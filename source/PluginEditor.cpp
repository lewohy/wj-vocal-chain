#include "PluginEditor.h"
#include "presets/FactoryPresets.h"

namespace refvox
{

namespace
{
    juce::String text (const char* utf8)   { return juce::String::fromUTF8 (utf8); }

    struct Page { const char* title; P first, last; };

    /** 표에서 이어진 구간이 곧 한 페이지임. 1..8은 StageId 순서와 같음. */
    constexpr Page pages[] = {
        { "Input", P::in_trim, P::in_phase },         { "Repair", P::rep_hpf, P::dyn_range },
        { "Voice FX", P::vox_mode, P::vox_width },    { "Compressor A", P::ca_model, P::ca_os },
        { "Saturation / Exciter", P::sat_model, P::sat_os }, { "Compressor B", P::cb_thresh, P::cb_mix },
        { "De-esser", P::ds_mode, P::ds_listen },     { "EQ", P::eq_mode, P::hs_gain },
        { "Space", P::dl_sync, P::rv_mix },           { "Output", P::out_gain, P::lim_rel } };
}

RefVoxEditor::RefVoxEditor (RefVoxProcessor& p)
    : AudioProcessorEditor (p), processorRef (p), bypass (p, P::bypass), rack (p), reference (p), meters (p)
{
    setLookAndFeel (&lookAndFeel);

    presets.setTextWhenNothingSelected (text ("프리셋 선택"));
    for (size_t i = 0; i < factoryPresets().size(); ++i)
        presets.addItem (factoryPresets()[i].name, (int) i + 1);
    presets.onChange = [this]
    {
        if (const int id = presets.getSelectedId(); id > 0)
            processorRef.applyFactoryPreset (id - 1);
    };

    openButton.setButtonText (text ("열기"));
    saveButton.setButtonText (text ("저장"));
    copyButton.setButtonText (text ("다른 쪽에 복사"));
    copyButton.setTooltip (text ("지금 설정을 A/B의 다른 쪽에 복사합니다."));
    slotButton.setTooltip (text ("A와 B 설정을 바꿔 가며 비교합니다."));
    openButton.onClick = [this] { openPreset(); };
    saveButton.onClick = [this] { savePreset(); };
    slotButton.onClick = [this] { processorRef.switchSlot(); };
    copyButton.onClick = [this] { processorRef.copyToOtherSlot(); };

    for (auto* c : std::initializer_list<juce::Component*> { &presets, &openButton, &saveButton, &slotButton, &copyButton, &bypass, &rack, &reference, &meters })
        addAndMakeVisible (c);

    rack.onSelect = [this] (int page) { showPage (page); };
    rack.select (1);

    setResizable (true, true);
    setResizeLimits (960, 600, 1920, 1200);
    setSize (1120, 700);
    startTimerHz (30);
}

RefVoxEditor::~RefVoxEditor()   { setLookAndFeel (nullptr); }

void RefVoxEditor::showPage (int page)
{
    currentPage = juce::jlimit (0, 9, page);
    const auto& info = pages[currentPage];
    pageTitle = info.title;
    controls.clear();
    for (int i = index (info.first); i <= index (info.last); ++i)
    {
        controls.push_back (std::make_unique<ParamControl> (processorRef, static_cast<P> (i)));
        addAndMakeVisible (*controls.back());
    }
    resized();
    repaint();
}

void RefVoxEditor::timerCallback()
{
    if (const int now = processorRef.revision.load(); now != seenRevision)
    {
        seenRevision = now;
        slotButton.setButtonText (processorRef.getActiveSlot() == 0 ? "[A]  B" : "A  [B]");
        rack.refresh();
    }
    reference.refresh();
    meters.repaint();
    for (auto& c : controls)
        c->refreshMatch();
}

void RefVoxEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
    g.setColour (theme::accent);
    g.setFont (theme::font (22.0f, true));
    g.drawText ("RefVox", 16, 10, 110, 32, juce::Justification::centredLeft);

    g.setColour (theme::panel);
    g.fillRoundedRectangle (controlArea.toFloat(), 8.0f);
    g.setColour (theme::text);
    g.setFont (theme::font (16.0f, true));
    g.drawText (pageTitle, controlArea.reduced (16, 10).removeFromTop (22), juce::Justification::centredLeft);
}

void RefVoxEditor::resized()
{
    auto area = getLocalBounds().reduced (12);
    auto top = area.removeFromTop (30);
    top.removeFromLeft (110);
    presets.setBounds (top.removeFromLeft (200));
    top.removeFromLeft (8);
    openButton.setBounds (top.removeFromLeft (56));
    top.removeFromLeft (4);
    saveButton.setBounds (top.removeFromLeft (56));
    bypass.setBounds (top.removeFromRight (90));
    top.removeFromRight (8);
    copyButton.setBounds (top.removeFromRight (110));
    top.removeFromRight (4);
    slotButton.setBounds (top.removeFromRight (80));

    area.removeFromTop (10);
    rack.setBounds (area.removeFromTop (76));
    area.removeFromTop (10);
    reference.setBounds (area.removeFromLeft (310));
    area.removeFromLeft (10);
    meters.setBounds (area.removeFromRight (170));
    area.removeFromRight (10);
    controlArea = area;

    auto grid = area.reduced (12);
    grid.removeFromTop (30);
    if (controls.empty())
        return;

    if (currentPage == (int) StageId::Eq + 1)
    {
        layoutEq (grid);
        return;
    }

    // 컨트롤 수와 창 크기에 맞춰 줄 수를 정함.
    const int count = (int) controls.size();
    const int columns = juce::jlimit (1, std::max (1, grid.getWidth() / 84), count <= 8 ? 4 : (count + 3) / 4);
    const int rows = (count + columns - 1) / columns;
    const int width = std::min (120, grid.getWidth() / columns), height = std::min (124, grid.getHeight() / rows);
    for (int i = 0; i < count; ++i)
        controls[(size_t) i]->setBounds (grid.getX() + (i % columns) * width, grid.getY() + (i / columns) * height, width, height);
}

void RefVoxEditor::layoutEq (juce::Rectangle<int> grid)
{
    // 밴드마다 한 열로 두고 위에서부터 주파수, 게인, Q를 놓음.
    constexpr P columns[numEqBands][3] = { { P::ls_freq, P::ls_gain, P::count }, { P::b1_freq, P::b1_gain, P::b1_q },
                                           { P::b2_freq, P::b2_gain, P::b2_q },  { P::b3_freq, P::b3_gain, P::b3_q },
                                           { P::b4_freq, P::b4_gain, P::b4_q },  { P::hs_freq, P::hs_gain, P::count } };
    const auto control = [this] (P p) -> ParamControl& { return *controls[(size_t) (index (p) - index (P::eq_mode))]; };

    control (P::eq_mode).setBounds (grid.removeFromTop (52).removeFromLeft (180));
    const int width = grid.getWidth() / numEqBands, height = std::min (130, grid.getHeight() / 3);
    for (int band = 0; band < numEqBands; ++band)
        for (int row = 0; row < 3; ++row)
            if (const auto p = columns[band][row]; p != P::count)
                control (p).setBounds (grid.getX() + band * width, grid.getY() + row * height, width, height);
}

void RefVoxEditor::showMessage (const juce::String& message)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RefVox", message, {}, this);
}

void RefVoxEditor::openPreset()
{
    chooser = std::make_unique<juce::FileChooser> (text ("프리셋 열기"), RefVoxProcessor::presetFolder(),
                                                   juce::String ("*") + RefVoxProcessor::presetExtension);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<RefVoxEditor> (this)] (const juce::FileChooser& c)
    {
        if (safe == nullptr || c.getResult() == juce::File())
            return;
        if (const auto result = safe->processorRef.loadPreset (c.getResult()); result.failed())
            safe->showMessage (result.getErrorMessage());
        else
            safe->presets.setSelectedId (0, juce::dontSendNotification);
    });
}

void RefVoxEditor::savePreset()
{
    RefVoxProcessor::presetFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> (text ("프리셋 저장"), RefVoxProcessor::presetFolder().getChildFile ("My Vocal"),
                                                   juce::String ("*") + RefVoxProcessor::presetExtension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<RefVoxEditor> (this)] (const juce::FileChooser& c)
    {
        if (safe == nullptr || c.getResult() == juce::File())
            return;
        const auto file = c.getResult().withFileExtension (RefVoxProcessor::presetExtension);
        if (const auto result = safe->processorRef.savePreset (file); result.failed())
            safe->showMessage (result.getErrorMessage());
    });
}

} // namespace refvox
