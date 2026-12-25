#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Look.h"
#include "Processor.h"
#include "SwtdPicture.h"

namespace r3
{
    class Editor : public juce::AudioProcessorEditor,
                   public juce::FileDragAndDropTarget,
                   private juce::Timer
    {
    public:
        explicit Editor (Processor&);
        ~Editor() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        bool isInterestedInFileDrag (const juce::StringArray&) override;
        void filesDropped (const juce::StringArray&, int, int) override;

        static constexpr int baseW = 1280, baseH = 800;

        class Content;

       #if R3PL1C4_SELFTEST
        int selfTestSectionCount() const;
        void selfTestZoom (int index);        // -1: none (no animation)
        void selfTestRefresh();
        void selfTestHelp (bool);
       #endif

    private:
        void timerCallback() override;

        Processor& proc;
        ui::Look look;
        std::unique_ptr<Content> body;

        swtd::SoftWindow softWindow{*this};          /* Windows: drawn in software (SwtdPicture.h) */
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
    };
}
