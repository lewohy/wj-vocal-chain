#pragma once

#include "analysis/MatchMapper.h"
#include "analysis/ReferenceMatchEngine.h"
#include "dsp/VocalChain.h"
#include "params/Parameters.h"

namespace refvox
{

class RefVoxProcessor final : public juce::AudioProcessor,
                              private juce::ChangeListener,
                              private juce::Timer
{
public:
    RefVoxProcessor();
    ~RefVoxProcessor() override;

    void prepareToPlay (double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                          { return true; }
    const juce::String getName() const override              { return "RefVox"; }
    bool acceptsMidi() const override                        { return false; }
    bool producesMidi() const override                       { return false; }
    double getTailLengthSeconds() const override;
    juce::AudioProcessorParameter* getBypassParameter() const override;

    // 일부 호스트가 로드 직후 프로그램 0을 골라 상태를 덮어쓰므로 프리셋을 프로그램으로 내보내지 않음.
    int getNumPrograms() override                            { return 1; }
    int getCurrentProgram() override                         { return 0; }
    void setCurrentProgram (int) override                    {}
    const juce::String getProgramName (int) override         { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // 아래는 UI가 메시지 스레드에서 씀.
    void applyFactoryPreset (int presetIndex);
    juce::Result savePreset (const juce::File&);
    juce::Result loadPreset (const juce::File&);
    static juce::File presetFolder();
    static constexpr auto presetExtension = ".refvox";

    void setStageOrder (const StageOrder&);
    void moveStage (int from, int to);

    /** A와 B 중 activeSlot이 지금 들리는 쪽임. */
    int getActiveSlot() const noexcept   { return activeSlot; }
    void switchSlot();
    void copyToOtherSlot();

    /** 저장된 레퍼런스와 내 보컬 프로필로 오프셋을 다시 계산함. */
    void recomputeMatch();
    void clearMatch();
    /** 지금 들리는 매치 결과를 노브 값으로 옮기고 오프셋을 0으로 만듦. */
    void bakeMatchIntoKnobs();
    bool hasMatch() const;
    juce::StringArray getMatchNotes() const   { return matchNotes; }

    void setParamValue (P, float value);

    juce::AudioProcessorValueTreeState state;
    ParamBank params;
    VocalChain chain;
    ReferenceMatchEngine engine;

    /** 상태가 통째로 바뀔 때마다 커짐. UI가 다시 그릴지 정하는 데 씀. */
    std::atomic<int> revision { 0 };

private:
    juce::ValueTree captureState();
    void restoreState (const juce::ValueTree&);
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    std::array<juce::ValueTree, 2> slots;
    int activeSlot = 0;
    juce::StringArray matchNotes;
    juce::HeapBlock<float> monoScratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RefVoxProcessor)
};

} // namespace refvox
