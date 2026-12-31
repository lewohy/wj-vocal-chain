#pragma once

#include "ReferenceProfile.h"
#include "VocalIsolator.h"

namespace refvox
{

/** 음원에서 톤, 다이내믹스, 치찰음, 포화, 공간감 특징을 뽑음. 상태가 없고 백그라운드 스레드에서만 씀. */
class ReferenceAnalyzer
{
public:
    using Progress = std::function<void (float)>;

    /** 목소리가 이보다 짧으면 분석을 거부함. */
    static constexpr double minActiveSeconds = 2.0;

    static juce::Result analyze (const DecodedAudio&, VocalIsolator&, ReferenceProfile&, const CancelCheck&, const Progress& = {});
};

} // namespace refvox
