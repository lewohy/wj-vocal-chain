#pragma once

#include "../dsp/VocalChain.h"
#include "AudioDecoder.h"
#include "ReferenceProfile.h"
#include <juce_events/juce_events.h>
#include <optional>

namespace refvox
{

/** 파일 분석과 Learn을 백그라운드 스레드에서 돌림. 끝나면 메시지 스레드로 change 메시지를 보냄. */
class ReferenceMatchEngine final : public juce::ChangeBroadcaster,
                                   private juce::Thread
{
public:
    enum class Material { VocalOnly, FullMix };

    explicit ReferenceMatchEngine (InputTap&);
    ~ReferenceMatchEngine() override;

    static constexpr double maxLearnSeconds = 60.0;

    /** 작업 중이면 아무것도 하지 않고 false를 돌려줌. .json이면 프로필로 읽음. */
    bool loadReference (const juce::File&, Material);
    bool startLearning (double sampleRate);
    void stopLearning() noexcept   { learning = false; }
    void cancel() noexcept         { cancelled = true; learning = false; }

    bool isBusy() const noexcept       { return busy.load(); }
    bool isLearning() const noexcept   { return learning.load(); }
    float getProgress() const noexcept { return progress.load(); }
    juce::String getStatus() const;

    std::optional<ReferenceProfile> getReference() const;
    std::optional<ReferenceProfile> getSource() const;
    void setProfiles (std::optional<ReferenceProfile> reference, std::optional<ReferenceProfile> source);

    /** 새 분석 결과가 있으면 한 번만 true. */
    bool consumeNewResult() noexcept   { return newResult.exchange (false); }

private:
    void run() override;
    void runLoad();
    void runLearn();
    void finish (const juce::String& message);
    bool shouldStop() const   { return cancelled.load() || threadShouldExit(); }

    InputTap& tap;
    juce::CriticalSection lock;
    std::optional<ReferenceProfile> reference, source;
    juce::String status;

    juce::File file;
    Material material = Material::VocalOnly;
    double learnRate = 0.0;
    std::atomic<bool> busy { false }, learning { false }, cancelled { false }, newResult { false };
    std::atomic<float> progress { 0.0f };
};

} // namespace refvox
