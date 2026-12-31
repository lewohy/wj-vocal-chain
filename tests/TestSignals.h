#pragma once

#include "PluginProcessor.h"
#include <numeric>

namespace refvox::test
{

/** 이 범위 안에서 일어난 힙 할당 횟수를 셈. malloc까지 보는 것은 glibc에서만 가능하고, 다른 곳에서는 operator new만 봄. */
struct AllocationCounter
{
    AllocationCounter();
    ~AllocationCounter();
    int count() const;
};

inline double rmsDb (const std::vector<float>& x, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to; ++i)
        sum += (double) x[i] * x[i];
    return 10.0 * std::log10 (sum / (double) (to - from) + 1.0e-20);
}

inline std::vector<float> sine (double fs, double seconds, double frequency, double amplitude)
{
    std::vector<float> x ((size_t) (fs * seconds));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = (float) (amplitude * std::sin (juce::MathConstants<double>::twoPi * frequency * (double) i / fs));
    return x;
}

/** 프레이즈, 음절, 비브라토, 모음 포먼트, 치찰음을 흉내 낸 드라이 보컬. 같은 seed면 항상 같은 신호임. */
inline std::vector<float> syntheticVocal (double fs, double seconds, juce::int64 seed = 1, double sibilance = 1.0)
{
    juce::Random random (seed);
    std::vector<float> x ((size_t) (fs * seconds), 0.0f);
    constexpr double formants[4][3] = { { 730, 1090, 2440 }, { 390, 1990, 2550 }, { 300, 870, 2240 }, { 570, 840, 2410 } };

    double t = 0.3, phase = 0.0;
    while (t < seconds - 0.5)
    {
        const int syllables = 4 + random.nextInt (4);
        for (int s = 0; s < syllables && t < seconds - 0.5; ++s)
        {
            const double length = 0.14 + 0.2 * random.nextDouble(), pitch = 150.0 + 130.0 * random.nextDouble();
            const double level = 0.32 * std::pow (10.0, -12.0 * random.nextDouble() / 20.0);
            const auto& vowel = formants[random.nextInt (4)];
            std::array<Svf, 3> filters;
            std::array<SvfCoeffs, 3> coeffs;
            for (size_t k = 0; k < 3; ++k)
                coeffs[k] = SvfCoeffs::make (FilterType::BandPass, fs, vowel[k], 7.0);

            if (random.nextFloat() < 0.35f)
            {
                Svf hiss;
                const auto c = SvfCoeffs::make (FilterType::BandPass, fs, 6500.0, 1.2);
                const auto count = (size_t) (0.09 * fs), start = (size_t) (t * fs);
                for (size_t i = 0; i < count && start + i < x.size(); ++i)
                {
                    const double shape = std::sin (juce::MathConstants<double>::pi * (double) i / (double) count);
                    x[start + i] += (float) (0.35 * sibilance * shape) * hiss.process (2.0f * random.nextFloat() - 1.0f, c);
                }
                t += 0.08;
            }

            const auto count = (size_t) (length * fs), start = (size_t) (t * fs), tail = (size_t) (0.04 * fs);
            for (size_t i = 0; i < count + tail && start + i < x.size(); ++i)
            {
                const double time = (double) i / fs;
                phase += pitch * (1.0 + 0.012 * std::sin (juce::MathConstants<double>::twoPi * 5.5 * time)) / fs;
                phase -= std::floor (phase);
                const double attack = std::min (1.0, time / 0.015);
                const double release = i < count ? 1.0 : 1.0 - (double) (i - count) / (double) tail;
                const auto source = (float) (level * attack * release * (1.0 - 2.0 * phase) + 0.004 * (random.nextDouble() - 0.5));
                float y = 0.25f * source;
                for (size_t k = 0; k < 3; ++k)
                    y += (k == 0 ? 1.5f : (k == 1 ? 0.9f : 0.5f)) * filters[k].process (source, coeffs[k]);
                x[start + i] += y;
            }
            t += length + 0.02 + 0.06 * random.nextDouble();
        }
        t += 1.3;   // 잔향이 드러나는 프레이즈 사이의 쉼
    }
    return x;
}

inline void set (RefVoxProcessor& p, P id, float value)   { p.setParamValue (id, value); }

/** 모든 모듈을 끄고 색이 입혀지지 않는 상태로 만듦. */
inline void makeNeutral (RefVoxProcessor& p)
{
    for (int i = 0; i < numStages; ++i)
        set (p, stageSwitch (static_cast<StageId> (i)), 0.0f);
    set (p, P::in_dc, 0.0f);
    set (p, P::lim_on, 0.0f);
}

/** 스테레오로 처리하고 왼쪽과 오른쪽을 돌려줌. */
inline std::array<std::vector<float>, 2> render (RefVoxProcessor& p, const std::vector<float>& input, int block = 512)
{
    std::array<std::vector<float>, 2> out { input, input };
    juce::MidiBuffer midi;
    for (size_t i = 0; i < input.size(); i += (size_t) block)
    {
        float* channels[] = { out[0].data() + i, out[1].data() + i };
        juce::AudioBuffer<float> buffer (channels, 2, (int) std::min ((size_t) block, input.size() - i));
        p.processBlock (buffer, midi);
    }
    return out;
}

inline DecodedAudio toAudio (const std::vector<float>& l, const std::vector<float>& r, double fs)
{
    DecodedAudio a;
    a.sampleRate = fs;
    a.buffer.setSize (2, (int) l.size());
    a.buffer.copyFrom (0, 0, l.data(), (int) l.size());
    a.buffer.copyFrom (1, 0, r.data(), (int) r.size());
    return a;
}

} // namespace refvox::test
