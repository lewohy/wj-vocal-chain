#include "MatchMapper.h"
#include "../dsp/Stages.h"

namespace refvox
{

namespace
{
    /** 테일 레벨 추정값을 내장 리버브의 웨트 게인으로 바꾸는 보정치. 합성 보컬로 측정해 정함(tests/AnalysisTests.cpp). */
    constexpr double tailLevelOffsetDb = 1.0;

    double clamp (double v, double low, double high)   { return juce::jlimit (low, high, v); }

    using Values = std::array<double, numLtasBands>;

    struct EqFit
    {
        std::array<double, numParams> values {};
        double get (P p) const        { return values[(size_t) index (p)]; }
        void set (P p, double v)      { values[(size_t) index (p)] = v; }
    };

    constexpr P gainIds[numEqBands] = { P::ls_gain, P::b1_gain, P::b2_gain, P::b3_gain, P::b4_gain, P::hs_gain };

    double responseDb (const EqCoeffs& coeffs, double f, double fs)
    {
        double db = 0.0;
        for (auto& c : coeffs)
            db += 20.0 * std::log10 (std::max (1.0e-6, c.magnitude (f, fs)));
        return db;
    }

    /** 가우스 소거. 정규 방정식이라 항상 양의 정부호임. */
    std::array<double, numEqBands> solve (std::array<std::array<double, numEqBands + 1>, numEqBands> m)
    {
        for (size_t c = 0; c < numEqBands; ++c)
            for (size_t r = c + 1; r < numEqBands; ++r)
            {
                const double k = m[r][c] / m[c][c];
                for (size_t j = c; j <= numEqBands; ++j)
                    m[r][j] -= k * m[c][j];
            }
        std::array<double, numEqBands> x {};
        for (size_t r = numEqBands; r-- > 0;)
        {
            double v = m[r][numEqBands];
            for (size_t j = r + 1; j < numEqBands; ++j)
                v -= m[r][j] * x[j];
            x[r] = v / m[r][r];
        }
        return x;
    }

    /** 주파수와 Q를 고정하고 여섯 게인을 릿지 최소제곱으로 구함. 벨 응답이 게인에 비선형이라 몇 번 반복함. */
    void fitGains (EqFit& fit, const Values& target, const Values& weight, const MatchMapper::Settings& s)
    {
        constexpr double ridge = 0.12, maxGain = 9.0;
        for (int iteration = 0; iteration < 5; ++iteration)
        {
            const auto now = EqStage::makeCoeffs ([&] (P p) { return fit.get (p); }, s.eqMode, s.sampleRate);
            std::array<std::array<double, numEqBands + 1>, numEqBands> m {};

            for (int b = 0; b < numLtasBands; ++b)
            {
                const double f = ltasFrequency (b), w = weight[(size_t) b];
                if (w <= 0.0)
                    continue;
                const double residual = target[(size_t) b] - responseDb (now, f, s.sampleRate);

                std::array<double, numEqBands> slope {};
                for (size_t i = 0; i < numEqBands; ++i)
                {
                    auto nudged = fit;
                    nudged.set (gainIds[i], fit.get (gainIds[i]) + 0.5);
                    const auto c = EqStage::makeCoeffs ([&] (P p) { return nudged.get (p); }, s.eqMode, s.sampleRate);
                    slope[i] = 2.0 * 20.0 * std::log10 (c[i].magnitude (f, s.sampleRate) / now[i].magnitude (f, s.sampleRate));
                }
                for (size_t i = 0; i < numEqBands; ++i)
                {
                    for (size_t j = 0; j < numEqBands; ++j)
                        m[i][j] += w * slope[i] * slope[j];
                    m[i][numEqBands] += w * slope[i] * residual;
                }
            }
            for (size_t i = 0; i < numEqBands; ++i)
            {
                m[i][i] += ridge;
                m[i][numEqBands] -= ridge * fit.get (gainIds[i]);
            }

            const auto step = solve (m);
            for (size_t i = 0; i < numEqBands; ++i)
                fit.set (gainIds[i], clamp (fit.get (gainIds[i]) + step[i], -maxGain, maxGain));
        }
    }

    EqFit fitEq (const Values& target, const Values& weight, const MatchMapper::Settings& s)
    {
        EqFit fit;
        for (int i = index (P::ls_freq); i <= index (P::hs_gain); ++i)
            fit.values[(size_t) i] = spec (static_cast<P> (i)).def;
        fitGains (fit, target, weight, s);

        // 쉘프로 기울기를 뺀 나머지에서 구간마다 가장 큰 봉우리를 찾아 벨을 옮김.
        struct Zone { P freq, gain, q; double low, high; };
        constexpr Zone zones[] = { { P::b1_freq, P::b1_gain, P::b1_q, 180.0, 560.0 },
                                   { P::b2_freq, P::b2_gain, P::b2_q, 560.0, 1700.0 },
                                   { P::b3_freq, P::b3_gain, P::b3_q, 1700.0, 4500.0 },
                                   { P::b4_freq, P::b4_gain, P::b4_q, 4500.0, 11000.0 } };
        auto shelves = fit;
        for (auto& z : zones)
            shelves.set (z.gain, 0.0);
        const auto shelfCoeffs = EqStage::makeCoeffs ([&] (P p) { return shelves.get (p); }, s.eqMode, s.sampleRate);
        Values residual {};
        for (int b = 0; b < numLtasBands; ++b)
            residual[(size_t) b] = target[(size_t) b] - responseDb (shelfCoeffs, ltasFrequency (b), s.sampleRate);

        for (auto& z : zones)
        {
            int peak = -1;
            for (int b = 0; b < numLtasBands; ++b)
                if (const double f = ltasFrequency (b); f >= z.low && f <= z.high && weight[(size_t) b] > 0.0
                    && (peak < 0 || std::abs (residual[(size_t) b]) > std::abs (residual[(size_t) peak])))
                    peak = b;
            if (peak < 0 || std::abs (residual[(size_t) peak]) < 0.7)
                continue;

            const double half = 0.5 * residual[(size_t) peak];
            const auto wide = [&] (int b) { return b >= 0 && b < numLtasBands && residual[(size_t) b] / half >= 1.0; };
            int from = peak, to = peak;
            while (wide (from - 1)) --from;
            while (wide (to + 1))   ++to;
            const double octaves = (to - from + 1) / 3.0;
            const double q = std::pow (2.0, octaves / 2.0) / (std::pow (2.0, octaves) - 1.0);

            fit.set (z.freq, clamp (ltasFrequency (peak), spec (z.freq).min, spec (z.freq).max));
            fit.set (z.q, clamp (q, 0.5, 3.0));
        }
        fitGains (fit, target, weight, s);
        return fit;
    }

    juce::String text (const char* utf8)                 { return juce::String::fromUTF8 (utf8); }
    juce::String signedDb (double v)                     { return (v >= 0.0 ? "+" : "") + juce::String (v, 1) + " dB"; }
}

//==============================================================================
MatchDeltas MatchResult::deltasFrom (const std::function<float (P)>& currentValue) const
{
    MatchDeltas deltas {};
    for (int i = 0; i < numParams; ++i)
        if (const auto& t = targets[(size_t) i])
        {
            const auto p = static_cast<P> (i);
            const auto& range = paramRange (p);
            const float goal = range.convertTo0to1 (juce::jlimit (range.start, range.end, t->value));
            deltas[(size_t) i] = (float) t->confidence * (goal - range.convertTo0to1 (currentValue (p)));
        }
    return deltas;
}

MatchResult MatchMapper::map (const ReferenceProfile& ref, const ReferenceProfile& src, const Settings& settings)
{
    MatchResult result;
    const auto put = [&] (P p, double value, double confidence)
    {
        jassert (spec (p).section != Section::None);
        result.targets[(size_t) index (p)] = MatchTarget { (float) clamp (value, spec (p).min, spec (p).max), clamp (confidence, 0.0, 1.0) };
    };

    // --- EQ: LTAS 차이를 6밴드에 맞춤 ---------------------------------------
    Values difference {}, weight {};
    double sum = 0.0, count = 0.0;
    for (int b = 0; b < numLtasBands; ++b)
    {
        const double f = ltasFrequency (b), level = ref.tone.ltasDb[(size_t) b];
        // MP3는 16 kHz 부근이 잘려 있고 초저역은 HPF 차이가 커서 비교에서 뺌.
        weight[(size_t) b] = f < 90.0 || f > 13500.0 || level < -60.0 ? 0.0 : (f < 130.0 || f > 10500.0 ? 0.5 : 1.0);
        difference[(size_t) b] = clamp (level - src.tone.ltasDb[(size_t) b], -14.0, 14.0);
        if (f > 200.0 && f < 5000.0)
        {
            sum += difference[(size_t) b];
            count += 1.0;
        }
    }
    for (auto& d : difference)
        d -= sum / count;   // 음량 차이가 아니라 모양만 맞춤.

    const auto eq = fitEq (difference, weight, settings);
    const double toneConfidence = std::min (ref.tone.confidence, src.tone.confidence);
    for (int i = index (P::ls_freq); i <= index (P::hs_gain); ++i)
    {
        const auto p = static_cast<P> (i);
        const bool isGain = std::find (std::begin (gainIds), std::end (gainIds), p) != std::end (gainIds);
        put (p, eq.get (p), isGain ? toneConfidence : 1.0);
    }
    result.notes.add ("EQ: low " + signedDb (eq.get (P::ls_gain)) + ", " + juce::String (juce::roundToInt (eq.get (P::b3_freq))) + " Hz "
                      + signedDb (eq.get (P::b3_gain)) + ", high " + signedDb (eq.get (P::hs_gain)));

    // --- 컴프: 줄여야 할 레벨 폭을 A 60%, B 40%로 나눔 -------------------------
    const auto& rd = ref.dynamics;
    const auto& sd = src.dynamics;
    const double dynamicsConfidence = std::min (rd.confidence, sd.confidence);
    const double crestExcess = std::max (0.0, sd.crestDb - rd.crestDb);
    // 어택과 릴리스 때문에 실제 압축은 정적 곡선보다 덜 걸리므로 그만큼 더 요구함.
    constexpr double ballisticsLoss = 1.8;
    const double needed = clamp (ballisticsLoss * std::max (0.0, sd.spreadDb - rd.spreadDb) + 0.7 * crestExcess, 0.0, 16.0);
    const double spread = clamp (sd.spreadDb, 6.0, 24.0);
    const double loudest = sd.loudnessDb + 3.0;

    const auto stage = [&] (double share, double depth, P threshold, P ratio, P makeup, double offset)
    {
        const double t = clamp (sd.loudnessDb - depth * spread, -45.0, -4.0);
        const double over = std::max (3.0, loudest - t);
        const double r = 1.0 / (1.0 - clamp (share * needed / over, 0.0, 0.88));
        put (threshold, t + offset, dynamicsConfidence);
        put (ratio, r, dynamicsConfidence);
        put (makeup, 0.6 * share * needed, dynamicsConfidence);
        return r;
    };
    // FET 모델은 피크를 보므로 RMS 기준보다 임계값을 올림.
    const double ratioA = stage (0.6, 0.4, P::ca_thresh, P::ca_ratio, P::ca_makeup, settings.compAIsFet ? 3.0 : 0.0);
    const double ratioB = stage (0.4, 0.25, P::cb_thresh, P::cb_ratio, P::cb_makeup, 0.0);

    const double attack = clamp (0.4 * rd.attackMs * (crestExcess > 2.0 ? 0.5 : 1.0), 0.8, 30.0);
    const double release = clamp (0.35 * rd.onsetIntervalMs, 40.0, 400.0);
    put (P::ca_attack, attack, dynamicsConfidence);
    put (P::ca_release, release, dynamicsConfidence);
    put (P::cb_attack, clamp (2.5 * attack, 5.0, 60.0), dynamicsConfidence);
    put (P::cb_release, 1.6 * release, dynamicsConfidence);
    result.notes.add ("Comp: A " + juce::String (ratioA, 1) + ":1, B " + juce::String (ratioB, 1) + ":1, "
                      + text ("총 ") + juce::String (needed, 1) + text (" dB 축소"));

    // --- 디에서: 레퍼런스의 치찰음 비율을 상한으로 삼음 ----------------------------
    const double sibilanceConfidence = std::min (ref.sibilance.confidence, src.sibilance.confidence);
    const double excess = src.sibilance.peakDb - ref.sibilance.peakDb;
    put (P::ds_thresh, clamp (ref.sibilance.peakDb - 1.0, -30.0, -1.0), sibilanceConfidence);
    put (P::ds_range, clamp (1.2 * excess + 2.0, 0.0, 15.0), sibilanceConfidence);
    result.notes.add (text ("De-ess: 치찰음 차이 ") + signedDb (excess));

    // --- 새추레이션: 진폭 분포 윗부분이 눌린 정도 --------------------------------
    const double satConfidence = std::min (ref.saturation.confidence, src.saturation.confidence);
    const double drive = clamp (1.6 * (src.saturation.topCompressionDb - ref.saturation.topCompressionDb), 0.0, 16.0);
    put (P::sat_drive, drive, satConfidence);

    const auto fitted = EqStage::makeCoeffs ([&] (P p) { return eq.get (p); }, settings.eqMode, settings.sampleRate);
    double airMissing = 0.0;
    for (int b = numLtasBands - 3; b < numLtasBands - 1; ++b)
        airMissing += 0.5 * (difference[(size_t) b] - responseDb (fitted, ltasFrequency (b), settings.sampleRate));
    put (P::air_amount, clamp (8.0 * airMissing, 0.0, 50.0), satConfidence);
    result.notes.add ("Sat: drive " + juce::String (drive, 1) + " dB");

    // --- 공간감 -----------------------------------------------------------
    const auto& space = ref.space;
    if (space.confidence <= 0.0)
    {
        result.notes.add (text ("Space: 잔향을 추정할 구간이 없어 그대로 둠"));
        return result;
    }

    // 감쇠가 짧으면 발음 자체의 꼬리로 보고 리버브를 넣지 않음.
    const bool reverberant = space.decaySeconds > 0.35 && space.tailLevelDb > -45.0;
    const double wet = std::pow (10.0, (space.tailLevelDb + tailLevelOffsetDb) / 20.0);
    put (P::rv_mix, reverberant ? clamp (50.0 * wet, 0.0, 60.0) : 0.0, space.confidence);
    if (reverberant)
    {
        put (P::rv_decay, space.decaySeconds, space.confidence);
        const double position = clamp ((space.highDecayRatio - 0.25) / 0.65, 0.0, 1.0);
        put (P::rv_damp, 2000.0 * std::pow (7.0, position), space.confidence);
        if (space.preDelayMs > 0.0)
            put (P::rv_pre, space.preDelayMs, 0.7 * space.confidence);
    }

    if (space.delayMs > 0.0)
    {
        put (P::dl_time, space.delayMs, 1.0);
        put (P::dl_mix, clamp (50.0 * std::pow (10.0, space.delayLevelDb / 20.0), 0.0, 40.0), space.confidence);
    }
    else
    {
        put (P::dl_mix, 0.0, space.confidence);
    }

    result.notes.add ("Space: " + (reverberant ? "RT60 " + juce::String (space.decaySeconds, 1) + " s" : text ("거의 드라이함"))
                      + (space.delayMs > 0.0 ? ", delay " + juce::String (juce::roundToInt (space.delayMs)) + " ms" : juce::String()));
    return result;
}

} // namespace refvox
