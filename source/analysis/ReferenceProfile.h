#pragma once

#include <juce_core/juce_core.h>
#include <array>

namespace refvox
{

/** LTAS 밴드는 1/3 옥타브 간격이고 50 Hz부터 16 kHz까지임. */
constexpr int numLtasBands = 26;
double ltasFrequency (int band) noexcept;

/** 분석 결과. 형식은 schema/reference-profile.schema.json과 같아야 함. */
struct ReferenceProfile
{
    static constexpr int schemaVersion = 1;

    juce::String sourceName;
    juce::String isolation;            // "none", "center-mask", "external"
    double sampleRate = 0.0;
    double durationSeconds = 0.0;
    double activeSeconds = 0.0;        // 목소리가 있다고 판단한 구간의 합

    struct Tone
    {
        std::array<double, numLtasBands> ltasDb {};   // 100 Hz~10 kHz 평균 파워를 0 dB로 맞춘 값
        double tiltDbPerOctave = 0.0;
        double confidence = 0.0;
    } tone;

    struct Dynamics
    {
        double loudnessDb = -100.0;    // 활성 구간 RMS(dBFS)
        double peakDb = -100.0;
        double crestDb = 0.0;          // 50 ms 창 안의 피크와 RMS 차이
        double spreadDb = 0.0;         // 활성 구간 단기 레벨의 P90 - P10
        double attackMs = 0.0;         // 온셋 상승 시간 중앙값
        double onsetIntervalMs = 0.0;  // 음절 간격 중앙값
        double confidence = 0.0;
    } dynamics;

    struct Sibilance
    {
        double averageDb = -100.0;     // 4~10 kHz 대 전체 에너지 비율
        double peakDb = -100.0;        // 프레임별 비율의 P95
        double confidence = 0.0;
    } sibilance;

    struct Saturation
    {
        double topCompressionDb = 0.0; // |x| 분포의 P99.9와 P95 차이. 포화가 심할수록 작음.
        double confidence = 0.0;
    } saturation;

    struct Space
    {
        double decaySeconds = 0.0;     // 중역 감쇠를 60 dB로 환산
        double highDecayRatio = 1.0;   // 고역 감쇠 / 중역 감쇠
        double tailLevelDb = -60.0;    // 직접음 대비 테일의 시작 레벨
        double earlyLateDb = 0.0;      // 오프셋 뒤 50 ms 이내와 이후의 에너지 비율
        double preDelayMs = 0.0;
        double delayMs = 0.0;          // 0이면 뚜렷한 에코 없음
        double delayLevelDb = -60.0;
        double confidence = 0.0;
    } space;

    juce::var toVar() const;
    juce::String toJson() const;

    /** 버전, 필수 항목, 범위, 유한성을 검사하고 실패 이유를 돌려줌. */
    static juce::Result fromVar (const juce::var&, ReferenceProfile& destination);
    static juce::Result fromJson (const juce::String&, ReferenceProfile& destination);

    /** 내 보컬을 Learn하지 않았을 때 쓰는 일반적인 드라이 보컬 기준값. */
    static ReferenceProfile neutralVocal();
};

} // namespace refvox
