#include "LinkServer.h"

namespace r3
{
    LinkServer::LinkServer() : juce::Thread ("R3PL1C4 0MN1 link") {}

    LinkServer::~LinkServer()
    {
        alive->store (false);
        stop();
    }

    bool LinkServer::start()
    {
        if (running.load()) return true;
        for (int p = firstPort; p < firstPort + portCount; ++p)
        {
            if (listener.createListener (p, "127.0.0.1"))
            {
                boundPort = p;
                running = true;
                startThread();
                return true;
            }
        }
        return false;
    }

    void LinkServer::stop()
    {
        if (! running.exchange (false)) return;
        signalThreadShouldExit();
        listener.close();
        stopThread (3000);
        boundPort = 0;
    }

    bool LinkServer::connected() const
    {
        return juce::Time::getMillisecondCounterHiRes() - (double) lastSeen.load() < 3000.0 && lastSeen.load() != 0;
    }

    void LinkServer::setState (const juce::String& json)
    {
        const juce::ScopedLock sl (lock);
        state = json;
    }

    bool LinkServer::originAllowed (const juce::String& origin)
    {
        if (origin.isEmpty()) return true;     // not a browser page (curl, tests)
        if (origin == "https://swtdr34mz-afk.github.io") return true;
        return origin.startsWith ("http://localhost:") || origin == "http://localhost"
            || origin.startsWith ("http://127.0.0.1:") || origin == "http://127.0.0.1";
    }

    void LinkServer::run()
    {
        while (! threadShouldExit())
        {
            std::unique_ptr<juce::StreamingSocket> client (listener.waitForNextConnection());
            if (client == nullptr)
            {
                if (threadShouldExit()) break;
                wait (50);
                continue;
            }
            handle (*client);
        }
    }

    void LinkServer::handle (juce::StreamingSocket& s)
    {
        std::string head;
        char buf[2048];
        const auto deadline = juce::Time::getMillisecondCounter() + 1500;
        while (head.find ("\r\n\r\n") == std::string::npos && head.size() < 8192 && juce::Time::getMillisecondCounter() < deadline)
        {
            if (s.waitUntilReady (true, 100) != 1) continue;
            const int n = s.read (buf, (int) sizeof (buf), false);
            if (n <= 0) break;
            head.append (buf, (size_t) n);
        }
        const juce::String req (head.c_str());
        const auto firstLine = req.upToFirstOccurrenceOf ("\r\n", false, false);
        const auto method = firstLine.upToFirstOccurrenceOf (" ", false, false);
        auto path = firstLine.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
        path = path.upToFirstOccurrenceOf ("?", false, false);

        juce::String origin;
        for (auto line : juce::StringArray::fromLines (req))
            if (line.startsWithIgnoreCase ("origin:")) origin = line.fromFirstOccurrenceOf (":", false, false).trim();

        auto send = [&s, &origin] (int code, const juce::String& body)
        {
            const auto utf8 = body.toStdString();
            juce::String h;
            h << "HTTP/1.1 " << code << (code == 200 ? " OK" : code == 204 ? " No Content" : code == 403 ? " Forbidden" : " Not Found") << "\r\n"
              << "Content-Type: application/json; charset=utf-8\r\n"
              << "Content-Length: " << (int) utf8.size() << "\r\n"
              << "Cache-Control: no-store\r\n";
            if (origin.isNotEmpty() && originAllowed (origin))
                h << "Access-Control-Allow-Origin: " << origin << "\r\n"
                  << "Vary: Origin\r\n"
                  << "Access-Control-Allow-Methods: GET, OPTIONS\r\n"
                  << "Access-Control-Allow-Headers: *\r\n"
                  << "Access-Control-Allow-Private-Network: true\r\n";
            h << "Connection: close\r\n\r\n";
            const auto hs = h.toStdString();
            s.write (hs.data(), (int) hs.size());
            if (! utf8.empty()) s.write (utf8.data(), (int) utf8.size());
        };

        if (! originAllowed (origin)) { send (403, "{\"ok\":false}"); return; }
        if (method == "OPTIONS") { send (204, {}); return; }
        if (method != "GET") { send (404, "{\"ok\":false}"); return; }

        lastSeen = (juce::int64) juce::Time::getMillisecondCounterHiRes();
        if (path == "/r3pl1c4/state" || path == "/r3pl1c4" || path == "/")
        {
            juce::String j;
            { const juce::ScopedLock sl (lock); j = state; }
            send (200, j);
            return;
        }
        if (path == "/r3pl1c4/listen" || path == "/r3pl1c4/arm" || path == "/r3pl1c4/stop")
        {
            const auto cmd = path.fromLastOccurrenceOf ("/", false, false);
            juce::MessageManager::callAsync ([this, a = alive, cmd]
            {
                if (a->load() && onCommand) onCommand (cmd);
            });
            send (200, "{\"ok\":true}");
            return;
        }
        send (404, "{\"ok\":false}");
    }
}
