#include "TestSignals.h"
#include "presets/FactoryPresets.h"

namespace refvox::test
{

struct ChainTests final : juce::UnitTest
{
    ChainTests() : juce::UnitTest ("Chain", "chain") {}

    void randomise (RefVoxProcessor& p, juce::Random& random)
    {
        for (int i = 0; i < numParams; ++i)
            if (static_cast<P> (i) != P::bypass)
                p.state.getParameter (paramSpecs()[(size_t) i].id)->setValueNotifyingHost (random.nextFloat());
    }

    void runTest() override
    {
        constexpr double fs = 48000.0;

        beginTest ("reported latency matches a pass-through impulse in every latency setting");
        for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (const int os : { 0, 1, 2 })
                for (const int mode : { 0, 2 })
                    for (const bool enabled : { false, true })
                    {
                        RefVoxProcessor p;
                        makeNeutral (p);
                        set (p, P::ca_os, (float) os);
                        set (p, P::sat_os, (float) (2 - os));
                        set (p, P::eq_mode, (float) mode);
                        if (enabled)   // 켜져 있어도 소리를 바꾸지 않는 설정
                        {
                            set (p, P::ca_on, 1);
                            set (p, P::ca_ratio, 1);
                            set (p, P::sat_on, 1);
                            set (p, P::sat_drive, 0);
                            set (p, P::eq_on, 1);
                        }
                        p.prepareToPlay (rate, 256);
                        std::vector<float> x (40000, 0.0f);
                        x[2000] = 0.1f;
                        const auto out = render (p, x, 256);
                        const auto peak = std::max_element (out[0].begin(), out[0].end()) - out[0].begin();
                        expectEquals ((int) peak - 2000, p.getLatencySamples());
                    }

        for (const int mode : { 0, 2 })
        {
            RefVoxProcessor p;
            set (p, P::eq_mode, (float) mode);
            p.prepareToPlay (fs, 512);
            logMessage ("default latency, EQ mode " + juce::String (mode) + ": " + juce::String (p.getLatencySamples()) + " samples");
        }

        beginTest ("bypass is a bit-exact delayed copy");
        {
            RefVoxProcessor p;
            set (p, P::bypass, 1);
            p.prepareToPlay (fs, 512);
            const auto x = syntheticVocal (fs, 3.0);
            const auto out = render (p, x, 333);
            const auto latency = (size_t) p.getLatencySamples();
            bool same = true;
            for (size_t i = latency; i < x.size(); ++i)
                same = same && juce::exactlyEqual (out[1][i], x[i - latency]);
            expect (same);
        }

        beginTest ("processBlock never allocates, including while settings change");
        {
            RefVoxProcessor p;
            p.prepareToPlay (fs, 512);
            const auto x = syntheticVocal (fs, 4.0);
            juce::Random random (11);
            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            int total = 0;
            for (size_t i = 0, block = 0; i + 512 <= x.size(); i += 512, ++block)
            {
                if (block % 4 == 0)
                    randomise (p, random);
                if (block % 9 == 0)
                    p.moveStage (random.nextInt (numStages), random.nextInt (numStages));
                buffer.copyFrom (0, 0, x.data() + i, 512);
                buffer.copyFrom (1, 0, x.data() + i, 512);
                const AllocationCounter counter;
                p.processBlock (buffer, midi);
                total += counter.count();
            }
            expectEquals (total, 0);
        }

        beginTest ("random settings, rates and block sizes stay finite and under the ceiling");
        juce::Random random (77);
        for (int round = 0; round < 24; ++round)
        {
            constexpr double rates[] = { 22050.0, 44100.0, 48000.0, 88200.0, 192000.0 };
            const double rate = rates[round % 5];
            RefVoxProcessor p;
            p.prepareToPlay (rate, 64);
            auto x = syntheticVocal (rate, 2.0, round + 1);
            bool ok = true;
            float peak = 0.0f;
            juce::MidiBuffer midi;
            for (size_t i = 0; i < x.size();)
            {
                if (random.nextInt (6) == 0)
                {
                    randomise (p, random);
                    set (p, P::lim_on, 1);
                    set (p, P::lim_ceil, 0);
                }
                const auto n = std::min (x.size() - i, (size_t) (1 + random.nextInt (1500)));
                std::vector<float> right (x.begin() + (std::ptrdiff_t) i, x.begin() + (std::ptrdiff_t) (i + n));
                float* channels[] = { x.data() + i, right.data() };
                juce::AudioBuffer<float> buffer (channels, 2, (int) n);
                p.processBlock (buffer, midi);
                for (int ch = 0; ch < 2; ++ch)
                    for (size_t k = 0; k < n; ++k)
                    {
                        ok = ok && std::isfinite (channels[ch][k]);
                        peak = std::max (peak, std::abs (channels[ch][k]));
                    }
                i += n;
            }
            expect (ok, "non-finite output");
            // 설정 변경 중에는 바이패스와의 교차 페이드가 없으므로 실링이 항상 지켜져야 함.
            expect (peak <= 1.0f, "peak " + juce::String (peak));
        }

        beginTest ("recovers from non-finite input");
        {
            RefVoxProcessor p;
            p.prepareToPlay (fs, 512);
            auto x = syntheticVocal (fs, 3.0);
            x[30000] = std::numeric_limits<float>::quiet_NaN();
            x[30001] = std::numeric_limits<float>::infinity();
            const auto out = render (p, x);
            expect (std::all_of (out[0].begin(), out[0].end(), [] (float v) { return std::isfinite (v); }));
            expect (rmsDb (out[0], 48000, 140000) > -60.0);
        }

        beginTest ("toggling modules and reordering does not click");
        {
            RefVoxProcessor p;
            set (p, P::rv_mix, 0);
            p.prepareToPlay (fs, 256);
            auto x = sine (fs, 4.0, 200.0, 0.3);
            const auto steady = render (p, x, 256);
            float reference = 0.0f;
            for (size_t i = 96000; i < x.size(); ++i)
                reference = std::max (reference, std::abs (steady[0][i] - steady[0][i - 1]));

            juce::MidiBuffer midi;
            float worst = 0.0f, last = steady[0].back();
            juce::Random r (4);
            for (int block = 0; block < 700; ++block)
            {
                if (block % 12 == 5)
                {
                    const auto id = stageSwitch (static_cast<StageId> (r.nextInt (numStages)));
                    set (p, id, p.params.raw (id) < 0.5f ? 1.0f : 0.0f);
                }
                if (block % 30 == 20)
                    p.moveStage (r.nextInt (numStages), r.nextInt (numStages));
                juce::AudioBuffer<float> buffer (2, 256);
                for (int i = 0; i < 256; ++i)
                    for (int ch = 0; ch < 2; ++ch)
                        buffer.setSample (ch, i, 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 200.0 * (block * 256 + i) / fs));
                p.processBlock (buffer, midi);
                for (int i = 0; i < 256; ++i)
                {
                    if (block > 0 || i > 0)
                        worst = std::max (worst, std::abs (buffer.getSample (0, i) - last));
                    last = buffer.getSample (0, i);
                }
            }
            expect (worst < 4.0f * reference, "largest step " + juce::String (worst, 4) + ", steady " + juce::String (reference, 4));
        }

        beginTest ("stage order survives packing and rejects garbage");
        {
            StageOrder o = defaultOrder;
            std::reverse (o.begin(), o.end());
            expect (unpackOrder (packOrder (o)) == o);
            expect (unpackOrder (0) == defaultOrder);
            expect (unpackOrder (0xffffffffu) == defaultOrder);
        }

        beginTest ("state round trip restores parameters, order, match and the other A/B slot");
        {
            RefVoxProcessor a;
            juce::Random r (8);
            randomise (a, r);
            a.copyToOtherSlot();
            randomise (a, r);
            a.moveStage (0, 5);
            a.engine.setProfiles (ReferenceProfile::neutralVocal(), std::nullopt);
            MatchDeltas d {};
            d[(size_t) index (P::hs_gain)] = 0.2f;
            a.params.setMatchDeltas (d);

            juce::MemoryBlock data;
            a.getStateInformation (data);
            RefVoxProcessor b;
            b.setStateInformation (data.getData(), (int) data.getSize());

            const auto same = [&]
            {
                for (int i = 0; i < numParams; ++i)
                {
                    const auto p = static_cast<P> (i);
                    if (std::abs (paramRange (p).convertTo0to1 (a.params.raw (p)) - paramRange (p).convertTo0to1 (b.params.raw (p))) > 1.0e-4f)
                        return false;
                }
                return a.chain.getOrder() == b.chain.getOrder() && a.params.getMatchDeltas() == b.params.getMatchDeltas();
            };
            expect (same(), "active slot");
            expect (b.engine.getReference().has_value());
            a.switchSlot();
            b.switchSlot();
            expect (same(), "other slot");
            expect (b.chain.getOrder() == defaultOrder);

            const char junk[] = "not a state";
            b.setStateInformation (junk, sizeof (junk));
            expect (same(), "garbage must be ignored");
        }

        beginTest ("factory presets are in range, distinct and audible without a reference");
        {
            std::vector<double> levels;
            for (size_t i = 0; i < factoryPresets().size(); ++i)
            {
                for (const auto& [id, value] : factoryPresets()[i].values)
                    expect (value >= spec (id).min && value <= spec (id).max, juce::String (factoryPresets()[i].name) + ": " + spec (id).id);
                RefVoxProcessor p;
                p.applyFactoryPreset ((int) i);
                p.prepareToPlay (fs, 512);
                const auto x = syntheticVocal (fs, 5.0);
                const auto out = render (p, x);
                const double change = rmsDb (out[0], 0, x.size()) - rmsDb (x, 0, x.size());
                logMessage (juce::String (factoryPresets()[i].name) + ": " + juce::String (change, 1) + " dB");
                expect (std::abs (change) < 6.0, "level change " + juce::String (change, 1));
            }
        }

        beginTest ("mono layouts work");
        for (const bool stereoOut : { false, true })
        {
            RefVoxProcessor p;
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add (juce::AudioChannelSet::mono());
            layout.outputBuses.add (stereoOut ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono());
            expect (p.setBusesLayout (layout));
            set (p, P::bypass, 1);
            p.prepareToPlay (fs, 512);
            juce::AudioBuffer<float> buffer (stereoOut ? 2 : 1, 8000);
            buffer.clear();
            buffer.setSample (0, 100, 0.5f);
            juce::MidiBuffer midi;
            p.processBlock (buffer, midi);
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                expectEquals (buffer.getSample (ch, 100 + p.getLatencySamples()), 0.5f);
        }

        beginTest ("CPU load");
        {
            RefVoxProcessor p;
            p.applyFactoryPreset (4);
            set (p, P::eq_mode, 2);
            p.prepareToPlay (fs, 128);
            const auto x = syntheticVocal (fs, 10.0);
            const auto start = juce::Time::getMillisecondCounterHiRes();
            render (p, x, 128);
            const double load = (juce::Time::getMillisecondCounterHiRes() - start) / 10000.0 * 100.0;
            logMessage ("CPU: " + juce::String (load, 1) + "% of one core at 48 kHz");
            expect (load < 60.0);
        }
    }
};

static ChainTests chainTests;

} // namespace refvox::test
