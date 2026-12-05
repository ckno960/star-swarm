#include "PluginProcessor.h"
#include "PluginEditor.h"

SkyriseProcessor::SkyriseProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "Skyrise", createLayout())
{
    amountParam = params.getRawParameterValue ("amount");
}

// 오토메이션용 Rise(0~100%)와, 효과마다 켜기/끄기 · 시작 값 · 끝 값
juce::AudioProcessorValueTreeState::ParameterLayout SkyriseProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // 퍼센트는 소수점 없이 보여준다 (0.0% → 0%)
    const auto percent = juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (
        [] (float v, int) { return juce::String (juce::roundToInt (v)); });
    const auto add = [&] (const char* id, const char* name, juce::NormalisableRange<float> range, float def,
                          juce::AudioParameterFloatAttributes attrs)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, def, attrs));
    };
    const auto onOff = [&] (const char* id, const char* name)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, true));
    };
    const juce::NormalisableRange<float> pct (0.0f, 100.0f, 0.1f);

    add ("amount", "Rise", pct, 0.0f, percent);

    juce::NormalisableRange<float> hz (20.0f, 20000.0f, 1.0f);
    hz.setSkewForCentre (1000.0f);
    const auto hzAttrs = juce::AudioParameterFloatAttributes().withLabel ("Hz");
    onOff ("filterOn", "Filter On");
    add ("filterFrom", "Filter From", hz, 20.0f, hzAttrs);
    add ("filterTo", "Filter To", hz, 2000.0f, hzAttrs);

    onOff ("reverbOn", "Reverb On");
    add ("reverbFrom", "Reverb From", pct, 0.0f, percent);
    add ("reverbTo", "Reverb To", pct, 50.0f, percent);

    onOff ("echoOn", "Echo On");
    add ("echoFrom", "Echo From", pct, 0.0f, percent);
    add ("echoTo", "Echo To", pct, 35.0f, percent);

    onOff ("noiseOn", "Noise On");
    add ("noiseFrom", "Noise From", pct, 0.0f, percent);
    add ("noiseTo", "Noise To", pct, 100.0f, percent);

    juce::StringArray divisions;
    for (auto* n : skyrise::gateNames) divisions.add (n);
    onOff ("gateOn", "Gate On");
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "gateFrom", 1 }, "Gate From", divisions, 2));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "gateTo", 1 }, "Gate To", divisions, 4));
    add ("gateDepth", "Gate Depth", pct, 100.0f, percent);

    const auto st = juce::AudioParameterFloatAttributes().withLabel ("st");
    onOff ("pitchOn", "Pitch On");
    add ("pitchFrom", "Pitch From", { -12.0f, 24.0f, 0.1f }, 0.0f, st);
    add ("pitchTo", "Pitch To", { -12.0f, 24.0f, 0.1f }, 12.0f, st);
    return layout;
}

skyrise::Config SkyriseProcessor::currentConfig() const
{
    const auto v = [this] (const char* id) { return params.getRawParameterValue (id)->load(); };
    skyrise::Config c;
    c.filterOn = v ("filterOn") > 0.5f;
    c.filterFromHz = v ("filterFrom");
    c.filterToHz = v ("filterTo");
    c.reverbOn = v ("reverbOn") > 0.5f;
    c.reverbFrom = v ("reverbFrom") / 100.0f;
    c.reverbTo = v ("reverbTo") / 100.0f;
    c.echoOn = v ("echoOn") > 0.5f;
    c.echoFrom = v ("echoFrom") / 100.0f;
    c.echoTo = v ("echoTo") / 100.0f;
    c.noiseOn = v ("noiseOn") > 0.5f;
    c.noiseFrom = v ("noiseFrom") / 100.0f;
    c.noiseTo = v ("noiseTo") / 100.0f;
    c.gateOn = v ("gateOn") > 0.5f;
    c.gateFrom = juce::roundToInt (v ("gateFrom"));
    c.gateTo = juce::roundToInt (v ("gateTo"));
    c.gateDepth = v ("gateDepth") / 100.0f;
    c.pitchOn = v ("pitchOn") > 0.5f;
    c.pitchFrom = v ("pitchFrom");
    c.pitchTo = v ("pitchTo");
    return c;
}

void SkyriseProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    engine.setAmount (amountParam->load() / 100.0f);
    engine.reset();
}

bool SkyriseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void SkyriseProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    // 게이트·에코를 곡 템포에 맞춘다. 재생 중이 아니면 ppq를 -1로 넘겨 내부 시계를 쓴다
    double bpm = 128.0, ppq = -1.0;
    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            if (const auto b = pos->getBpm()) bpm = *b;
            if (pos->getIsPlaying())
                if (const auto p = pos->getPpqPosition()) ppq = *p;
        }
    }

    engine.setAmount (amountParam->load() / 100.0f);
    engine.setConfig (currentConfig());
    engine.process (buffer, bpm, ppq);
}

void SkyriseProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = params.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void SkyriseProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (params.state.getType()))
            params.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* SkyriseProcessor::createEditor()
{
    return new SkyriseEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SkyriseProcessor();
}
