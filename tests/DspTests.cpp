#include "TestSignals.h"

namespace refvox::test
{

struct DspTests final : juce::UnitTest
{
    DspTests() : juce::UnitTest ("DSP", "dsp") {}

    static constexpr double fs = 48000.0;

    void expectNear (double actual, double expected, double tolerance, const juce::String& what)
    {
        expect (std::abs (actual - expected) <= tolerance,
                what + ": " + juce::String (actual, 3) + ", expected " + juce::String (expected, 3) + " +- " + juce::String (tolerance, 3));
    }

    /** 켤 모듈 하나만 남기고 사인파를 넣어 정상 상태의 레벨 변화를 잼. */
    double steadyGainDb (RefVoxProcessor& p, double frequency, double amplitude)
    {
        p.prepareToPlay (fs, 512);
        const auto in = sine (fs, 2.0, frequency, amplitude);
        const auto out = render (p, in);
        return rmsDb (out[0], (size_t) (1.2 * fs), (size_t) (1.8 * fs)) - rmsDb (in, (size_t) (1.2 * fs), (size_t) (1.8 * fs));
    }

    void runTest() override
    {
        beginTest ("limiter never exceeds the ceiling");
        for (const double rate : { 44100.0, 96000.0 })
        {
            RefVoxProcessor p;
            makeNeutral (p);
            set (p, P::lim_on, 1);
            set (p, P::lim_ceil, -3);
            set (p, P::in_trim, 18);
            p.prepareToPlay (rate, 512);
            auto x = syntheticVocal (rate, 6.0);
            juce::Random random (5);
            for (size_t i = 0; i < x.size(); i += 997)
                x[i] = random.nextBool() ? 1.0f : -1.0f;
            const auto out = render (p, x);
            float peak = 0.0f;
            for (size_t i = 2000; i < x.size(); ++i)
                peak = std::max (peak, std::abs (out[0][i]));
            expect (peak <= dbToGain (-3.0f), "peak " + juce::String (gainToDb (peak), 4));
            expect (peak > dbToGain (-3.2f), "limiter should reach the ceiling");
        }

        beginTest ("EQ matches its magnitude response in every mode");
        for (int mode = 0; mode < 3; ++mode)
            for (const double f : { 120.0, 900.0, 3000.0, 12000.0 })
            {
                RefVoxProcessor p;
                makeNeutral (p);
                set (p, P::eq_on, 1);
                set (p, P::eq_mode, (float) mode);
                set (p, P::ls_gain, 5);
                set (p, P::b2_gain, -7);
                set (p, P::b3_gain, 6);
                set (p, P::hs_gain, -4);
                const auto coeffs = EqStage::makeCoeffs ([&] (P id) { return (double) p.params.raw (id); }, mode, fs);
                double expected = 0.0;
                for (auto& c : coeffs)
                    expected += 20.0 * std::log10 (c.magnitude (f, fs));
                expectNear (steadyGainDb (p, f, 0.1), expected, 0.15, "mode " + juce::String (mode) + " at " + juce::String (f));
            }

        beginTest ("linear phase EQ is symmetric around its latency");
        {
            RefVoxProcessor p;
            makeNeutral (p);
            set (p, P::eq_on, 1);
            set (p, P::eq_mode, 2);
            set (p, P::b3_gain, 9);
            p.prepareToPlay (fs, 512);
            std::vector<float> x (16384, 0.0f);
            x[4000] = 0.25f;
            const auto out = render (p, x);
            const auto centre = (size_t) (4000 + p.getLatencySamples());
            double difference = 0.0;
            for (size_t k = 1; k < 400; ++k)
                difference = std::max (difference, (double) std::abs (out[0][centre + k] - out[0][centre - k]));
            expect (difference < 2.0e-5, "asymmetry " + juce::String (difference, 7));
            expect (out[0][centre] > 0.25f);
        }

        beginTest ("compressors follow the static curve");
        {
            RefVoxProcessor a;
            makeNeutral (a);
            set (a, P::ca_on, 1);
            set (a, P::ca_thresh, -30);
            set (a, P::ca_ratio, 4);
            // 사인파 RMS는 -13 dBFS이므로 17 dB 초과분의 3/4이 줄어야 함.
            expectNear (steadyGainDb (a, 1000.0, dbToGain (-10.0f)), -12.75, 0.8, "opto");

            RefVoxProcessor b;
            makeNeutral (b);
            set (b, P::cb_on, 1);
            set (b, P::cb_thresh, -30);
            set (b, P::cb_ratio, 4);
            expectNear (steadyGainDb (b, 1000.0, dbToGain (-10.0f)), -12.75, 0.4, "vca");

            RefVoxProcessor f;
            makeNeutral (f);
            set (f, P::ca_on, 1);
            set (f, P::ca_model, 1);
            set (f, P::ca_thresh, -30);
            set (f, P::ca_ratio, 8);
            set (f, P::ca_attack, 0.1f);
            set (f, P::ca_release, 200);
            expectNear (steadyGainDb (f, 1000.0, dbToGain (-10.0f)), -17.5, 1.2, "fet");
        }

        beginTest ("de-esser reacts to sibilance and leaves vowels alone, at any level");
        for (const float level : { -6.0f, -26.0f })
            for (const int mode : { 0, 1 })
            {
                RefVoxProcessor p;
                makeNeutral (p);
                set (p, P::ds_on, 1);
                set (p, P::ds_mode, (float) mode);
                set (p, P::ds_thresh, -12);
                set (p, P::ds_range, 10);
                expectNear (steadyGainDb (p, 14000.0, dbToGain (level)), -10.0, 0.5, "sibilance");
                expectNear (steadyGainDb (p, 500.0, dbToGain (level)), 0.0, 0.1, "vowel");
            }

        beginTest ("resonance tamer cuts a narrow peak only");
        {
            RefVoxProcessor p;
            makeNeutral (p);
            set (p, P::rep_on, 1);
            set (p, P::rep_depth, 100);
            set (p, P::rep_hpf, 20);
            expect (steadyGainDb (p, 2500.0, 0.3) < -4.0, "resonance should be reduced");

            p.prepareToPlay (fs, 512);
            juce::Random random (3);
            std::vector<float> noise ((size_t) fs * 2);
            float pink = 0.0f;
            for (auto& v : noise)
                v = pink = 0.9f * pink + 0.05f * (random.nextFloat() - 0.5f);
            const auto out = render (p, noise);
            expectNear (rmsDb (out[0], 48000, 90000) - rmsDb (noise, 48000, 90000), 0.0, 0.7, "broadband");
        }

        beginTest ("LUFS meter reads the BS.1770 reference tone");
        for (const double rate : { 44100.0, 48000.0, 96000.0 })
        {
            LufsMeter meter;
            meter.prepare (rate);
            const auto x = sine (rate, 5.0, 997.0, dbToGain (-23.0f));
            meter.process (x.data(), x.data(), (int) x.size());
            expectNear (meter.integrated, -23.0, 0.1, "integrated");
            expectNear (meter.momentary, -23.0, 0.1, "momentary");
            expectNear (meter.shortTerm, -23.0, 0.1, "short term");
        }

        beginTest ("saturation adds harmonics without a big level jump");
        for (const int model : { 0, 1 })
        {
            RefVoxProcessor p;
            makeNeutral (p);
            set (p, P::sat_on, 1);
            set (p, P::sat_model, (float) model);
            set (p, P::sat_drive, 12);
            expectNear (steadyGainDb (p, 440.0, 0.25), 0.0, 1.6, "level");
            const auto out = render (p, sine (fs, 1.0, 1000.0, 0.25));
            const auto harmonic = [&] (double f)
            {
                double re = 0.0, im = 0.0;
                for (size_t i = 24000; i < 48000; ++i)
                {
                    re += out[0][i] * std::cos (juce::MathConstants<double>::twoPi * f * (double) i / fs);
                    im += out[0][i] * std::sin (juce::MathConstants<double>::twoPi * f * (double) i / fs);
                }
                return 20.0 * std::log10 (std::hypot (re, im) / 12000.0 + 1.0e-12);
            };
            const double fundamental = harmonic (1000.0);
            expect (harmonic (3000.0) > fundamental - 45.0, "third harmonic");
            const double second = harmonic (2000.0) - fundamental;
            expect (model == 0 ? second > -45.0 : second < -70.0, "second harmonic " + juce::String (second, 1));
            expect (harmonic (7300.0) < fundamental - 85.0, "no aliasing at an inharmonic frequency");
        }

        beginTest ("reverb decays at the requested time and shimmer stays stable");
        for (const float decay : { 0.6f, 1.5f, 4.0f })
            for (const int type : { 0, 1, 2 })
            {
                RefVoxProcessor p;
                makeNeutral (p);
                set (p, P::sp_on, 1);
                set (p, P::rv_type, (float) type);
                set (p, P::rv_decay, decay);
                set (p, P::rv_damp, 18000);
                set (p, P::rv_mix, 100);
                p.prepareToPlay (fs, 512);
                auto x = sine (fs, 0.5 + 1.2 * decay, 400.0, 0.3);
                std::fill (x.begin() + 24000, x.end(), 0.0f);
                juce::Random random (9);
                for (size_t i = 0; i < 24000; ++i)
                    x[i] = 0.3f * (random.nextFloat() - 0.5f);
                const auto out = render (p, x);
                const auto at = [&] (double s) { const auto i = (size_t) ((0.5 + s) * fs); return rmsDb (out[0], i, i + 2400); };
                const double slope = (at (0.15 + 0.5 * decay) - at (0.15)) / (0.5 * decay);
                expectNear (-60.0 / slope, decay, 0.3 * decay, "RT60 type " + juce::String (type));
            }
        {
            RefVoxProcessor p;
            makeNeutral (p);
            set (p, P::sp_on, 1);
            set (p, P::rv_decay, 10);
            set (p, P::rv_shim, 100);
            set (p, P::rv_mix, 100);
            set (p, P::rv_damp, 18000);
            set (p, P::dl_fb, 95);
            set (p, P::dl_mix, 100);
            p.prepareToPlay (fs, 512);
            const auto out = render (p, sine (fs, 40.0, 330.0, 0.25));
            const double early = rmsDb (out[0], (size_t) (15 * fs), (size_t) (20 * fs)), late = rmsDb (out[0], (size_t) (35 * fs), (size_t) (40 * fs));
            expect (std::isfinite (late) && late < early + 3.0 && late < 15.0, "level " + juce::String (early, 1) + " -> " + juce::String (late, 1));
        }

        beginTest ("delay lands on the requested time");
        for (const bool sync : { false, true })
        {
            RefVoxProcessor p;
            makeNeutral (p);
            set (p, P::sp_on, 1);
            set (p, P::rv_mix, 0);
            set (p, P::dl_mix, 50);
            set (p, P::dl_pp, 0);
            set (p, P::dl_time, 250);
            set (p, P::dl_sync, sync ? 1.0f : 0.0f);
            set (p, P::dl_div, 4);   // 플레이헤드가 없으면 120 BPM이라 1/4은 500 ms임.
            p.prepareToPlay (fs, 512);
            std::vector<float> x (48000, 0.0f);
            x[1000] = 0.5f;
            const auto out = render (p, x);
            const auto from = out[0].begin() + 6000;
            const auto peak = std::max_element (from, out[0].end(), [] (float a, float b) { return std::abs (a) < std::abs (b); }) - out[0].begin();
            expectNear ((double) peak - 1000.0 - p.getLatencySamples(), sync ? 24000.0 : 12000.0, 6.0, "echo position");
        }

        beginTest ("micro pitch shifts by the requested cents");
        {
            MicroPitchEngine engine;
            engine.prepare (fs);
            GranularShifter shifter;
            shifter.prepare (fs, 0.045, 0.06);
            const auto x = sine (fs, 2.0, 1000.0, 0.5);
            std::vector<float> y (x.size());
            const float ratio = std::pow (2.0f, 50.0f / 1200.0f);
            for (size_t i = 0; i < x.size(); ++i)
                y[i] = shifter.process (x[i], ratio, 100.0f);
            int crossings = 0;
            for (size_t i = 48000; i < 96000; ++i)
                crossings += y[i - 1] < 0.0f && y[i] >= 0.0f ? 1 : 0;
            expectNear (crossings, 1000.0 * ratio, 25.0, "frequency");
        }
    }
};

static DspTests dspTests;

} // namespace refvox::test
