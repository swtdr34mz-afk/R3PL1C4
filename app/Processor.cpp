#include "Processor.h"

#include "Editor.h"
#include "LinkServer.h"

namespace r3
{
    namespace
    {
        constexpr float armThreshold = 0.0045f;      // about -47 dBFS: a note has started
        constexpr float quietThreshold = 0.0025f;    // about -52 dBFS: the note is over
        constexpr double prerollSeconds = 0.1;
        constexpr double maxCaptureSeconds = 14.0;

        juce::String jsonEscape (const juce::String& s)
        {
            return s.replace ("\\", "\\\\").replace ("\"", "\\\"").replace ("\n", " ");
        }
        juce::String jsonEscape (const std::string& s) { return jsonEscape (juce::String::fromUTF8 (s.c_str(), (int) s.size())); }

        std::string summarise (const Features& f)
        {
            juce::String s;
            if (f.tilt < -35.0) s << "Almost a pure sine";
            else if (f.evenOdd < -12.0) s << "Hollow (odd harmonics)";
            else s << "Full of harmonics";
            s << juce::String::formatted (" · brightness about %.0f Hz", f.brightness * (f.f0 > 0.0 ? f.f0 : 100.0));
            s << " · attack " << juce::String (juce::roundToInt (f.attack * 1000.0)) << " ms";
            if (f.sustainDb < -3.0) s << juce::String::formatted (" · falls to %.0f dB while held", f.sustainDb);
            if (f.hasRelease) s << " · release " << juce::String (juce::roundToInt (f.release * 1000.0)) << " ms";
            if (f.filterEnv > 0.4) s << juce::String::formatted (" · filter closes %.1f octaves", f.filterEnv);
            if (f.vibDepth > 5.0) s << juce::String::formatted (" · vibrato %.1f Hz", f.vibRate);
            if (f.noiseDb > -22.0) s << " · noisy";
            if (f.motion > 1.5) s << " · detuned / chorus";
            return s.toStdString();
        }
    }

    juce::String phaseName (Phase p)
    {
        switch (p)
        {
            case Phase::idle:          return "idle";
            case Phase::playingTarget: return "playing";
            case Phase::armed:         return "armed";
            case Phase::capturing:     return "recording";
            case Phase::analysing:     return "analysing";
            case Phase::resting:       return "scored";
        }
        return {};
    }

    juce::AudioProcessorValueTreeState::ParameterLayout Processor::layout()
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout l;
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "monitor", 1 }, "Monitor input", true));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "targetLevel", 1 }, "Target level",
                                                      NormalisableRange<float> (-30.0f, 0.0f, 0.1f), -8.0f,
                                                      AudioParameterFloatAttributes().withLabel ("dB")));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "autoPlay", 1 }, "Auto-play via MIDI", false));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "loop", 1 }, "Loop tries", false));
        l.add (std::make_unique<AudioParameterInt> (ParameterID { "midiChannel", 1 }, "MIDI channel", 1, 16, 1));
        l.add (std::make_unique<AudioParameterInt> (ParameterID { "transpose", 1 }, "Transpose", -24, 24, 0,
                                                    AudioParameterIntAttributes().withLabel ("st")));
        return l;
    }

    Processor::Processor()
        : juce::AudioProcessor (BusesProperties()
                                    .withInput ("Synth In", juce::AudioChannelSet::stereo(), true)
                                    .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          juce::Thread ("R3PL1C4 analysis"),
          params (*this, nullptr, "R3PL1C4", layout())
    {
        formats.registerBasicFormats();
        // the app: you hear your synth through the interface or mixer, not twice
        if (isStandalone())
            if (auto* m = params.getParameter ("monitor")) m->setValueNotifyingHost (0.0f);

        linkServer = std::make_unique<LinkServer>();
        linkServer->onCommand = [this] (const juce::String& cmd)
        {
            if (cmd == "listen") listen();
            else if (cmd == "stop") stop();
            else if (cmd == "arm") { if (autoPlay()) tryNow(); else stop(); }
        };
        linkServer->start();

        params.addParameterListener ("transpose", this);
        rebuildTarget();
        startThread (juce::Thread::Priority::low);
        startTimerHz (5);
    }

    Processor::~Processor()
    {
        alive->store (false);
        stopTimer();
        params.removeParameterListener ("transpose", this);
        cancelPendingUpdate();
        signalThreadShouldExit();
        stopThread (4000);
        linkServer = nullptr;
        if (props != nullptr) props->saveIfNeeded();
    }

    juce::PropertiesFile& Processor::settings()
    {
        if (props == nullptr)
        {
            juce::PropertiesFile::Options o;
            o.applicationName = "R3PL1C4";
            o.folderName = "SWTD AUDIO";
            o.filenameSuffix = ".settings";
            o.osxLibrarySubFolder = "Application Support";
            props = std::make_unique<juce::PropertiesFile> (o);
        }
        return *props;
    }

    bool Processor::autoPlay() const { return params.getRawParameterValue ("autoPlay")->load() > 0.5f; }
    bool Processor::looping() const  { return params.getRawParameterValue ("loop")->load() > 0.5f; }

    bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
    {
        const auto out = l.getMainOutputChannelSet();
        const auto in = l.getMainInputChannelSet();
        if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
        return in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    }

    void Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
    {
        const bool changed = std::abs (sampleRate - sr) > 0.5;
        sr = sampleRate;
        blockSize = samplesPerBlock;
        {
            const juce::ScopedLock sl (workLock);
            capture.assign ((size_t) (maxCaptureSeconds * sr), 0.0f);
            workPending = false;
        }
        scratch.assign ((size_t) juce::jmax (samplesPerBlock, 4096), 0.0f);
        preroll.assign ((size_t) (prerollSeconds * sr), 0.0f);
        preWrite = 0;
        phaseNow = (int) Phase::idle;
        midiNoteOn = -1;
        midiOffIn = -1;
        if (changed || current == nullptr || std::abs (current->sampleRate - sr) > 0.5) rebuildTarget();
    }

    // ------------------------------------------------------------------------------------------------
    // Targets

    std::shared_ptr<const Target> Processor::target() const { return current; }

    void Processor::rebuildTarget()
    {
        auto t = std::make_shared<Target>();
        t->sampleRate = sr;
        const int transpose = (int) params.getRawParameterValue ("transpose")->load();

        if (sel.source == Source::sample && sel.samplePath.isNotEmpty())
        {
            juce::File f (sel.samplePath);
            std::unique_ptr<juce::AudioFormatReader> reader (f.existsAsFile() ? formats.createReaderFor (f) : nullptr);
            if (reader != nullptr)
            {
                const int len = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (10.0 * reader->sampleRate));
                juce::AudioBuffer<float> raw ((int) juce::jmax (1u, reader->numChannels), len);
                reader->read (&raw, 0, len, 0, true, true);
                std::vector<float> mono ((size_t) len, 0.0f);
                for (int c = 0; c < raw.getNumChannels(); ++c)
                    for (int i = 0; i < len; ++i) mono[(size_t) i] += raw.getSample (c, i) / (float) raw.getNumChannels();
                // to the session's rate
                const double ratio = reader->sampleRate / sr;
                std::vector<float> res ((size_t) ((double) len / ratio) + 8, 0.0f);
                juce::LagrangeInterpolator interp;
                interp.process (ratio, mono.data(), res.data(), (int) res.size() - 4, (int) mono.size(), 0);
                // start just before the sound, peak at -6 dBFS
                float pk = 0.0f;
                for (auto v : res) pk = juce::jmax (pk, std::abs (v));
                int start = 0;
                while (start < (int) res.size() && std::abs (res[(size_t) start]) < pk * 0.02f) ++start;
                start = juce::jmax (0, start - (int) (0.02 * sr));
                t->audio.assign (res.begin() + start, res.end());
                if (pk > 0.0f) for (auto& v : t->audio) v *= 0.5f / pk;
                AnalysisOptions o;
                t->features = analyse (t->audio, sr, o);
                t->challenge.id = "SAMPLE";
                t->challenge.name = f.getFileNameWithoutExtension().toUpperCase().toStdString();
                t->challenge.level = sel.level;
                t->note = t->features.f0 > 0.0 ? juce::roundToInt (t->features.midi) : 48;
                t->hold = juce::jlimit (0.3, 6.0, (t->features.noteOff - t->features.onset) / sr);
                t->challenge.patch.note = t->note;
                t->challenge.patch.hold = (float) t->hold;
                t->challenge.blurb = "Your own target, from " + f.getFileName().toStdString() + ". Play "
                                     + noteName (t->note) + " and hold it about " + juce::String (t->hold, 1).toStdString() + " s.";
                t->challenge.hint = "What R3PL1C4 hears: " + summarise (t->features) + ".";
            }
            else
            {
                sel.source = Source::challenge;
                sel.samplePath = {};
            }
        }

        if (sel.source != Source::sample || t->audio.empty())
        {
            if (sel.source == Source::endless)
                t->challenge = randomChallenge (sel.level, sel.seed);
            else
            {
                sel.source = Source::challenge;
                sel.index = juce::jlimit (0, (int) challenges().size() - 1, sel.index);
                t->challenge = challenges()[(size_t) sel.index];
            }
            t->challenge.patch.note = juce::jlimit (12, 108, t->challenge.patch.note + transpose);
            int off = 0;
            t->audio = render (t->challenge.patch, sr, &off, 1);
            AnalysisOptions o;
            o.noteOffSample = off;
            t->features = analyse (t->audio, sr, o);
            t->note = t->challenge.patch.note;
            t->hold = t->challenge.patch.hold;
        }
        t->lengthSamples = (int) t->audio.size();

        std::shared_ptr<const Target> ct = t;
        current = ct;
        {
            const juce::SpinLock::ScopedLockType sl (targetLock);
            std::swap (live, ct);
        }
        // the old target is released here, on this thread, never on the audio thread
        ct.reset();
        wantStop = true;
        const juce::String id (t->challenge.id);
        hintUsed = id.startsWith ("L") && settings().getBoolValue ("hint." + id);
        clearShown();
        link().setState (linkJson());

        if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
            juce::MessageManager::callAsync ([this, a = alive]
            {
                if (a->load() && onTargetChanged) onTargetChanged();
            });
    }

    void Processor::parameterChanged (const juce::String& id, float)
    {
        if (id != "transpose") return;
        juce::MessageManager::callAsync ([this, a = alive]
        {
            if (a->load() && sel.source != Source::sample) rebuildTarget();
        });
    }

    void Processor::timerCallback()
    {
        if (linkServer != nullptr) linkServer->setState (linkJson());
    }

    void Processor::selectChallenge (int index)
    {
        sel.source = Source::challenge;
        sel.index = juce::jlimit (0, (int) challenges().size() - 1, index);
        sel.level = challenges()[(size_t) sel.index].level;
        rebuildTarget();
    }

    void Processor::selectEndless (int level, bool fresh)
    {
        sel.source = Source::endless;
        sel.level = juce::jlimit (1, numLevels, level);
        if (fresh) sel.seed = (uint32_t) juce::Random::getSystemRandom().nextInt (1 << 30) + 1u;
        rebuildTarget();
    }

    void Processor::setSampleLevel (int level)
    {
        sel.level = juce::jlimit (1, numLevels, level);
        if (sel.source == Source::sample) rebuildTarget();
    }

    bool Processor::loadSample (const juce::File& f, juce::String& error)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
        if (reader == nullptr) { error = "Can't read " + f.getFileName() + " (WAV, AIFF, FLAC or OGG)."; return false; }
        const auto prev = sel;
        sel.source = Source::sample;
        sel.samplePath = f.getFullPathName();
        if (sel.level < 1) sel.level = 3;
        rebuildTarget();
        if (sel.source != Source::sample || ! current->features.ok)
        {
            error = "No note found in " + f.getFileName() + ".";
            sel = prev;
            rebuildTarget();
            return false;
        }
        return true;
    }

    void Processor::step (int delta)
    {
        if (sel.source == Source::endless) { selectEndless (sel.level, true); return; }
        const int n = (int) challenges().size();
        selectChallenge (((sel.source == Source::challenge ? sel.index : 0) + delta + n) % n);
    }

    // ------------------------------------------------------------------------------------------------
    // Actions

    void Processor::listen()  { wantListen = true; }
    void Processor::tryNow()  { wantTry = true; }
    void Processor::stop()    { wantStop = true; }

    void Processor::revealHint()
    {
        hintUsed = true;
        if (current != nullptr && current->challenge.id.rfind ("L", 0) == 0)
        {
            settings().setValue ("hint." + juce::String (current->challenge.id), true);
            settings().saveIfNeeded();
        }
    }

    bool Processor::hintShown() const { return hintUsed; }

    float Processor::holdProgress() const
    {
        if (phase() != Phase::capturing) return -1.0f;
        return juce::jlimit (0.0f, 1.5f, (float) holdNum.load() / (float) juce::jmax (1, holdDen.load()));
    }

    float Processor::playProgress() const
    {
        if (phase() != Phase::playingTarget) return -1.0f;
        return juce::jlimit (0.0f, 1.0f, (float) playNum.load() / (float) juce::jmax (1, playDen.load()));
    }

    Shown Processor::shown() const
    {
        const juce::ScopedLock sl (shownLock);
        return last;
    }

    void Processor::clearShown()
    {
        const juce::ScopedLock sl (shownLock);
        last = {};
        last.seq = ++seqNow;
        if (current != nullptr)
        {
            last.best = bestFor (current->challenge.id);
            last.bestStars = starsFor (current->challenge.id);
        }
    }

    juce::String Processor::statusText() const
    {
        const auto t = current;
        const auto key = t != nullptr ? juce::String (noteName (t->note)) : juce::String ("C3");
        const auto hold = t != nullptr ? juce::String (t->hold, 1) : juce::String ("1.6");
        switch (phase())
        {
            case Phase::playingTarget: return "Playing the target. Listen closely.";
            case Phase::armed:         return "Your turn: play " + key + " on your synth and hold it for " + hold + " s.";
            case Phase::capturing:
                if (autoPlay()) return "Playing " + key + " on your synth over MIDI...";
                return holdProgress() >= 1.0f ? juce::String ("Let go now.") : "Recording. Hold " + key + "...";
            case Phase::analysing:     return "Listening closely...";
            case Phase::resting:       return autoPlay() ? juce::String ("Scored. Turn a knob and press TRY again.") : juce::String ("Scored. Turn a knob and play " + key + " again.");
            case Phase::idle:
                if (autoPlay()) return "Press TRY: R3PL1C4 plays " + key + " on your synth over MIDI (channel "
                                       + juce::String ((int) params.getRawParameterValue ("midiChannel")->load()) + ").";
                return "Get ready...";
        }
        return {};
    }

    // ------------------------------------------------------------------------------------------------
    // Audio

    void Processor::startCapture (int samples, bool fromPreroll)
    {
        capLen = juce::jmin (samples, (int) capture.size());
        capPos = 0;
        if (fromPreroll)
        {
            const int n = (int) preroll.size();
            for (int i = 0; i < n && capPos < capLen; ++i)
                capture[(size_t) capPos++] = preroll[(size_t) ((preWrite + i) % n)];
        }
        holdNum = 0;
        phaseNow = (int) Phase::capturing;
    }

    void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int numIn = getTotalNumInputChannels();
        const int numOut = getTotalNumOutputChannels();
        midi.clear();
        if (capture.empty()) { buffer.clear(); return; }

        // mono input, before the output overwrites the shared channels
        float peak = 0.0f;
        auto& in = scratch;
        if ((int) in.size() < n) in.resize ((size_t) n);   // only if a host sends a bigger block than it announced
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int c = 0; c < numIn; ++c) s += buffer.getSample (c, i);
            s = numIn > 0 ? s / (float) numIn : 0.0f;
            in[(size_t) i] = s;
            peak = juce::jmax (peak, std::abs (s));
        }
        inLevel = juce::jmax (peak, inLevel.load() * std::pow (0.5f, (float) n / (float) (0.15 * sr)));

        const bool monitor = params.getRawParameterValue ("monitor")->load() > 0.5f;
        if (! monitor) buffer.clear();
        for (int c = numIn; c < numOut; ++c) buffer.clear (c, 0, n);
        const float gain = juce::Decibels::decibelsToGain (params.getRawParameterValue ("targetLevel")->load());
        const bool autoMode = autoPlay();
        const int channel = juce::jlimit (1, 16, (int) params.getRawParameterValue ("midiChannel")->load());

        const juce::SpinLock::ScopedTryLockType tl (targetLock);
        const Target* t = tl.isLocked() ? live.get() : nullptr;

        auto phase = (Phase) phaseNow.load();
        if (phase == Phase::analysing && analysisDone.exchange (false))
        {
            phase = Phase::resting;
            quietSamples = 0;
        }
        auto noteOffNow = [&] (int at)
        {
            if (midiNoteOn >= 0) midi.addEvent (juce::MidiMessage::noteOff (channel, midiNoteOn), at);
            midiNoteOn = -1;
            midiOffIn = -1;
        };

        if (wantStop.exchange (false))
        {
            noteOffNow (0);
            if (phase != Phase::analysing) phase = autoMode ? Phase::idle : Phase::armed;
            loopWait = -1;
        }
        if (wantListen.exchange (false) && t != nullptr && phase != Phase::analysing)
        {
            noteOffNow (0);
            phase = Phase::playingTarget;
            playPos = 0;
            playDen = t->lengthSamples;
        }
        if (wantTry.exchange (false) && t != nullptr && phase != Phase::analysing)
        {
            noteOffNow (0);
            midiNoteOn = juce::jlimit (0, 127, t->note);
            midi.addEvent (juce::MidiMessage::noteOn (channel, midiNoteOn, (juce::uint8) 100), 0);
            midiOffIn = (int) (t->hold * sr);
            holdDen = midiOffIn;
            captureWasAuto = true;
            phaseNow = (int) phase;
            startCapture (t->lengthSamples + (int) (0.8 * sr), false);
            phase = Phase::capturing;
        }
        if (! autoMode && phase == Phase::idle) phase = Phase::armed;
        if (autoMode && phase == Phase::armed) phase = Phase::idle;

        if (midiOffIn >= 0)
        {
            if (midiOffIn < n) noteOffNow (midiOffIn);
            else midiOffIn -= n;
        }

        const int pre = (int) preroll.size();
        for (int i = 0; i < n; ++i)
        {
            const float x = in[(size_t) i];
            switch (phase)
            {
                case Phase::playingTarget:
                {
                    if (t != nullptr && playPos < t->lengthSamples)
                    {
                        const float v = t->audio[(size_t) playPos++] * gain;
                        for (int c = 0; c < numOut; ++c) buffer.addSample (c, i, v);
                    }
                    else
                    {
                        phase = autoMode ? Phase::idle : Phase::armed;
                        quietSamples = 0;
                    }
                    break;
                }
                case Phase::armed:
                {
                    preroll[(size_t) preWrite] = x;
                    preWrite = (preWrite + 1) % pre;
                    if (std::abs (x) > armThreshold && t != nullptr)
                    {
                        captureWasAuto = false;
                        holdDen = (int) (t->hold * sr);
                        startCapture (t->lengthSamples + (int) (1.0 * sr), true);
                        phase = Phase::capturing;
                    }
                    break;
                }
                case Phase::capturing:
                {
                    if (capPos < capLen) capture[(size_t) capPos++] = x;
                    holdNum = captureWasAuto ? capPos : capPos - pre;
                    if (capPos >= capLen)
                    {
                        phase = Phase::analysing;
                        workAuto = captureWasAuto;
                        workPending = true;
                    }
                    break;
                }
                case Phase::resting:
                {
                    // wait for the last note to be over before listening again
                    if (std::abs (x) < quietThreshold) ++quietSamples; else quietSamples = 0;
                    if (quietSamples > (int) (0.25 * sr))
                    {
                        if (autoMode && looping()) { loopWait = (int) (0.5 * sr); phase = Phase::idle; }
                        else phase = autoMode ? Phase::idle : Phase::armed;
                    }
                    break;
                }
                case Phase::idle:
                    if (loopWait > 0 && --loopWait == 0) { loopWait = -1; wantTry = true; }
                    break;
                case Phase::analysing:
                    break;
            }
        }
        playNum = playPos;
        if (phase == Phase::resting && ! looping()) loopWait = -1;
        phaseNow = (int) phase;
    }

    // ------------------------------------------------------------------------------------------------
    // Analysis worker

    void Processor::run()
    {
        while (! threadShouldExit())
        {
            if (! workPending.exchange (false)) { wait (15); continue; }

            std::shared_ptr<const Target> t;
            {
                const juce::SpinLock::ScopedLockType sl (targetLock);
                t = live;
            }
            {
                const juce::ScopedLock sl (workLock);
                workBuffer.assign (capture.begin(), capture.begin() + juce::jmin (capLen, (int) capture.size()));
            }
            if (t != nullptr)
            {
                AnalysisOptions o;
                o.expectedHold = t->hold;
                const auto att = analyse (workBuffer, sr, o);
                auto res = compare (t->features, att, t->challenge.level);
                {
                    const juce::ScopedLock sl (shownLock);
                    last.result = std::move (res);
                    last.attempt = att;
                    lastTarget = t;
                }
            }
            analysisDone = true;
            triggerAsyncUpdate();
        }
    }

    void Processor::handleAsyncUpdate()
    {
        std::shared_ptr<const Target> t;
        Result r;
        {
            const juce::ScopedLock sl (shownLock);
            t = lastTarget;
            r = last.result;
        }
        if (t == nullptr || t != current)            // the target changed meanwhile: forget that attempt
        {
            const juce::ScopedLock sl (shownLock);
            last.result = {};
            last.attempt = {};
            return;
        }
        const double before = bestFor (t->challenge.id);
        storeProgress (*t, r);
        {
            const juce::ScopedLock sl (shownLock);
            last.best = bestFor (t->challenge.id);
            last.bestStars = starsFor (t->challenge.id);
            last.newBest = r.ok && r.match > before + 0.05;
            last.seq = ++seqNow;
        }
        link().setState (linkJson());
        if (onResult) onResult();
    }

    // ------------------------------------------------------------------------------------------------
    // Progress

    void Processor::storeProgress (const Target& t, const Result& r)
    {
        if (! r.ok) return;
        const juce::String id (t.challenge.id);
        if (id.startsWith ("L"))
        {
            if (r.match > settings().getDoubleValue ("best." + id, 0.0))
            {
                settings().setValue ("best." + id, r.match);
                settings().saveIfNeeded();
            }
        }
        else
        {
            sessionBest[id + juce::String (t.challenge.name)] = juce::jmax (sessionBest[id + juce::String (t.challenge.name)], r.match);
        }
    }

    double Processor::bestFor (const juce::String& id) const
    {
        if (id.startsWith ("L")) return const_cast<Processor*> (this)->settings().getDoubleValue ("best." + id, 0.0);
        if (current != nullptr)
        {
            const auto key = id + juce::String (current->challenge.name);
            const auto it = sessionBest.find (key);
            if (it != sessionBest.end()) return it->second;
        }
        return 0.0;
    }

    int Processor::starsFor (const juce::String& id) const
    {
        int s = r3::starsFor (bestFor (id));
        if (id.startsWith ("L") && const_cast<Processor*> (this)->settings().getBoolValue ("hint." + id) && s > 2) s = 2;
        return s;
    }

    int Processor::totalStars (int level) const
    {
        int sum = 0;
        for (const auto& c : challenges()) if (c.level == level) sum += starsFor (c.id);
        return sum;
    }

    // ------------------------------------------------------------------------------------------------
    // 0MN1 link state

    juce::String Processor::linkJson() const
    {
        const auto t = current;
        const auto s = shown();
        juce::String j;
        j << "{\"app\":\"R3PL1C4\",\"version\":\"" << JucePlugin_VersionString << "\",\"phase\":\"" << phaseName (phase()) << "\"";
        j << ",\"autoPlay\":" << (autoPlay() ? "true" : "false");
        if (t != nullptr)
        {
            j << ",\"target\":{\"name\":\"" << jsonEscape (t->challenge.name) << "\",\"id\":\"" << jsonEscape (t->challenge.id)
              << "\",\"level\":" << t->challenge.level << ",\"note\":" << t->note << ",\"noteName\":\"" << noteName (t->note)
              << "\",\"hold\":" << juce::String (t->hold, 2) << ",\"blurb\":\"" << jsonEscape (t->challenge.blurb) << "\"}";
        }
        j << ",\"seq\":" << s.seq;
        if (s.result.ok)
        {
            j << ",\"match\":" << juce::String (s.result.match, 1) << ",\"stars\":" << s.result.stars
              << ",\"best\":" << juce::String (s.best, 1);
            j << ",\"tips\":[";
            for (size_t i = 0; i < s.result.tips.size() && i < 4; ++i)
                j << (i ? "," : "") << "\"" << jsonEscape (s.result.tips[i].text) << "\"";
            j << "],\"dims\":[";
            bool first = true;
            for (const auto& d : s.result.dims)
            {
                if (! d.scored) continue;
                j << (first ? "" : ",") << "{\"name\":\"" << dimName (d.dim) << "\",\"score\":" << juce::roundToInt (d.score)
                  << ",\"target\":\"" << jsonEscape (d.target) << "\",\"yours\":\"" << jsonEscape (d.yours) << "\"}";
                first = false;
            }
            j << "]";
        }
        else if (s.result.problem.size() > 0)
            j << ",\"problem\":\"" << jsonEscape (s.result.problem) << "\"";
        j << "}";
        return j;
    }

    // ------------------------------------------------------------------------------------------------
    // State

    void Processor::getStateInformation (juce::MemoryBlock& dest)
    {
        auto state = params.copyState();
        juce::ValueTree s ("R3PL1C4");
        s.setProperty ("source", (int) sel.source, nullptr);
        s.setProperty ("index", sel.index, nullptr);
        s.setProperty ("level", sel.level, nullptr);
        s.setProperty ("seed", (int) sel.seed, nullptr);
        s.setProperty ("sample", sel.samplePath, nullptr);
        s.setProperty ("uiScale", projectUiScale, nullptr);
        s.appendChild (state, nullptr);
        if (auto xml = s.createXml()) copyXmlToBinary (*xml, dest);
    }

    void Processor::setStateInformation (const void* data, int size)
    {
        auto xml = getXmlFromBinary (data, size);
        if (xml == nullptr) return;
        auto s = juce::ValueTree::fromXml (*xml);
        if (! s.hasType ("R3PL1C4")) return;
        if (auto p = s.getChildWithName (params.state.getType()); p.isValid()) params.replaceState (p);
        sel.source = (Source) juce::jlimit (0, 2, (int) s.getProperty ("source", 0));
        sel.index = (int) s.getProperty ("index", 0);
        sel.level = juce::jlimit (1, numLevels, (int) s.getProperty ("level", 1));
        sel.seed = (uint32_t) (int) s.getProperty ("seed", 1);
        sel.samplePath = s.getProperty ("sample", "").toString();
        projectUiScale = (double) s.getProperty ("uiScale", 0.0);
        rebuildTarget();
    }

    juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new r3::Processor(); }
