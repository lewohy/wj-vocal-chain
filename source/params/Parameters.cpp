#include "Parameters.h"

namespace refvox
{

const std::array<ParamSpec, numParams>& paramSpecs() noexcept
{
    static const std::array<ParamSpec, numParams> specs {{
       #define X(id, name, kind, min, max, def, mid, unit, section, choices) \
        { #id, name, Kind::kind, (float) (min), (float) (max), (float) (def), (float) (mid), unit, Section::section, choices },
        REFVOX_PARAMS (X)
       #undef X
    }};
    return specs;
}

const juce::NormalisableRange<float>& paramRange (P p) noexcept
{
    static const auto ranges = []
    {
        std::array<juce::NormalisableRange<float>, numParams> r;
        for (size_t i = 0; i < r.size(); ++i)
        {
            const auto& s = paramSpecs()[i];
            r[i] = { s.min, s.max };
            if (s.kind != Kind::Float)
                r[i].interval = 1.0f;
            else if (s.mid > 0.0f)
                r[i].setSkewForCentre (s.mid);
        }
        return r;
    }();
    return ranges[(size_t) index (p)];
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (int i = 0; i < numParams; ++i)
    {
        const auto p = static_cast<P> (i);
        const auto& s = spec (p);
        const juce::ParameterID id { s.id, 1 };

        switch (s.kind)
        {
            case Kind::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (id, s.name, s.def >= 0.5f));
                break;

            case Kind::Choice:
            {
                // 지연 시간을 바꾸는 선택지는 재생 중에 호스트 PDC가 흔들리므로 오토메이션을 막음.
                const bool changesLatency = p == P::ca_os || p == P::sat_os || p == P::eq_mode;
                layout.add (std::make_unique<juce::AudioParameterChoice> (
                    id, s.name, juce::StringArray::fromTokens (s.choices, "|", ""), (int) s.def,
                    juce::AudioParameterChoiceAttributes().withAutomatable (! changesLatency)));
                break;
            }

            case Kind::Float:
            {
                const int decimals = s.max - s.min >= 1000.0f ? 0 : (s.max <= 20.0f && s.min >= 0.0f ? 2 : 1);
                layout.add (std::make_unique<juce::AudioParameterFloat> (
                    id, s.name, paramRange (p), s.def,
                    juce::AudioParameterFloatAttributes()
                        .withLabel (s.unit)
                        .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); })));
                break;
            }
        }
    }

    return layout;
}

P sectionToggle (Section s) noexcept
{
    switch (s)
    {
        case Section::Eq:    return P::matchEq;
        case Section::Comp:  return P::matchComp;
        case Section::Sat:   return P::matchSat;
        case Section::Space: return P::matchSpace;
        case Section::None:  break;
    }
    return P::matchEq;
}

//==============================================================================
ParamBank::ParamBank (juce::AudioProcessorValueTreeState& state)
{
    for (int i = 0; i < numParams; ++i)
    {
        pointers[(size_t) i] = state.getRawParameterValue (paramSpecs()[(size_t) i].id);
        jassert (pointers[(size_t) i] != nullptr);
        matchDeltas[(size_t) i].store (0.0f);
        paramRange (static_cast<P> (i)); // 정적 테이블을 메시지 스레드에서 미리 만들어 둠.
    }
    prepare (fs);
}

void ParamBank::setMatchDeltas (const MatchDeltas& deltas) noexcept
{
    for (size_t i = 0; i < deltas.size(); ++i)
    {
        const bool usable = paramSpecs()[i].section != Section::None && std::isfinite (deltas[i]);
        matchDeltas[i].store (usable ? juce::jlimit (-1.0f, 1.0f, deltas[i]) : 0.0f, std::memory_order_relaxed);
    }
}

MatchDeltas ParamBank::getMatchDeltas() const noexcept
{
    MatchDeltas d {};
    for (size_t i = 0; i < d.size(); ++i)
        d[i] = matchDeltas[i].load (std::memory_order_relaxed);
    return d;
}

float ParamBank::effectiveWithAmount (int i, float amount) const noexcept
{
    const float value = pointers[(size_t) i]->load (std::memory_order_relaxed);
    const float delta = matchDeltas[(size_t) i].load (std::memory_order_relaxed);

    if (juce::exactlyEqual (delta, 0.0f) || amount <= 0.0f)
        return value;

    if (raw (sectionToggle (paramSpecs()[(size_t) i].section)) < 0.5f)
        return value;

    const auto& range = paramRange (static_cast<P> (i));
    return range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, range.convertTo0to1 (value) + amount * delta));
}

float ParamBank::effective (P p) const noexcept
{
    return effectiveWithAmount (index (p), raw (P::matchAmount) * 0.01f);
}

void ParamBank::prepare (double sampleRate) noexcept
{
    fs = sampleRate;
    for (int i = 0; i < numParams; ++i)
        values[(size_t) i] = effective (static_cast<P> (i));
}

void ParamBank::advance (int numSamples) noexcept
{
    constexpr double smoothingSeconds = 0.02;
    const float step = 1.0f - (float) std::exp (-numSamples / (smoothingSeconds * fs));
    const float amount = raw (P::matchAmount) * 0.01f;

    for (int i = 0; i < numParams; ++i)
    {
        auto& v = values[(size_t) i];
        const auto& s = paramSpecs()[(size_t) i];
        const float target = effectiveWithAmount (i, amount);

        if (s.kind != Kind::Float || std::abs (target - v) < 1.0e-5f * (s.max - s.min))
            v = target;
        else
            v += step * (target - v);
    }
}

} // namespace refvox
