#pragma once

#include "../PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace refvox
{

namespace theme
{
    const juce::Colour background { 0xff14171c }, panel { 0xff1d2128 }, raised { 0xff282e38 }, outline { 0xff39414e },
                       text { 0xffe8ebf0 }, dim { 0xff98a2b3 }, accent { 0xfff2a65a }, match { 0xff5ac8d8 }, danger { 0xffe5645e };
    juce::FontOptions font (float height, bool bold = false);
}

class RefVoxLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    RefVoxLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override   { return theme::font (13.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override   { return theme::font (13.0f); }
};

/** 파라미터 하나의 컨트롤. 종류에 따라 노브, 토글, 콤보박스가 됨. */
class ParamControl final : public juce::Component
{
public:
    ParamControl (RefVoxProcessor&, P);
    void resized() override;

    /** 매치가 적용된 실제 값을 노브의 두 번째 표시로 갱신함. */
    void refreshMatch();

private:
    RefVoxProcessor& processor;
    const P id;
    juce::Label caption;
    std::unique_ptr<juce::Slider> knob;
    std::unique_ptr<juce::ToggleButton> toggle;
    std::unique_ptr<juce::ComboBox> combo;
    std::unique_ptr<juce::SliderParameterAttachment> knobAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> toggleAttachment;
    std::unique_ptr<juce::ComboBoxParameterAttachment> comboAttachment;
};

/** 신호 흐름 순서대로 놓인 모듈 타일. 끌어서 순서를 바꾸고, 화살표로도 옮길 수 있음. */
class RackPanel final : public juce::Component
{
public:
    explicit RackPanel (RefVoxProcessor&);
    ~RackPanel() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();

    /** 0 = 입력, 1..8 = 모듈, 9 = 출력. */
    std::function<void (int page)> onSelect;
    void select (int page);

private:
    class Tile;
    int slotAt (int x) const;
    juce::Rectangle<int> slotBounds (int slot) const;
    void finishDrag (int from, int x);

    RefVoxProcessor& processor;
    std::vector<std::unique_ptr<Tile>> tiles;
    int selected = 1;
};

/** 레퍼런스 불러오기, Learn, 매치 양과 영역 토글. */
class ReferencePanel final : public juce::Component,
                             public juce::FileDragAndDropTarget
{
public:
    explicit ReferencePanel (RefVoxProcessor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override   { dragging = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override              { dragging = false; repaint(); }

private:
    void load (const juce::File&);
    void drawSpectrum (juce::Graphics&, juce::Rectangle<float>);

    RefVoxProcessor& processor;
    juce::ComboBox material;
    juce::TextButton loadButton, learnButton, clearButton, bakeButton;
    juce::Slider amount { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::SliderParameterAttachment amountAttachment;
    std::vector<std::unique_ptr<ParamControl>> toggles;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> spectrumArea, textArea;
    double progress = 0.0;
    juce::ProgressBar progressBar { progress };
    juce::String status;
    int seenRevision = -1;
    bool dragging = false;
};

/** 입출력 레벨, 게인 리덕션, 라우드니스 표시. */
class MeterPanel final : public juce::Component
{
public:
    explicit MeterPanel (RefVoxProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    RefVoxProcessor& processor;
    juce::TextButton resetButton { "Reset LUFS" };
};

} // namespace refvox
