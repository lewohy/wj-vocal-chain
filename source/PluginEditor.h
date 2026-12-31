#pragma once

#include "ui/Panels.h"

namespace refvox
{

class RefVoxEditor final : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit RefVoxEditor (RefVoxProcessor&);
    ~RefVoxEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void selectPage (int page)   { rack.select (page); }

private:
    void showPage (int page);
    void layoutEq (juce::Rectangle<int> grid);
    void timerCallback() override;
    void openPreset();
    void savePreset();
    void showMessage (const juce::String&);

    RefVoxProcessor& processorRef;
    RefVoxLookAndFeel lookAndFeel;
    juce::ComboBox presets;
    juce::TextButton openButton, saveButton, slotButton, copyButton;
    ParamControl bypass;
    RackPanel rack;
    ReferencePanel reference;
    MeterPanel meters;
    std::vector<std::unique_ptr<ParamControl>> controls;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> controlArea;
    juce::String pageTitle;
    int currentPage = 1;
    int seenRevision = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RefVoxEditor)
};

} // namespace refvox
