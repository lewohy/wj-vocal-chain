#pragma once

#include "../params/Parameters.h"
#include "ReferenceProfile.h"
#include <optional>

namespace refvox
{

struct MatchTarget
{
    float value = 0.0f;        // 파라미터 단위의 목표 값
    double confidence = 1.0;   // 100% 매치에서 목표까지 실제로 가는 비율
};

struct MatchResult
{
    std::array<std::optional<MatchTarget>, numParams> targets;
    juce::StringArray notes;   // UI와 로그에 보일 요약

    /** 현재 노브 값에서 목표까지의 정규화 오프셋. */
    MatchDeltas deltasFrom (const std::function<float (P)>& currentValue) const;
};

/** 레퍼런스와 내 보컬의 특징 차이를 체인 파라미터로 바꿈. 순수 함수라 스레드와 무관함. */
class MatchMapper
{
public:
    struct Settings
    {
        double sampleRate = 48000.0;
        int eqMode = 0;
        bool compAIsFet = false;
    };

    static MatchResult map (const ReferenceProfile& reference, const ReferenceProfile& source, const Settings&);
};

} // namespace refvox
