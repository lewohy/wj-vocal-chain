#pragma once

#include "../params/Parameters.h"
#include <vector>

namespace refvox
{

struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<P, float>> values;   // 여기 없는 파라미터는 기본값을 씀.
};

const std::vector<FactoryPreset>& factoryPresets();

/** 프리셋이 바꾸지 않는 파라미터. 입력 게인 단계, 바이패스, 매치 설정은 곡과 트랙에 딸린 값이라 유지함. */
bool isPresetNeutral (P) noexcept;

} // namespace refvox
