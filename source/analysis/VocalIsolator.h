#pragma once

#include "AudioDecoder.h"

namespace refvox
{

/** 분석에 쓸 보컬 추정 신호를 만드는 단계. ONNX 같은 분리 모델은 이 인터페이스를 구현해 분석기에 넘기면 됨.
    모델을 플러그인에 넣지 않고 외부에서 돌릴 때는 tools/separate의 스크립트로 프로필 JSON을 만들어 불러옴. */
class VocalIsolator
{
public:
    virtual ~VocalIsolator() = default;

    /** 프로필의 source.isolation에 기록되는 이름. */
    virtual juce::String getName() const = 0;

    /** 분리가 불완전할수록 낮은 값. 매퍼가 이만큼 매치 강도를 줄임. */
    virtual double confidence() const = 0;

    /** 모노 보컬 추정을 돌려줌. 백그라운드 스레드 전용. */
    virtual std::vector<float> isolate (const DecodedAudio&, const CancelCheck&) = 0;
};

/** 보컬만 있는 파일용. 단순 모노 합임. */
class PassThroughIsolator final : public VocalIsolator
{
public:
    explicit PassThroughIsolator (juce::String nameToReport = "none") : name (std::move (nameToReport)) {}
    juce::String getName() const override   { return name; }
    double confidence() const override      { return 1.0; }
    std::vector<float> isolate (const DecodedAudio&, const CancelCheck&) override;

private:
    juce::String name;
};

/** MR이 섞인 스테레오 파일용. 좌우가 같은 중앙 성분을 보컬 대역 가중치와 함께 STFT 마스크로 남김.
    중앙에 있는 킥, 베이스, 스네어는 완전히 없어지지 않음. */
class CenterMaskIsolator final : public VocalIsolator
{
public:
    juce::String getName() const override   { return "center-mask"; }
    double confidence() const override      { return 0.5; }
    std::vector<float> isolate (const DecodedAudio&, const CancelCheck&) override;
};

} // namespace refvox
