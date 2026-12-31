#pragma once

#include "Primitives.h"
#include <atomic>

namespace refvox
{

/** 오디오 스레드가 쓰고 UI가 읽는 미터 값. */
struct Meters
{
    std::atomic<float> inputPeakDb { -100.0f }, inputRmsDb { -100.0f };
    std::atomic<float> outputPeakDb { -100.0f }, outputRmsDb { -100.0f };
    std::atomic<float> repairGr { 0 }, compAGr { 0 }, compBGr { 0 }, deEsserGr { 0 }, limiterGr { 0 };
    std::atomic<float> lufsMomentary { -100.0f }, lufsShortTerm { -100.0f }, lufsIntegrated { -100.0f };
};

/** 피크는 빠르게 오르고 천천히 내려오며, RMS는 300 ms로 평균함. */
class LevelFollower
{
public:
    void reset() noexcept   { peak = power = 0.0f; }

    void process (const float* l, const float* r, int n, double fs) noexcept
    {
        float top = 0.0f, sum = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            top = std::max ({ top, std::abs (l[i]), std::abs (r[i]) });
            sum += 0.5f * (l[i] * l[i] + r[i] * r[i]);
        }
        peak = std::max (top, peak * timeCoeff (0.4, fs / n));
        const float p = sum / (float) n;
        power = p + timeCoeff (0.3, fs / n) * (power - p);
    }

    float peakDb() const noexcept   { return std::max (-100.0f, gainToDb (peak)); }
    float rmsDb() const noexcept    { return std::max (-100.0f, powerToDb (power)); }

private:
    float peak = 0.0f, power = 0.0f;
};

/** ITU-R BS.1770-4 K-가중 라우드니스. 통합값은 0.1 LU 히스토그램으로 게이팅해 메모리가 늘지 않음. */
class LufsMeter
{
public:
    void prepare (double sampleRate) noexcept
    {
        // 규격의 48 kHz 계수를 아날로그 원형으로 환산해 임의의 샘플레이트에 맞춤.
        const double k1 = std::tan (juce::MathConstants<double>::pi * 1681.974450955533 / sampleRate);
        const double q1 = 0.7071752369554196;
        const double vh = std::pow (10.0, 3.999843853973347 / 20.0), vb = std::pow (vh, 0.4996667741545416);
        const double a0 = 1.0 + k1 / q1 + k1 * k1;
        shelf = { (vh + vb * k1 / q1 + k1 * k1) / a0, 2.0 * (k1 * k1 - vh) / a0, (vh - vb * k1 / q1 + k1 * k1) / a0,
                  2.0 * (k1 * k1 - 1.0) / a0, (1.0 - k1 / q1 + k1 * k1) / a0 };

        const double k2 = std::tan (juce::MathConstants<double>::pi * 38.13547087602444 / sampleRate);
        const double q2 = 0.5003270373238773;
        const double b0 = 1.0 + k2 / q2 + k2 * k2;
        highPass = { 1.0, -2.0, 1.0, 2.0 * (k2 * k2 - 1.0) / b0, (1.0 - k2 / q2 + k2 * k2) / b0 };

        stepLength = juce::roundToInt (sampleRate * 0.1);
        reset();
    }

    void reset() noexcept
    {
        states = {};
        steps.fill (0.0);
        histogram.fill (0);
        stepSum = 0.0;
        stepCount = stepIndex = 0;
        stepsSeen = 0;
        momentary = shortTerm = integrated = -100.0f;
    }

    void process (const float* l, const float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const double a = highPass.tick (shelf.tick (l[i], states[0]), states[1]);
            const double b = highPass.tick (shelf.tick (r[i], states[2]), states[3]);
            stepSum += a * a + b * b;

            if (++stepCount == stepLength)
                finishStep();
        }
    }

    float momentary = -100.0f, shortTerm = -100.0f, integrated = -100.0f;

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double tick (double x, std::array<double, 2>& z) const noexcept
        {
            const double y = b0 * x + z[0];
            z[0] = b1 * x - a1 * y + z[1];
            z[1] = b2 * x - a2 * y;
            return y;
        }
    };

    static constexpr int numBins = 800;   // -70 .. +10 LUFS

    static float toLufs (double power) noexcept   { return (float) (-0.691 + 10.0 * std::log10 (std::max (power, 1.0e-10))); }
    static double binPower (int bin) noexcept     { return std::pow (10.0, (-70.0 + (bin + 0.5) * 0.1 + 0.691) / 10.0); }

    double average (int count) const noexcept
    {
        double sum = 0.0;
        for (int i = 0; i < count; ++i)
            sum += steps[(size_t) ((stepIndex - i + 30) % 30)];
        return sum / count;
    }

    void finishStep() noexcept
    {
        stepIndex = (stepIndex + 1) % 30;
        steps[(size_t) stepIndex] = stepSum / stepLength;
        stepSum = 0.0;
        stepCount = 0;
        stepsSeen = std::min (stepsSeen + 1, 30);
        if (stepsSeen < 4)
            return;

        momentary = toLufs (average (4));
        shortTerm = toLufs (average (stepsSeen));

        if (momentary > -70.0f)
            ++histogram[(size_t) juce::jlimit (0, numBins - 1, (int) ((momentary + 70.0f) * 10.0f))];

        const auto gated = [&] (int firstBin)
        {
            double sum = 0.0, count = 0.0;
            for (int b = firstBin; b < numBins; ++b)
            {
                sum += binPower (b) * histogram[(size_t) b];
                count += histogram[(size_t) b];
            }
            return count > 0.0 ? sum / count : 0.0;
        };

        if (const double ungated = gated (0); ungated > 0.0)
            integrated = toLufs (gated (juce::jlimit (0, numBins - 1, (int) ((toLufs (ungated) - 10.0f + 70.0f) * 10.0f))));
    }

    Biquad shelf, highPass;
    std::array<std::array<double, 2>, 4> states {};
    std::array<double, 30> steps {};
    std::array<juce::uint32, numBins> histogram {};
    double stepSum = 0.0;
    int stepLength = 4800, stepCount = 0, stepIndex = 0, stepsSeen = 0;
};

//==============================================================================
/** 룩어헤드 리미터. 창 안의 최소 게인을 이동 평균하므로 샘플 피크가 실링을 넘지 않음. */
class Limiter
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        length = std::max (8, juce::roundToInt (0.0015 * fs));
        for (auto& d : delay)
            d.allocate (length);
        minima.assign ((size_t) length + 1, {});
        box.assign ((size_t) length, 1.0f);
        reset();
    }

    void reset() noexcept
    {
        for (auto& d : delay)
            d.clear();
        std::fill (box.begin(), box.end(), 1.0f);
        boxSum = length;
        boxIndex = head = count = 0;
        time = 0;
        envelope = 1.0f;
        reductionDb = 0.0f;
    }

    int latency() const noexcept   { return length - 1; }

    void process (float* l, float* r, int n, float ceilingStart, float ceilingStep, float releaseSeconds, bool enabled) noexcept
    {
        const float release = 1.0f - timeCoeff (releaseSeconds, fs);
        float lowest = 1.0f, ceiling = ceilingStart;

        for (int i = 0; i < n; ++i)
        {
            ceiling += ceilingStep;
            const float peak = std::max (std::abs (l[i]), std::abs (r[i]));
            // 이동 평균의 반올림 오차로 실링을 넘지 않게 목표를 아주 조금 낮춤.
            const float needed = enabled && peak > ceiling ? ceiling * 0.9999f / peak : 1.0f;

            // 단조 큐로 최근 length 샘플의 최솟값을 상수 시간에 구함.
            const int capacity = (int) minima.size();
            while (count > 0 && minima[(size_t) ((head + count - 1) % capacity)].value >= needed)
                --count;
            minima[(size_t) ((head + count) % capacity)] = { needed, time };
            ++count;
            if (time - minima[(size_t) head].time >= length)
            {
                head = (head + 1) % capacity;
                --count;
            }
            ++time;

            const float held = minima[(size_t) head].value;
            envelope = std::min (held, envelope + release * (held - envelope));

            boxSum += (double) envelope - (double) box[(size_t) boxIndex];
            box[(size_t) boxIndex] = envelope;
            boxIndex = (boxIndex + 1) % length;

            const float g = (float) (boxSum / length);
            lowest = std::min (lowest, g);

            delay[0].push (l[i]);
            delay[1].push (r[i]);
            l[i] = delay[0].read (length - 1) * g;
            r[i] = delay[1].read (length - 1) * g;
        }
        reductionDb = gainToDb (lowest);
    }

    float reductionDb = 0.0f;

private:
    struct Entry { float value = 1.0f; juce::int64 time = 0; };

    double fs = 48000.0, boxSum = 0.0;
    int length = 72, boxIndex = 0, head = 0, count = 0;
    juce::int64 time = 0;
    float envelope = 1.0f;
    std::array<DelayBuffer, 2> delay;
    std::vector<Entry> minima;
    std::vector<float> box;
};

} // namespace refvox
