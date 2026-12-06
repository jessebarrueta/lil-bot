#include "CameraCompanion.h"
#include "AmpCameraAssets.h"
#include <array>
#include <atomic>
#include <cmath>
#include <deque>
#include <map>
#include <mutex>
#include <string>

#if JUCE_WINDOWS
 #include <winsock2.h>
 #include <windows.h>
 #include <bcrypt.h>
#elif JUCE_MAC
 #include <Security/SecRandom.h>
#endif
#if ! JUCE_WINDOWS
 #include <cerrno>
 #include <fcntl.h>
 #include <sys/socket.h>
 #if ! JUCE_MAC
  #include <sys/random.h>
 #endif
#endif

namespace {
constexpr std::size_t maxHeaderBytes = 8192, maxBodyBytes = 2048, maxPendingCommands = 16;
constexpr double peerTimeoutMs = 4000.0, loadingTimeoutMs = 30000.0, commandExpiryMs = 1500.0;
double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }

// Both accept() and every send must remain cancellable even when readiness is
// stale or the browser abandons a large model download. Do not change the host's
// process-wide SIGPIPE disposition from inside a plug-in.
bool prepareSocket(juce::StreamingSocket& socket) {
   #if JUCE_WINDOWS
    u_long nonBlocking = 1;
    return ioctlsocket(static_cast<SOCKET>(socket.getRawSocketHandle()), FIONBIO, &nonBlocking) == 0;
   #else
    const int handle = socket.getRawSocketHandle();
    const int flags = fcntl(handle, F_GETFL, 0);
    if (flags < 0 || fcntl(handle, F_SETFL, flags | O_NONBLOCK) != 0) return false;
    #if JUCE_MAC
    const int suppressSigpipe = 1;
    if (setsockopt(handle, SOL_SOCKET, SO_NOSIGPIPE, &suppressSigpipe, sizeof(suppressSigpipe)) != 0) return false;
    #endif
    return true;
   #endif
}

// Zero means a transient interruption/full socket; negative means disconnected.
int writeAvailable(juce::StreamingSocket& socket, const char* bytes, int length) {
   #if JUCE_WINDOWS
    const auto count = ::send(static_cast<SOCKET>(socket.getRawSocketHandle()), bytes, length, 0);
    if (count < 0) {
        const int error = WSAGetLastError();
        if (error == WSAEWOULDBLOCK || error == WSAEINTR) return 0;
    }
   #else
    #if JUCE_MAC
    constexpr int sendFlags = 0; // SO_NOSIGPIPE was set on this socket.
    #else
    constexpr int sendFlags = MSG_NOSIGNAL;
    #endif
    const auto count = ::send(socket.getRawSocketHandle(), bytes, static_cast<std::size_t>(length), sendFlags);
    if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return 0;
   #endif
    return count > 0 ? static_cast<int>(count) : -1;
}

bool onMessageThread() {
    const auto* manager = juce::MessageManager::getInstanceWithoutCreating();
    return manager != nullptr && manager->isThisTheMessageThread();
}
juce::var object(std::initializer_list<std::pair<juce::Identifier, juce::var>> values) {
    auto* result = new juce::DynamicObject;
    for (const auto& entry : values) result->setProperty(entry.first, entry.second);
    return juce::var(result);
}
bool isHex(const juce::String& value, int length) {
    return value.length() == length && value.containsOnly("0123456789abcdef");
}
bool integer(const juce::var& value, double minimum, double maximum) {
    if (!value.isInt() && !value.isInt64() && !value.isDouble()) return false;
    const auto n = static_cast<double>(value);
    return std::isfinite(n) && n >= minimum && n <= maximum && std::floor(n) == n;
}
const char* reason(int status) {
    switch (status) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Content Too Large";
        case 429: return "Too Many Requests";
        default: return "Service Unavailable";
    }
}
struct Asset { const char* route; const char* resource; const char* type; };
constexpr Asset assets[] {
    { "/", "index_html", "text/html; charset=utf-8" },
    { "/index.html", "index_html", "text/html; charset=utf-8" },
    { "/style.css", "style_css", "text/css; charset=utf-8" },
    { "/app.js", "app_js", "text/javascript; charset=utf-8" },
    { "/amps/playground/camera.js", "camera_js", "text/javascript; charset=utf-8" },
    { "/vendor/mediapipe/vision_bundle.mjs", "vision_bundle_mjs", "text/javascript; charset=utf-8" },
    { "/vendor/mediapipe/wasm/vision_wasm_internal.js", "vision_wasm_internal_js", "text/javascript; charset=utf-8" },
    { "/vendor/mediapipe/wasm/vision_wasm_internal.wasm", "vision_wasm_internal_wasm", "application/wasm" },
    { "/vendor/mediapipe/hand_landmarker.task", "hand_landmarker_task", "application/octet-stream" },
    { "/vendor/mediapipe/LICENSE", "LICENSE", "text/plain; charset=utf-8" },
    { "/vendor/mediapipe/NOTICE.md", "NOTICE_md", "text/plain; charset=utf-8" },
    { "/vendor/mediapipe/manifest.json", "manifest_json", "application/json" }
};
}

struct CameraCompanion::Request {
    juce::String method, path, body;
    std::map<juce::String, juce::String> headers;
    juce::String header(const char* name) const {
        const auto it = headers.find(name);
        return it != headers.end() ? it->second : juce::String();
    }
};

struct CameraCompanion::DispatchState {
    explicit DispatchState(std::function<void(int)> callback) : apply(std::move(callback)) {}

    void invalidateClientLocked(const juce::String& message) {
        ++generation;
        client.clear();
        lastSequence = 0;
        pending.clear();
        state.connected = false;
        state.cameraState = "off";
        state.candidate = -1;
        state.progress = 0;
        state.message = message;
    }

    // Callback lock always precedes the state lock. Host notifications execute
    // without the state lock and may synchronously call getState() or stop().
    std::recursive_mutex callbackMutex;
    std::mutex mutex;
    std::function<void(int)> apply;
    State state;
    juce::String token, origin, client;
    std::uint64_t generation = 0, lastSequence = 0;
    double lastPeerAt = 0;
    std::deque<Command> pending;
};

class CameraCompanion::DispatchTimer final : private juce::Timer {
public:
    explicit DispatchTimer(std::shared_ptr<DispatchState> shared) : data(std::move(shared)) { startTimerHz(30); }
    ~DispatchTimer() override { cancel(); }
    void cancel() {
        cancelled->store(true, std::memory_order_release);
        stopTimer();
    }
    static void retire(std::unique_ptr<DispatchTimer>);

private:
    void timerCallback() override {
        // An in-flight callback owns its data independently of the service and
        // processor. The timer itself is retired only on the message thread.
        const auto shared = data;
        const auto cancellation = cancelled;
        for (std::size_t i = 0; i < maxPendingCommands; ++i) {
            std::lock_guard<std::recursive_mutex> callback(shared->callbackMutex);
            if (cancellation->load(std::memory_order_acquire)) return;
            int command = -1;
            {
                std::lock_guard<std::mutex> lock(shared->mutex);
                if (!shared->state.enabled) return;
                const auto timeout = shared->state.cameraState == "loading" ? loadingTimeoutMs : peerTimeoutMs;
                if (shared->state.connected && nowMs() - shared->lastPeerAt > timeout)
                    shared->invalidateClientLocked("Companion disconnected. Reopen it to reconnect; check its window to confirm the camera stopped.");
                if (shared->pending.empty()) return;
                const auto item = shared->pending.front();
                shared->pending.pop_front();
                if (!shared->state.connected || item.generation != shared->generation
                    || nowMs() - item.receivedAt > commandExpiryMs) continue;
                command = item.value;
                shared->state.lastCommand = command;
                ++shared->state.commandSerial;
            }
            // A recursive gate lets synchronous host callbacks stop the service,
            // while off-thread teardown waits only for this in-flight callback.
            const auto apply = shared->apply;
            if (apply) apply(command);
        }
    }

    std::shared_ptr<DispatchState> data;
    std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);
};

void CameraCompanion::DispatchTimer::retire(std::unique_ptr<DispatchTimer> timer) {
    if (!timer) return;
    if (onMessageThread() || juce::MessageManager::getInstanceWithoutCreating() == nullptr) return;

    // stopTimer() alone cannot invalidate a raw Timer pointer already selected
    // by JUCE's message loop. Keep ownership until that same thread retires it.
    auto ownership = std::make_shared<std::unique_ptr<DispatchTimer>>(std::move(timer));
    if (juce::MessageManager::callAsync([ownership] { ownership->reset(); })) return;

    // The host may already be shutting its message loop down. A failed post must
    // not destroy the timer on this worker; JUCE's shutdown cleanup owns it now.
    struct ShutdownCleanup final : juce::DeletedAtShutdown {
        explicit ShutdownCleanup(std::unique_ptr<DispatchTimer> value) : stopped(std::move(value)) {}
        std::unique_ptr<DispatchTimer> stopped;
    };
    new ShutdownCleanup(std::move(*ownership));
}

CameraCompanion::CameraCompanion(std::function<void(int)> callback)
    : juce::Thread("Amp camera companion"), dispatch(std::make_shared<DispatchState>(std::move(callback))) {}

CameraCompanion::~CameraCompanion() {
    stop();
    std::lock_guard<std::recursive_mutex> callback(dispatch->callbackMutex);
    dispatch->apply = {};
}

juce::String CameraCompanion::makeSecret() {
    std::array<unsigned char, 32> bytes {};
   #if JUCE_WINDOWS
    if (BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()),
                       BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return {};
   #elif JUCE_MAC
    if (SecRandomCopyBytes(kSecRandomDefault, bytes.size(), bytes.data()) != errSecSuccess) return {};
   #else
    std::size_t filled = 0;
    while (filled < bytes.size()) {
        const auto count = getrandom(bytes.data() + filled, bytes.size() - filled, 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return {};
        filled += static_cast<std::size_t>(count);
    }
   #endif
    return juce::String::toHexString(bytes.data(), static_cast<int>(bytes.size()), 0);
}

bool CameraCompanion::start(int preferredPort) {
    if (!onMessageThread() || preferredPort < 0 || preferredPort > 65535) return false;
    stop();
    auto secret = makeSecret();
    auto socket = std::make_unique<juce::StreamingSocket>();
    if (secret.isEmpty() || !socket->createListener(preferredPort, "127.0.0.1") || !prepareSocket(*socket)) {
        std::lock_guard<std::mutex> lock(dispatch->mutex);
        dispatch->state.message = "The local camera companion could not start. This host may block local connections. Keyboard shortcuts still work.";
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(dispatch->mutex);
        dispatch->token = secret;
        dispatch->origin = "http://127.0.0.1:" + juce::String(socket->getBoundPort());
        listener = std::move(socket);
        dispatch->state.enabled = true;
        dispatch->state.message = "Waiting for the camera companion. Enable the camera in its browser window.";
    }
    if (!startThread(juce::Thread::Priority::low)) {
        stop();
        std::lock_guard<std::mutex> lock(dispatch->mutex);
        dispatch->state.message = "The local camera companion could not start. Keyboard shortcuts still work.";
        return false;
    }
    dispatchTimer = std::make_unique<DispatchTimer>(dispatch);
    return true;
}

bool CameraCompanion::open() {
    if (!start()) return false;
    if (getLaunchUrl().launchInDefaultBrowser()) return true;
    stop();
    std::lock_guard<std::mutex> lock(dispatch->mutex);
    dispatch->state.message = "The default browser could not open. Check your browser settings, then try again.";
    return false;
}

void CameraCompanion::stop() {
    auto retired = std::move(dispatchTimer);
    if (retired) retired->cancel();
    {
        // Drain an existing host callback before its processor may disappear.
        // This never waits for the message loop to run a posted cleanup task.
        std::lock_guard<std::recursive_mutex> callback(dispatch->callbackMutex);
        std::lock_guard<std::mutex> lock(dispatch->mutex);
        dispatch->state.enabled = false;
        dispatch->token.clear();
        dispatch->invalidateClientLocked("Gestures disconnected. The companion will stop its camera when it detects the lost connection.");
    }
    // Worker reads/writes poll in bounded slices, so shutdown never waits on a
    // browser to finish a download. No worker touches the processor directly.
    signalThreadShouldExit();
    stopThread(3000);
    listener.reset();
    {
        std::lock_guard<std::mutex> lock(dispatch->mutex);
        dispatch->origin.clear();
    }
    DispatchTimer::retire(std::move(retired));
}

CameraCompanion::State CameraCompanion::getState() const {
    std::lock_guard<std::mutex> lock(dispatch->mutex);
    return dispatch->state;
}

juce::URL CameraCompanion::getLaunchUrl() const {
    std::lock_guard<std::mutex> lock(dispatch->mutex);
    if (!dispatch->state.enabled) return {};
    // URL(String) parses the fragment, then launchInDefaultBrowser() escapes its
    // '=' as %3D. Keep this already-formed loopback URL intact through toString(true).
    return juce::URL::createWithoutParsing(dispatch->origin + "/#session=" + dispatch->token);
}

void CameraCompanion::run() {
    while (!threadShouldExit()) {
        if (listener->waitUntilReady(true, 50) <= 0) continue;
        std::unique_ptr<juce::StreamingSocket> socket(listener->waitForNextConnection());
        if (!socket || !socket->isLocal() || !prepareSocket(*socket)) continue;
        Request request;
        if (readRequest(*socket, request)) handleRequest(*socket, request);
    }
}

bool CameraCompanion::readRequest(juce::StreamingSocket& socket, Request& request) {
    std::string bytes;
    std::size_t headerEnd = std::string::npos, bodySize = 0;
    const auto deadline = nowMs() + 1200.0;
    while (!threadShouldExit() && nowMs() < deadline) {
        if (socket.waitUntilReady(true, 50) <= 0) continue;
        std::array<char, 2048> buffer {};
        const auto count = socket.read(buffer.data(), static_cast<int>(buffer.size()), false);
        if (count <= 0) return false;
        bytes.append(buffer.data(), static_cast<std::size_t>(count));
        if (bytes.find('\0') != std::string::npos) break;
        if (headerEnd == std::string::npos) {
            headerEnd = bytes.find("\r\n\r\n");
            if ((headerEnd == std::string::npos && bytes.size() > maxHeaderBytes)
                || (headerEnd != std::string::npos && headerEnd > maxHeaderBytes)) break;
            if (headerEnd == std::string::npos) continue;
            const auto headerText = juce::String::fromUTF8(bytes.data(), static_cast<int>(headerEnd));
            auto lines = juce::StringArray::fromLines(headerText);
            if (lines.isEmpty()) break;
            auto first = juce::StringArray::fromTokens(lines[0], " ", "");
            if (first.size() != 3 || first[2] != "HTTP/1.1") break;
            request.method = first[0]; request.path = first[1];
            bool invalid = false;
            for (int i = 1; i < lines.size(); ++i) {
                const auto colon = lines[i].indexOfChar(':');
                if (colon <= 0 || lines[i].startsWithChar(' ') || lines[i].startsWithChar('\t')) { invalid = true; break; }
                auto name = lines[i].substring(0, colon).toLowerCase();
                if (!name.containsOnly("abcdefghijklmnopqrstuvwxyz0123456789-")) { invalid = true; break; }
                const auto value = lines[i].substring(colon + 1).trim();
                if (!request.headers.emplace(name, value).second) { invalid = true; break; }
            }
            const auto length = request.header("content-length");
            if (invalid || request.headers.count("transfer-encoding") != 0
                || request.headers.count("expect") != 0) break;
            if (length.isNotEmpty()) {
                if (length.length() > 6 || !length.containsOnly("0123456789")) break;
                bodySize = static_cast<std::size_t>(length.getIntValue());
            } else if (request.method == "POST") break;
            if (bodySize > maxBodyBytes) {
                respondJson(socket, 413, object({ { "error", "Request is too large." } }));
                return false;
            }
            if (request.method == "GET" && bodySize != 0) break;
        }
        if (headerEnd != std::string::npos && bytes.size() >= headerEnd + 4 + bodySize) {
            // Deliberately no request pipelining or protocol upgrades.
            if (bytes.size() != headerEnd + 4 + bodySize) break;
            request.body = juce::String::fromUTF8(bytes.data() + headerEnd + 4, static_cast<int>(bodySize));
            return true;
        }
    }
    respondJson(socket, 400, object({ { "error", "Invalid or incomplete request." } }));
    return false;
}

void CameraCompanion::respond(juce::StreamingSocket& socket, int status, const juce::String& type,
                              const void* data, std::size_t length) {
    const auto headers = "HTTP/1.1 " + juce::String(status) + " " + reason(status) + "\r\n"
        "Content-Type: " + type + "\r\nContent-Length: " + juce::String(static_cast<juce::int64>(length)) + "\r\n"
        "Connection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        "Referrer-Policy: no-referrer\r\nCross-Origin-Opener-Policy: same-origin\r\n"
        "Cross-Origin-Embedder-Policy: require-corp\r\nCross-Origin-Resource-Policy: same-origin\r\n"
        "Permissions-Policy: camera=(self), microphone=(), geolocation=()\r\n"
        "Content-Security-Policy: default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; "
        "style-src 'self' 'unsafe-inline'; img-src 'self' data:; media-src 'self' blob:; "
        "connect-src 'self'; worker-src 'self' blob:; object-src 'none'; base-uri 'none'; "
        "frame-ancestors 'none'; form-action 'none'\r\n\r\n";
    const auto deadline = nowMs() + 15000.0;
    const auto write = [&](const char* bytes, std::size_t total) {
        std::size_t sent = 0;
        while (sent < total && !threadShouldExit() && nowMs() < deadline) {
            const auto ready = socket.waitUntilReady(false, 50);
            if (ready < 0) return false;
            if (ready == 0) continue;
            const auto count = writeAvailable(socket, bytes + sent, static_cast<int>(std::min<std::size_t>(total - sent, 16384)));
            if (count < 0) return false;
            sent += static_cast<std::size_t>(count);
        }
        return sent == total;
    };
    if (write(headers.toRawUTF8(), headers.getNumBytesAsUTF8()))
        write(static_cast<const char*>(data), length);
}

void CameraCompanion::respondJson(juce::StreamingSocket& socket, int status, const juce::var& value) {
    const auto json = juce::JSON::toString(value, true);
    respond(socket, status, "application/json; charset=utf-8", json.toRawUTF8(), json.getNumBytesAsUTF8());
}

juce::var CameraCompanion::stateJson() const {
    const auto value = getState();
    return object({ { "enabled", value.enabled }, { "connected", value.connected },
        { "cameraState", value.cameraState }, { "message", value.message },
        { "candidate", value.candidate }, { "progress", value.progress },
        { "lastCommand", value.lastCommand }, { "commandSerial", static_cast<juce::int64>(value.commandSerial) } });
}

void CameraCompanion::handleRequest(juce::StreamingSocket& socket, const Request& request) {
    const auto shared = dispatch;
    juce::String expectedOrigin, expectedToken;
    {
        std::lock_guard<std::mutex> lock(shared->mutex);
        if (!shared->state.enabled) return;
        expectedOrigin = shared->origin; expectedToken = shared->token;
    }
    const auto error = [&](int status, const char* message) {
        respondJson(socket, status, object({ { "error", message } }));
    };
    if (request.header("host") != expectedOrigin.fromFirstOccurrenceOf("//", false, false)
        || (request.header("origin").isNotEmpty() && request.header("origin") != expectedOrigin)
        || request.header("sec-fetch-site") == "cross-site") {
        error(403, "Only the local companion may connect."); return;
    }
    if (!request.path.startsWith("/api/")) {
        if (request.method != "GET") { error(405, "Only GET is supported for assets."); return; }
        for (const auto& asset : assets) {
            if (request.path != asset.route) continue;
            int size = 0;
            const auto* data = AmpCameraAssets::getNamedResource(asset.resource, size);
            if (data != nullptr && size > 0) respond(socket, 200, asset.type, data, static_cast<std::size_t>(size));
            else error(404, "Companion asset is missing.");
            return;
        }
        error(404, "Not found."); return;
    }
    if (expectedToken.isEmpty() || request.header("authorization") != "Bearer " + expectedToken) {
        error(401, "This companion session has expired. Reopen it from the plug-in."); return;
    }
    if (request.method == "POST" && (request.header("origin") != expectedOrigin
        || request.header("content-type").upToFirstOccurrenceOf(";", false, false).trim() != "application/json")) {
        error(403, "A same-origin JSON request is required."); return;
    }
    if (request.path == "/api/connect" && request.method == "POST") {
        const auto body = juce::JSON::parse(request.body);
        const auto nextClient = body["clientId"].toString();
        if (!body.isObject() || !isHex(nextClient, 32)) { error(400, "Invalid client identifier."); return; }
        {
            std::lock_guard<std::mutex> lock(shared->mutex);
            if (!shared->state.enabled || shared->token != expectedToken) return;
            // A retried handshake must not reopen the replay window by clearing
            // the active client's sequence watermark or queued-command generation.
            if (!shared->state.connected || shared->client != nextClient) {
                shared->invalidateClientLocked("Connected. Enable camera in the companion, or use its number keys.");
                shared->client = nextClient;
                shared->state.connected = true;
            }
            shared->lastPeerAt = nowMs();
        }
        respondJson(socket, 200, object({ { "ok", true }, { "state", stateJson() } })); return;
    }
    {
        std::lock_guard<std::mutex> lock(shared->mutex);
        if (!shared->state.enabled || shared->token != expectedToken || !shared->state.connected
            || request.header("x-amp-client") != shared->client || shared->client.isEmpty()) {
            // Response is sent outside the lock below.
            expectedToken.clear();
        } else shared->lastPeerAt = nowMs();
    }
    if (expectedToken.isEmpty()) { error(409, "This companion is disconnected. Reopen it from the plug-in."); return; }
    if (request.path == "/api/state" && request.method == "GET") {
        respondJson(socket, 200, object({ { "ok", true }, { "state", stateJson() } })); return;
    }
    if (request.path != "/api/event" || request.method != "POST") { error(404, "Not found."); return; }
    const auto body = juce::JSON::parse(request.body);
    const auto kind = body["kind"].toString();
    if (!body.isObject() || !integer(body["seq"], 1, 9007199254740991.0)) { error(400, "Invalid event sequence."); return; }
    const auto sequence = static_cast<std::uint64_t>(static_cast<double>(body["seq"]));
    const auto gesture = body["gesture"];
    const auto cameraState = body["state"].toString();
    if ((kind == "gesture" && !integer(gesture, 0, 5))
        || (kind == "candidate" && (!integer(gesture, -1, 5)
            || (!body["progress"].isDouble() && !body["progress"].isInt() && !body["progress"].isInt64())
            || !std::isfinite(static_cast<double>(body["progress"]))
            || static_cast<double>(body["progress"]) < 0 || static_cast<double>(body["progress"]) > 1))
        || (kind == "status" && cameraState != "off" && cameraState != "loading" && cameraState != "ready"
            && cameraState != "tracking" && cameraState != "error")
        || (kind != "gesture" && kind != "candidate" && kind != "status" && kind != "disconnect")) {
        error(400, "Invalid control event."); return;
    }
    int result = 200;
    {
        std::lock_guard<std::mutex> lock(shared->mutex);
        if (!shared->state.enabled || !shared->state.connected || shared->token != expectedToken
            || request.header("x-amp-client") != shared->client || sequence <= shared->lastSequence) result = 409;
        else if (kind == "gesture" && shared->pending.size() >= maxPendingCommands) result = 429;
        else {
            shared->lastSequence = sequence;
            if (kind == "gesture") shared->pending.push_back({ static_cast<int>(gesture), shared->generation, nowMs() });
            else if (kind == "candidate") {
                shared->state.candidate = static_cast<int>(gesture);
                shared->state.progress = shared->state.candidate < 0 ? 0.f : static_cast<float>(body["progress"]);
            } else if (kind == "status") {
                shared->state.cameraState = cameraState;
                shared->state.message = body["message"].toString().substring(0, 240);
                if (cameraState == "off" || cameraState == "error") {
                    shared->state.candidate = -1; shared->state.progress = 0.f; shared->pending.clear();
                }
            } else shared->invalidateClientLocked("Companion disconnected. Keyboard shortcuts still work in the plug-in.");
        }
    }
    if (result != 200) { error(result, "Stale event or full control queue. Reopen the companion."); return; }
    respondJson(socket, 200, object({ { "ok", true } }));
}
