#include "ReferenceProfile.h"
#include <cmath>

namespace refvox
{

namespace
{
    constexpr auto formatName = "refvox.reference-profile";

    /** 필드 목록 하나로 읽기와 쓰기, 범위 검사를 모두 처리함. */
    template <typename Profile, typename Visitor>
    void visitFields (Profile& p, Visitor&& v)
    {
        v ("tone", "tiltDbPerOctave", p.tone.tiltDbPerOctave, -30.0, 30.0);
        v ("tone", "confidence", p.tone.confidence, 0.0, 1.0);
        v ("dynamics", "loudnessDb", p.dynamics.loudnessDb, -200.0, 20.0);
        v ("dynamics", "peakDb", p.dynamics.peakDb, -200.0, 20.0);
        v ("dynamics", "crestDb", p.dynamics.crestDb, 0.0, 60.0);
        v ("dynamics", "spreadDb", p.dynamics.spreadDb, 0.0, 100.0);
        v ("dynamics", "attackMs", p.dynamics.attackMs, 0.0, 1000.0);
        v ("dynamics", "onsetIntervalMs", p.dynamics.onsetIntervalMs, 0.0, 60000.0);
        v ("dynamics", "confidence", p.dynamics.confidence, 0.0, 1.0);
        v ("sibilance", "averageDb", p.sibilance.averageDb, -200.0, 0.0);
        v ("sibilance", "peakDb", p.sibilance.peakDb, -200.0, 0.0);
        v ("sibilance", "confidence", p.sibilance.confidence, 0.0, 1.0);
        v ("saturation", "topCompressionDb", p.saturation.topCompressionDb, 0.0, 60.0);
        v ("saturation", "confidence", p.saturation.confidence, 0.0, 1.0);
        v ("space", "decaySeconds", p.space.decaySeconds, 0.0, 60.0);
        v ("space", "highDecayRatio", p.space.highDecayRatio, 0.0, 10.0);
        v ("space", "tailLevelDb", p.space.tailLevelDb, -200.0, 20.0);
        v ("space", "earlyLateDb", p.space.earlyLateDb, -100.0, 100.0);
        v ("space", "preDelayMs", p.space.preDelayMs, 0.0, 1000.0);
        v ("space", "delayMs", p.space.delayMs, 0.0, 5000.0);
        v ("space", "delayLevelDb", p.space.delayLevelDb, -200.0, 20.0);
        v ("space", "confidence", p.space.confidence, 0.0, 1.0);
    }

    bool isNumber (const juce::var& v)   { return v.isDouble() || v.isInt() || v.isInt64(); }

    juce::String text (const char* utf8)   { return juce::String::fromUTF8 (utf8); }
}

double ltasFrequency (int band) noexcept   { return 1000.0 * std::pow (2.0, (band - 13) / 3.0); }

juce::var ReferenceProfile::toVar() const
{
    auto* root = new juce::DynamicObject();
    juce::var result (root);
    root->setProperty ("format", formatName);
    root->setProperty ("schemaVersion", schemaVersion);

    auto* source = new juce::DynamicObject();
    root->setProperty ("source", source);
    source->setProperty ("name", sourceName);
    source->setProperty ("isolation", isolation);
    source->setProperty ("sampleRate", sampleRate);
    source->setProperty ("durationSeconds", durationSeconds);
    source->setProperty ("activeSeconds", activeSeconds);

    for (auto* group : { "tone", "dynamics", "sibilance", "saturation", "space" })
        root->setProperty (group, new juce::DynamicObject());

    juce::Array<juce::var> frequencies, levels;
    for (int b = 0; b < numLtasBands; ++b)
    {
        frequencies.add (std::round (ltasFrequency (b) * 100.0) / 100.0);
        levels.add (tone.ltasDb[(size_t) b]);
    }
    root->getProperty ("tone").getDynamicObject()->setProperty ("frequenciesHz", frequencies);
    root->getProperty ("tone").getDynamicObject()->setProperty ("ltasDb", levels);

    visitFields (*this, [&] (const char* group, const char* name, double value, double, double)
    {
        root->getProperty (group).getDynamicObject()->setProperty (name, value);
    });
    return result;
}

juce::String ReferenceProfile::toJson() const   { return juce::JSON::toString (toVar()); }

juce::Result ReferenceProfile::fromVar (const juce::var& root, ReferenceProfile& destination)
{
    if (! root.isObject() || root["format"].toString() != formatName)
        return juce::Result::fail (text ("RefVox 분석 프로필이 아닙니다."));

    if (! isNumber (root["schemaVersion"]) || (int) root["schemaVersion"] != schemaVersion)
        return juce::Result::fail (text ("지원하지 않는 프로필 버전입니다: ") + root["schemaVersion"].toString());

    ReferenceProfile p;
    const auto source = root["source"];
    p.sourceName = source["name"].toString().substring (0, 256);
    p.isolation = source["isolation"].toString().substring (0, 32);

    juce::String problem;
    const auto read = [&] (const juce::var& object, const juce::String& path, const char* name, double& value, double low, double high)
    {
        const auto& v = object[name];
        const double number = isNumber (v) ? (double) v : std::nan ("");
        if (! std::isfinite (number) || number < low || number > high)
        {
            if (problem.isEmpty())
                problem = text ("프로필 값이 없거나 범위를 벗어났습니다: ") + path + "." + name;
            return;
        }
        value = number;
    };

    read (source, "source", "sampleRate", p.sampleRate, 0.0, 1.0e6);
    read (source, "source", "durationSeconds", p.durationSeconds, 0.0, 1.0e6);
    read (source, "source", "activeSeconds", p.activeSeconds, 0.0, 1.0e6);

    visitFields (p, [&] (const char* group, const char* name, double& value, double low, double high)
    {
        read (root[group], group, name, value, low, high);
    });

    const auto* levels = root["tone"]["ltasDb"].getArray();
    if (levels == nullptr || levels->size() != numLtasBands)
        return juce::Result::fail (text ("tone.ltasDb는 값이 26개여야 합니다."));
    for (int b = 0; b < numLtasBands; ++b)
    {
        const auto& v = levels->getReference (b);
        const double number = isNumber (v) ? (double) v : std::nan ("");
        if (! std::isfinite (number) || std::abs (number) > 200.0)
            return juce::Result::fail (text ("tone.ltasDb에 잘못된 값이 있습니다."));
        p.tone.ltasDb[(size_t) b] = number;
    }

    if (problem.isNotEmpty())
        return juce::Result::fail (problem);

    destination = p;
    return juce::Result::ok();
}

juce::Result ReferenceProfile::fromJson (const juce::String& json, ReferenceProfile& destination)
{
    juce::var root;
    const auto parsed = juce::JSON::parse (json, root);
    return parsed.failed() ? parsed : fromVar (root, destination);
}

ReferenceProfile ReferenceProfile::neutralVocal()
{
    ReferenceProfile p;
    p.sourceName = "Neutral vocal";
    p.isolation = "none";

    // Byrne 등(1994)의 장기 평균 음성 스펙트럼(LTASS)에 가까운 값임. 노래가 아닌 말소리라 대략의 기준으로만 씀.
    constexpr double ltass[numLtasBands] = { 34.0, 38.6, 43.5, 54.4, 57.7, 56.8, 60.2, 60.3, 59.0, 62.1, 62.1, 60.5, 56.8,
                                             53.7, 53.0, 52.0, 48.7, 48.1, 46.8, 45.6, 44.5, 44.3, 43.7, 43.4, 41.3, 40.7 };
    double power = 0.0;
    int count = 0;
    for (int b = 0; b < numLtasBands; ++b)
        if (ltasFrequency (b) >= 100.0 && ltasFrequency (b) <= 10100.0)
        {
            power += std::pow (10.0, ltass[b] / 10.0);
            ++count;
        }
    const double reference = 10.0 * std::log10 (power / count);
    for (int b = 0; b < numLtasBands; ++b)
        p.tone.ltasDb[(size_t) b] = ltass[b] - reference;

    p.tone.tiltDbPerOctave = -3.5;
    p.tone.confidence = 0.6;
    p.dynamics = { -20.0, -4.0, 11.0, 18.0, 25.0, 280.0, 0.6 };
    p.sibilance = { -15.0, -4.0, 0.6 };
    p.saturation = { 9.0, 0.4 };
    p.space.decaySeconds = 0.2;
    p.space.confidence = 0.6;
    return p;
}

} // namespace refvox
