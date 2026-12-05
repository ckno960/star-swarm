#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// 큰 세로 슬라이더, 작은 값 막대, 켜기/끄기 스위치, 박자 선택 상자의 모양
class SkyriseLook : public juce::LookAndFeel_V4
{
public:
    SkyriseLook();
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    // 손잡이 반지름만큼 슬라이더 안쪽에서 움직이게 해 위아래 끝에서 잘리지 않게
    int getSliderThumbRadius (juce::Slider&) override { return 16; }
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

// 효과 한 줄: 켜기/끄기, 이름, 지금 값, 시작 → 끝 조절
struct EffectRow
{
    juce::String name;
    juce::ToggleButton on;
    std::unique_ptr<juce::Component> from, to, extra;   // 값 막대(Slider) 또는 박자 선택(ComboBox)
    juce::Rectangle<int> area;
};

class SkyriseEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SkyriseEditor (SkyriseProcessor&);
    ~SkyriseEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    EffectRow& addRow (const juce::String& name, const char* onId);
    std::unique_ptr<juce::Slider> makeBar (const char* id, const juce::String& suffix, int decimals);
    std::unique_ptr<juce::ComboBox> makeChoice (const char* id);

    SkyriseProcessor& processor;
    SkyriseLook look;
    juce::Slider rise;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    std::vector<std::unique_ptr<EffectRow>> rows;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderLinks;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonLinks;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> choiceLinks;
    float shown = -1.0f;   // 화면에 마지막으로 그린 세기 (0~1)
    skyrise::Config shownConfig;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SkyriseEditor)
};
