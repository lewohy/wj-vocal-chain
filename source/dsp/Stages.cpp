#include "Stages.h"

namespace refvox
{

namespace
{
    template <typename Filters>
    void resetAll (Filters& filters) noexcept
    {
        for (auto& f : filters)
            f.reset();
    }

    float chunkPower (const float* x, int n) noexcept
    {
        float sum = 0.0f;
        for (int i = 0; i < n; ++i)
            sum += x[i] * x[i];
        return sum / (float) n;
    }

    /** 0 dBFS 근처에서 완만하게 눌리는 증폭 소자 착색. */
    float colour (float x, float amount) noexcept   { return std::tanh (x * amount) / amount; }
}

//==============================================================================
void RepairStage::prepare (double sampleRate)
{
    fs = sampleRate;
    for (int b = 0; b < numBands; ++b)
    {
        centres[(size_t) b] = std::min (180.0 * std::pow (9500.0 / 180.0, b / (double) (numBands - 1)), fs * 0.45);
        detectorCoeffs[(size_t) b] = SvfCoeffs::make (FilterType::BandPass, fs, centres[(size_t) b], 5.0);
    }
    reset();
}

void RepairStage::reset() noexcept
{
    for (auto& s : hpf)   resetAll (s);
    for (auto& s : cuts)  resetAll (s);
    resetAll (detectors);
    resetAll (dynBell);
    dynDetector.reset();
    levels.fill (0.0f);
    cutDb.fill (0.0f);
    dynLevel = dynCut = reduction = 0.0f;
}

void RepairStage::configure (const ParamBank& p) noexcept   { steep = p.choice (P::rep_slope) == 1; }

void RepairStage::process (float* l, float* r, int n, const ProcessInfo& info) noexcept
{
    const auto& p = info.params;
    float* channels[] = { l, r };

    // 24 dB/oct는 4차 버터워스의 두 섹션임.
    const int sections = steep ? 2 : 1;
    for (int s = 0; s < sections; ++s)
    {
        const double q = steep ? (s == 0 ? 0.5412 : 1.3066) : 0.7071;
        const auto c = SvfCoeffs::make (FilterType::HighPass, fs, p[P::rep_hpf], q);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                channels[ch][i] = hpf[(size_t) s][(size_t) ch].process (channels[ch][i], c);
    }

    float mono[maxChunk];
    for (int i = 0; i < n; ++i)
        mono[i] = 0.5f * (l[i] + r[i]);

    const double chunkRate = fs / n;
    const auto follow = [&] (float& state, float power, double attack, double release)
    {
        state = power + timeCoeff (power > state ? attack : release, chunkRate) * (state - power);
        return powerToDb (state);
    };

    reduction = 0.0f;
    const float depth = p[P::rep_depth] * 0.01f;

    if (depth > 0.001f)
    {
        std::array<float, numBands> db;
        float band[maxChunk];
        for (size_t b = 0; b < numBands; ++b)
        {
            for (int i = 0; i < n; ++i)
                band[i] = detectors[b].process (mono[i], detectorCoeffs[b]);
            db[b] = follow (levels[b], chunkPower (band, n), 0.008, 0.08);
        }

        // 이웃 대역 평균보다 margin 이상 튀어나온 만큼만 누름. 절대 레벨과 무관하게 공진만 잡힘.
        // 공진이 두 대역 사이에 걸칠 수 있어 가장 큰 이웃은 평균에서 뺌.
        const float margin = 10.0f - 0.08f * p[P::rep_sens];
        for (int b = 0; b < numBands; ++b)
        {
            // 저역에서는 기음과 낮은 배음이 봉우리로 보이므로 800 Hz 아래로 갈수록 여유를 더 둠.
            const float extra = 3.0f * std::max (0.0f, (float) std::log2 (800.0 / centres[(size_t) b]));
            float sum = 0.0f, loudest = -200.0f;
            int count = 0;
            for (int o = -2; o <= 2; ++o)
                if (o != 0 && b + o >= 0 && b + o < numBands)
                {
                    sum += db[(size_t) (b + o)];
                    loudest = std::max (loudest, db[(size_t) (b + o)]);
                    ++count;
                }

            const float excess = db[(size_t) b] - (sum - loudest) / (float) (count - 1) - margin - extra;
            const float target = db[(size_t) b] > -65.0f ? -depth * juce::jlimit (0.0f, 12.0f, excess) : 0.0f;
            auto& cut = cutDb[(size_t) b];
            cut = target + timeCoeff (target < cut ? 0.005 : 0.05, chunkRate) * (cut - target);
            reduction = std::min (reduction, cut);

            const auto c = SvfCoeffs::make (FilterType::Bell, fs, centres[(size_t) b], 3.0, cut);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < n; ++i)
                    channels[ch][i] = cuts[(size_t) b][(size_t) ch].process (channels[ch][i], c);
        }
    }

    const float range = p[P::dyn_range];
    if (range < -0.05f || dynCut < -0.01f)
    {
        const auto detector = SvfCoeffs::make (FilterType::BandPass, fs, p[P::dyn_freq], p[P::dyn_q]);
        float band[maxChunk];
        for (int i = 0; i < n; ++i)
            band[i] = dynDetector.process (mono[i], detector);

        const float over = follow (dynLevel, chunkPower (band, n), 0.005, 0.08) - p[P::dyn_thresh];
        const float target = juce::jlimit (range, 0.0f, -0.75f * over);
        dynCut = target + timeCoeff (target < dynCut ? 0.005 : 0.06, chunkRate) * (dynCut - target);
        reduction = std::min (reduction, dynCut);

        const auto c = SvfCoeffs::make (FilterType::Bell, fs, p[P::dyn_freq], p[P::dyn_q], dynCut);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                channels[ch][i] = dynBell[(size_t) ch].process (channels[ch][i], c);
    }
}

//==============================================================================
void MicroPitchEngine::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto& s : shifters)
        s.prepare (fs, 0.045, 0.06);
}

void MicroPitchEngine::reset() noexcept
{
    for (auto& s : shifters)
        s.reset();
    delay.snap (0.0f);
}

void MicroPitchEngine::render (const float* l, const float* r, float* wetL, float* wetR, int n, const ParamBank& p) noexcept
{
    const float up = std::pow (2.0f, p[P::vox_detune] / 1200.0f);
    const float down = 1.0f / up;
    delay.begin (p[P::vox_delay] * 0.001f * (float) fs, n);

    for (int i = 0; i < n; ++i)
    {
        // 좌우 지연을 다르게 해서 모노로 합쳤을 때 빗살 필터가 겹치지 않게 함.
        const float d = delay.next();
        wetL[i] = shifters[0].process (l[i], up, d);
        wetR[i] = shifters[1].process (r[i], down, d * 1.31f);
    }
}

void ChorusEngine::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto& line : lines)
        line.allocate ((int) (0.08 * fs));
    reset();
}

void ChorusEngine::reset() noexcept
{
    for (auto& line : lines)
        line.clear();
    phase = 0.0;
    delay.snap (0.0f);
    depth.snap (0.0f);
}

void ChorusEngine::render (const float* l, const float* r, float* wetL, float* wetR, int n, const ParamBank& p) noexcept
{
    const float msToSamples = 0.001f * (float) fs;
    delay.begin (p[P::vox_delay] * msToSamples, n);
    depth.begin (p[P::vox_depth] * 0.01f * 6.0f * msToSamples, n);
    const double increment = p[P::vox_rate] / fs;

    for (int i = 0; i < n; ++i)
    {
        const float d = delay.next(), w = depth.next();
        const float a = 2.0f * pi * (float) phase;
        phase += increment;
        phase -= std::floor (phase);

        lines[0].push (l[i]);
        lines[1].push (r[i]);
        wetL[i] = lines[0].read (d + 1.0f + w * (0.5f + 0.5f * std::sin (a)));
        wetR[i] = lines[1].read (d + 1.0f + w * (0.5f + 0.5f * std::cos (a)));
    }
}

VoiceStage::VoiceStage()
{
    engines[0] = std::make_unique<MicroPitchEngine>();
    engines[1] = std::make_unique<ChorusEngine>();
}

void VoiceStage::prepare (double fs)
{
    for (auto& e : engines)
        e->prepare (fs);
    reset();
}

void VoiceStage::reset() noexcept
{
    for (auto& e : engines)
        e->reset();
    mix.snap (0.0f);
    width.snap (1.0f);
}

void VoiceStage::configure (const ParamBank& p) noexcept
{
    const auto next = (size_t) p.choice (P::vox_mode);
    if (next != active)
        engines[next]->reset();
    active = next;
}

int VoiceStage::latency (const ParamBank& p) const noexcept   { return engines[(size_t) p.choice (P::vox_mode)]->latency(); }

void VoiceStage::process (float* l, float* r, int n, const ProcessInfo& info) noexcept
{
    const auto& p = info.params;
    float wetL[maxChunk], wetR[maxChunk];
    engines[active]->render (l, r, wetL, wetR, n, p);

    mix.begin (p[P::vox_mix] * 0.01f, n);
    width.begin (p[P::vox_width] * 0.01f, n);

    for (int i = 0; i < n; ++i)
    {
        const float m = mix.next(), w = width.next();
        const float left = l[i] + m * wetL[i];
        const float right = r[i] + m * wetR[i];
        const float mid = 0.5f * (left + right), side = 0.5f * (left - right) * w;
        l[i] = mid + side;
        r[i] = mid - side;
    }
}

//==============================================================================
void CompressorAStage::prepare (double sampleRate)
{
    fs = sampleRate;
    oversampler.prepare();
    reset();
}

void CompressorAStage::reset() noexcept
{
    oversampler.reset();
    core.reset();
    meanSquare = reduction = 0.0f;
    makeup.snap (1.0f);
    mix.snap (1.0f);
}

void CompressorAStage::configure (const ParamBank& p) noexcept
{
    fet = p.choice (P::ca_model) == 1;
    oversampler.select (p.choice (P::ca_os));
    oversampler.reset();
}

void CompressorAStage::process (float* l, float* r, int n, const ProcessInfo& info) noexcept
{
    const auto& p = info.params;
    const double rate = fs * oversampler.factor();
    const double attack = p[P::ca_attack] * 0.001, release = p[P::ca_release] * 0.001;

    core.set (p[P::ca_thresh], p[P::ca_ratio], fet ? 3.0f : 12.0f);
    if (fet)
        core.setTimes (attack, release, 0.0f, 0.0, rate);
    else
        core.setTimes (attack, release, 0.45f, release * 5.0, rate);

    // Opto는 광소자처럼 느린 RMS를, FET는 순간 피크를 봄.
    const float detector = fet ? 0.0f : timeCoeff (0.004, rate);
    const float drive = fet ? 0.55f : 0.3f;
    const float makeupTarget = dbToGain (p[P::ca_makeup]), mixTarget = p[P::ca_mix] * 0.01f;
    float lowest = 0.0f;

    oversampler.process (l, r, n, [&] (float* a, float* b, int count)
    {
        makeup.begin (makeupTarget, count);
        mix.begin (mixTarget, count);

        for (int i = 0; i < count; ++i)
        {
            const float power = std::max (a[i] * a[i], b[i] * b[i]);
            meanSquare = power + detector * (meanSquare - power);
            const float gr = core.tick (powerToDb (meanSquare));
            lowest = std::min (lowest, gr);

            const float g = dbToGain (gr), m = mix.next(), gain = makeup.next();
            a[i] += m * (gain * colour (a[i] * g, drive) - a[i]);
            b[i] += m * (gain * colour (b[i] * g, drive) - b[i]);
        }
    });

    reduction = lowest;
}

//==============================================================================
void CompressorBStage::prepare (double sampleRate)
{
    fs = sampleRate;
    reset();
}

void CompressorBStage::reset() noexcept
{
    core.reset();
    resetAll (sidechain);
    meanSquare = reduction = 0.0f;
    makeup.snap (1.0f);
    mix.snap (1.0f);
}

void CompressorBStage::process (float* l, float* r, int n, const ProcessInfo& info) noexcept
{
    const auto& p = info.params;
    core.set (p[P::cb_thresh], p[P::cb_ratio], 6.0f);

    const double attack = p[P::cb_attack] * 0.001;
    if (p.on (P::cb_auto))
        core.setTimes (attack, 0.08, 0.5f, 0.9, fs);
    else
        core.setTimes (attack, p[P::cb_release] * 0.001, 0.0f, 0.0, fs);

    const auto hp = SvfCoeffs::make (FilterType::HighPass, fs, p[P::cb_schpf], 0.7071);
    const float detector = timeCoeff (0.01, fs);
    makeup.begin (dbToGain (p[P::cb_makeup]), n);
    mix.begin (p[P::cb_mix] * 0.01f, n);
    reduction = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const float a = sidechain[0].process (l[i], hp), b = sidechain[1].process (r[i], hp);
        const float power = std::max (a * a, b * b);
        meanSquare = power + detector * (meanSquare - power);
        const float gr = core.tick (powerToDb (meanSquare));
        reduction = std::min (reduction, gr);

        const float m = mix.next();
        const float g = 1.0f + m * (dbToGain (gr) * makeup.next() - 1.0f);
        l[i] *= g;
        r[i] *= g;
    }
}

//==============================================================================
namespace
{
    /** 비대칭 클리핑. 짝수 배음이 생기고 소신호 기울기는 1임. */
    float tubeShape (float x) noexcept
    {
        constexpr float bias = 0.25f;
        static const float offset = std::tanh (bias);
        static const float slope = 1.0f - offset * offset;
        return (std::tanh (x + bias) - offset) / slope;
    }

    float tapeShape (float x) noexcept   { return std::tanh (x); }

    float foldback (float x, float limit) noexcept
    {
        const float t = x / (4.0f * limit) + 0.25f;
        return limit * (1.0f - 4.0f * std::abs (t - std::floor (t) - 0.5f));
    }
}

void SaturationStage::prepare (double sampleRate)
{
    fs = sampleRate;
    oversampler.prepare();
    reset();
}

void SaturationStage::reset() noexcept
{
    oversampler.reset();
    for (auto* f : { &emphasis, &deemphasis, &headBump, &rolloff, &dcBlock, &airIn, &airOut })
        resetAll (*f);
    drive.snap (1.0f);
    trim.snap (1.0f);
    analogMix.snap (0.0f);
    digitalAmount.snap (0.0f);
    air.snap (0.0f);
    held.fill (0.0f);
    holdPhase = 0.0f;
}

void SaturationStage::configure (const ParamBank& p) noexcept
{
    tape = p.choice (P::sat_model) == 1;
    digital = p.choice (P::dig_mode);
    oversampler.select (p.choice (P::sat_os));
    reset();
}

void SaturationStage::process (float* l, float* r, int n, const ProcessInfo& info) noexcept
{
    const auto& p = info.params;
    const double rate = fs * oversampler.factor();
    const float driveDb = p[P::sat_drive];
    const float driveGain = dbToGain (driveDb);

    // 평균적인 보컬 피크(-12 dBFS)의 출력 레벨이 그대로가 되게 보정해서 드라이브가 음량 차이로 들리지 않게 함.
    constexpr float reference = 0.25f;
    const float shaped = tape ? tapeShape (reference * driveGain)
                              : 0.5f * (tubeShape (reference * driveGain) - tubeShape (-reference * driveGain));
    const float trimTarget = reference / shaped;
    const float mixTarget = p[P::sat_mix] * 0.01f * std::min (1.0f, driveDb * 0.5f);
    const float amount = digital == 0 ? 0.0f : p[P::dig_amount] * 0.01f;

    const double warmth = driveDb / 24.0;
    const auto pre = SvfCoeffs::make (FilterType::HighShelf, rate, 4000.0, 0.7071, 5.0);
    const auto post = SvfCoeffs::make (FilterType::HighShelf, rate, 4000.0, 0.7071, -5.0);
    const auto bump = SvfCoeffs::make (FilterType::Bell, rate, 95.0, 0.8, 2.0 * warmth);
    const auto loss = SvfCoeffs::make (FilterType::LowPass, rate, 20000.0 - 8000.0 * warmth, 0.6);
    const auto dc = SvfCoeffs::make (FilterType::HighPass, rate, 8.0, 0.7071);
    const auto airHp = SvfCoeffs::make (FilterType::HighPass, rate, p[P::air_freq], 0.7071);

    oversampler.process (l, r, n, [&] (float* a, float* b, int count)
    {
        drive.begin (driveGain, count);
        trim.begin (trimTarget, count);
        analogMix.begin (mixTarget, count);
        air.begin (p[P::air_amount] * 0.01f, count);
        if (digital == 1)
            digitalAmount.begin (amount, count);

        float* channels[] = { a, b };
        for (int i = 0; i < count; ++i)
        {
            const float g = drive.next(), t = trim.next(), m = analogMix.next(), e = air.next();
            const float fold = digital == 1 ? digitalAmount.next() : 0.0f;

            for (size_t ch = 0; ch < 2; ++ch)
            {
                const float x = channels[ch][i];
                float y;
                if (tape)
                {
                    // 고역을 올려 먼저 포화시킨 뒤 되돌림. 테이프의 고역 압축과 헤드 범프를 근사함(히스테리시스는 생략).
                    y = deemphasis[ch].process (tapeShape (emphasis[ch].process (x * g, pre)), post);
                    y = rolloff[ch].process (headBump[ch].process (y, bump), loss);
                }
                else
                {
                    y = dcBlock[ch].process (tubeShape (x * g), dc);
                }
                y = x + m * (y * t - x);

                if (fold > 0.0f)
                {
                    const float limit = 1.0f - 0.92f * fold;
                    y += std::min (1.0f, fold * 10.0f) * (foldback (y, limit) - y);
                }

                // 고역만 뽑아 배음을 만든 뒤 다시 고역만 남겨 더함.
                const float high = airIn[ch].process (y, airHp);
                const float harmonics = airOut[ch].process (std::tanh (6.0f * high) * 0.25f, airHp);
                channels[ch][i] = y + e * (0.9f * high + harmonics);
            }
        }
    });

    // 비트크러시와 샘플레이트 감소는 앨리어싱 자체가 효과라 오버샘플링하지 않음.
    if (digital >= 2)
    {
        digitalAmount.begin (amount, n);
        float* channels[] = { l, r };
        for (int i = 0; i < n; ++i)
        {
            const float amt = digitalAmount.next();
            const float blend = std::min (1.0f, amt * 20.0f);
            if (digital == 2)
            {
                const float levels = std::exp2 (15.0f - 13.0f * amt);
                for (auto* ch : channels)
                    ch[i] += blend * (std::round (ch[i] * levels) / levels - ch[i]);
            }
            else
            {
                const float target = 48000.0f * std::pow (1500.0f / 48000.0f, amt);
                holdPhase += std::min (1.0f, target / (float) fs);
                if (holdPhase >= 1.0f)
                {
                    holdPhase -= 1.0f;
                    held = { l[i], r[i] };
                }
                l[i] += blend * (held[0] - l[i]);
                r[i] += blend * (held[1] - r[i]);
            }
        }
    }
}

//==============================================================================
void DeEsserStage::prepare (double sampleRate)
{
    fs = sampleRate;
    crossover.prepare ({ fs, (juce::uint32) maxChunk, 2 });
    reset();
}

void DeEsserStage::reset() noexcept
{
    crossover.reset();
    highPower = fullPower = gainDb = reduction = 0.0f;
}

void DeEsserStage::process (float* l, float* r, int n, const ProcessInfo& info) noexcept
{
    const auto& p = info.params;
    const bool wideband = p.choice (P::ds_mode) == 1, listen = p.on (P::ds_listen);
    const float threshold = p[P::ds_thresh], range = p[P::ds_range];
    const float fastCoeff = timeCoeff (0.002, fs), slowCoeff = timeCoeff (0.03, fs);
    const float attack = timeCoeff (0.001, fs), release = timeCoeff (0.04, fs);

    crossover.setCutoffFrequency (std::min (p[P::ds_freq], (float) fs * 0.45f));
    reduction = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        float low[2], high[2];
        crossover.processSample (0, l[i], low[0], high[0]);
        crossover.processSample (1, r[i], low[1], high[1]);
        const float full[] = { low[0] + high[0], low[1] + high[1] };

        const float hp = high[0] * high[0] + high[1] * high[1];
        const float fp = full[0] * full[0] + full[1] * full[1];
        highPower = hp + fastCoeff * (highPower - hp);
        fullPower = fp + slowCoeff * (fullPower - fp);

        float target = 0.0f;
        if (highPower > 1.0e-7f)
        {
            const float ratioDb = powerToDb (highPower) - powerToDb (std::max (fullPower, highPower));
            target = -juce::jlimit (0.0f, range, ratioDb - threshold);
        }
        gainDb = target + (target < gainDb ? attack : release) * (gainDb - target);
        reduction = std::min (reduction, gainDb);

        const float g = dbToGain (gainDb);
        if (listen)
        {
            l[i] = high[0] * g;
            r[i] = high[1] * g;
        }
        else
        {
            l[i] = wideband ? full[0] * g : low[0] + high[0] * g;
            r[i] = wideband ? full[1] * g : low[1] + high[1] * g;
        }
    }
}

//==============================================================================
void EqStage::prepare (double sampleRate)
{
    fs = sampleRate;
    linear.prepare (fs);
    reset();
}

void EqStage::reset() noexcept
{
    for (auto& f : filters)
        resetAll (f);
    linear.reset();
}

void EqStage::configure (const ParamBank& p) noexcept
{
    const int next = p.choice (P::eq_mode);
    if (next != mode)
        reset();
    mode = next;
}

void EqStage::process (float* l, float* r, int n, const ProcessInfo& info) noexcept
{
    const auto coeffs = makeCoeffs ([&] (P id) { return (double) info.params[id]; }, mode, fs);

    if (mode == LinearPhase)
    {
        linear.process (l, r, n, coeffs);
        return;
    }

    float* channels[] = { l, r };
    for (size_t b = 0; b < numEqBands; ++b)
        for (size_t ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                channels[ch][i] = filters[b][ch].process (channels[ch][i], coeffs[b]);
}

} // namespace refvox
