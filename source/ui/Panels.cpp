#include "Panels.h"

namespace refvox
{

namespace
{
    juce::String text (const char* utf8)   { return juce::String::fromUTF8 (utf8); }
}

namespace theme
{
    juce::FontOptions font (float height, bool bold)
    {
        return juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain);
    }
}

RefVoxLookAndFeel::RefVoxLookAndFeel()
{
    using namespace juce;
    setColour (ResizableWindow::backgroundColourId, theme::background);
    setColour (Label::textColourId, theme::dim);
    setColour (TextButton::buttonColourId, theme::raised);
    setColour (TextButton::buttonOnColourId, theme::accent);
    setColour (TextButton::textColourOffId, theme::text);
    setColour (TextButton::textColourOnId, theme::background);
    setColour (ComboBox::backgroundColourId, theme::raised);
    setColour (ComboBox::outlineColourId, theme::outline);
    setColour (ComboBox::textColourId, theme::text);
    setColour (PopupMenu::backgroundColourId, theme::raised);
    setColour (PopupMenu::highlightedBackgroundColourId, theme::accent);
    setColour (PopupMenu::highlightedTextColourId, theme::background);
    setColour (Slider::textBoxTextColourId, theme::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::trackColourId, theme::match);
    setColour (Slider::backgroundColourId, theme::raised);
    setColour (Slider::thumbColourId, theme::text);
    setColour (ProgressBar::foregroundColourId, theme::match);
    setColour (ProgressBar::backgroundColourId, theme::raised);
}

void RefVoxLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float position, float start, float end, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (5.0f);
    const auto centre = bounds.getCentre();
    const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto arc = [&] (float r, float from, float to, juce::Colour colour, float thickness)
    {
        juce::Path path;
        path.addCentredArc (centre.x, centre.y, r, r, 0.0f, from, to, true);
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };

    const float angle = start + position * (end - start);
    arc (radius - 2.0f, start, end, theme::outline, 3.0f);

    // 양수와 음수를 모두 갖는 값은 0에서 시작하는 호로 그림.
    const float origin = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0 ? start + (float) slider.valueToProportionOfLength (0.0) * (end - start) : start;
    arc (radius - 2.0f, std::min (origin, angle), std::max (origin, angle), theme::accent, 3.0f);

    g.setColour (theme::raised);
    g.fillEllipse (juce::Rectangle<float> (2.0f * radius - 14.0f, 2.0f * radius - 14.0f).withCentre (centre));
    g.setColour (theme::text);
    g.drawLine (juce::Line<float> (centre.getPointOnCircumference (radius * 0.3f, angle), centre.getPointOnCircumference (radius - 9.0f, angle)), 2.0f);

    // 청록색 점은 매치까지 반영되어 실제로 들리는 값임.
    if (const auto& matched = slider.getProperties()["matched"]; ! matched.isVoid())
    {
        const auto dot = centre.getPointOnCircumference (radius - 2.0f, start + (float) matched * (end - start));
        g.setColour (theme::match);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (dot));
    }
}

void RefVoxLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool)
{
    const auto area = button.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = button.getToggleState();
    g.setColour (on ? theme::accent : (highlighted ? theme::outline : theme::raised));
    g.fillRoundedRectangle (area, 5.0f);
    g.setColour (on ? theme::background : theme::dim);
    g.setFont (theme::font (12.0f, true));
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (3), juce::Justification::centred, 1);
}

//==============================================================================
ParamControl::ParamControl (RefVoxProcessor& p, P param) : processor (p), id (param)
{
    const auto& s = spec (id);
    auto& parameter = *processor.state.getParameter (s.id);
    caption.setText (s.name, juce::dontSendNotification);
    caption.setJustificationType (juce::Justification::centred);
    caption.setFont (theme::font (12.0f));
    caption.setMinimumHorizontalScale (0.7f);

    switch (s.kind)
    {
        case Kind::Float:
            knob = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
            knob->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            knob->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 84, 16);
            knobAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter, *knob);
            knob->setTextValueSuffix (*s.unit != 0 ? " " + juce::String (s.unit) : juce::String());
            knob->setDoubleClickReturnValue (true, s.def);
            knob->setTitle (s.name);
            addAndMakeVisible (caption);
            addAndMakeVisible (*knob);
            break;
        case Kind::Bool:
            toggle = std::make_unique<juce::ToggleButton> (s.name);
            toggleAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter, *toggle);
            addAndMakeVisible (*toggle);
            break;
        case Kind::Choice:
            combo = std::make_unique<juce::ComboBox>();
            combo->addItemList (juce::StringArray::fromTokens (s.choices, "|", ""), 1);
            comboAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (parameter, *combo);
            combo->setTitle (s.name);
            addAndMakeVisible (caption);
            addAndMakeVisible (*combo);
            break;
    }
}

void ParamControl::resized()
{
    auto area = getLocalBounds().reduced (3);
    if (toggle != nullptr)
    {
        toggle->setBounds (area.withSizeKeepingCentre (area.getWidth(), std::min (28, area.getHeight())));
        return;
    }
    caption.setBounds (area.removeFromTop (16));
    if (knob != nullptr)
        knob->setBounds (area);
    else
        combo->setBounds (area.withSizeKeepingCentre (area.getWidth(), 26));
}

void ParamControl::refreshMatch()
{
    if (knob == nullptr || spec (id).section == Section::None)
        return;
    const float raw = processor.params.raw (id), effective = processor.params.effective (id);
    const auto& range = paramRange (id);
    const juce::var next = std::abs (range.convertTo0to1 (raw) - range.convertTo0to1 (effective)) < 0.002f ? juce::var()
                                                                                                              : juce::var (range.convertTo0to1 (effective));
    if (knob->getProperties()["matched"] == next)
        return;
    if (next.isVoid())
        knob->getProperties().remove ("matched");
    else
        knob->getProperties().set ("matched", next);
    knob->setTooltip (next.isVoid() ? juce::String()
                                    : text ("매치 적용 값: ") + processor.state.getParameter (spec (id).id)->getText (range.convertTo0to1 (effective), 32)
                                          + " " + spec (id).unit);
    knob->repaint();
}

//==============================================================================
class RackPanel::Tile final : public juce::Component
{
public:
    Tile (RackPanel& r, int tilePage) : rack (r), page (tilePage)
    {
        if (page >= 1 && page <= numStages)
        {
            const auto stage = static_cast<StageId> (page - 1);
            power.setButtonText ("ON");
            power.setTitle (juce::String (stageName (stage)) + " on");
            attachment = std::make_unique<juce::ButtonParameterAttachment> (*rack.processor.state.getParameter (spec (stageSwitch (stage)).id), power);
            addAndMakeVisible (power);
            addAndMakeVisible (left);
            addAndMakeVisible (right);
            left.setTitle (text ("앞으로 이동"));
            right.setTitle (text ("뒤로 이동"));
            left.onClick = [this] { shift (-1); };
            right.onClick = [this] { shift (1); };
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (theme::panel);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (rack.selected == page ? theme::accent : theme::outline);
        g.drawRoundedRectangle (area, 6.0f, rack.selected == page ? 2.0f : 1.0f);
        g.setColour (theme::text);
        g.setFont (theme::font (13.0f, true));
        const auto name = page == 0 ? "Input" : (page == numStages + 1 ? "Output" : stageName (static_cast<StageId> (page - 1)));
        auto label = getLocalBounds().reduced (4);
        g.drawFittedText (name, attachment != nullptr ? label.removeFromTop (30) : label, juce::Justification::centred, 1);
    }

    void resized() override
    {
        auto row = getLocalBounds().reduced (6).removeFromBottom (24);
        left.setBounds (row.removeFromLeft (20).reduced (4, 6));
        right.setBounds (row.removeFromRight (20).reduced (4, 6));
        power.setBounds (row.reduced (2, 1));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        rack.select (page);
        grab = e.getPosition();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (attachment == nullptr || (! dragging && e.getDistanceFromDragStart() < 6))
            return;
        dragging = true;
        toFront (false);
        setTopLeftPosition (getX() + e.x - grab.x, getY());
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (std::exchange (dragging, false))
            rack.finishDrag (position, getBounds().getCentreX());
    }


private:
    void shift (int direction)
    {
        rack.processor.moveStage (position, position + direction);
        rack.refresh();
    }

    RackPanel& rack;

public:
    const int page;
    int position = 0;   // 체인에서의 현재 위치

private:
    juce::ToggleButton power;
    juce::ArrowButton left { "left", 0.5f, theme::dim }, right { "right", 0.0f, theme::dim };
    std::unique_ptr<juce::ButtonParameterAttachment> attachment;
    juce::Point<int> grab;
    bool dragging = false;
};

RackPanel::RackPanel (RefVoxProcessor& p) : processor (p)
{
    for (int page = 0; page < numStages + 2; ++page)
    {
        tiles.push_back (std::make_unique<Tile> (*this, page));
        addAndMakeVisible (*tiles.back());
    }
}

RackPanel::~RackPanel() = default;

juce::Rectangle<int> RackPanel::slotBounds (int slot) const
{
    const float width = (float) getWidth() / (float) (numStages + 2);
    return juce::Rectangle<float> ((float) slot * width, 0.0f, width, (float) getHeight()).toNearestInt().reduced (3, 0);
}

int RackPanel::slotAt (int x) const
{
    return juce::jlimit (1, numStages, x * (numStages + 2) / std::max (1, getWidth())) - 1;
}

void RackPanel::finishDrag (int from, int x)
{
    processor.moveStage (from, slotAt (x));
    refresh();
}

void RackPanel::refresh()
{
    const auto order = processor.chain.getOrder();
    for (int i = 0; i < numStages; ++i)
        tiles[(size_t) order[(size_t) i] + 1]->position = i;
    resized();
}

void RackPanel::select (int page)
{
    selected = page;
    for (auto& t : tiles)
        t->repaint();
    if (onSelect)
        onSelect (page);
}

void RackPanel::resized()
{
    tiles.front()->setBounds (slotBounds (0));
    tiles.back()->setBounds (slotBounds (numStages + 1));
    for (int i = 1; i <= numStages; ++i)
        tiles[(size_t) i]->setBounds (slotBounds (tiles[(size_t) i]->position + 1));
}

void RackPanel::paint (juce::Graphics& g)
{
    g.setColour (theme::outline);
    g.drawHorizontalLine (getHeight() / 2, 0.0f, (float) getWidth());
}

//==============================================================================
ReferencePanel::ReferencePanel (RefVoxProcessor& p)
    : processor (p), amountAttachment (*p.state.getParameter (spec (P::matchAmount).id), amount)
{
    material.addItem (text ("보컬만 있는 파일"), 1);
    material.addItem (text ("MR이 섞인 파일"), 2);
    material.setSelectedId (1, juce::dontSendNotification);
    material.setTooltip (text ("MR이 섞인 파일은 중앙 성분만 골라 분석하므로 정확도가 낮습니다."));

    loadButton.setButtonText (text ("레퍼런스 불러오기"));
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (text ("레퍼런스 음원 또는 분석 프로필"), juce::File(), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.json");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer<ReferencePanel> (this)] (const juce::FileChooser& c)
        {
            if (safe != nullptr && c.getResult() != juce::File())
                safe->load (c.getResult());
        });
    };

    learnButton.setTooltip (text ("DAW에서 내 보컬을 10초 이상 재생하면 레퍼런스와의 차이를 정확히 계산합니다."));
    learnButton.onClick = [this]
    {
        if (processor.engine.isLearning())
            processor.engine.stopLearning();
        else if (processor.engine.isBusy())
            processor.engine.cancel();
        else
            processor.engine.startLearning (processor.getSampleRate());
    };

    bakeButton.setButtonText (text ("노브에 반영"));
    bakeButton.setTooltip (text ("지금 들리는 매치 결과를 노브 값으로 옮깁니다."));
    bakeButton.onClick = [this] { processor.bakeMatchIntoKnobs(); };
    clearButton.setButtonText (text ("매치 해제"));
    clearButton.onClick = [this] { processor.clearMatch(); };

    amount.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    amount.setTextValueSuffix (" %");
    amount.setTitle ("Match Amount");
    for (auto id : { P::matchEq, P::matchComp, P::matchSat, P::matchSpace })
    {
        toggles.push_back (std::make_unique<ParamControl> (processor, id));
        addAndMakeVisible (*toggles.back());
    }
    for (auto* c : std::initializer_list<juce::Component*> { &material, &loadButton, &learnButton, &bakeButton, &clearButton, &amount })
        addAndMakeVisible (c);
    addChildComponent (progressBar);
}

void ReferencePanel::load (const juce::File& file)
{
    processor.engine.loadReference (file, material.getSelectedId() == 2 ? ReferenceMatchEngine::Material::FullMix
                                                                        : ReferenceMatchEngine::Material::VocalOnly);
}

bool ReferencePanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;mp3;aif;aiff;flac;json") && ! processor.engine.isBusy();
}

void ReferencePanel::filesDropped (const juce::StringArray& files, int, int)
{
    dragging = false;
    load (juce::File (files[0]));
    repaint();
}

void ReferencePanel::refresh()
{
    const auto& engine = processor.engine;
    const bool busy = engine.isBusy(), learning = engine.isLearning();
    learnButton.setButtonText (learning ? text ("Learn 끝내기") : (busy ? text ("취소") : text ("내 보컬 Learn")));
    learnButton.setToggleState (learning, juce::dontSendNotification);
    loadButton.setEnabled (! busy);
    bakeButton.setEnabled (processor.hasMatch());
    clearButton.setEnabled (engine.getReference().has_value());
    progress = engine.getProgress();
    progressBar.setVisible (busy);

    juce::StringArray lines;
    if (learning)
        lines.add (text ("내 보컬을 재생하세요 (최대 60초)"));
    else if (busy)
        lines.add (text ("분석 중..."));
    else if (engine.getStatus().isNotEmpty())
        lines.add (engine.getStatus());
    else if (const auto reference = engine.getReference())
        lines.add (text ("레퍼런스: ") + reference->sourceName);
    else
        lines.add (text ("레퍼런스 없이도 프리셋으로 바로 쓸 수 있습니다. 파일을 여기로 끌어 놓아도 됩니다."));
    lines.addArray (processor.getMatchNotes());

    const auto next = lines.joinIntoString ("\n");
    const int revision = processor.revision.load();
    if (next != status || revision != seenRevision)
    {
        status = next;
        seenRevision = revision;
        repaint();
    }
}

void ReferencePanel::resized()
{
    auto area = getLocalBounds().reduced (12);
    area.removeFromTop (24);
    auto row = area.removeFromTop (28);
    material.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
    row.removeFromLeft (6);
    loadButton.setBounds (row);
    area.removeFromTop (6);
    row = area.removeFromTop (28);
    learnButton.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
    row.removeFromLeft (6);
    progressBar.setBounds (row.reduced (0, 5));
    area.removeFromTop (10);
    spectrumArea = area.removeFromTop (std::max (90, area.getHeight() - 296));
    area.removeFromTop (26);
    amount.setBounds (area.removeFromTop (24));
    amount.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
    area.removeFromTop (4);
    row = area.removeFromTop (34);
    const int width = row.getWidth() / 4;
    for (auto& t : toggles)
        t->setBounds (row.removeFromLeft (width));
    area.removeFromTop (6);
    row = area.removeFromTop (26);
    bakeButton.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
    row.removeFromLeft (6);
    clearButton.setBounds (row);
    area.removeFromTop (8);
    textArea = area;
}

void ReferencePanel::drawSpectrum (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (theme::background);
    g.fillRoundedRectangle (area, 5.0f);

    const auto xOf = [&] (double f) { return area.getX() + (float) (std::log (f / 60.0) / std::log (16000.0 / 60.0)) * area.getWidth(); };
    const auto yOf = [&] (double db, double low, double high) { return juce::jmap ((float) juce::jlimit (low, high, db), (float) low, (float) high, area.getBottom() - 3.0f, area.getY() + 3.0f); };

    g.setFont (theme::font (10.0f));
    for (const double f : { 100.0, 1000.0, 10000.0 })
    {
        g.setColour (theme::raised);
        g.drawVerticalLine ((int) xOf (f), area.getY(), area.getBottom());
        g.setColour (theme::dim);
        g.drawText (f < 1000.0 ? juce::String ((int) f) : juce::String ((int) f / 1000) + "k", (int) xOf (f) + 3, (int) area.getBottom() - 14, 30, 12, juce::Justification::left);
    }

    const auto draw = [&] (const ReferenceProfile& p, juce::Colour colour)
    {
        juce::Path path;
        for (int b = 1; b < numLtasBands; ++b)
        {
            const juce::Point<float> point (xOf (ltasFrequency (b)), yOf (p.tone.ltasDb[(size_t) b], -40.0, 12.0));
            b == 1 ? path.startNewSubPath (point) : path.lineTo (point);
        }
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (1.6f));
    };

    const auto reference = processor.engine.getReference();
    const auto source = processor.engine.getSource();
    if (source)
        draw (*source, theme::dim);
    if (reference)
        draw (*reference, theme::match);

    // 매치까지 반영된 실제 EQ 곡선(±15 dB).
    const double fs = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
    const auto coeffs = EqStage::makeCoeffs ([this] (P p) { return (double) processor.params.effective (p); }, juce::roundToInt (processor.params.raw (P::eq_mode)), fs);
    juce::Path eq;
    for (int i = 0; i <= 120; ++i)
    {
        const double f = 60.0 * std::pow (16000.0 / 60.0, i / 120.0);
        double db = 0.0;
        for (auto& c : coeffs)
            db += 20.0 * std::log10 (std::max (1.0e-6, c.magnitude (f, fs)));
        const juce::Point<float> point (xOf (f), yOf (db, -15.0, 15.0));
        i == 0 ? eq.startNewSubPath (point) : eq.lineTo (point);
    }
    g.setColour (theme::accent);
    g.strokePath (eq, juce::PathStrokeType (2.0f));

    auto legend = area.reduced (8.0f, 5.0f).removeFromTop (12.0f);
    for (const auto& [label, colour] : { std::pair (text ("EQ"), theme::accent), std::pair (text ("레퍼런스"), theme::match), std::pair (text ("내 보컬"), theme::dim) })
    {
        g.setColour (colour);
        g.drawText (label, legend.removeFromLeft (52.0f), juce::Justification::left);
    }
}

void ReferencePanel::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    if (dragging)
    {
        g.setColour (theme::match);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 8.0f, 2.0f);
    }

    g.setColour (theme::text);
    g.setFont (theme::font (16.0f, true));
    g.drawText ("Reference Match", getLocalBounds().reduced (12, 10).removeFromTop (20), juce::Justification::left);
    drawSpectrum (g, spectrumArea.toFloat());

    g.setColour (theme::dim);
    g.setFont (theme::font (12.0f));
    g.drawText ("Match Amount", amount.getX(), amount.getY() - 20, 160, 16, juce::Justification::left);

    auto lines = textArea;
    g.setColour (theme::dim.withAlpha (0.8f));
    g.setFont (theme::font (11.0f));
    g.drawFittedText (text ("감각적 매칭입니다. 잔향 IR이나 원곡의 처리를 그대로 복제하지 않습니다."), lines.removeFromBottom (28), juce::Justification::bottomLeft, 2);
    g.setColour (theme::text);
    g.setFont (theme::font (12.0f));
    g.drawFittedText (status, lines, juce::Justification::topLeft, std::max (1, lines.getHeight() / 14), 0.8f);
}

//==============================================================================
MeterPanel::MeterPanel (RefVoxProcessor& p) : processor (p)
{
    resetButton.onClick = [this] { processor.chain.resetLoudness = true; };
    addAndMakeVisible (resetButton);
}

void MeterPanel::resized()   { resetButton.setBounds (getLocalBounds().reduced (12).removeFromBottom (24)); }

void MeterPanel::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    const auto& m = processor.chain.meters;
    auto area = getLocalBounds().reduced (12);
    area.removeFromBottom (32);

    auto readout = area.removeFromBottom (62);
    const auto show = [] (float v) { return v <= -99.0f ? juce::String ("-inf") : juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1); };
    for (const auto& [name, value] : { std::pair ("LUFS M", m.lufsMomentary.load()), std::pair ("LUFS S", m.lufsShortTerm.load()), std::pair ("LUFS I", m.lufsIntegrated.load()) })
    {
        auto row = readout.removeFromTop (20);
        g.setFont (theme::font (12.0f));
        g.setColour (theme::dim);
        g.drawText (name, row, juce::Justification::left);
        g.setColour (theme::text);
        g.drawText (show (value), row, juce::Justification::right);
    }
    area.removeFromBottom (8);

    struct Bar { const char* name; float value; float peak; bool reduction; };
    const Bar bars[] = { { "IN", m.inputRmsDb.load(), m.inputPeakDb.load(), false },
                         { "RP", m.repairGr.load(), 0, true },   { "A", m.compAGr.load(), 0, true },
                         { "B", m.compBGr.load(), 0, true },     { "DS", m.deEsserGr.load(), 0, true },
                         { "LM", m.limiterGr.load(), 0, true },  { "OUT", m.outputRmsDb.load(), m.outputPeakDb.load(), false } };
    const int width = area.getWidth() / (int) std::size (bars);
    for (const auto& bar : bars)
    {
        auto column = area.removeFromLeft (width).reduced (2, 0);
        g.setFont (theme::font (10.0f));
        g.setColour (theme::dim);
        g.drawFittedText (bar.name, column.removeFromTop (14), juce::Justification::centred, 1, 0.7f);
        g.setColour (theme::text);
        g.drawFittedText (show (bar.reduction ? bar.value : bar.peak), column.removeFromBottom (14), juce::Justification::centred, 1, 0.7f);

        const auto track = column.toFloat().reduced (1.0f, 2.0f);
        g.setColour (theme::background);
        g.fillRoundedRectangle (track, 2.0f);
        if (bar.reduction)
        {
            const float h = juce::jlimit (0.0f, 1.0f, -bar.value / 20.0f) * track.getHeight();
            g.setColour (theme::accent);
            g.fillRoundedRectangle (track.withHeight (h), 2.0f);
        }
        else
        {
            const auto level = [&] (float db) { return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f) * track.getHeight(); };
            g.setColour (theme::match);
            g.fillRoundedRectangle (track.withTop (track.getBottom() - level (bar.value)), 2.0f);
            g.setColour (bar.peak > -0.1f ? theme::danger : theme::text);
            g.fillRect (track.withTop (track.getBottom() - level (bar.peak)).withHeight (2.0f));
        }
    }
}

} // namespace refvox
