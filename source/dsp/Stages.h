#pragma once

#include "../params/Parameters.h"
#include "LinearPhaseEq.h"
#include "Primitives.h"

namespace refvox
{

/** 순서를 바꿀 수 있는 모듈. 값은 저장 형식에 쓰이므로 바꾸면 안 됨. */
enum class StageId : int { Repair, Voice, CompA, Saturation, CompB, DeEsser, Eq, Space };
constexpr int numStages = 8;

struct ProcessInfo
{
    const ParamBank& params;
    double bpm = 120.0;
};

/** 체인 모듈 공통 인터페이스. 바이패스와 드라이 지연 보정은 체인이 처리함. */
class Stage
{
public:
    virtual ~Stage() = default;

    /** 메모리는 여기서만 할당함. */
    virtual void prepare (double sampleRate) = 0;
    virtual void reset() noexcept = 0;

    /** 선택형 파라미터가 바뀌었을 때 출력이 페이드아웃된 상태에서 호출됨. */
    virtual void configure (const ParamBank&) noexcept {}

    /** 스테레오 청크를 제자리에서 처리함. n <= maxChunk. */
    virtual void process (float* l, float* r, int n, const ProcessInfo&) noexcept = 0;

    /** 현재 설정의 지연(샘플). 켜짐 여부와는 무관함. */
    virtual int latency (const ParamBank&) const noexcept   { return 0; }

    /** 마지막 청크의 게인 리덕션(dB, 0 이하). */
    virtual float gainReductionDb() const noexcept   { return 0.0f; }
};

//==============================================================================
/** HPF, 공진 억제기, 다이내믹 EQ 밴드 1개. */
class RepairStage final : public Stage
{
public:
    void prepare (double) override;
    void reset() noexcept override;
    void configure (const ParamBank&) noexcept override;
    void process (float*, float*, int, const ProcessInfo&) noexcept override;
    float gainReductionDb() const noexcept override   { return reduction; }

private:
    static constexpr int numBands = 14;

    double fs = 48000.0;
    bool steep = true;
    std::array<StereoSvf, 2> hpf;
    std::array<SvfCoeffs, numBands> detectorCoeffs;
    std::array<double, numBands> centres {};
    std::array<Svf, numBands> detectors;
    std::array<StereoSvf, numBands> cuts;
    std::array<float, numBands> levels {}, cutDb {};
    Svf dynDetector;
    StereoSvf dynBell;
    float dynLevel = 0, dynCut = 0, reduction = 0;
};

//==============================================================================
/** 피치, 포먼트, 더블러 엔진이 끼워지는 자리. 새 엔진은 이 인터페이스를 구현해 VoiceStage에 등록하면 됨. */
class VoiceEngine
{
public:
    virtual ~VoiceEngine() = default;
    virtual void prepare (double sampleRate) = 0;
    virtual void reset() noexcept = 0;
    virtual int latency() const noexcept   { return 0; }

    /** 입력의 웨트 신호만 wetL, wetR에 씀. */
    virtual void render (const float* l, const float* r, float* wetL, float* wetR, int n, const ParamBank&) noexcept = 0;
};

class MicroPitchEngine final : public VoiceEngine
{
public:
    void prepare (double) override;
    void reset() noexcept override;
    void render (const float*, const float*, float*, float*, int, const ParamBank&) noexcept override;

private:
    double fs = 48000.0;
    std::array<GranularShifter, 2> shifters;
    Ramp delay;
};

class ChorusEngine final : public VoiceEngine
{
public:
    void prepare (double) override;
    void reset() noexcept override;
    void render (const float*, const float*, float*, float*, int, const ParamBank&) noexcept override;

private:
    double fs = 48000.0, phase = 0.0;
    std::array<DelayBuffer, 2> lines;
    Ramp delay, depth;
};

class VoiceStage final : public Stage
{
public:
    VoiceStage();
    void prepare (double) override;
    void reset() noexcept override;
    void configure (const ParamBank&) noexcept override;
    void process (float*, float*, int, const ProcessInfo&) noexcept override;
    int latency (const ParamBank&) const noexcept override;

private:
    std::array<std::unique_ptr<VoiceEngine>, 2> engines;
    size_t active = 0;
    Ramp mix, width;
};

//==============================================================================
/** Opto, FET 성향 컴프레서. 게인 계산과 비선형을 오버샘플 영역에서 처리함. */
class CompressorAStage final : public Stage
{
public:
    void prepare (double) override;
    void reset() noexcept override;
    void configure (const ParamBank&) noexcept override;
    void process (float*, float*, int, const ProcessInfo&) noexcept override;
    int latency (const ParamBank& p) const noexcept override   { return oversampler.latency (p.choice (P::ca_os)); }
    float gainReductionDb() const noexcept override   { return reduction; }

private:
    double fs = 48000.0;
    bool fet = false;
    OversamplerBank oversampler;
    CompressorCore core;
    float meanSquare = 0, reduction = 0;
    Ramp makeup, mix;
};

/** VCA 버스 성향 글루 컴프레서. RMS 검출과 사이드체인 HPF를 씀. */
class CompressorBStage final : public Stage
{
public:
    void prepare (double) override;
    void reset() noexcept override;
    void process (float*, float*, int, const ProcessInfo&) noexcept override;
    float gainReductionDb() const noexcept override   { return reduction; }

private:
    double fs = 48000.0;
    CompressorCore core;
    StereoSvf sidechain;
    float meanSquare = 0, reduction = 0;
    Ramp makeup, mix;
};

//==============================================================================
/** 아날로그(Tube, Tape), 디지털(Foldback, Bitcrush, Sample Rate), Air 대역 익사이터. */
class SaturationStage final : public Stage
{
public:
    void prepare (double) override;
    void reset() noexcept override;
    void configure (const ParamBank&) noexcept override;
    void process (float*, float*, int, const ProcessInfo&) noexcept override;
    int latency (const ParamBank& p) const noexcept override   { return oversampler.latency (p.choice (P::sat_os)); }

private:
    double fs = 48000.0;
    bool tape = false;
    int digital = 0;
    OversamplerBank oversampler;
    StereoSvf emphasis, deemphasis, headBump, rolloff, dcBlock, airIn, airOut;
    Ramp drive, trim, analogMix, digitalAmount, air;
    std::array<float, 2> held {};
    float holdPhase = 0;
};

//==============================================================================
/** 고역과 전체 대역의 레벨 비율로 동작해 입력 레벨이 달라도 같은 치찰음을 잡는 디에서. */
class DeEsserStage final : public Stage
{
public:
    void prepare (double) override;
    void reset() noexcept override;
    void process (float*, float*, int, const ProcessInfo&) noexcept override;
    float gainReductionDb() const noexcept override   { return reduction; }

private:
    double fs = 48000.0;
    juce::dsp::LinkwitzRileyFilter<float> crossover;
    float highPower = 0, fullPower = 0, gainDb = 0, reduction = 0;
};

//==============================================================================
/** 6밴드 EQ. Analog는 게인에 따라 Q가 변하고, Linear는 같은 응답을 선형 위상으로 적용함. */
class EqStage final : public Stage
{
public:
    enum Mode { Analog, MinimumPhase, LinearPhase };

    void prepare (double) override;
    void reset() noexcept override;
    void configure (const ParamBank&) noexcept override;
    void process (float*, float*, int, const ProcessInfo&) noexcept override;
    int latency (const ParamBank& p) const noexcept override   { return p.choice (P::eq_mode) == LinearPhase ? linear.latency() : 0; }

    /** 값을 주는 함수 get(P)로 계수를 만듦. UI 곡선과 매퍼도 같은 함수를 씀. */
    template <typename Getter>
    static EqCoeffs makeCoeffs (Getter&& get, int mode, double fs) noexcept
    {
        const bool analog = mode == Analog;
        const double shelfQ = analog ? 0.55 : 0.7071;
        const auto bell = [&] (P f, P g, P q)
        {
            const double gain = get (g);
            // 아날로그 모드의 비례 Q: 게인이 클수록 좁아짐.
            const double qScale = analog ? 0.6 + 0.05 * std::abs (gain) : 1.0;
            return SvfCoeffs::make (FilterType::Bell, fs, get (f), get (q) * qScale, gain);
        };
        return { SvfCoeffs::make (FilterType::LowShelf, fs, get (P::ls_freq), shelfQ, get (P::ls_gain)),
                 bell (P::b1_freq, P::b1_gain, P::b1_q),
                 bell (P::b2_freq, P::b2_gain, P::b2_q),
                 bell (P::b3_freq, P::b3_gain, P::b3_q),
                 bell (P::b4_freq, P::b4_gain, P::b4_q),
                 SvfCoeffs::make (FilterType::HighShelf, fs, get (P::hs_freq), shelfQ, get (P::hs_gain)) };
    }

private:
    double fs = 48000.0;
    int mode = Analog;
    std::array<StereoSvf, numEqBands> filters;
    LinearPhaseEq linear;
};

//==============================================================================
/** 8라인 FDN 리버브. */
class Reverb
{
public:
    enum Type { Plate, Hall, Room };

    void prepare (double);
    void reset() noexcept;
    void setType (int) noexcept;
    void process (const float* inL, const float* inR, float* wetL, float* wetR, int n, const ParamBank&) noexcept;

private:
    static constexpr int numLines = 8;
    static constexpr int numDiffusers = 4;

    double fs = 48000.0;
    std::array<DelayBuffer, 2> preDelay;
    std::array<std::array<DelayBuffer, numDiffusers>, 2> diffusers;
    std::array<DelayBuffer, numLines> lines;
    std::array<OnePole, numLines> damping;
    std::array<GranularShifter, 2> shimmer;
    std::array<float, numLines> lengths {};
    std::array<Svf, 2> lowCut;
    SvfCoeffs lowCutCoeffs;
    Ramp preDelaySamples;
    double lfoPhase = 0.0;
};

/** 스테레오 딜레이 다음에 리버브를 두는 공간계. */
class SpaceStage final : public Stage
{
public:
    void prepare (double) override;
    void reset() noexcept override;
    void configure (const ParamBank&) noexcept override;
    void process (float*, float*, int, const ProcessInfo&) noexcept override;

    static double delaySeconds (const ParamBank&, double bpm) noexcept;
    static constexpr double maxDelaySeconds = 2.0;

private:
    double fs = 48000.0;
    float smoothedDelay = 0;
    bool delayPrimed = false;
    std::array<DelayBuffer, 2> echo;
    StereoSvf echoHighPass, echoLowPass;
    Ramp delaySamples, feedback, echoDry, echoWet, reverbDry, reverbWet;
    Reverb reverb;
};

} // namespace refvox
