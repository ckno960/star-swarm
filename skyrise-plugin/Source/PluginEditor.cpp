#include "PluginEditor.h"

namespace
{
const juce::Colour night { 0xff0e1530 };
const juce::Colour dusk { 0xff3a1f5c };
const juce::Colour sun { 0xffff8a3d };
const juce::Colour glow { 0xffffd166 };
const juce::Colour dim { 0xff7f8bb3 };

constexpr int leftWidth = 220;
constexpr int rowHeight = 84;

// 세기에 따라 밤하늘 → 노을 → 해 뜨는 색으로
juce::Colour skyAt (float a)
{
    return a < 0.5f ? night.interpolatedWith (dusk, a * 2.0f) : dusk.interpolatedWith (sun.darker (0.6f), (a - 0.5f) * 2.0f);
}

juce::String hzText (float hz)
{
    return hz >= 1000.0f ? juce::String (hz / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
}

juce::String pctText (float v)
{
    return juce::String (juce::roundToInt (v * 100.0f)) + "%";
}
} // namespace

SkyriseLook::SkyriseLook()
{
    setColour (juce::Slider::backgroundColourId, juce::Colours::black.withAlpha (0.3f));
    setColour (juce::Slider::trackColourId, glow.withAlpha (0.45f));
    setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId, juce::Colours::black.withAlpha (0.3f));
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::textColourId, juce::Colours::white);
    setColour (juce::ComboBox::arrowColourId, glow);
    setColour (juce::PopupMenu::backgroundColourId, night);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, dusk);
}

void SkyriseLook::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                    float sliderPos, float minSliderPos, float maxSliderPos,
                                    juce::Slider::SliderStyle style, juce::Slider& slider)
{
    // 효과 줄의 작은 값 막대는 기본 모양(둥근 막대 + 글자)으로
    if (style != juce::Slider::LinearVertical)
    {
        const auto box = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
        g.setColour (findColour (juce::Slider::backgroundColourId));
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (findColour (juce::Slider::trackColourId));
        g.fillRoundedRectangle (box.withRight (juce::jmax (box.getX() + 6.0f, sliderPos)), 6.0f);
        juce::ignoreUnused (minSliderPos, maxSliderPos, slider);
        return;
    }

    // JUCE가 넘겨주는 영역은 손잡이 반지름만큼 줄어 있어서, 막대는 그만큼 위아래로 늘려 그린다
    const auto track = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height)
                           .expanded (0.0f, 16.0f).withSizeKeepingCentre (56.0f, (float) height + 32.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (track, 28.0f);

    // 슬라이더 아래부터 손잡이까지 채운다 (둥근 막대 모양 안쪽만)
    {
        juce::Graphics::ScopedSaveState state (g);
        juce::Path shape;
        shape.addRoundedRectangle (track, 28.0f);
        g.reduceClipRegion (shape);
        const auto filled = track.withTop (sliderPos);
        g.setGradientFill (juce::ColourGradient (glow, filled.getX(), filled.getY(), sun.withAlpha (0.6f), filled.getX(), track.getBottom(), false));
        g.fillRect (filled);
    }

    const auto thumb = juce::Rectangle<float> (track.getX() - 14.0f, sliderPos - 14.0f, track.getWidth() + 28.0f, 28.0f);
    g.setColour (juce::Colours::white);
    g.fillRoundedRectangle (thumb, 14.0f);
    g.setColour (night.withAlpha (0.5f));
    for (int i = -1; i <= 1; ++i)
        g.fillRect (thumb.getCentreX() - 14.0f, thumb.getCentreY() + i * 5.0f - 0.75f, 28.0f, 1.5f);
}

// 켜기/끄기 스위치: 켜지면 노란 알약, 꺼지면 어두운 알약
void SkyriseLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    const auto pill = b.getLocalBounds().toFloat().withSizeKeepingCentre (40.0f, 22.0f);
    const auto on = b.getToggleState();
    g.setColour (on ? glow : juce::Colours::black.withAlpha (highlighted ? 0.5f : 0.4f));
    g.fillRoundedRectangle (pill, 11.0f);
    const auto knob = juce::Rectangle<float> (on ? pill.getRight() - 20.0f : pill.getX() + 2.0f, pill.getY() + 2.0f, 18.0f, 18.0f);
    g.setColour (on ? night : dim);
    g.fillEllipse (knob);
}

std::unique_ptr<juce::Slider> SkyriseEditor::makeBar (const char* id, const juce::String& suffix, int decimals)
{
    auto s = std::make_unique<juce::Slider> (juce::Slider::LinearBar, juce::Slider::TextBoxLeft);
    s->setLookAndFeel (&look);
    s->setTextValueSuffix (suffix);
    s->setNumDecimalPlacesToDisplay (decimals);
    addAndMakeVisible (*s);
    sliderLinks.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.params, id, *s));
    return s;
}

std::unique_ptr<juce::ComboBox> SkyriseEditor::makeChoice (const char* id)
{
    auto c = std::make_unique<juce::ComboBox>();
    c->setLookAndFeel (&look);
    for (int i = 0; i < skyrise::gateCount; ++i)
        c->addItem (skyrise::gateNames[i], i + 1);
    addAndMakeVisible (*c);
    choiceLinks.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.params, id, *c));
    return c;
}

EffectRow& SkyriseEditor::addRow (const juce::String& name, const char* onId)
{
    auto row = std::make_unique<EffectRow>();
    row->name = name;
    row->on.setLookAndFeel (&look);
    row->on.onClick = [this] { repaint(); };
    addAndMakeVisible (row->on);
    buttonLinks.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.params, onId, row->on));
    rows.push_back (std::move (row));
    return *rows.back();
}

SkyriseEditor::SkyriseEditor (SkyriseProcessor& p)
    : AudioProcessorEditor (&p), processor (p), attachment (p.params, "amount", rise)
{
    rise.setSliderStyle (juce::Slider::LinearVertical);
    rise.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    rise.setLookAndFeel (&look);
    rise.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (rise);

    auto& filter = addRow ("FILTER", "filterOn");
    filter.from = makeBar ("filterFrom", " Hz", 0);
    filter.to = makeBar ("filterTo", " Hz", 0);
    auto& reverb = addRow ("REVERB", "reverbOn");
    reverb.from = makeBar ("reverbFrom", "%", 0);
    reverb.to = makeBar ("reverbTo", "%", 0);
    auto& echo = addRow ("ECHO", "echoOn");
    echo.from = makeBar ("echoFrom", "%", 0);
    echo.to = makeBar ("echoTo", "%", 0);
    auto& noise = addRow ("NOISE", "noiseOn");
    noise.from = makeBar ("noiseFrom", "%", 0);
    noise.to = makeBar ("noiseTo", "%", 0);
    auto& gate = addRow ("GATE", "gateOn");
    gate.from = makeChoice ("gateFrom");
    gate.to = makeChoice ("gateTo");
    gate.extra = makeBar ("gateDepth", "% depth", 0);
    auto& pitch = addRow ("PITCH", "pitchOn");
    pitch.from = makeBar ("pitchFrom", " st", 1);
    pitch.to = makeBar ("pitchTo", " st", 1);

    setSize (660, 560);
    startTimerHz (30);
}

SkyriseEditor::~SkyriseEditor()
{
    // 모양(LookAndFeel)이 먼저 사라지지 않도록 조절기들을 먼저 떼어 낸다
    rise.setLookAndFeel (nullptr);
    sliderLinks.clear();
    buttonLinks.clear();
    choiceLinks.clear();
    for (auto& r : rows)
    {
        r->on.setLookAndFeel (nullptr);
        for (auto* c : { r->from.get(), r->to.get(), r->extra.get() })
            if (c != nullptr) c->setLookAndFeel (nullptr);
    }
}

void SkyriseEditor::timerCallback()
{
    const auto a = (float) rise.getValue() / 100.0f;
    const auto c = processor.currentConfig();
    if (std::abs (a - shown) > 0.001f || c != shownConfig)
    {
        shown = a;
        shownConfig = c;
        // 꺼진 효과의 조절기는 흐리게
        const bool ons[] = { c.filterOn, c.reverbOn, c.echoOn, c.noiseOn, c.gateOn, c.pitchOn };
        for (size_t i = 0; i < rows.size(); ++i)
            for (auto* comp : { rows[i]->from.get(), rows[i]->to.get(), rows[i]->extra.get() })
                if (comp != nullptr) comp->setAlpha (ons[i] ? 1.0f : 0.4f);
        repaint();
    }
}

void SkyriseEditor::paint (juce::Graphics& g)
{
    const auto a = juce::jmax (0.0f, shown);
    const auto& c = shownConfig;
    const auto bounds = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (night, 0, 0, skyAt (a), 0, bounds.getBottom(), false));
    g.fillAll();

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("SKYRISE", 0, 10, leftWidth, 50, juce::Justification::centred);
    g.setColour (glow);
    g.setFont (juce::FontOptions (44.0f, juce::Font::bold));
    g.drawText (juce::String (juce::roundToInt (a * 100.0f)) + "%", 0, 58, leftWidth, 50, juce::Justification::centred);

    // 효과 줄: 지금 값과 켜짐 상태
    const auto s = skyrise::settingsFor (a, c);
    const juce::String now[] = {
        hzText (s.highpassHz),
        pctText (s.reverbWet),
        pctText (s.echoWet),
        pctText (s.noiseGain / 0.15f),
        juce::String (skyrise::gateNames[skyrise::gateIndexFor (a, c)]) + "  " + pctText (s.gateDepth),
        (s.pitchSemis >= 0 ? "+" : "") + juce::String (s.pitchSemis, 1) + " st",
    };
    const bool active[] = { s.highpassMix > 0.01f && s.highpassHz > 40.0f, s.reverbWet > 0.02f, s.echoWet > 0.02f,
                            s.noiseGain > 0.004f, s.gateDepth > 0.02f, s.pitchMix > 0.02f };
    const bool ons[] = { c.filterOn, c.reverbOn, c.echoOn, c.noiseOn, c.gateOn, c.pitchOn };
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto area = rows[i]->area.toFloat();
        g.setColour (active[i] ? glow.withAlpha (0.14f) : juce::Colours::black.withAlpha (0.18f));
        g.fillRoundedRectangle (area, 10.0f);
        auto top = area.reduced (12.0f, 6.0f).withHeight (26.0f);
        top.removeFromLeft (48.0f);   // 스위치 자리
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.setColour (ons[i] ? juce::Colours::white : dim);
        g.drawText (rows[i]->name, top, juce::Justification::centredLeft);
        g.setColour (active[i] ? glow : dim);
        g.drawText (ons[i] ? now[i] : juce::String ("OFF"), top, juce::Justification::centredRight);
        // 시작 → 끝 사이 화살표
        if (rows[i]->from != nullptr && rows[i]->to != nullptr)
        {
            const auto f = rows[i]->from->getBounds(), t = rows[i]->to->getBounds();
            g.setColour (dim);
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawText (juce::CharPointer_UTF8 ("\xe2\x86\x92"), f.getRight(), f.getY(), t.getX() - f.getRight(), f.getHeight(), juce::Justification::centred);
        }
    }

    g.setColour (dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("Each effect moves from its left value to its right value as RISE goes 0 -> 100%",
                leftWidth, getHeight() - 26, getWidth() - leftWidth - 10, 20, juce::Justification::centred);
}

void SkyriseEditor::resized()
{
    rise.setBounds (50, 130, 120, 380);
    auto area = getLocalBounds().withTrimmedLeft (leftWidth).withTrimmedRight (14).withTrimmedTop (12);
    for (auto& r : rows)
    {
        r->area = area.removeFromTop (rowHeight).reduced (0, 4);
        auto inner = r->area.reduced (12, 6);
        auto top = inner.removeFromTop (26);
        r->on.setBounds (top.removeFromLeft (44));
        inner.removeFromTop (8);
        auto line = inner.removeFromTop (28);
        if (r->extra != nullptr)
        {
            // 게이트: 시작 박자 → 끝 박자, 깊이
            r->from->setBounds (line.removeFromLeft (92));
            line.removeFromLeft (28);
            r->to->setBounds (line.removeFromLeft (92));
            line.removeFromLeft (16);
            r->extra->setBounds (line);
        }
        else
        {
            const auto w = (line.getWidth() - 28) / 2;
            r->from->setBounds (line.removeFromLeft (w));
            line.removeFromLeft (28);
            r->to->setBounds (line);
        }
    }
}
