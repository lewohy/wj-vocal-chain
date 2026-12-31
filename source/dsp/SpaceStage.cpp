#include "Stages.h"

namespace refvox
{

namespace
{
    constexpr float lineMs[3][8] = {
        { 23.1f, 27.7f, 31.3f, 35.9f, 40.7f, 45.1f, 50.3f, 55.7f },   // Plate
        { 47.3f, 54.1f, 61.7f, 68.9f, 76.3f, 83.9f, 91.1f, 98.7f },   // Hall
        { 11.3f, 13.9f, 16.7f, 19.1f, 22.3f, 25.7f, 28.1f, 31.9f } }; // Room
    constexpr float diffuserMs[4] = { 4.77f, 3.59f, 12.73f, 9.31f };
    constexpr float maxModulation = 12.0f;

    /** 에너지를 보존하는 8x8 하다마드 변환. */
    void hadamard (std::array<float, 8>& v) noexcept
    {
        for (size_t step = 1; step < 8; step *= 2)
            for (size_t i = 0; i < 8; i += 2 * step)
                for (size_t j = i; j < i + step; ++j)
                {
                    const float a = v[j], b = v[j + step];
                    v[j] = a + b;
                    v[j + step] = a - b;
                }
        for (auto& x : v)
            x *= 0.35355339f;
    }

    /** 50%까지는 드라이를 유지하고 그 뒤로 드라이를 줄이는 믹스 곡선. */
    void mixGains (float percent, float& dry, float& wet) noexcept
    {
        const float m = percent * 0.01f;
        wet = std::min (1.0f, 2.0f * m);
        dry = std::min (1.0f, 2.0f - 2.0f * m);
    }
}

//==============================================================================
void Reverb::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto& d : preDelay)
        d.allocate ((int) (0.21 * fs));
    for (auto& channel : diffusers)
        for (auto& d : channel)
            d.allocate ((int) (0.016 * fs));
    for (auto& line : lines)
        line.allocate ((int) (0.1 * fs + 2.0 * maxModulation * fs / 48000.0) + 8);
    for (auto& s : shimmer)
        s.prepare (fs, 0.09, 0.0);
    lowCutCoeffs = SvfCoeffs::make (FilterType::HighPass, fs, 160.0, 0.7071);
    setType (Plate);
    reset();
}

void Reverb::reset() noexcept
{
    for (auto& d : preDelay)  d.clear();
    for (auto& channel : diffusers)
        for (auto& d : channel)
            d.clear();
    for (auto& d : lines)     d.clear();
    for (auto& d : damping)   d.reset();
    for (auto& s : shimmer)   s.reset();
    for (auto& f : lowCut)    f.reset();
    preDelaySamples.snap (1.0f);
    lfoPhase = 0.0;
}

void Reverb::setType (int type) noexcept
{
    for (size_t i = 0; i < numLines; ++i)
        lengths[i] = std::round (lineMs[juce::jlimit (0, 2, type)][i] * 0.001f * (float) fs) + (float) (i % 2);
}

void Reverb::process (const float* inL, const float* inR, float* wetL, float* wetR, int n, const ParamBank& p) noexcept
{
    const float decay = p[P::rv_decay];
    std::array<float, numLines> gains;
    for (size_t i = 0; i < numLines; ++i)
    {
        gains[i] = std::pow (10.0f, -3.0f * lengths[i] / (decay * (float) fs));
        damping[i].setCutoff (p[P::rv_damp], fs);
    }

    const float diffusion = 0.72f * p[P::rv_diff] * 0.01f;
    const float shimmerAmount = p[P::rv_shim] * 0.01f;
    const float rateScale = (float) (fs / 48000.0);
    const float depth = 0.5f * maxModulation * rateScale;
    preDelaySamples.begin (std::max (1.0f, p[P::rv_pre] * 0.001f * (float) fs), n);

    // 짧은 감쇠에서는 에너지가 덜 쌓이므로 웨트 레벨이 감쇠 시간에 크게 좌우되지 않게 보정함.
    const float level = 0.7f * std::sqrt (1.0f - gains[3] * gains[3]) + 0.06f;

    const double lfoIncrement = 0.6 / fs;
    std::array<float, numLines> modulation;
    for (size_t i = 0; i < numLines; ++i)
        modulation[i] = depth * (1.0f + std::sin (2.0f * pi * ((float) lfoPhase + (float) i / 8.0f)));
    lfoPhase += lfoIncrement * n;
    lfoPhase -= std::floor (lfoPhase);
    std::array<float, numLines> modulationStep;
    for (size_t i = 0; i < numLines; ++i)
    {
        const float next = depth * (1.0f + std::sin (2.0f * pi * ((float) lfoPhase + (float) i / 8.0f)));
        modulationStep[i] = (next - modulation[i]) / (float) n;
    }

    for (int s = 0; s < n; ++s)
    {
        const float d = preDelaySamples.next();
        const float inputs[] = { inL[s], inR[s] };
        float diffused[2];

        for (size_t ch = 0; ch < 2; ++ch)
        {
            preDelay[ch].push (lowCut[ch].process (inputs[ch], lowCutCoeffs));
            float x = preDelay[ch].read (d);
            for (size_t k = 0; k < numDiffusers; ++k)
            {
                const int length = (int) (diffuserMs[k] * (ch == 0 ? 1.0f : 1.07f) * 0.001f * (float) fs);
                const float delayed = diffusers[ch][k].read (length - 1);
                const float v = x - diffusion * delayed;
                diffusers[ch][k].push (v);
                x = delayed + diffusion * v;
            }
            diffused[ch] = x;
        }

        std::array<float, numLines> v;
        for (size_t i = 0; i < numLines; ++i)
        {
            v[i] = gains[i] * damping[i].process (lines[i].read (lengths[i] - 1.0f + modulation[i]));
            modulation[i] += modulationStep[i];
        }

        // 피드백 신호 일부를 한 옥타브 위로 바꿔치기함. 더하지 않고 섞으므로 루프 게인이 1을 넘지 않음.
        const float up0 = shimmer[0].process (v[0], 2.0f, 0.0f);
        const float up1 = shimmer[1].process (v[1], 2.0f, 0.0f);
        v[0] += shimmerAmount * (up0 - v[0]);
        v[1] += shimmerAmount * (up1 - v[1]);

        wetL[s] = level * (v[0] - v[2] + v[4] - v[6]);
        wetR[s] = level * (v[1] - v[3] + v[5] - v[7]);

        hadamard (v);
        for (size_t i = 0; i < numLines; ++i)
            lines[i].push (v[i] + 0.5f * diffused[i % 2]);
    }
}

//==============================================================================
void SpaceStage::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto& e : echo)
        e.allocate ((int) (maxDelaySeconds * fs) + 8);
    reverb.prepare (fs);
    reset();
}

void SpaceStage::reset() noexcept
{
    for (auto& e : echo)
        e.clear();
    for (auto* f : { &echoHighPass, &echoLowPass })
        for (auto& c : *f)
            c.reset();
    reverb.reset();
    for (auto* r : { &feedback, &echoWet, &reverbWet })
        r->snap (0.0f);
    echoDry.snap (1.0f);
    reverbDry.snap (1.0f);
    delayPrimed = false;
}

void SpaceStage::configure (const ParamBank& p) noexcept
{
    reverb.setType (p.choice (P::rv_type));
    reverb.reset();
}

double SpaceStage::delaySeconds (const ParamBank& p, double bpm) noexcept
{
    if (! p.on (P::dl_sync))
        return p[P::dl_time] * 0.001;

    constexpr double beats[] = { 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 1.5, 2.0 };
    return std::min (maxDelaySeconds, beats[juce::jlimit (0, 6, p.choice (P::dl_div))] * 60.0 / juce::jlimit (20.0, 999.0, bpm));
}

void SpaceStage::process (float* l, float* r, int n, const ProcessInfo& info) noexcept
{
    const auto& p = info.params;

    const float targetDelay = (float) (delaySeconds (p, info.bpm) * fs);
    if (! delayPrimed)
    {
        smoothedDelay = targetDelay;
        delaySamples.snap (targetDelay);
        delayPrimed = true;
    }
    smoothedDelay = targetDelay + timeCoeff (0.12, fs / n) * (smoothedDelay - targetDelay);
    delaySamples.begin (smoothedDelay, n);
    feedback.begin (p[P::dl_fb] * 0.01f, n);

    float dry, wet;
    mixGains (p[P::dl_mix], dry, wet);
    echoDry.begin (dry, n);
    echoWet.begin (wet, n);

    const bool pingPong = p.on (P::dl_pp);
    const auto hp = SvfCoeffs::make (FilterType::HighPass, fs, p[P::dl_hp], 0.6);
    const auto lp = SvfCoeffs::make (FilterType::LowPass, fs, p[P::dl_lp], 0.6);

    for (int i = 0; i < n; ++i)
    {
        const float d = delaySamples.next(), fb = feedback.next();
        const float outL = echo[0].read (d), outR = echo[1].read (d);

        float inL, inR;
        if (pingPong)
        {
            inL = 0.5f * (l[i] + r[i]) + fb * outR;
            inR = outL;
        }
        else
        {
            inL = l[i] + fb * outL;
            inR = r[i] + fb * outR;
        }
        echo[0].push (echoLowPass[0].process (echoHighPass[0].process (inL, hp), lp));
        echo[1].push (echoLowPass[1].process (echoHighPass[1].process (inR, hp), lp));

        const float dg = echoDry.next(), wg = echoWet.next();
        l[i] = dg * l[i] + wg * outL;
        r[i] = dg * r[i] + wg * outR;
    }

    float wetL[maxChunk], wetR[maxChunk];
    reverb.process (l, r, wetL, wetR, n, p);

    mixGains (p[P::rv_mix], dry, wet);
    reverbDry.begin (dry, n);
    reverbWet.begin (wet, n);
    for (int i = 0; i < n; ++i)
    {
        const float dg = reverbDry.next(), wg = reverbWet.next();
        l[i] = dg * l[i] + wg * wetL[i];
        r[i] = dg * r[i] + wg * wetR[i];
    }
}

} // namespace refvox
