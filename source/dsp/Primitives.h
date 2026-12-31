#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace refvox
{

/** 체인이 한 번에 처리하는 최대 샘플 수. 파라미터와 필터 계수는 이 간격으로 갱신됨. */
constexpr int maxChunk = 64;
constexpr float pi = juce::MathConstants<float>::pi;

inline float dbToGain (float db) noexcept     { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept      { return 20.0f * std::log10 (std::max (g, 1.0e-6f)); }
inline float powerToDb (float p) noexcept     { return 10.0f * std::log10 (std::max (p, 1.0e-12f)); }

/** 시정수(초)에 대한 1차 스무딩 계수. */
inline float timeCoeff (double seconds, double rate) noexcept
{
    return seconds <= 0.0 ? 0.0f : (float) std::exp (-1.0 / (seconds * rate));
}

//==============================================================================
/** 청크 경계 사이를 샘플 단위로 잇는 선형 램프. */
struct Ramp
{
    void snap (float v) noexcept   { current = v; }

    /** 청크 시작에서 호출하면 n 샘플 동안 target까지 가는 증분을 정함. */
    void begin (float target, int n) noexcept
    {
        step = (target - current) / (float) n;
    }

    float next() noexcept   { return current += step; }

    float current = 0.0f, step = 0.0f;
};

//==============================================================================
enum class FilterType { LowPass, HighPass, BandPass, Bell, LowShelf, HighShelf };

/** TPT 상태변수 필터 계수(Andrew Simper, Cytomic). 계수를 매 청크 바꿔도 안정적이라 모듈레이션에 씀. */
struct SvfCoeffs
{
    float a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0;
    double g = 0, k = 1;

    static SvfCoeffs make (FilterType type, double fs, double freq, double q, double gainDb = 0.0) noexcept
    {
        SvfCoeffs c;
        const double f = juce::jlimit (5.0, fs * 0.49, freq);
        const double A = std::pow (10.0, gainDb / 40.0);
        double g = std::tan (juce::MathConstants<double>::pi * f / fs);
        double k = 1.0 / q, m0 = 0, m1 = 0, m2 = 0;

        switch (type)
        {
            case FilterType::LowPass:   m2 = 1; break;
            case FilterType::HighPass:  m0 = 1; m1 = -k; m2 = -1; break;
            case FilterType::BandPass:  m1 = k; break;
            case FilterType::Bell:      k = 1.0 / (q * A); m0 = 1; m1 = k * (A * A - 1.0); break;
            case FilterType::LowShelf:  g /= std::sqrt (A); m0 = 1; m1 = k * (A - 1.0); m2 = A * A - 1.0; break;
            case FilterType::HighShelf: g *= std::sqrt (A); m0 = A * A; m1 = k * (1.0 - A) * A; m2 = 1.0 - A * A; break;
        }

        const double a1 = 1.0 / (1.0 + g * (g + k));
        c.a1 = (float) a1;
        c.a2 = (float) (g * a1);
        c.a3 = (float) (g * g * a1);
        c.m0 = (float) m0;  c.m1 = (float) m1;  c.m2 = (float) m2;
        c.g = g;  c.k = k;
        return c;
    }

    /** 이 디지털 필터의 실제 진폭 응답. 선형 위상 커널과 UI 곡선이 이 값을 씀. */
    double magnitude (double freq, double fs) const noexcept
    {
        const double w = std::tan (juce::MathConstants<double>::pi * std::min (freq, fs * 0.4999) / fs) / g;
        const std::complex<double> s { 0.0, w };
        return std::abs ((double) m0 + ((double) m1 * s + (double) m2) / (s * s + k * s + 1.0));
    }
};

struct Svf
{
    void reset() noexcept   { ic1 = ic2 = 0.0f; }

    float process (float x, const SvfCoeffs& c) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = c.a1 * ic1 + c.a2 * v3;
        const float v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }

    float ic1 = 0.0f, ic2 = 0.0f;
};

using StereoSvf = std::array<Svf, 2>;

/** 1차 로우패스. y += c(x - y) */
struct OnePole
{
    void setCutoff (double freq, double fs) noexcept
    {
        c = 1.0f - (float) std::exp (-juce::MathConstants<double>::twoPi * std::min (freq, fs * 0.49) / fs);
    }
    float process (float x) noexcept   { return z += c * (x - z); }
    void reset() noexcept              { z = 0.0f; }

    float c = 1.0f, z = 0.0f;
};

//==============================================================================
/** 2의 거듭제곱 크기 원형 버퍼. 크기는 prepare에서만 정함. */
class DelayBuffer
{
public:
    void allocate (int minSamples)
    {
        data.assign ((size_t) juce::nextPowerOfTwo (std::max (8, minSamples + 4)), 0.0f);
        mask = (int) data.size() - 1;
        write = 0;
    }

    void clear() noexcept   { std::fill (data.begin(), data.end(), 0.0f); }

    void push (float x) noexcept
    {
        write = (write + 1) & mask;
        data[(size_t) write] = x;
    }

    /** 마지막으로 push한 샘플이 지연 0임. */
    float read (int delay) const noexcept   { return data[(size_t) ((write - delay) & mask)]; }

    /** 3차 Hermite 보간. 지연은 1 이상이어야 함. */
    float read (float delay) const noexcept
    {
        delay = juce::jlimit (1.0f, (float) (mask - 3), delay);
        const int i = (int) delay;
        const float t = delay - (float) i;
        const float ym = read (i - 1), y0 = read (i), y1 = read (i + 1), y2 = read (i + 2);
        const float c1 = 0.5f * (y1 - ym);
        const float c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }

private:
    std::vector<float> data;
    int mask = 0, write = 0;
};

//==============================================================================
/** 두 탭을 교차 페이드하는 딜레이 기반 피치 시프터. 탭 게인의 합이 항상 1이라 피드백 안에서도 발산하지 않음. */
class GranularShifter
{
public:
    void prepare (double fs, double windowSeconds, double maxBaseSeconds)
    {
        window = (float) (windowSeconds * fs);
        buffer.allocate ((int) ((windowSeconds + maxBaseSeconds) * fs) + 8);
        reset();
    }

    void reset() noexcept   { buffer.clear(); phase = 0.0f; }

    float process (float x, float ratio, float baseDelay) noexcept
    {
        buffer.push (x);
        phase += (1.0f - ratio) / window;
        phase -= std::floor (phase);

        const float other = phase >= 0.5f ? phase - 0.5f : phase + 0.5f;
        const float g = 1.0f - std::abs (2.0f * phase - 1.0f);
        return g * buffer.read (baseDelay + 1.0f + phase * window)
             + (1.0f - g) * buffer.read (baseDelay + 1.0f + other * window);
    }

private:
    DelayBuffer buffer;
    float window = 1.0f, phase = 0.0f;
};

//==============================================================================
/** 피드포워드 컴프레서 게인 계산과 dB 영역 스무딩. 두 컴프 스테이지가 같이 씀. */
class CompressorCore
{
public:
    void set (float thresholdDb, float ratio, float kneeDb) noexcept
    {
        threshold = thresholdDb;
        slope = 1.0f / std::max (1.0f, ratio) - 1.0f;
        knee = kneeDb;
    }

    /** slowShare가 0보다 크면 릴리스가 빠른 성분과 느린 성분의 합이 되어 프로그램 의존적으로 풀림. */
    void setTimes (double attack, double release, float slowShareToUse, double slowRelease, double rate) noexcept
    {
        attackCoeff = timeCoeff (attack, rate);
        releaseCoeff = timeCoeff (release, rate);
        slowAttackCoeff = timeCoeff (std::max (attack, 0.05), rate);
        slowReleaseCoeff = timeCoeff (slowRelease, rate);
        slowShare = slowShareToUse;
    }

    void reset() noexcept   { fast = slow = 0.0f; }

    /** 정적 곡선. 반환 값은 0 이하의 게인(dB). */
    float curve (float levelDb) const noexcept
    {
        const float over = levelDb - threshold;
        if (2.0f * over <= -knee)
            return 0.0f;
        if (2.0f * over < knee)
            return slope * juce::square (over + 0.5f * knee) / (2.0f * knee);
        return slope * over;
    }

    float tick (float levelDb) noexcept
    {
        const float target = curve (levelDb);
        fast = target + (target < fast ? attackCoeff : releaseCoeff) * (fast - target);
        if (slowShare <= 0.0f)
            return fast;
        slow = target + (target < slow ? slowAttackCoeff : slowReleaseCoeff) * (slow - target);
        return (1.0f - slowShare) * fast + slowShare * slow;
    }

private:
    float threshold = 0, slope = 0, knee = 6, slowShare = 0;
    float attackCoeff = 0, releaseCoeff = 0, slowAttackCoeff = 0, slowReleaseCoeff = 0;
    float fast = 0, slow = 0;
};

//==============================================================================
/** 1x, 2x, 4x 오버샘플러를 미리 만들어 두고 실시간으로 골라 씀. 지연은 정수 샘플임. */
class OversamplerBank
{
public:
    void prepare()
    {
        for (size_t i = 0; i < banks.size(); ++i)
        {
            banks[i] = std::make_unique<juce::dsp::Oversampling<float>> (
                (size_t) 2, i + 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
            banks[i]->initProcessing ((size_t) maxChunk);
            latencies[i] = juce::roundToInt (banks[i]->getLatencyInSamples());
        }
    }

    void reset() noexcept
    {
        for (auto& b : banks)
            if (b != nullptr)
                b->reset();
    }

    void select (int choice) noexcept    { active = choice; }
    int factor() const noexcept          { return 1 << active; }
    int latency (int choice) const noexcept   { return choice == 0 ? 0 : latencies[(size_t) choice - 1]; }

    /** fn(left, right, numOversampledSamples)를 오버샘플 영역에서 실행함. */
    template <typename Fn>
    void process (float* l, float* r, int n, Fn&& fn) noexcept
    {
        if (active == 0)
        {
            fn (l, r, n);
            return;
        }

        float* channels[] = { l, r };
        juce::dsp::AudioBlock<float> block (channels, 2, (size_t) n);
        auto& os = *banks[(size_t) active - 1];
        auto up = os.processSamplesUp (block);
        fn (up.getChannelPointer (0), up.getChannelPointer (1), (int) up.getNumSamples());
        os.processSamplesDown (block);
    }

private:
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 2> banks;
    std::array<int, 2> latencies {};
    int active = 0;
};

} // namespace refvox
