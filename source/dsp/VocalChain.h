#pragma once

#include "Metering.h"
#include "Stages.h"

namespace refvox
{

using StageOrder = std::array<StageId, numStages>;
constexpr StageOrder defaultOrder { StageId::Repair, StageId::Voice, StageId::CompA, StageId::Saturation,
                                    StageId::CompB, StageId::DeEsser, StageId::Eq, StageId::Space };

const char* stageName (StageId) noexcept;
P stageSwitch (StageId) noexcept;

/** 순서를 4비트씩 묶어 원자적으로 전달함. */
juce::uint32 packOrder (const StageOrder&) noexcept;
/** 여덟 모듈의 순열이 아니면 기본 순서를 돌려줌. */
StageOrder unpackOrder (juce::uint32) noexcept;

/** Learn 중에 입력을 백그라운드 스레드로 넘기는 잠금 없는 FIFO. */
class InputTap
{
public:
    void push (const float* l, const float* r, int n) noexcept;
    int pull (float* destination, int maxSamples) noexcept;
    void clear() noexcept   { fifo.reset(); }

    std::atomic<bool> active { false };

private:
    static constexpr int capacity = 1 << 18;
    juce::AbstractFifo fifo { capacity };
    std::vector<float> data = std::vector<float> ((size_t) capacity);
};

/** 입력, 순서를 바꿀 수 있는 8개 모듈, 출력으로 이어지는 전체 체인. */
class VocalChain
{
public:
    explicit VocalChain (ParamBank& bank);

    void prepare (double sampleRate);
    void reset() noexcept;

    /** 실시간 안전. n은 제한이 없고 내부에서 maxChunk로 나눔. */
    void process (float* l, float* r, int n, double bpm) noexcept;

    /** 현재 적용된 설정의 총 지연. 메시지 스레드가 읽어 호스트에 알림. */
    int latencySamples() const noexcept   { return totalLatency.load(); }

    void setOrder (const StageOrder& o) noexcept   { requestedOrder.store (packOrder (o)); }
    StageOrder getOrder() const noexcept           { return unpackOrder (requestedOrder.load()); }

    std::atomic<bool> resetLoudness { false };
    Meters meters;
    InputTap tap;

private:
    struct Slot
    {
        std::unique_ptr<Stage> stage;
        std::array<DelayBuffer, 2> dryDelay;
        float mix = 0.0f;
        int latency = 0;
        int warmUp = 0;   // 켠 직후 내부 버퍼가 찰 때까지 남은 샘플
    };

    void processChunk (float* l, float* r, int n, const ProcessInfo&) noexcept;
    void runSlot (Slot&, bool enabled, float* l, float* r, int n, const ProcessInfo&) noexcept;
    bool configurationChanged() const noexcept;
    void applyConfiguration() noexcept;

    ParamBank& params;
    double fs = 48000.0;
    std::array<Slot, numStages> slots;
    std::array<float, numParams> applied {};
    juce::uint32 appliedOrder = 0;
    StageOrder order = defaultOrder;
    std::atomic<juce::uint32> requestedOrder;
    std::atomic<int> totalLatency { 0 };
    int holdSamples = 0;   // 설정을 바꾼 뒤 무음을 유지할 남은 샘플

    StereoSvf dcFilter;
    std::array<DelayBuffer, 2> bypassDelay;
    Limiter limiter;
    LevelFollower inputLevel, outputLevel;
    LufsMeter loudness;
    Ramp inputGain, outputGain;
    float dcMix = 1.0f, bypassMix = 0.0f, fade = 1.0f, ceiling = 1.0f;
};

} // namespace refvox
