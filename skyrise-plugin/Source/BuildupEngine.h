#pragma once

#include <juce_dsp/juce_dsp.h>

// 슬라이더 하나(amount 0~1)로 빌드업 효과를 함께 올리는 소리 처리.
// 순서: 하이패스 필터 → 피치 레이어 → 게이트 → 노이즈 라이저 → 에코 → 리버브
// 효과마다 켜고 끌 수 있고, RISE 0%→100%에서 값이 어디서 어디까지 변할지(시작~끝) 정할 수 있다.
// 화면·호스트와 분리돼 있어서 DAW 없이도 테스트할 수 있다.

namespace skyrise
{

// 게이트 한 칸 길이(박)와 이름. 화면의 박자 선택 목록 순서와 같다
inline constexpr double gateBeatsList[] = { 2.0, 1.0, 0.5, 0.25, 0.125, 0.0625 };
inline constexpr const char* gateNames[] = { "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" };
inline constexpr int gateCount = 6;

// 화면에서 정하는 효과별 켜기/끄기와 시작~끝 값. 기본값은 처음 만든 소리 그대로
struct Config
{
    bool filterOn = true;
    float filterFromHz = 20.0f, filterToHz = 2000.0f;
    bool reverbOn = true;
    float reverbFrom = 0.0f, reverbTo = 0.5f;     // 리버브 섞는 양 (0~1)
    bool echoOn = true;
    float echoFrom = 0.0f, echoTo = 0.35f;        // 에코 섞는 양 (0~1)
    bool noiseOn = true;
    float noiseFrom = 0.0f, noiseTo = 1.0f;       // 노이즈 크기 (1 = 기본 최대)
    bool gateOn = true;
    int gateFrom = 2, gateTo = 4;                 // gateBeatsList 번호 (1/8 → 1/32)
    float gateDepth = 1.0f;                       // 끝에서의 깊이 (1 = 꺼지는 칸이 완전히 무음)
    bool pitchOn = true;
    float pitchFrom = 0.0f, pitchTo = 12.0f;      // 반음 (음수면 내려감)

    bool operator== (const Config& o) const
    {
        const auto same = [] (float x, float y) { return juce::approximatelyEqual (x, y); };
        return filterOn == o.filterOn && same (filterFromHz, o.filterFromHz) && same (filterToHz, o.filterToHz)
            && reverbOn == o.reverbOn && same (reverbFrom, o.reverbFrom) && same (reverbTo, o.reverbTo)
            && echoOn == o.echoOn && same (echoFrom, o.echoFrom) && same (echoTo, o.echoTo)
            && noiseOn == o.noiseOn && same (noiseFrom, o.noiseFrom) && same (noiseTo, o.noiseTo)
            && gateOn == o.gateOn && gateFrom == o.gateFrom && gateTo == o.gateTo && same (gateDepth, o.gateDepth)
            && pitchOn == o.pitchOn && same (pitchFrom, o.pitchFrom) && same (pitchTo, o.pitchTo);
    }
    bool operator!= (const Config& o) const { return ! (*this == o); }
};

// amount 하나에서 각 효과의 세기를 정한다
struct Settings
{
    float highpassHz;    // 하이패스 차단 주파수
    float highpassQ;
    float highpassMix;   // 0%에서는 필터를 완전히 빼서 원음과 똑같게
    float gateDepth;     // 0이면 게이트 없음, 1이면 꺼지는 칸이 완전히 무음
    double gateBeats;    // 게이트 한 칸 길이(박). 0.5 = 8분음표
    float pitchSemis;    // 피치 레이어가 올라가는 반음 수
    float pitchMix;      // 피치 레이어 섞는 양
    float noiseGain;     // 화이트 노이즈 라이저 크기
    float noiseHz;       // 노이즈 밴드패스 중심 주파수
    float echoWet;
    float echoFeedback;
    float reverbWet;
    float reverbRoom;
    float outputGain;
};

inline float smoothstep (float edge0, float edge1, float x)
{
    const auto t = juce::jlimit (0.0f, 1.0f, (x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

// 게이트 박자: RISE 35%부터 시작 박자에서 끝 박자까지 한 칸씩 바뀐다 (1/8 → 1/16 → 1/32)
inline int gateIndexFor (float a, const Config& c)
{
    const auto from = juce::jlimit (0, gateCount - 1, c.gateFrom);
    const auto to = juce::jlimit (0, gateCount - 1, c.gateTo);
    const auto steps = std::abs (to - from) + 1;
    const auto u = juce::jlimit (0.0f, 1.0f, (a - 0.35f) / 0.6f);
    const auto k = juce::jmin (steps - 1, (int) (u * (float) steps));
    return from + (to >= from ? k : -k);
}

inline Settings settingsFor (float amount, const Config& c = {})
{
    const auto a = juce::jlimit (0.0f, 1.0f, amount);
    const auto lerp = [] (float from, float to, float t) { return from + (to - from) * t; };
    // 시작 값이 0이 아니어도 RISE 0%에서는 원음이 되도록, 처음 5% 동안 모든 효과를 서서히 들인다
    const auto entry = smoothstep (0.0f, 0.05f, a);
    Settings s {};
    // 시작 → 끝 주파수까지 지수로 올라간다 (기본 20Hz → 2kHz)
    const auto fromHz = juce::jlimit (20.0f, 20000.0f, c.filterFromHz);
    const auto toHz = juce::jlimit (20.0f, 20000.0f, c.filterToHz);
    s.highpassHz = fromHz * std::pow (toHz / fromHz, std::pow (a, 1.5f));
    s.highpassQ = 0.707f + 0.6f * a;
    s.highpassMix = c.filterOn ? entry : 0.0f;
    s.gateDepth = c.gateOn ? c.gateDepth * smoothstep (0.3f, 0.7f, a) * entry : 0.0f;
    s.gateBeats = gateBeatsList[gateIndexFor (a, c)];
    s.pitchSemis = lerp (c.pitchFrom, c.pitchTo, smoothstep (0.45f, 1.0f, a));
    s.pitchMix = c.pitchOn ? 0.5f * smoothstep (0.45f, 0.9f, a) * entry : 0.0f;
    const auto n = smoothstep (0.2f, 1.0f, a);
    s.noiseGain = c.noiseOn ? 0.15f * lerp (c.noiseFrom, c.noiseTo, n * n) * entry : 0.0f;
    s.noiseHz = 500.0f * std::pow (16.0f, a);
    s.echoWet = c.echoOn ? lerp (c.echoFrom, c.echoTo, smoothstep (0.15f, 0.9f, a)) * entry : 0.0f;
    s.echoFeedback = 0.2f + 0.4f * a;
    s.reverbWet = c.reverbOn ? lerp (c.reverbFrom, c.reverbTo, smoothstep (0.1f, 1.0f, a)) * entry : 0.0f;
    s.reverbRoom = 0.5f + 0.45f * a;
    // 효과가 쌓일수록 소리가 커지므로 출력을 줄여 DAW에서 찢어지지 않게
    s.outputGain = 1.0f - 0.45f * smoothstep (0.0f, 1.0f, a);
    return s;
}

// 지연선 두 개를 엇갈려 읽어 음높이를 바꾸는 단순한 피치 시프터 (Hann 창으로 겹쳐 이음)
class PitchShifter
{
public:
    void prepare (double sampleRate)
    {
        window = juce::jmax (64, (int) (sampleRate * 0.04));
        buffer.assign ((size_t) (window * 2 + 4), 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        write = 0;
        phase = 0.0;
    }

    float process (float x, float ratio)
    {
        const auto size = (int) buffer.size();
        buffer[(size_t) write] = x;
        // ratio > 1(음이 올라감)이면 지연이 줄어드는 쪽으로 돈다
        phase += (1.0 - ratio) / window;
        phase -= std::floor (phase);
        const auto p2 = std::fmod (phase + 0.5, 1.0);
        const auto y = read (phase * window + 1.0, size) * hann (phase)
                     + read (p2 * window + 1.0, size) * hann (p2);
        write = (write + 1) % size;
        return (float) y;
    }

private:
    static double hann (double p) { return 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * p); }

    double read (double delay, int size) const
    {
        auto pos = write - delay;
        while (pos < 0) pos += size;
        const auto i = (int) pos;
        const auto frac = pos - i;
        const auto a = buffer[(size_t) (i % size)];
        const auto b = buffer[(size_t) ((i + 1) % size)];
        return a + (b - a) * frac;
    }

    std::vector<float> buffer;
    int window = 1764, write = 0;
    double phase = 0.0;
};

class BuildupEngine
{
public:
    static constexpr int maxChannels = 2;
    static constexpr int subBlock = 32;   // 효과 세기는 32샘플마다 다시 정한다

    void prepare (double newSampleRate, int maxBlockSize)
    {
        sampleRate = newSampleRate;
        const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlockSize, (juce::uint32) maxChannels };
        highpass.prepare (spec);
        highpass.setType (juce::dsp::StateVariableTPTFilterType::highpass);
        noiseFilter.prepare ({ sampleRate, (juce::uint32) maxBlockSize, 1 });
        noiseFilter.setType (juce::dsp::StateVariableTPTFilterType::bandpass);
        noiseFilter.setResonance (1.2f);
        for (auto& p : pitch) p.prepare (sampleRate);
        echo.prepare (spec);
        echo.setMaximumDelayInSamples ((int) (sampleRate * 3.0));
        reverb.prepare (spec);
        reverbBuffer.setSize (maxChannels, maxBlockSize);
        amount.reset (sampleRate, 0.05);
        gateGain.reset (sampleRate, 0.003);
        reset();
    }

    void reset()
    {
        highpass.reset();
        noiseFilter.reset();
        for (auto& p : pitch) p.reset();
        echo.reset();
        reverb.reset();
        freeBeats = 0.0;
        amount.setCurrentAndTargetValue (amount.getTargetValue());
        gateGain.setCurrentAndTargetValue (1.0f);
    }

    void setAmount (float a) { amount.setTargetValue (juce::jlimit (0.0f, 1.0f, a)); }
    void setConfig (const Config& c) { config = c; }
    float getAmount() const { return amount.getCurrentValue(); }

    // bpm: 호스트 템포. ppq: 이 블록 첫 샘플의 재생 위치(박). 재생 중이 아니면 음수 → 내부 시계로 게이트를 돌린다
    void process (juce::AudioBuffer<float>& buffer, double bpm, double ppq)
    {
        const auto channels = juce::jmin (buffer.getNumChannels(), maxChannels);
        const auto samples = buffer.getNumSamples();
        if (channels == 0 || samples == 0) return;

        const auto beatsPerSample = juce::jmax (30.0, bpm) / 60.0 / sampleRate;
        const auto startBeats = ppq >= 0.0 ? ppq : freeBeats;

        // 리버브는 원음을 따로 보내 젖은 소리만 받아 더한다
        reverbBuffer.setSize (maxChannels, samples, false, false, true);
        reverbBuffer.clear();

        for (int start = 0; start < samples; start += subBlock)
        {
            const auto n = juce::jmin (subBlock, samples - start);
            const auto a = amount.skip (n);
            const auto s = settingsFor (a, config);
            highpass.setCutoffFrequency (juce::jmin (s.highpassHz, (float) (sampleRate * 0.45)));
            highpass.setResonance (s.highpassQ);
            noiseFilter.setCutoffFrequency (juce::jmin (s.noiseHz, (float) (sampleRate * 0.45)));
            const auto ratio = std::pow (2.0f, s.pitchSemis / 12.0f);
            const auto echoDelay = (float) (0.75 * 60.0 / juce::jmax (30.0, bpm) * sampleRate);   // 점8분음표
            echo.setDelay (juce::jmin (echoDelay, (float) (sampleRate * 2.9)));

            juce::dsp::Reverb::Parameters rp;
            rp.roomSize = s.reverbRoom;
            rp.damping = 0.35f;
            rp.width = 1.0f;
            rp.wetLevel = 1.0f;
            rp.dryLevel = 0.0f;
            reverb.setParameters (rp);

            for (int i = start; i < start + n; ++i)
            {
                // 게이트: 칸의 앞 절반은 켜고 뒤 절반은 depth만큼 줄인다
                const auto beat = startBeats + i * beatsPerSample;
                const auto inStep = std::fmod (beat, s.gateBeats) / s.gateBeats;
                gateGain.setTargetValue (inStep < 0.5 ? 1.0f : 1.0f - s.gateDepth);
                const auto g = gateGain.getNextValue();
                const auto noise = noiseFilter.processSample (0, random.nextFloat() * 2.0f - 1.0f) * s.noiseGain;

                for (int ch = 0; ch < channels; ++ch)
                {
                    const auto dry = buffer.getSample (ch, i);
                    auto x = dry + (highpass.processSample (ch, dry) - dry) * s.highpassMix;
                    if (s.pitchMix > 0.0f)
                        x += pitch[(size_t) ch].process (x, ratio) * s.pitchMix;
                    else
                        pitch[(size_t) ch].process (x, 1.0f);   // 지연선은 계속 채워 둔다
                    x = (x + noise) * g;

                    const auto delayed = echo.popSample (ch);
                    echo.pushSample (ch, x + delayed * s.echoFeedback);
                    reverbBuffer.setSample (ch, i, x);
                    buffer.setSample (ch, i, (x + delayed * s.echoWet) * s.outputGain);
                }
            }

            // 리버브는 서브블록마다 처리해야 그 사이 바뀐 wet 값을 반영할 수 있다
            juce::dsp::AudioBlock<float> block (reverbBuffer);
            auto sub = block.getSubsetChannelBlock (0, (size_t) channels).getSubBlock ((size_t) start, (size_t) n);
            reverb.process (juce::dsp::ProcessContextReplacing<float> (sub));
            for (int ch = 0; ch < channels; ++ch)
                buffer.addFrom (ch, start, reverbBuffer, ch, start, n, s.reverbWet * s.outputGain);
        }

        freeBeats = startBeats + samples * beatsPerSample;
    }

private:
    double sampleRate = 44100.0;
    juce::dsp::StateVariableTPTFilter<float> highpass, noiseFilter;
    std::array<PitchShifter, maxChannels> pitch;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> echo { 192000 };
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> reverbBuffer;
    juce::SmoothedValue<float> amount { 0.0f }, gateGain { 1.0f };
    Config config;
    juce::Random random { 1234 };
    double freeBeats = 0.0;
};

} // namespace skyrise
