#include "CameraCompanion.h"
#include <atomic>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
struct Endpoint {
    juce::String origin, token, client { "0123456789abcdef0123456789abcdef" };
    int port;
    explicit Endpoint(const CameraCompanion& service) {
        const auto url = service.getLaunchUrl().toString(true);
        origin = url.upToFirstOccurrenceOf("/#", false, false);
        token = url.fromFirstOccurrenceOf("#session=", false, false);
        port = juce::URL(origin).getPort();
    }
};
struct Response { int status = 0; std::string headers, body; };
Response rawRequest(const Endpoint& endpoint, const juce::String& request) {
    juce::StreamingSocket socket;
    check(socket.connect("127.0.0.1", endpoint.port, 1000), "Local service connection failed");
    check(socket.write(request.toRawUTF8(), static_cast<int>(request.getNumBytesAsUTF8()))
        == static_cast<int>(request.getNumBytesAsUTF8()), "Request write failed");
    std::string data;
    const auto deadline = juce::Time::getMillisecondCounterHiRes() + 10000.0;
    while (juce::Time::getMillisecondCounterHiRes() < deadline) {
        const auto ready = socket.waitUntilReady(true, 50);
        if (ready < 0) break;
        if (ready == 0) continue;
        char buffer[32768];
        const auto count = socket.read(buffer, sizeof(buffer), false);
        if (count <= 0) break;
        data.append(buffer, static_cast<std::size_t>(count));
    }
    const auto split = data.find("\r\n\r\n");
    check(split != std::string::npos, "Incomplete HTTP response");
    Response result;
    result.headers = data.substr(0, split);
    result.body = data.substr(split + 4);
    result.status = std::stoi(data.substr(9, 3));
    return result;
}
Response request(const Endpoint& endpoint, const juce::String& method, const juce::String& path,
                 const juce::String& body = {}, const juce::String& extraHeaders = {}) {
    return rawRequest(endpoint, method + " " + path + " HTTP/1.1\r\nHost: 127.0.0.1:"
        + juce::String(endpoint.port) + "\r\nOrigin: " + endpoint.origin
        + "\r\nAuthorization: Bearer " + endpoint.token + "\r\nX-Amp-Client: " + endpoint.client
        + "\r\nContent-Type: application/json\r\nContent-Length: "
        + juce::String(static_cast<juce::int64>(body.getNumBytesAsUTF8()))
        + "\r\nConnection: close\r\n" + extraHeaders + "\r\n" + body);
}
void connect(const Endpoint& endpoint) {
    check(request(endpoint, "POST", "/api/connect", "{\"clientId\":\"" + endpoint.client + "\"}").status == 200,
          "Companion authentication failed");
}
juce::String event(int seq, int command) {
    return "{\"seq\":" + juce::String(seq) + ",\"kind\":\"gesture\",\"gesture\":" + juce::String(command) + "}";
}
class TimerDispatchBarrier final : private juce::Timer {
public:
    TimerDispatchBarrier() { startTimer(50); }
    ~TimerDispatchBarrier() override { stopTimer(); }
    bool reached = false;
private:
    void timerCallback() override { stopTimer(); reached = true; }
};

void pump() {
    check(juce::MessageManager::getInstance()->isThisTheMessageThread(),
          "Companion test attempted timer delivery outside the message thread");
    // Pinned JUCE advances countdowns on TimerThread, not in this synchronous
    // dispatch call. A fixed sleep followed by one call can therefore dispatch
    // nothing, particularly while TimerThread starts on a busy runner. Observe
    // a timer firing instead: this barrier's 50 ms period follows the already
    // registered companion's 33 ms period, so queued commands have had a real
    // dispatch opportunity before either positive or negative assertions run.
    // This does not resend requests or retry failed assertions. The bounded
    // deadline remains shorter than the service's 1500 ms stale-command limit.
    TimerDispatchBarrier barrier;
    const auto deadline = juce::Time::getMillisecondCounterHiRes() + 1000.0;
    while (!barrier.reached && juce::Time::getMillisecondCounterHiRes() < deadline) {
        juce::Timer::callPendingTimersSynchronously();
        if (!barrier.reached) juce::Thread::sleep(1);
    }
    check(barrier.reached, "JUCE timer dispatch barrier timed out before TimerThread advanced its countdown");
}

void protocolAndIsolation() {
    std::vector<int> commands;
    bool onMessageThread = true;
    CameraCompanion service([&](int command) {
        onMessageThread = onMessageThread && juce::MessageManager::getInstance()->isThisTheMessageThread();
        commands.push_back(command);
    });
    CameraCompanion other([](int) {});
    check(!service.getState().enabled && service.getLaunchUrl().isEmpty(), "Camera auto-started");
    check(service.start() && other.start(), "Could not start isolated companions");
    Endpoint first(service), second(other);
    check(first.token.length() == 64 && first.token != second.token && first.port != second.port,
          "Plug-in instances did not receive independent sessions");
    const auto browserUrl = service.getLaunchUrl();
    const auto launched = browserUrl.toString(true); // Same serialization used by JUCE's browser launcher.
    check(launched == first.origin + "/#session=" + first.token && !launched.contains("%3D"),
          "Browser launch escaped the session fragment delimiter");
    check(!launched.containsChar('?') && browserUrl.getParameterNames().isEmpty(),
          "Browser launch moved the session token into a query string");

    auto wrong = first; wrong.token = second.token;
    check(request(wrong, "POST", "/api/connect", "{\"clientId\":\"" + first.client + "\"}").status == 401,
          "Another plug-in's token was accepted");
    wrong = first; wrong.origin = "https://unrelated.example";
    check(request(wrong, "POST", "/api/connect", "{}").status == 403, "Foreign Origin accepted");
    check(rawRequest(first, "GET / HTTP/1.1\r\nHost: unrelated.example\r\n\r\n").status == 403,
          "Foreign Host accepted (DNS rebinding)");
    check(rawRequest(first, "GET /api/state HTTP/1.1\r\nHost: 127.0.0.1:" + juce::String(first.port)
        + "\r\n\r\n").status == 401, "Unauthenticated state exposed");
    connect(first);
    check(service.getState().connected, "Authenticated companion not connected");
    wrong = first; wrong.client = "ffffffffffffffffffffffffffffffff";
    check(request(wrong, "POST", "/api/event", event(1, 1)).status == 409, "Wrong client accepted");
    check(request(first, "POST", "/api/event", event(1, 8)).status == 400, "Invalid gesture accepted");
    check(request(first, "POST", "/api/event", event(1, 0)).status == 200, "Clean command rejected");
    check(request(first, "POST", "/api/event", event(1, 3)).status == 409, "Replay accepted");
    connect(first);
    check(request(first, "POST", "/api/event", event(1, 3)).status == 409,
          "Repeated connect reset the replay boundary");
    for (int value = 1; value <= 5; ++value)
        check(request(first, "POST", "/api/event", event(value + 1, value)).status == 200, "Slot command rejected");
    check(commands.empty(), "Worker invoked audio/host control instead of message thread");
    pump();
    check(onMessageThread, "Companion control callback ran outside the message thread");
    if (commands != std::vector<int>({0, 1, 2, 3, 4, 5})) {
        std::cerr << "Expected companion commands [0,1,2,3,4,5]; received [";
        for (std::size_t i = 0; i < commands.size(); ++i)
            std::cerr << (i == 0 ? "" : ",") << commands[i];
        std::cerr << "]\n";
        check(false, "Companion control mapping/order failed after confirmed timer dispatch");
    }
    check(service.getState().lastCommand == 5 && service.getState().commandSerial == 6,
          "Accepted-command feedback missing");

    check(request(first, "POST", "/api/event", "{\"seq\":7,\"kind\":\"candidate\",\"gesture\":3,\"progress\":0.5}").status == 200,
          "Candidate progress rejected");
    pump();
    check(commands.size() == 6 && service.getState().candidate == 3, "Candidate changed sound");
    check(request(first, "POST", "/api/event", "{\"seq\":8,\"kind\":\"candidate\",\"gesture\":-1,\"progress\":0}").status == 200,
          "Absent hand rejected");
    pump();
    check(commands.size() == 6 && service.getState().candidate == -1, "No hand became clean bypass");

    check(request(first, "POST", "/api/event", event(9, 4)).status == 200, "Queue setup failed");
    const auto oldPage = first;
    first.client = "abcdef0123456789abcdef0123456789";
    connect(first);
    check(request(oldPage, "POST", "/api/event", "{\"seq\":10,\"kind\":\"disconnect\"}").status == 409,
          "A reloaded page's late disconnect revoked the replacement client");
    check(service.getState().connected, "Replacement client lost its connection after an old page closed");
    pump();
    check(commands.size() == 6, "Replaced client dispatched a queued stale command");
    check(request(first, "POST", "/api/event", event(1, 2)).status == 200, "New client sequence did not reset");
    check(request(first, "POST", "/api/event", "{\"seq\":2,\"kind\":\"disconnect\"}").status == 200,
          "Explicit disconnect rejected");
    pump();
    check(commands.size() == 6 && !service.getState().connected, "Disconnected client dispatched a queued command");
    check(request(first, "POST", "/api/event", event(3, 1)).status == 409, "Disconnected client accepted");
    connect(first);
    check(request(first, "POST", "/api/event", event(1, 4)).status == 200, "Native-stop setup failed");
    service.stop(); pump();
    check(commands.size() == 6 && service.getLaunchUrl().isEmpty(), "Native stop retained a queued command/session");
    check(service.start(), "Companion restart failed");
    check(Endpoint(service).token != first.token, "Native restart reused session secret");
}

void assetsAndBounds() {
    int commands = 0;
    CameraCompanion service([&](int) { ++commands; });
    check(service.start(), "Service start failed");
    Endpoint endpoint(service);
    const auto page = request(endpoint, "GET", "/");
    check(page.status == 200 && page.body.find("<html") != std::string::npos, "Offline companion page missing");
    check(page.headers.find("connect-src 'self'") != std::string::npos
        && page.headers.find("frame-ancestors 'none'") != std::string::npos, "Local-only page policy missing");
    for (const auto* path : { "/app.js", "/style.css", "/amps/playground/camera.js",
                            "/vendor/mediapipe/vision_bundle.mjs", "/vendor/mediapipe/wasm/vision_wasm_internal.js",
                            "/vendor/mediapipe/hand_landmarker.task", "/vendor/mediapipe/LICENSE",
                            "/vendor/mediapipe/NOTICE.md", "/vendor/mediapipe/manifest.json" }) {
        const auto response = request(endpoint, "GET", path);
        check(response.status == 200 && !response.body.empty(), "Required offline asset missing");
    }
    const auto wasm = request(endpoint, "GET", "/vendor/mediapipe/wasm/vision_wasm_internal.wasm");
    check(wasm.status == 200 && wasm.body.size() == 14665716 && wasm.body.substr(0, 4) == std::string("\0asm", 4),
          "Bundled WASM missing, truncated or corrupt");
    check(wasm.headers.find("application/wasm") != std::string::npos, "WASM MIME type wrong");
    check(request(endpoint, "GET", "/../../etc/passwd").status == 404, "Path outside asset allowlist served");
    check(request(endpoint, "GET", "/vendor/mediapipe/../secret").status == 404, "Asset traversal served");
    check(request(endpoint, "POST", "/", "{}").status == 405, "Asset mutation accepted");
    check(request(endpoint, "POST", "/api/connect", juce::String::repeatedString("x", 2049)).status == 413,
          "Oversized message accepted");
    check(request(endpoint, "GET", "/", {}, "Host: localhost\r\n").status == 400, "Duplicate Host accepted");
    check(request(endpoint, "GET", "/", {}, "Transfer-Encoding: chunked\r\n").status == 400,
          "Ambiguous request framing accepted");
    connect(endpoint);
    for (int seq = 1; seq <= 16; ++seq)
        check(request(endpoint, "POST", "/api/event", event(seq, 1)).status == 200, "Bounded mailbox filled early");
    check(request(endpoint, "POST", "/api/event", event(17, 2)).status == 429, "Unbounded command mailbox");
    service.stop(); pump();
    check(commands == 0, "Stopping a full mailbox dispatched commands");
}

void expiryAndShutdown() {
    int commands = 0;
    CameraCompanion service([&](int) { ++commands; });
    check(service.start(), "Service start failed");
    Endpoint endpoint(service); connect(endpoint);
    check(request(endpoint, "POST", "/api/event", event(1, 2)).status == 200, "Expiry setup failed");
    juce::Thread::sleep(1600); pump();
    check(commands == 0, "Stale queued gesture fired after a message-thread stall");
    juce::Thread::sleep(2500); pump();
    check(!service.getState().connected && commands == 0, "Dead companion did not expire harmlessly");
    check(request(endpoint, "POST", "/api/event", event(2, 0)).status == 409, "Expired companion could change sound");

    juce::StreamingSocket slow;
    check(slow.connect("127.0.0.1", endpoint.port, 1000), "Slow client setup failed");
    const juce::String partial { "POST /api/event HTTP/1.1\r\nHost: " };
    slow.write(partial.toRawUTF8(), static_cast<int>(partial.getNumBytesAsUTF8()));
    juce::Thread::sleep(60);
    auto start = juce::Time::getMillisecondCounterHiRes();
    service.stop();
    check(juce::Time::getMillisecondCounterHiRes() - start < 1000.0, "Incomplete request blocked native shutdown");

    check(service.start(), "Asset shutdown setup failed"); endpoint = Endpoint(service);
    juce::StreamingSocket abandoned;
    check(abandoned.connect("127.0.0.1", endpoint.port, 1000), "Asset client setup failed");
    const auto asset = "GET /vendor/mediapipe/wasm/vision_wasm_internal.wasm HTTP/1.1\r\nHost: 127.0.0.1:"
        + juce::String(endpoint.port) + "\r\n\r\n";
    abandoned.write(asset.toRawUTF8(), static_cast<int>(asset.getNumBytesAsUTF8()));
    juce::Thread::sleep(80);
    start = juce::Time::getMillisecondCounterHiRes();
    service.stop();
    check(juce::Time::getMillisecondCounterHiRes() - start < 1000.0, "Unread large asset blocked native shutdown");
}

void backgroundDestruction() {
    // Hosts can dispose a processor on a worker while the message thread is in
    // its control callback. Teardown must drain that callback without waiting
    // for a new message-thread lock or leaving a raw timer target behind.
    std::atomic<bool> callbackStarted { false }, destroyed { false };
    juce::WaitableEvent callbackEntered, destructionRequested;
    int commands = 0;
    bool teardownStartedDuringCallback = false, teardownWaitedForCallback = false;
    auto service = std::make_unique<CameraCompanion>([&](int) {
        callbackStarted.store(true);
        callbackEntered.signal();
        teardownStartedDuringCallback = destructionRequested.wait(1000);
        juce::Thread::sleep(40);
        teardownWaitedForCallback = !destroyed.load();
        ++commands;
    });
    check(service->start(), "Background teardown setup failed");
    Endpoint endpoint(*service); connect(endpoint);
    check(request(endpoint, "POST", "/api/event", event(1, 3)).status == 200, "Callback teardown setup failed");
    std::thread remover([owned = std::move(service), &callbackEntered, &destructionRequested, &destroyed]() mutable {
        if (callbackEntered.wait(1500)) destructionRequested.signal();
        owned.reset();
        destroyed.store(true);
    });
    // callPendingTimersSynchronously dispatches timers that are already due;
    // JUCE's TimerThread advances their countdown separately. Keep pumping
    // until the callback actually enters instead of joining after one tick.
    const auto dispatchDeadline = juce::Time::getMillisecondCounterHiRes() + 1000.0;
    try {
        while (!callbackStarted.load() && juce::Time::getMillisecondCounterHiRes() < dispatchDeadline)
            pump();
    } catch (...) {
        remover.join(); // A failed scheduler barrier must also drain ownership.
        throw;
    }
    const bool enteredBeforeJoin = callbackStarted.load();
    remover.join(); // Join on timeout too, so every failure cleans up safely.
    check(enteredBeforeJoin, "Message-thread dispatch did not enter the teardown callback before timeout");
    check(teardownStartedDuringCallback, "Background teardown did not start while the callback was active");
    check(destroyed.load() && commands == 1, "Background destruction did not drain the active callback");
    check(teardownWaitedForCallback, "Processor lifetime ended while its control callback was still running");
    pump();
    check(commands == 1, "Destroyed companion retained an active callback");

    auto pending = std::make_unique<CameraCompanion>([&](int) { ++commands; });
    check(pending->start(), "Pending teardown setup failed");
    endpoint = Endpoint(*pending); connect(endpoint);
    check(request(endpoint, "POST", "/api/event", event(1, 4)).status == 200, "Pending teardown event failed");
    std::thread pendingRemover([owned = std::move(pending)]() mutable { owned.reset(); });
    pendingRemover.join(); // Deliberately no message pumping while it shuts down.
    pump();
    check(commands == 1, "Background destruction dispatched a stale pending command");
}
}

int main() {
    juce::ScopedJuceInitialiser_GUI initialize;
    try {
        protocolAndIsolation(); std::cout << "PASS: authenticated per-instance control, ordered message-thread delivery and session revocation\n";
        assetsAndBounds(); std::cout << "PASS: complete offline camera assets, request boundaries and bounded mailbox\n";
        expiryAndShutdown(); std::cout << "PASS: stale/lost companion expiry and bounded native shutdown\n";
        backgroundDestruction(); std::cout << "PASS: background host teardown drains callbacks and revokes pending gestures\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << "FAIL: " << error.what() << '\n'; return 1; }
}
