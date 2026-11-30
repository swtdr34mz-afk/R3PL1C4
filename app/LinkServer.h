#pragma once
// R3PL1C4 · the 0MN1 LINK.
//
// A tiny web server on this computer only (127.0.0.1, never the network, so no firewall question). 0MN1 runs in
// the browser next to it and asks:
//   GET /r3pl1c4/state   the target (name, level, key, hold time), the phase, the last score and the tips
//   GET /r3pl1c4/listen  play the target
//   GET /r3pl1c4/arm     get ready for a note (0MN1 then plays your synth itself, over its own MIDI)
// So while you turn knobs in 0MN1's editor, 0MN1 plays the note, R3PL1C4 hears it and the match updates live.
// Several R3PL1C4s each take the next free port of 47310..47313.

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <functional>
#include <memory>

namespace r3
{
    class LinkServer : private juce::Thread
    {
    public:
        static constexpr int firstPort = 47310, portCount = 4;

        LinkServer();
        ~LinkServer() override;

        bool start();
        void stop();
        int port() const { return boundPort.load(); }
        bool connected() const;                    // 0MN1 asked within the last 3 s

        void setState (const juce::String& json);
        std::function<void (const juce::String& command)> onCommand;   // message thread: "listen", "arm", "stop"

        static bool originAllowed (const juce::String& origin);

    private:
        void run() override;
        void handle (juce::StreamingSocket&);

        juce::StreamingSocket listener;
        std::atomic<int> boundPort { 0 };
        std::atomic<bool> running { false };
        std::atomic<juce::int64> lastSeen { 0 };
        juce::CriticalSection lock;
        juce::String state { "{}" };
        std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    };
}
