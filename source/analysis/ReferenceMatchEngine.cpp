#include "ReferenceMatchEngine.h"
#include "ReferenceAnalyzer.h"

namespace refvox
{

namespace
{
    juce::String text (const char* utf8)   { return juce::String::fromUTF8 (utf8); }
}

ReferenceMatchEngine::ReferenceMatchEngine (InputTap& inputTap)
    : juce::Thread ("RefVox analysis"), tap (inputTap) {}

ReferenceMatchEngine::~ReferenceMatchEngine()
{
    cancel();
    stopThread (-1);   // 취소 플래그를 자주 확인하므로 곧 끝남. 강제 종료는 메모리를 망가뜨릴 수 있어 쓰지 않음.
}

bool ReferenceMatchEngine::loadReference (const juce::File& f, Material m)
{
    if (busy.exchange (true))
        return false;
    stopThread (-1);
    file = f;
    material = m;
    cancelled = false;
    progress = 0.0f;
    startThread (juce::Thread::Priority::low);
    return true;
}

bool ReferenceMatchEngine::startLearning (double sampleRate)
{
    if (sampleRate <= 0.0 || busy.exchange (true))
        return false;
    stopThread (-1);
    learnRate = sampleRate;
    cancelled = false;
    progress = 0.0f;
    learning = true;
    startThread (juce::Thread::Priority::low);
    return true;
}

void ReferenceMatchEngine::run()
{
    if (learning.load())
        runLearn();
    else
        runLoad();
}

void ReferenceMatchEngine::runLoad()
{
    const auto stop = [this] { return shouldStop(); };
    ReferenceProfile profile;
    auto result = juce::Result::ok();

    if (file.hasFileExtension ("json"))
    {
        // 분석 프로필은 몇 KB라 이보다 크면 잘못 고른 파일임.
        result = file.getSize() > 1024 * 1024 ? juce::Result::fail (text ("프로필 파일이 너무 큽니다."))
                                              : ReferenceProfile::fromJson (file.loadFileAsString(), profile);
    }
    else
    {
        DecodedAudio audio;
        result = AudioDecoder().decode (file, audio, stop);
        progress = 0.2f;
        if (result.wasOk())
        {
            // 모노 파일에는 중앙 성분이라는 개념이 없어 마스크를 쓸 수 없지만, 대역 가중치는 그대로 유효함.
            PassThroughIsolator whole;
            CenterMaskIsolator centre;
            VocalIsolator& isolator = material == Material::FullMix ? static_cast<VocalIsolator&> (centre) : whole;
            result = ReferenceAnalyzer::analyze (audio, isolator, profile, stop, [this] (float v) { progress = 0.2f + 0.8f * v; });
        }
        profile.sourceName = file.getFileName();
    }

    if (shouldStop())
        return finish (text ("취소했습니다."));
    if (result.failed())
        return finish (result.getErrorMessage());

    {
        const juce::ScopedLock sl (lock);
        reference = profile;
    }
    newResult = true;
    finish (text ("레퍼런스 분석 완료: ") + profile.sourceName);
}

void ReferenceMatchEngine::runLearn()
{
    DecodedAudio audio;
    audio.sampleRate = learnRate;
    const int capacity = (int) (maxLearnSeconds * learnRate);
    audio.buffer.setSize (1, capacity);
    int filled = 0;

    std::vector<float> discard (8192);
    while (tap.pull (discard.data(), (int) discard.size()) > 0) {}   // 이전 Learn에서 남은 샘플을 버림.
    tap.active = true;

    // 우선순위가 낮은 스레드는 10 ms보다 훨씬 오래 잠들 수 있으므로, 깰 때마다 쌓인 샘플을 모두 가져옴.
    const auto drain = [&]
    {
        if (filled < capacity)
            filled += tap.pull (audio.buffer.getWritePointer (0, filled), capacity - filled);
        progress = (float) filled / (float) capacity;
    };

    while (learning.load() && ! shouldStop() && filled < capacity)
    {
        drain();
        if (filled < capacity)
            wait (10);
    }
    tap.active = false;
    drain();   // 끝내기 직전에 들어온 샘플까지 씀.
    learning = false;

    if (shouldStop())
        return finish (text ("취소했습니다."));

    audio.buffer.setSize (1, filled, true);
    ReferenceProfile profile;
    PassThroughIsolator whole;
    const auto result = ReferenceAnalyzer::analyze (audio, whole, profile, [this] { return shouldStop(); });
    if (result.failed())
        return finish (text ("내 보컬 Learn 실패: ") + result.getErrorMessage());

    profile.sourceName = "Learned input";
    {
        const juce::ScopedLock sl (lock);
        source = profile;
    }
    newResult = true;
    finish (text ("내 보컬 Learn 완료: 목소리 ") + juce::String (profile.activeSeconds, 1) + text ("초"));
}

void ReferenceMatchEngine::finish (const juce::String& message)
{
    {
        const juce::ScopedLock sl (lock);
        status = message;
    }
    busy = false;
    if (! threadShouldExit())
        sendChangeMessage();
}

juce::String ReferenceMatchEngine::getStatus() const
{
    const juce::ScopedLock sl (lock);
    return status;
}

std::optional<ReferenceProfile> ReferenceMatchEngine::getReference() const
{
    const juce::ScopedLock sl (lock);
    return reference;
}

std::optional<ReferenceProfile> ReferenceMatchEngine::getSource() const
{
    const juce::ScopedLock sl (lock);
    return source;
}

void ReferenceMatchEngine::setProfiles (std::optional<ReferenceProfile> newReference, std::optional<ReferenceProfile> newSource)
{
    const juce::ScopedLock sl (lock);
    reference = std::move (newReference);
    source = std::move (newSource);
}

} // namespace refvox
