#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>

// Optional control service. The browser owns camera capture and inference; this
// object only handles bounded local control messages. Nothing here runs in the
// audio callback, and no connection/session state belongs in a saved project.
class CameraCompanion final : private juce::Thread {
public:
    struct State {
        bool enabled = false;
        bool connected = false;
        juce::String cameraState { "off" };
        juce::String message { "Camera gestures are off. Keyboard shortcuts work without a camera." };
        int candidate = -1;
        float progress = 0.f;
        int lastCommand = -1;
        std::uint64_t commandSerial = 0;
    };

    explicit CameraCompanion(std::function<void(int)> applyCommand);
    ~CameraCompanion() override;

    // start/open are message-thread operations. Each rotates the secret and
    // revokes the previous companion. stop/destruction also support host teardown
    // on another thread; they drain callbacks without locking the message manager.
    bool start(int preferredPort = 0);
    bool open();
    void stop();
    State getState() const;
    // Preserve the literal fragment delimiter when JUCE serializes for launch.
    juce::URL getLaunchUrl() const;

private:
    struct Command {
        int value;
        std::uint64_t generation;
        double receivedAt;
    };
    struct Request;
    struct DispatchState;
    class DispatchTimer;
    void run() override;
    bool readRequest(juce::StreamingSocket&, Request&);
    void handleRequest(juce::StreamingSocket&, const Request&);
    void respond(juce::StreamingSocket&, int status, const juce::String& type,
                 const void* data, std::size_t length);
    void respondJson(juce::StreamingSocket&, int status, const juce::var&);
    juce::var stateJson() const;
    static juce::String makeSecret();

    std::shared_ptr<DispatchState> dispatch;
    std::unique_ptr<DispatchTimer> dispatchTimer;
    std::unique_ptr<juce::StreamingSocket> listener;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CameraCompanion)
};
