#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

namespace refvox
{

enum class Kind { Float, Bool, Choice };

/** 레퍼런스 매치가 건드릴 수 있는 영역. None인 파라미터는 매치 대상이 아님. */
enum class Section { None = -1, Eq, Comp, Sat, Space };
constexpr int numSections = 4;

// 파라미터 정의는 이 표 하나로 관리함. enum, APVTS 레이아웃, 프리셋, 매퍼가 모두 여기서 나옴.
// X(id, 이름, 종류, 최소, 최대, 기본값, 스큐 중심(0 = 선형), 단위, 매치 영역, 선택지)
#define REFVOX_PARAMS(X) \
    X(bypass,     "Bypass",             Bool,   0, 1, 0, 0, "", None, "") \
    X(matchAmount,"Match Amount",       Float,  0, 100, 100, 0, "%", None, "") \
    X(matchEq,    "Match EQ",           Bool,   0, 1, 1, 0, "", None, "") \
    X(matchComp,  "Match Comp",         Bool,   0, 1, 1, 0, "", None, "") \
    X(matchSat,   "Match Sat",          Bool,   0, 1, 1, 0, "", None, "") \
    X(matchSpace, "Match Space",        Bool,   0, 1, 1, 0, "", None, "") \
    \
    X(in_trim,    "Input Trim",         Float,  -24, 24, 0, 0, "dB", None, "") \
    X(in_dc,      "DC Filter",          Bool,   0, 1, 1, 0, "", None, "") \
    X(in_phase,   "Phase Invert",       Bool,   0, 1, 0, 0, "", None, "") \
    \
    X(rep_on,     "Repair On",          Bool,   0, 1, 1, 0, "", None, "") \
    X(rep_hpf,    "HPF Freq",           Float,  20, 400, 80, 100, "Hz", None, "") \
    X(rep_slope,  "HPF Slope",          Choice, 0, 1, 1, 0, "", None, "12 dB|24 dB") \
    X(rep_depth,  "Tamer Depth",        Float,  0, 100, 30, 0, "%", None, "") \
    X(rep_sens,   "Tamer Sensitivity",  Float,  0, 100, 50, 0, "%", None, "") \
    X(dyn_freq,   "Dyn EQ Freq",        Float,  100, 10000, 3000, 1000, "Hz", None, "") \
    X(dyn_q,      "Dyn EQ Q",           Float,  0.5f, 8, 2, 2, "", None, "") \
    X(dyn_thresh, "Dyn EQ Threshold",   Float,  -60, 0, -24, 0, "dB", None, "") \
    X(dyn_range,  "Dyn EQ Range",       Float,  -18, 0, 0, 0, "dB", None, "") \
    \
    X(vox_on,     "Voice FX On",        Bool,   0, 1, 1, 0, "", None, "") \
    X(vox_mode,   "Voice FX Mode",      Choice, 0, 1, 0, 0, "", None, "Micro Pitch|Chorus") \
    X(vox_detune, "Detune",             Float,  0, 50, 9, 0, "ct", None, "") \
    X(vox_delay,  "Doubler Delay",      Float,  1, 40, 12, 0, "ms", None, "") \
    X(vox_rate,   "Chorus Rate",        Float,  0.05f, 5, 0.4f, 0.7f, "Hz", None, "") \
    X(vox_depth,  "Chorus Depth",       Float,  0, 100, 40, 0, "%", None, "") \
    X(vox_mix,    "Doubler Mix",        Float,  0, 100, 0, 0, "%", None, "") \
    X(vox_width,  "Stereo Width",       Float,  0, 200, 100, 0, "%", None, "") \
    \
    X(ca_on,      "Comp A On",          Bool,   0, 1, 1, 0, "", None, "") \
    X(ca_model,   "Comp A Model",       Choice, 0, 1, 0, 0, "", None, "Opto|FET") \
    X(ca_thresh,  "Comp A Threshold",   Float,  -50, 0, -20, 0, "dB", Comp, "") \
    X(ca_ratio,   "Comp A Ratio",       Float,  1, 20, 3, 4, ":1", Comp, "") \
    X(ca_attack,  "Comp A Attack",      Float,  0.05f, 100, 10, 8, "ms", Comp, "") \
    X(ca_release, "Comp A Release",     Float,  20, 1500, 150, 200, "ms", Comp, "") \
    X(ca_makeup,  "Comp A Makeup",      Float,  -12, 24, 0, 0, "dB", Comp, "") \
    X(ca_mix,     "Comp A Mix",         Float,  0, 100, 100, 0, "%", None, "") \
    X(ca_os,      "Comp A Oversampling",Choice, 0, 2, 1, 0, "", None, "Off|2x|4x") \
    \
    X(sat_on,     "Saturation On",      Bool,   0, 1, 1, 0, "", None, "") \
    X(sat_model,  "Analog Model",       Choice, 0, 1, 0, 0, "", None, "Tube|Tape") \
    X(sat_drive,  "Drive",              Float,  0, 24, 3, 0, "dB", Sat, "") \
    X(sat_mix,    "Saturation Mix",     Float,  0, 100, 100, 0, "%", None, "") \
    X(dig_mode,   "Digital Mode",       Choice, 0, 3, 0, 0, "", None, "Off|Foldback|Bitcrush|Sample Rate") \
    X(dig_amount, "Digital Amount",     Float,  0, 100, 0, 0, "%", None, "") \
    X(air_amount, "Air Amount",         Float,  0, 100, 0, 0, "%", Sat, "") \
    X(air_freq,   "Air Freq",           Float,  4000, 16000, 9000, 9000, "Hz", None, "") \
    X(sat_os,     "Sat Oversampling",   Choice, 0, 2, 2, 0, "", None, "Off|2x|4x") \
    \
    X(cb_on,      "Comp B On",          Bool,   0, 1, 1, 0, "", None, "") \
    X(cb_thresh,  "Comp B Threshold",   Float,  -50, 0, -18, 0, "dB", Comp, "") \
    X(cb_ratio,   "Comp B Ratio",       Float,  1, 10, 2, 3, ":1", Comp, "") \
    X(cb_attack,  "Comp B Attack",      Float,  0.1f, 100, 20, 15, "ms", Comp, "") \
    X(cb_release, "Comp B Release",     Float,  20, 1500, 200, 200, "ms", Comp, "") \
    X(cb_auto,    "Comp B Auto Release",Bool,   0, 1, 0, 0, "", None, "") \
    X(cb_schpf,   "Comp B SC HPF",      Float,  20, 400, 100, 100, "Hz", None, "") \
    X(cb_makeup,  "Comp B Makeup",      Float,  -12, 24, 0, 0, "dB", Comp, "") \
    X(cb_mix,     "Comp B Mix",         Float,  0, 100, 100, 0, "%", None, "") \
    \
    X(ds_on,      "De-esser On",        Bool,   0, 1, 1, 0, "", None, "") \
    X(ds_mode,    "De-esser Mode",      Choice, 0, 1, 0, 0, "", None, "Split|Wideband") \
    X(ds_freq,    "De-esser Freq",      Float,  3000, 12000, 5500, 6000, "Hz", None, "") \
    X(ds_thresh,  "De-esser Threshold", Float,  -40, 0, -10, 0, "dB", Comp, "") \
    X(ds_range,   "De-esser Range",     Float,  0, 24, 6, 0, "dB", Comp, "") \
    X(ds_listen,  "De-esser Listen",    Bool,   0, 1, 0, 0, "", None, "") \
    \
    X(eq_on,      "EQ On",              Bool,   0, 1, 1, 0, "", None, "") \
    X(eq_mode,    "EQ Mode",            Choice, 0, 2, 0, 0, "", None, "Analog|Digital Min Phase|Digital Linear") \
    X(ls_freq,    "Low Shelf Freq",     Float,  40, 500, 120, 140, "Hz", Eq, "") \
    X(ls_gain,    "Low Shelf Gain",     Float,  -15, 15, 0, 0, "dB", Eq, "") \
    X(b1_freq,    "Bell 1 Freq",        Float,  80, 1000, 300, 280, "Hz", Eq, "") \
    X(b1_gain,    "Bell 1 Gain",        Float,  -15, 15, 0, 0, "dB", Eq, "") \
    X(b1_q,       "Bell 1 Q",           Float,  0.3f, 8, 1, 1.5f, "", Eq, "") \
    X(b2_freq,    "Bell 2 Freq",        Float,  300, 3000, 900, 950, "Hz", Eq, "") \
    X(b2_gain,    "Bell 2 Gain",        Float,  -15, 15, 0, 0, "dB", Eq, "") \
    X(b2_q,       "Bell 2 Q",           Float,  0.3f, 8, 1, 1.5f, "", Eq, "") \
    X(b3_freq,    "Bell 3 Freq",        Float,  1000, 8000, 2800, 2800, "Hz", Eq, "") \
    X(b3_gain,    "Bell 3 Gain",        Float,  -15, 15, 0, 0, "dB", Eq, "") \
    X(b3_q,       "Bell 3 Q",           Float,  0.3f, 8, 1, 1.5f, "", Eq, "") \
    X(b4_freq,    "Bell 4 Freq",        Float,  3000, 16000, 6500, 7000, "Hz", Eq, "") \
    X(b4_gain,    "Bell 4 Gain",        Float,  -15, 15, 0, 0, "dB", Eq, "") \
    X(b4_q,       "Bell 4 Q",           Float,  0.3f, 8, 1, 1.5f, "", Eq, "") \
    X(hs_freq,    "High Shelf Freq",    Float,  3000, 18000, 10000, 9000, "Hz", Eq, "") \
    X(hs_gain,    "High Shelf Gain",    Float,  -15, 15, 0, 0, "dB", Eq, "") \
    \
    X(sp_on,      "Space On",           Bool,   0, 1, 1, 0, "", None, "") \
    X(dl_sync,    "Delay Sync",         Bool,   0, 1, 0, 0, "", None, "") \
    X(dl_time,    "Delay Time",         Float,  20, 1000, 250, 250, "ms", Space, "") \
    X(dl_div,     "Delay Division",     Choice, 0, 6, 2, 0, "", None, "1/16|1/8T|1/8|1/8D|1/4|1/4D|1/2") \
    X(dl_fb,      "Delay Feedback",     Float,  0, 95, 25, 0, "%", Space, "") \
    X(dl_pp,      "Ping-Pong",          Bool,   0, 1, 1, 0, "", None, "") \
    X(dl_hp,      "Delay Low Cut",      Float,  20, 1000, 200, 200, "Hz", None, "") \
    X(dl_lp,      "Delay High Cut",     Float,  1000, 18000, 5000, 5000, "Hz", None, "") \
    X(dl_mix,     "Delay Mix",          Float,  0, 100, 0, 25, "%", Space, "") \
    X(rv_type,    "Reverb Type",        Choice, 0, 2, 0, 0, "", None, "Plate|Hall|Room") \
    X(rv_pre,     "Reverb Pre-delay",   Float,  0, 200, 20, 40, "ms", Space, "") \
    X(rv_decay,   "Reverb Decay",       Float,  0.2f, 10, 1.4f, 1.8f, "s", Space, "") \
    X(rv_damp,    "Reverb Damping",     Float,  1000, 18000, 7000, 5000, "Hz", Space, "") \
    X(rv_diff,    "Reverb Diffusion",   Float,  0, 100, 75, 0, "%", None, "") \
    X(rv_shim,    "Reverb Shimmer",     Float,  0, 100, 0, 0, "%", None, "") \
    X(rv_mix,     "Reverb Mix",         Float,  0, 100, 10, 25, "%", Space, "") \
    \
    X(out_gain,   "Output Gain",        Float,  -24, 24, 0, 0, "dB", None, "") \
    X(lim_on,     "Limiter On",         Bool,   0, 1, 1, 0, "", None, "") \
    X(lim_ceil,   "Limiter Ceiling",    Float,  -12, 0, -1, 0, "dB", None, "") \
    X(lim_rel,    "Limiter Release",    Float,  10, 500, 80, 80, "ms", None, "")

enum class P : int
{
   #define X(id, ...) id,
    REFVOX_PARAMS (X)
   #undef X
    count
};

constexpr int numParams = static_cast<int> (P::count);
constexpr int index (P p) noexcept   { return static_cast<int> (p); }

struct ParamSpec
{
    const char* id;
    const char* name;
    Kind kind;
    float min, max, def, mid;
    const char* unit;
    Section section;
    const char* choices;
};

const std::array<ParamSpec, numParams>& paramSpecs() noexcept;
inline const ParamSpec& spec (P p) noexcept   { return paramSpecs()[(size_t) index (p)]; }

/** 표의 범위와 스큐로 만든 정규화 범위. 메모리 할당 없이 오디오 스레드에서도 쓸 수 있음. */
const juce::NormalisableRange<float>& paramRange (P p) noexcept;

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

//==============================================================================
/** 매치 결과. 노브 값에 더할 정규화 오프셋이라, 매치 후에도 노브가 그대로 듣고 amount 0이면 원래 소리와 같음. */
using MatchDeltas = std::array<float, numParams>;

/** 오디오 스레드가 보는 파라미터. APVTS 값, 매치 오프셋, 스무딩을 한곳에서 처리함. */
class ParamBank
{
public:
    explicit ParamBank (juce::AudioProcessorValueTreeState& state);

    /** 아무 스레드에서나 호출 가능함. */
    void setMatchDeltas (const MatchDeltas& deltas) noexcept;
    MatchDeltas getMatchDeltas() const noexcept;

    /** 매치까지 반영한 목표 값(스무딩 전). UI 표시와 노브로 굽기에 씀. */
    float effective (P p) const noexcept;
    float raw (P p) const noexcept   { return pointers[(size_t) index (p)]->load (std::memory_order_relaxed); }

    // 아래는 오디오 스레드 전용.
    void prepare (double sampleRate) noexcept;
    void advance (int numSamples) noexcept;

    float operator[] (P p) const noexcept   { return values[(size_t) index (p)]; }
    bool on (P p) const noexcept            { return values[(size_t) index (p)] >= 0.5f; }
    int choice (P p) const noexcept         { return juce::roundToInt (values[(size_t) index (p)]); }

private:
    float effectiveWithAmount (int i, float amount) const noexcept;

    std::array<std::atomic<float>*, numParams> pointers {};
    std::array<std::atomic<float>, numParams> matchDeltas {};
    std::array<float, numParams> values {};
    double fs = 44100.0;
};

/** 매치 오프셋이 적용되는 영역 토글. */
P sectionToggle (Section s) noexcept;

} // namespace refvox
