#include "TestSignals.h"
#include "analysis/ReferenceAnalyzer.h"

namespace refvox::test
{

struct AnalysisTests final : juce::UnitTest
{
    AnalysisTests() : juce::UnitTest ("Analysis", "analysis") {}

    static constexpr double fs = 48000.0;

    ReferenceProfile analyse (const std::vector<float>& l, const std::vector<float>& r)
    {
        ReferenceProfile p;
        PassThroughIsolator whole;
        const auto result = ReferenceAnalyzer::analyze (toAudio (l, r, fs), whole, p, [] { return false; });
        expect (result.wasOk(), result.getErrorMessage());
        return p;
    }

    void expectNear (double actual, double expected, double tolerance, const juce::String& what)
    {
        logMessage (what + ": " + juce::String (actual, 2) + " (expected " + juce::String (expected, 2) + ")");
        expect (std::abs (actual - expected) <= tolerance, what);
    }

    static double eqDifference (const ReferenceProfile& a, const ReferenceProfile& b)
    {
        double sum = 0.0, mean = 0.0;
        int count = 0;
        for (int i = 0; i < numLtasBands; ++i)
            if (const double f = ltasFrequency (i); f > 150.0 && f < 10000.0)
            {
                mean += a.tone.ltasDb[(size_t) i] - b.tone.ltasDb[(size_t) i];
                ++count;
            }
        mean /= count;
        for (int i = 0; i < numLtasBands; ++i)
            if (const double f = ltasFrequency (i); f > 150.0 && f < 10000.0)
                sum += juce::square (a.tone.ltasDb[(size_t) i] - b.tone.ltasDb[(size_t) i] - mean);
        return std::sqrt (sum / count);
    }

    void runTest() override
    {
        beginTest ("dry vocal analyses cleanly");
        const auto dry = syntheticVocal (fs, 30.0);
        const auto source = analyse (dry, dry);

        beginTest ("profile survives JSON and rejects bad documents");
        {
            ReferenceProfile copy;
            expect (ReferenceProfile::fromJson (source.toJson(), copy).wasOk());
            for (size_t i = 0; i < numLtasBands; ++i)
                expectWithinAbsoluteError (copy.tone.ltasDb[i], source.tone.ltasDb[i], 1.0e-6);
            expectWithinAbsoluteError (copy.space.decaySeconds, source.space.decaySeconds, 1.0e-6);

            expect (ReferenceProfile::fromJson ("{}", copy).failed());
            expect (ReferenceProfile::fromJson ("[1, 2", copy).failed());
            expect (ReferenceProfile::fromJson (source.toJson().replace ("\"schemaVersion\": 1", "\"schemaVersion\": 99"), copy).failed());
            auto broken = source.toVar();
            broken["dynamics"].getDynamicObject()->setProperty ("spreadDb", "loud");
            expect (ReferenceProfile::fromVar (broken, copy).failed());
            broken = source.toVar();
            broken["tone"]["ltasDb"].getArray()->remove (3);
            expect (ReferenceProfile::fromVar (broken, copy).failed());
        }

        beginTest ("space: decay and tail level follow the reverb that was applied");
        logMessage ("dry: RT60 " + juce::String (source.space.decaySeconds, 2) + ", tail " + juce::String (source.space.tailLevelDb, 1));
        expect (source.space.decaySeconds < 0.35 || source.space.tailLevelDb < -45.0, "a dry voice must not look reverberant");
        for (const float decay : { 0.8f, 1.5f, 3.0f })
            for (const float mix : { 6.0f, 15.0f, 30.0f })
            {
                RefVoxProcessor p;
                makeNeutral (p);
                set (p, P::sp_on, 1);
                set (p, P::rv_decay, decay);
                set (p, P::rv_mix, mix);
                p.prepareToPlay (fs, 512);
                const auto wet = render (p, dry);
                const auto profile = analyse (wet[0], wet[1]);
                expectNear (profile.space.decaySeconds, decay, 0.35 * decay, "RT60 at mix " + juce::String (mix));

                const auto result = MatchMapper::map (profile, source, {});
                expectNear (result.targets[(size_t) index (P::rv_mix)]->value, mix, 0.45 * mix, "mix (tail " + juce::String (profile.space.tailLevelDb, 1) + " dB)");
            }

        beginTest ("space: high frequency damping is ordered");
        {
            double last = 0.0;
            for (const float damp : { 2000.0f, 5000.0f, 14000.0f })
            {
                RefVoxProcessor p;
                makeNeutral (p);
                set (p, P::sp_on, 1);
                set (p, P::rv_decay, 2.0f);
                set (p, P::rv_mix, 25);
                set (p, P::rv_damp, damp);
                p.prepareToPlay (fs, 512);
                const auto wet = render (p, dry);
                const auto profile = analyse (wet[0], wet[1]);
                const double mapped = MatchMapper::map (profile, source, {}).targets[(size_t) index (P::rv_damp)]->value;
                logMessage ("damping " + juce::String (damp) + ": ratio " + juce::String (profile.space.highDecayRatio, 2) + " -> " + juce::String (mapped));
                expect (mapped > last);
                last = mapped;
            }
        }

        beginTest ("space: a clear echo is found and absent echoes are not invented");
        {
            expectEquals (source.space.delayMs, 0.0);
            for (const float ms : { 180.0f, 375.0f })
            {
                RefVoxProcessor p;
                makeNeutral (p);
                set (p, P::sp_on, 1);
                set (p, P::rv_mix, 0);
                set (p, P::dl_time, ms);
                set (p, P::dl_mix, 15);
                set (p, P::dl_pp, 0);
                p.prepareToPlay (fs, 512);
                const auto wet = render (p, dry);
                expectNear (analyse (wet[0], wet[1]).space.delayMs, ms, 4.0, "delay ms");
            }
        }

        beginTest ("EQ: matching moves the spectrum to the reference");
        for (const int mode : { 0, 1, 2 })
        {
            RefVoxProcessor maker;
            makeNeutral (maker);
            set (maker, P::eq_on, 1);
            set (maker, P::eq_mode, 1);
            set (maker, P::ls_gain, -3);
            set (maker, P::b2_freq, 1100);
            set (maker, P::b2_gain, -4);
            set (maker, P::b3_gain, 5);
            set (maker, P::hs_gain, 5);
            maker.prepareToPlay (fs, 512);
            const auto target = render (maker, dry);
            const auto reference = analyse (target[0], target[1]);

            RefVoxProcessor p;
            makeNeutral (p);
            set (p, P::eq_on, 1);
            set (p, P::eq_mode, (float) mode);
            p.prepareToPlay (fs, 512);
            p.engine.setProfiles (reference, source);
            p.recomputeMatch();
            const auto matched = render (p, dry);
            const double before = eqDifference (reference, source), after = eqDifference (reference, analyse (matched[0], matched[1]));
            logMessage ("mode " + juce::String (mode) + ": LTAS error " + juce::String (before, 2) + " -> " + juce::String (after, 2) + " dB");
            expect (after < 0.25 * before);
        }

        beginTest ("dynamics: a compressed reference asks for compression, an equal one does not");
        {
            RefVoxProcessor maker;
            makeNeutral (maker);
            set (maker, P::ca_on, 1);
            set (maker, P::ca_thresh, -38);
            set (maker, P::ca_ratio, 8);
            set (maker, P::ca_attack, 1);
            set (maker, P::ca_release, 60);
            maker.prepareToPlay (fs, 512);
            const auto squashed = render (maker, dry);
            const auto reference = analyse (squashed[0], squashed[1]);
            logMessage ("spread " + juce::String (source.dynamics.spreadDb, 1) + " -> " + juce::String (reference.dynamics.spreadDb, 1)
                        + ", crest " + juce::String (source.dynamics.crestDb, 1) + " -> " + juce::String (reference.dynamics.crestDb, 1));

            const auto strong = MatchMapper::map (reference, source, {}), same = MatchMapper::map (source, source, {});
            expect (strong.targets[(size_t) index (P::ca_ratio)]->value > 1.8f);
            expectWithinAbsoluteError (same.targets[(size_t) index (P::ca_ratio)]->value, 1.0f, 0.01f);
            expect (strong.targets[(size_t) index (P::ca_ratio)]->value > strong.targets[(size_t) index (P::cb_ratio)]->value);

            RefVoxProcessor p;
            makeNeutral (p);
            set (p, P::ca_on, 1);
            set (p, P::cb_on, 1);
            p.prepareToPlay (fs, 512);
            p.engine.setProfiles (reference, source);
            p.recomputeMatch();
            const auto matched = render (p, dry);
            const auto result = analyse (matched[0], matched[1]);
            logMessage ("matched spread " + juce::String (result.dynamics.spreadDb, 1));
            expect (std::abs (result.dynamics.spreadDb - reference.dynamics.spreadDb) < std::abs (source.dynamics.spreadDb - reference.dynamics.spreadDb));
        }

        beginTest ("sibilance: a harsher source gets more de-essing");
        {
            const auto harsh = syntheticVocal (fs, 30.0, 1, 3.0);
            const auto harshProfile = analyse (harsh, harsh);
            expect (harshProfile.sibilance.averageDb > source.sibilance.averageDb + 3.0);
            const auto more = MatchMapper::map (source, harshProfile, {}), less = MatchMapper::map (source, source, {});
            expect (more.targets[(size_t) index (P::ds_range)]->value >= less.targets[(size_t) index (P::ds_range)]->value);
        }

        beginTest ("saturation: a driven reference raises drive");
        {
            RefVoxProcessor maker;
            makeNeutral (maker);
            set (maker, P::sat_on, 1);
            set (maker, P::sat_model, 1);
            set (maker, P::sat_drive, 18);
            maker.prepareToPlay (fs, 512);
            const auto driven = render (maker, dry);
            const auto reference = analyse (driven[0], driven[1]);
            logMessage ("top compression " + juce::String (source.saturation.topCompressionDb, 1) + " -> " + juce::String (reference.saturation.topCompressionDb, 1));
            expect (MatchMapper::map (reference, source, {}).targets[(size_t) index (P::sat_drive)]->value > 1.0f);
        }

        beginTest ("match amount 0 and section toggles restore the original sound; baking keeps it");
        {
            RefVoxProcessor plain, matched;
            for (auto* p : { &plain, &matched })
                p->prepareToPlay (fs, 512);
            auto reference = source;
            for (size_t i = 0; i < numLtasBands; ++i)
                reference.tone.ltasDb[i] += 0.4 * (double) i;
            reference.dynamics.spreadDb = std::max (0.0, reference.dynamics.spreadDb - 6.0);
            matched.engine.setProfiles (reference, source);
            matched.recomputeMatch();
            expect (matched.hasMatch());
            expect (std::abs (matched.params.effective (P::hs_gain) - matched.params.raw (P::hs_gain)) > 0.5f);

            const auto section = [&] (P id) { return std::abs (matched.params.effective (id) - matched.params.raw (id)); };
            set (matched, P::matchEq, 0);
            expectEquals (section (P::hs_gain), 0.0f);
            expect (section (P::ca_ratio) > 0.0f);
            set (matched, P::matchEq, 1);

            set (matched, P::matchAmount, 0);
            matched.prepareToPlay (fs, 512);
            const std::vector<float> part (dry.begin(), dry.begin() + 96000);
            expect (render (plain, part)[0] == render (matched, part)[0], "amount 0 must be identical");

            set (matched, P::matchAmount, 60);
            const float before = matched.params.effective (P::hs_gain);
            matched.bakeMatchIntoKnobs();
            expect (! matched.hasMatch());
            expectWithinAbsoluteError (matched.params.raw (P::hs_gain), before, 0.01f);
        }

        beginTest ("centre mask keeps the centre voice and rejects wide backing");
        {
            juce::Random random (21);
            std::vector<float> l = dry, r = dry, backing (dry.size());
            for (size_t i = 0; i < dry.size(); ++i)
            {
                backing[i] = 0.12f * (random.nextFloat() - 0.5f);
                l[i] += backing[i];
                r[i] -= backing[i];
            }
            CenterMaskIsolator mask;
            const auto voice = mask.isolate (toAudio (l, r, fs), [] { return false; });
            // 쉼표 구간에는 반주만 있으므로 그 레벨이 크게 줄어야 함.
            const double before = rmsDb (backing, 0, 12000), after = rmsDb (voice, 2000, 12000);
            expectNear (rmsDb (voice, 0, voice.size()), rmsDb (dry, 0, dry.size()), 2.5, "voice level");
            expect (after < before - 20.0, "backing " + juce::String (before, 1) + " -> " + juce::String (after, 1));

            auto audio = toAudio (l, r, fs);
            ReferenceProfile p;
            expect (ReferenceAnalyzer::analyze (audio, mask, p, [] { return false; }).wasOk());
            expect (p.space.confidence <= 0.5);
            expectEquals (p.isolation, juce::String ("center-mask"));
        }

        beginTest ("analysis rejects silence and stops when cancelled");
        {
            ReferenceProfile p;
            PassThroughIsolator whole;
            const std::vector<float> silence (480000, 0.0f);
            expect (ReferenceAnalyzer::analyze (toAudio (silence, silence, fs), whole, p, [] { return false; }).failed());
            expect (ReferenceAnalyzer::analyze (toAudio (dry, dry, fs), whole, p, [] { return true; }).failed());
        }

        beginTest ("decoder reads WAV and explains unsupported files");
        {
            const juce::TemporaryFile wav (".wav"), junk (".mp3");
            {
                std::unique_ptr<juce::OutputStream> stream = wav.getFile().createOutputStream();
                auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2).withBitsPerSample (24));
                const auto audio = toAudio (dry, dry, fs);
                expect (writer != nullptr && writer->writeFromAudioSampleBuffer (audio.buffer, 0, audio.buffer.getNumSamples()));
            }
            DecodedAudio decoded;
            const auto never = [] { return false; };
            expect (AudioDecoder().decode (wav.getFile(), decoded, never).wasOk());
            expectEquals (decoded.buffer.getNumSamples(), (int) dry.size());
            expectWithinAbsoluteError (decoded.buffer.getSample (1, 20000), dry[20000], 1.0e-5f);

            junk.getFile().replaceWithText ("this is not audio");
            const auto failed = AudioDecoder().decode (junk.getFile(), decoded, never);
            expect (failed.failed() && failed.getErrorMessage().contains ("WAV"));
        }

        beginTest ("engine: background load, learn and the automatic match");
        {
            const juce::TemporaryFile wav (".wav");
            {
                std::unique_ptr<juce::OutputStream> stream = wav.getFile().createOutputStream();
                auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2).withBitsPerSample (16));
                const auto audio = toAudio (dry, dry, fs);
                writer->writeFromAudioSampleBuffer (audio.buffer, 0, audio.buffer.getNumSamples());
            }
            RefVoxProcessor p;
            p.prepareToPlay (fs, 512);
            const auto pump = [&] (auto&& done)
            {
                for (int i = 0; i < 1000 && ! done(); ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
                return done();
            };
            expect (p.engine.loadReference (wav.getFile(), ReferenceMatchEngine::Material::VocalOnly));
            expect (! p.engine.loadReference (wav.getFile(), ReferenceMatchEngine::Material::VocalOnly), "second request while busy");
            expect (pump ([&] { return ! p.engine.isBusy() && p.hasMatch(); }), p.engine.getStatus());

            expect (p.engine.startLearning (fs));
            expect (pump ([&] { return p.chain.tap.active.load(); }));
            // FIFO보다 작은 4초씩 한꺼번에 넣음. 마지막 묶음은 기다리지 않고 바로 끝내므로, 남은 샘플을 버리면 실패함.
            constexpr size_t burst = 4 * 48000, total = 3 * burst;
            for (size_t i = 0; i < total; i += burst)
            {
                render (p, { dry.begin() + (std::ptrdiff_t) i, dry.begin() + (std::ptrdiff_t) (i + burst) });
                const double pushed = (double) (i + burst) / fs;
                if (i + burst < total)
                    expect (pump ([&] { return p.engine.getProgress() * ReferenceMatchEngine::maxLearnSeconds > pushed - 0.01; }), "FIFO was not drained");
            }
            p.engine.stopLearning();
            expect (pump ([&] { return p.engine.getSource().has_value(); }), p.engine.getStatus());
            if (const auto learned = p.engine.getSource())
                expectWithinAbsoluteError (learned->durationSeconds, (double) total / fs, 1.0e-6);
        }
    }
};

static AnalysisTests analysisTests;

} // namespace refvox::test
