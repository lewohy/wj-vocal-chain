#include "ReferenceAnalyzer.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <complex>
#include <numeric>

namespace refvox
{

namespace
{
    double toDb (double power)   { return 10.0 * std::log10 (std::max (power, 1.0e-20)); }

    double percentile (std::vector<double> values, double fraction)
    {
        if (values.empty())
            return 0.0;
        const auto i = (std::ptrdiff_t) std::lround (fraction * (double) (values.size() - 1));
        std::nth_element (values.begin(), values.begin() + i, values.end());
        return values[(size_t) i];
    }

    double median (std::vector<double> values)   { return percentile (std::move (values), 0.5); }

    /** 최소제곱 직선. y = slope * x + intercept */
    std::pair<double, double> fitLine (const std::vector<double>& x, const std::vector<double>& y)
    {
        const double n = (double) x.size();
        const double mx = std::accumulate (x.begin(), x.end(), 0.0) / n;
        const double my = std::accumulate (y.begin(), y.end(), 0.0) / n;
        double sxy = 0.0, sxx = 0.0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            sxy += (x[i] - mx) * (y[i] - my);
            sxx += (x[i] - mx) * (x[i] - mx);
        }
        const double slope = sxx > 0.0 ? sxy / sxx : 0.0;
        return { slope, my - slope * mx };
    }

    /** 창 길이 step초마다의 평균 파워(dB). */
    std::vector<double> envelopeDb (const std::vector<float>& x, double fs, double step)
    {
        const auto length = (size_t) std::max (1.0, std::round (fs * step));
        std::vector<double> env;
        env.reserve (x.size() / length + 1);
        for (size_t i = 0; i + length <= x.size(); i += length)
        {
            double sum = 0.0;
            for (size_t j = i; j < i + length; ++j)
                sum += (double) x[j] * x[j];
            env.push_back (toDb (sum / (double) length));
        }
        return env;
    }

    std::vector<float> bandPass (const std::vector<float>& x, double fs, float low, float high)
    {
        using Coeffs = juce::dsp::IIR::Coefficients<float>;
        juce::dsp::IIR::Filter<float> hp1 (Coeffs::makeHighPass (fs, low)), hp2 (Coeffs::makeHighPass (fs, low));
        const float top = std::min (high, (float) fs * 0.45f);
        juce::dsp::IIR::Filter<float> lp1 (Coeffs::makeLowPass (fs, top)), lp2 (Coeffs::makeLowPass (fs, top));
        std::vector<float> y (x.size());
        for (size_t i = 0; i < x.size(); ++i)
            y[i] = lp2.processSample (lp1.processSample (hp2.processSample (hp1.processSample (x[i]))));
        return y;
    }

    //==============================================================================
    void analyseSpectrum (const std::vector<float>& x, double fs, ReferenceProfile& p, const CancelCheck& cancelled)
    {
        const int order = fs > 60000.0 ? 13 : 12;
        const int size = 1 << order, hop = size / 2, bins = size / 2 + 1;
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> window ((size_t) size, juce::dsp::WindowingFunction<float>::hann, false);

        const auto bin = [&] (double f) { return juce::jlimit (1, bins - 1, juce::roundToInt (f * size / fs)); };
        const int low = bin (100.0), sibLow = bin (4000.0), sibHigh = bin (10000.0), top = bin (16000.0);

        std::vector<std::vector<float>> frames;
        std::vector<double> levels;
        std::vector<float> data ((size_t) (2 * size));
        for (size_t start = 0; start + (size_t) size <= x.size(); start += (size_t) hop)
        {
            if (cancelled())
                return;
            std::copy_n (x.begin() + (std::ptrdiff_t) start, size, data.begin());
            std::fill (data.begin() + size, data.end(), 0.0f);
            window.multiplyWithWindowingTable (data.data(), (size_t) size);
            fft.performFrequencyOnlyForwardTransform (data.data(), true);

            std::vector<float> power ((size_t) bins);
            double total = 0.0;
            for (int k = 0; k < bins; ++k)
            {
                power[(size_t) k] = data[(size_t) k] * data[(size_t) k];
                if (k >= low && k <= top)
                    total += power[(size_t) k];
            }
            frames.push_back (std::move (power));
            levels.push_back (toDb (total));
        }
        if (frames.empty())
            return;

        // 프레이즈 사이의 무음과 잔향 꼬리는 평균에서 뺌.
        const double gate = percentile (levels, 0.95) - 25.0;
        std::vector<double> average ((size_t) bins, 0.0), ratios;
        int used = 0;
        for (size_t f = 0; f < frames.size(); ++f)
        {
            if (levels[f] < gate)
                continue;
            ++used;
            double sib = 0.0;
            for (int k = 0; k < bins; ++k)
            {
                average[(size_t) k] += frames[f][(size_t) k];
                if (k >= sibLow && k <= sibHigh)
                    sib += frames[f][(size_t) k];
            }
            ratios.push_back (toDb (sib) - levels[f]);
        }

        double reference = 0.0, sibilant = 0.0, total = 0.0;
        int referenceBands = 0;
        std::array<double, numLtasBands> band {};
        for (int b = 0; b < numLtasBands; ++b)
        {
            const double f = ltasFrequency (b), edge = std::pow (2.0, 1.0 / 6.0);
            // 저역 밴드는 빈 하나보다 좁을 수 있어 밴드폭에 걸친 비율로 적분함.
            const double from = f / edge * size / fs, to = std::min (f * edge * size / fs, (double) bins - 1.0);
            double sum = 0.0;
            for (int k = (int) std::floor (from + 0.5); k <= (int) std::floor (to + 0.5) && k < bins; ++k)
                sum += average[(size_t) k] * std::max (0.0, std::min (to, k + 0.5) - std::max (from, k - 0.5));
            band[(size_t) b] = sum / used;
            if (f >= 100.0 && f <= 10100.0)
            {
                reference += band[(size_t) b];
                ++referenceBands;
            }
        }
        for (int k = low; k <= top; ++k)
        {
            total += average[(size_t) k];
            if (k >= sibLow && k <= sibHigh)
                sibilant += average[(size_t) k];
        }

        std::vector<double> octaves, dbs;
        for (int b = 0; b < numLtasBands; ++b)
        {
            const double db = juce::jlimit (-90.0, 40.0, toDb (band[(size_t) b]) - toDb (reference / referenceBands));
            p.tone.ltasDb[(size_t) b] = db;
            if (const double f = ltasFrequency (b); f >= 200.0 && f <= 10100.0)
            {
                octaves.push_back (std::log2 (f));
                dbs.push_back (db);
            }
        }
        p.tone.tiltDbPerOctave = juce::jlimit (-30.0, 30.0, fitLine (octaves, dbs).first);
        p.sibilance.averageDb = juce::jlimit (-120.0, 0.0, toDb (sibilant) - toDb (total));
        p.sibilance.peakDb = juce::jlimit (-120.0, 0.0, percentile (ratios, 0.95));
    }

    //==============================================================================
    void analyseDynamics (const std::vector<float>& x, double fs, ReferenceProfile& p)
    {
        const auto window = (size_t) (0.05 * fs);
        std::vector<double> rms, crest;
        double peak = 0.0;
        for (size_t i = 0; i + window <= x.size(); i += window)
        {
            double sum = 0.0, top = 0.0;
            for (size_t j = i; j < i + window; ++j)
            {
                sum += (double) x[j] * x[j];
                top = std::max (top, (double) std::abs (x[j]));
            }
            rms.push_back (toDb (sum / (double) window));
            crest.push_back (2.0 * toDb (top) - rms.back());
            peak = std::max (peak, top);
        }

        const double gate = std::max (-70.0, percentile (rms, 0.95) - 25.0);
        std::vector<double> active, activeCrest;
        double power = 0.0;
        for (size_t i = 0; i < rms.size(); ++i)
            if (rms[i] > gate)
            {
                active.push_back (rms[i]);
                activeCrest.push_back (crest[i]);
                power += std::pow (10.0, rms[i] / 10.0);
            }

        p.activeSeconds = (double) active.size() * 0.05;
        if (active.empty())
            return;

        auto& d = p.dynamics;
        d.loudnessDb = toDb (power / (double) active.size());
        d.peakDb = 2.0 * toDb (peak);
        d.crestDb = juce::jlimit (0.0, 60.0, std::accumulate (activeCrest.begin(), activeCrest.end(), 0.0) / (double) activeCrest.size());
        d.spreadDb = percentile (active, 0.9) - percentile (active, 0.1);

        // 5 ms 엔벨로프에서 100 ms 안에 9 dB 이상 오른 곳을 온셋으로 봄.
        const auto env = envelopeDb (x, fs, 0.005);
        std::vector<double> rises, onsets;
        for (size_t i = 20; i + 20 < env.size(); ++i)
        {
            const double before = env[i - 20];
            if (env[i] < gate || env[i] - before < 9.0 || env[i] < env[i - 1])
                continue;
            size_t top = i;
            while (top + 1 < env.size() && top < i + 20 && env[top + 1] > env[top])
                ++top;
            size_t start = top;
            while (start > 0 && top - start < 40 && env[start] > env[top] - 9.0)
                --start;
            rises.push_back ((double) (top - start) * 5.0);
            onsets.push_back ((double) top * 5.0);
            i = top + 16;   // 80 ms 안의 재검출을 막음.
        }
        std::vector<double> intervals;
        for (size_t i = 1; i < onsets.size(); ++i)
            if (const double gap = onsets[i] - onsets[i - 1]; gap < 1500.0)
                intervals.push_back (gap);
        d.attackMs = rises.empty() ? 25.0 : juce::jlimit (1.0, 200.0, median (rises));
        d.onsetIntervalMs = intervals.empty() ? 300.0 : median (intervals);
        d.confidence = juce::jlimit (0.2, 1.0, p.activeSeconds / 15.0);

        // 큰 구간의 진폭 분포 윗부분이 얼마나 눌렸는지 봄.
        std::vector<double> magnitudes;
        const double loud = percentile (active, 0.5);
        for (size_t w = 0; w < rms.size(); ++w)
            if (rms[w] >= loud)
                for (size_t j = w * window; j < (w + 1) * window; j += 2)
                    magnitudes.push_back (std::abs ((double) x[j]));
        p.saturation.topCompressionDb = juce::jlimit (0.0, 60.0, 2.0 * (toDb (percentile (magnitudes, 0.999)) - toDb (percentile (magnitudes, 0.95))));
        p.saturation.confidence = 0.5 * d.confidence;
    }

    //==============================================================================
    struct Tail { double slope = 0.0, startLevel = 0.0, earlyLate = 0.0; };

    struct Tails
    {
        std::vector<Tail> found;
        int abrupt = 0;   // 꼬리 없이 바로 끊긴 프레이즈 수. 드라이하다는 증거로 씀.
    };

    /** 프레이즈가 끝난 뒤의 감쇠를 찾아 직선을 맞춤. slope는 dB/s, startLevel은 끝나기 직전 레벨 대비 값임. */
    Tails findTails (const std::vector<double>& env, double step)
    {
        Tails tails;
        const double loud = percentile (env, 0.95), floor = percentile (env, 0.02) + 4.0;
        const auto frames = [step] (double seconds) { return (size_t) std::lround (seconds / step); };
        const size_t before = frames (0.08), skip = frames (0.06), minimum = frames (0.08), limit = frames (2.5);

        for (size_t i = before; i + skip + minimum < env.size(); ++i)
        {
            double level = 0.0;
            for (size_t j = i - before; j < i; ++j)
                level += env[j] / (double) before;
            if (level < loud - 15.0 || env[i] < level - 6.0 || env[std::min (i + frames (0.05), env.size() - 1)] > level - 6.0)
                continue;

            // 다시 커지는 지점이나 바닥에서 끝냄.
            size_t end = i;
            double lowest = env[i];
            while (end + 1 < env.size() && end - i < limit && env[end + 1] < lowest + 4.0 && env[end + 1] > std::max (floor, level - 50.0))
                lowest = std::min (lowest, env[++end]);

            // 충분히 내려가지 않고 끝나면 다음 음절이 이어진 것이지 프레이즈의 끝이 아님.
            if (lowest > level - 14.0)
                continue;
            if (end < i + skip + minimum)
            {
                // 다음 100 ms가 계속 조용해야 진짜 끝으로 셈.
                const auto from = env.begin() + (std::ptrdiff_t) end, to = env.begin() + (std::ptrdiff_t) std::min (env.size(), end + frames (0.1));
                if (std::all_of (from + 1, to, [&] (double v) { return v < level - 14.0; }))
                {
                    ++tails.abrupt;
                    i = end;
                }
                continue;
            }

            // 발음 자체의 꼬리(처음 60 ms)는 빼고 맞춤.
            std::vector<double> t, y;
            for (size_t j = i + skip; j <= end; ++j)
            {
                t.push_back ((double) (j - i) * step);
                y.push_back (env[j]);
            }
            const auto [slope, intercept] = fitLine (t, y);
            const double span = -slope * (t.back() - t.front());
            if (slope >= -4.0 || span < 6.0)
                continue;

            double early = 0.0, late = 0.0;
            for (size_t j = i; j <= end; ++j)
                ((double) (j - i) * step < 0.05 ? early : late) += std::pow (10.0, env[j] / 10.0);

            tails.found.push_back ({ slope, intercept - level, toDb (early) - toDb (late) });
            i = end;
        }
        return tails;
    }

    struct Echo { double ms = 0.0, level = 0.0; };

    /** 백색화한 자기상관에서 [fromMs, toMs]의 가장 뚜렷한 봉우리를 찾음. 정확히 복사된 신호만 봉우리가 생김. */
    Echo findEcho (const std::vector<double>& correlation, double fs, double fromMs, double toMs, double minimumLevel)
    {
        const auto from = (size_t) (fromMs * 0.001 * fs), to = std::min ((size_t) (toMs * 0.001 * fs), correlation.size() / 2);
        if (to <= from + 2)
            return {};
        std::vector<double> magnitudes;
        size_t best = from;
        for (size_t i = from; i < to; ++i)
        {
            magnitudes.push_back (std::abs (correlation[i]));
            if (correlation[i] > correlation[best])
                best = i;
        }
        const double noise = median (magnitudes) + 1.0e-9;
        // 음정이 유지되는 목소리는 0.03 안팎의 가짜 봉우리를 만들고, 실제 에코는 대개 0.1을 넘음.
        if (correlation[best] < std::max (minimumLevel, 40.0 * noise))
            return {};
        // 반사음은 필터링되어 봉우리가 퍼지므로 주변을 함께 더함.
        double level = 0.0;
        for (size_t i = best - 2; i <= best + 2; ++i)
            level += std::max (0.0, correlation[i]);
        return { (double) best * 1000.0 / fs, level };
    }

    std::vector<double> whitenedAutocorrelation (const std::vector<float>& x, double fs, const CancelCheck& cancelled)
    {
        const int order = fs > 60000.0 ? 18 : 17;
        const size_t size = (size_t) 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<double> power (size / 2 + 1, 0.0);
        std::vector<float> data (2 * size);
        for (size_t start = 0; start < x.size(); start += size / 2)
        {
            if (cancelled())
                return {};
            const size_t count = std::min (size / 2, x.size() - start);
            std::fill (data.begin(), data.end(), 0.0f);
            for (size_t i = 0; i < count; ++i)
                data[i] = x[start + i] * (float) std::sin (juce::MathConstants<double>::pi * (double) i / (double) count);
            fft.performRealOnlyForwardTransform (data.data(), true);
            for (size_t k = 0; k <= size / 2; ++k)
                power[k] += (double) data[2 * k] * data[2 * k] + (double) data[2 * k + 1] * data[2 * k + 1];
        }

        // 약 20 Hz 폭의 이동 평균으로 나눠 스펙트럼 모양을 없앰. 에코가 만드는 빗살(주기 1/지연)은 남음.
        const auto half = (size_t) std::max (4.0, 10.0 * (double) size / fs);
        std::vector<double> prefix (power.size() + 1, 0.0);
        for (size_t k = 0; k < power.size(); ++k)
            prefix[k + 1] = prefix[k] + power[k];
        std::fill (data.begin(), data.end(), 0.0f);
        const auto lowBin = (size_t) (150.0 * (double) size / fs), highBin = std::min (power.size() - 1, (size_t) (6000.0 * (double) size / fs));
        for (size_t k = lowBin; k < highBin; ++k)
        {
            const size_t a = k > half ? k - half : 0, b = std::min (power.size(), k + half + 1);
            const double mean = (prefix[b] - prefix[a]) / (double) (b - a);
            const auto value = (float) (mean > 0.0 ? std::min (8.0, power[k] / mean) : 0.0);
            data[2 * k] = value;
            data[2 * (size - k)] = value;
        }
        fft.performRealOnlyInverseTransform (data.data());

        std::vector<double> result (size / 2);
        for (size_t i = 0; i < result.size(); ++i)
            result[i] = data[i] / std::max (1.0e-9f, data[0]);
        return result;
    }

    void analyseSpace (const std::vector<float>& x, double fs, double isolationConfidence, ReferenceProfile& p, const CancelCheck& cancelled)
    {
        constexpr double step = 0.01;
        const auto midTails = findTails (envelopeDb (bandPass (x, fs, 400.0f, 3000.0f), fs, step), step);
        const auto high = findTails (envelopeDb (bandPass (x, fs, 4000.0f, 9000.0f), fs, step), step).found;
        const auto& mid = midTails.found;
        if (cancelled())
            return;

        auto& s = p.space;
        const auto collect = [] (const std::vector<Tail>& tails, auto&& get)
        {
            std::vector<double> v;
            for (auto& t : tails)
                v.push_back (get (t));
            return median (std::move (v));
        };
        const auto rt = [] (const Tail& t) { return -60.0 / t.slope; };

        const bool dry = midTails.abrupt > (int) mid.size();
        if (dry)
        {
            s.decaySeconds = 0.1;
            s.tailLevelDb = -60.0;
        }
        else if (! mid.empty())
        {
            s.decaySeconds = juce::jlimit (0.05, 15.0, collect (mid, rt));
            s.tailLevelDb = juce::jlimit (-60.0, 6.0, collect (mid, [] (const Tail& t) { return t.startLevel; }));
            s.earlyLateDb = juce::jlimit (-60.0, 60.0, collect (mid, [] (const Tail& t) { return t.earlyLate; }));
            if (high.size() >= 2)
                s.highDecayRatio = juce::jlimit (0.1, 1.5, collect (high, rt) / s.decaySeconds);
            else
                s.highDecayRatio = 0.6;
        }

        const auto correlation = whitenedAutocorrelation (x, fs, cancelled);
        if (cancelled())
            return;
        if (const auto echo = findEcho (correlation, fs, 70.0, 900.0, 0.05); echo.ms > 0.0)
        {
            s.delayMs = echo.ms;
            s.delayLevelDb = juce::jlimit (-60.0, 0.0, 2.0 * toDb (echo.level));
        }
        if (const auto early = findEcho (correlation, fs, 12.0, 70.0, 0.05); early.ms > 0.0)
            s.preDelayMs = early.ms;

        // 분리되지 않은 반주의 감쇠는 보컬 잔향으로 오인되기 쉬워 신뢰도를 한 번 더 낮춤.
        s.confidence = juce::jlimit (0.0, 1.0, (double) std::max (mid.size(), (size_t) midTails.abrupt) / 6.0) * isolationConfidence;
    }
}

//==============================================================================
juce::Result ReferenceAnalyzer::analyze (const DecodedAudio& audio, VocalIsolator& isolator, ReferenceProfile& destination,
                                         const CancelCheck& cancelled, const Progress& progress)
{
    const auto report = [&] (float v) { if (progress) progress (v); };
    const auto stopped = juce::Result::fail ("cancelled");

    ReferenceProfile p;
    p.sampleRate = audio.sampleRate;
    p.durationSeconds = audio.buffer.getNumSamples() / audio.sampleRate;
    p.isolation = isolator.getName();

    const auto vocal = isolator.isolate (audio, cancelled);
    if (cancelled())
        return stopped;
    report (0.4f);

    analyseDynamics (vocal, audio.sampleRate, p);
    if (p.activeSeconds < minActiveSeconds || p.dynamics.loudnessDb < -65.0)
        return juce::Result::fail (juce::String::fromUTF8 ("분석할 목소리가 부족합니다. 소리가 2초 이상 있는 파일이 필요합니다."));
    report (0.55f);

    analyseSpectrum (vocal, audio.sampleRate, p, cancelled);
    report (0.75f);

    const double isolation = isolator.confidence();
    p.tone.confidence = isolation < 1.0 ? 0.7 : p.dynamics.confidence;
    p.sibilance.confidence = p.dynamics.confidence * std::sqrt (isolation);
    p.dynamics.confidence *= std::sqrt (isolation);
    p.saturation.confidence *= isolation;

    analyseSpace (vocal, audio.sampleRate, isolation, p, cancelled);
    if (cancelled())
        return stopped;

    report (1.0f);
    destination = p;
    return juce::Result::ok();
}

} // namespace refvox
