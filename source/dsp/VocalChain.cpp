#include "VocalChain.h"

namespace refvox
{

namespace
{
    struct StageInfo { const char* name; P enabled; };
    constexpr StageInfo stageInfo[numStages] = {
        { "Repair", P::rep_on }, { "Voice FX", P::vox_on }, { "Comp A", P::ca_on }, { "Saturation", P::sat_on },
        { "Comp B", P::cb_on },  { "De-esser", P::ds_on },  { "EQ", P::eq_on },     { "Space", P::sp_on } };

    std::unique_ptr<Stage> makeStage (StageId id)
    {
        switch (id)
        {
            case StageId::Repair:     return std::make_unique<RepairStage>();
            case StageId::Voice:      return std::make_unique<VoiceStage>();
            case StageId::CompA:      return std::make_unique<CompressorAStage>();
            case StageId::Saturation: return std::make_unique<SaturationStage>();
            case StageId::CompB:      return std::make_unique<CompressorBStage>();
            case StageId::DeEsser:    return std::make_unique<DeEsserStage>();
            case StageId::Eq:         return std::make_unique<EqStage>();
            case StageId::Space:      return std::make_unique<SpaceStage>();
        }
        return {};
    }

    constexpr int maxStageLatency = 1 << 15;
    constexpr double fadeSeconds = 0.006;

    /** current를 target 쪽으로 한 청크만큼 옮김. */
    float approach (float current, float target, int n, double fs) noexcept
    {
        const float step = (float) (n / (fadeSeconds * fs));
        return current + juce::jlimit (-step, step, target - current);
    }
}

const char* stageName (StageId id) noexcept   { return stageInfo[(int) id].name; }
P stageSwitch (StageId id) noexcept           { return stageInfo[(int) id].enabled; }

juce::uint32 packOrder (const StageOrder& o) noexcept
{
    juce::uint32 packed = 0;
    for (size_t i = 0; i < o.size(); ++i)
        packed |= (juce::uint32) o[i] << (4 * i);
    return packed;
}

StageOrder unpackOrder (juce::uint32 packed) noexcept
{
    StageOrder o {};
    unsigned seen = 0;
    for (size_t i = 0; i < o.size(); ++i)
    {
        const auto id = (packed >> (4 * i)) & 15u;
        if (id >= (unsigned) numStages)
            return defaultOrder;
        o[i] = static_cast<StageId> (id);
        seen |= 1u << id;
    }
    return seen == (1u << numStages) - 1 ? o : defaultOrder;
}

//==============================================================================
void InputTap::push (const float* l, const float* r, int n) noexcept
{
    if (! active.load (std::memory_order_relaxed))
        return;
    int offset = 0;
    const auto scope = fifo.write (n);
    scope.forEach ([&] (int i) { data[(size_t) i] = 0.5f * (l[offset] + r[offset]); ++offset; });
}

int InputTap::pull (float* destination, int maxSamples) noexcept
{
    int offset = 0;
    const auto scope = fifo.read (maxSamples);
    scope.forEach ([&] (int i) { destination[offset++] = data[(size_t) i]; });
    return offset;
}

//==============================================================================
VocalChain::VocalChain (ParamBank& bank)
    : params (bank), requestedOrder (packOrder (defaultOrder))
{
    for (int i = 0; i < numStages; ++i)
        slots[(size_t) i].stage = makeStage (static_cast<StageId> (i));
}

void VocalChain::prepare (double sampleRate)
{
    fs = sampleRate;
    params.prepare (fs);
    for (auto& slot : slots)
    {
        slot.stage->prepare (fs);
        for (auto& d : slot.dryDelay)
            d.allocate (maxStageLatency);
    }
    for (auto& d : bypassDelay)
        d.allocate (2 * maxStageLatency);
    limiter.prepare (fs);
    loudness.prepare (fs);
    reset();
}

void VocalChain::reset() noexcept
{
    params.prepare (fs);
    for (size_t i = 0; i < slots.size(); ++i)
    {
        slots[i].stage->reset();
        for (auto& d : slots[i].dryDelay)
            d.clear();
        slots[i].mix = params.on (stageInfo[i].enabled) ? 1.0f : 0.0f;
        slots[i].warmUp = slots[i].mix > 0.0f ? 0 : -1;
    }
    for (auto& d : bypassDelay)
        d.clear();
    for (auto& f : dcFilter)
        f.reset();
    limiter.reset();
    loudness.reset();
    inputLevel.reset();
    outputLevel.reset();

    appliedOrder = 0;   // 모든 모듈을 다시 설정하게 함.
    applyConfiguration();
    inputGain.snap (dbToGain (params[P::in_trim]) * (params.on (P::in_phase) ? -1.0f : 1.0f));
    outputGain.snap (dbToGain (params[P::out_gain]));
    ceiling = dbToGain (params[P::lim_ceil]);
    dcMix = params.on (P::in_dc) ? 1.0f : 0.0f;
    bypassMix = params.on (P::bypass) ? 1.0f : 0.0f;
    fade = 1.0f;
    holdSamples = 0;
}

bool VocalChain::configurationChanged() const noexcept
{
    if (requestedOrder.load (std::memory_order_relaxed) != appliedOrder)
        return true;
    for (int i = 0; i < numParams; ++i)
        if (paramSpecs()[(size_t) i].kind == Kind::Choice
            && ! juce::exactlyEqual (applied[(size_t) i], params[static_cast<P> (i)]))
            return true;
    return false;
}

void VocalChain::applyConfiguration() noexcept
{
    constexpr std::pair<P, StageId> owners[] = {
        { P::rep_slope, StageId::Repair }, { P::vox_mode, StageId::Voice },
        { P::ca_model, StageId::CompA },   { P::ca_os, StageId::CompA },
        { P::sat_model, StageId::Saturation }, { P::dig_mode, StageId::Saturation }, { P::sat_os, StageId::Saturation },
        { P::eq_mode, StageId::Eq },       { P::rv_type, StageId::Space } };

    // 바뀐 모듈만 다시 설정해서 다른 모듈의 잔향이 끊기지 않게 함.
    std::array<bool, numStages> dirty {};
    const bool first = appliedOrder == 0;
    for (auto& [param, stage] : owners)
        if (first || ! juce::exactlyEqual (applied[(size_t) index (param)], params[param]))
            dirty[(size_t) stage] = true;

    for (int i = 0; i < numParams; ++i)
        applied[(size_t) i] = params[static_cast<P> (i)];

    const auto previousOrder = appliedOrder;
    appliedOrder = requestedOrder.load();
    order = unpackOrder (appliedOrder);

    int total = limiter.latency();
    holdSamples = 0;
    for (size_t i = 0; i < slots.size(); ++i)
    {
        if (dirty[i])
            slots[i].stage->configure (params);
        slots[i].latency = slots[i].stage->latency (params);
        jassert (slots[i].latency < maxStageLatency);
        total += slots[i].latency;
        if (dirty[i] && slots[i].mix > 0.0f && slots[i].latency > 0)
            holdSamples += slots[i].latency + maxChunk;
    }

    // 순서가 바뀌면 각 모듈의 지연 버퍼에 이전 순서의 신호가 남으므로 모두 빠져나갈 때까지 무음을 유지함.
    if (! first && previousOrder != appliedOrder)
        holdSamples = total + maxChunk;
    totalLatency.store (total);
}

void VocalChain::runSlot (Slot& slot, bool enabled, float* l, float* r, int n, const ProcessInfo& info) noexcept
{
    float dryL[maxChunk], dryR[maxChunk];
    for (int i = 0; i < n; ++i)
    {
        slot.dryDelay[0].push (l[i]);
        slot.dryDelay[1].push (r[i]);
        dryL[i] = slot.dryDelay[0].read (slot.latency);
        dryR[i] = slot.dryDelay[1].read (slot.latency);
    }

    const float start = slot.mix;

    // 켤 때는 묵은 상태를 버리고, 지연만큼 미리 돌려 출력이 채워진 뒤에 페이드를 시작함. 그러지 않으면 무음에서 튀는 클릭이 남.
    if (enabled && start <= 0.0f && slot.warmUp < 0)
    {
        slot.stage->reset();
        slot.warmUp = slot.latency > 0 ? slot.latency + maxChunk : 0;
    }
    const bool warming = enabled && slot.warmUp > 0;
    const float end = approach (start, enabled && ! warming ? 1.0f : 0.0f, n, fs);
    slot.mix = end;
    if (warming)
        slot.warmUp = std::max (0, slot.warmUp - n);
    if (! enabled && end <= 0.0f)
        slot.warmUp = -1;

    if (start <= 0.0f && end <= 0.0f && ! warming)
    {
        std::copy_n (dryL, n, l);
        std::copy_n (dryR, n, r);
        return;
    }

    slot.stage->process (l, r, n, info);

    if (start >= 1.0f && end >= 1.0f)
        return;

    for (int i = 0; i < n; ++i)
    {
        const float m = start + (end - start) * (float) (i + 1) / (float) n;
        l[i] = dryL[i] + m * (l[i] - dryL[i]);
        r[i] = dryR[i] + m * (r[i] - dryR[i]);
    }
}

void VocalChain::processChunk (float* l, float* r, int n, const ProcessInfo& info) noexcept
{
    params.advance (n);

    // 순서나 알고리즘 선택이 바뀌면 짧게 페이드아웃한 뒤 바꾸고 다시 올려서 클릭을 없앰.
    const bool pending = configurationChanged();
    if (pending && fade <= 0.0f)
        applyConfiguration();
    const float fadeStart = fade;
    const bool silent = (pending && fadeStart > 0.0f) || holdSamples > 0;
    fade = approach (fade, silent ? 0.0f : 1.0f, n, fs);
    holdSamples = std::max (0, holdSamples - n);

    // 비정상 입력이 필터와 딜레이 상태를 영구히 오염시키지 않게 입구에서 막음.
    for (int i = 0; i < n; ++i)
    {
        l[i] = std::isfinite (l[i]) ? l[i] : 0.0f;
        r[i] = std::isfinite (r[i]) ? r[i] : 0.0f;
    }

    inputLevel.process (l, r, n, fs);

    // 이 값은 청크마다 고정이라 바이패스 지연이 설정 변경과 함께 바뀜.
    const int latency = totalLatency.load (std::memory_order_relaxed);
    float dryL[maxChunk], dryR[maxChunk];
    for (int i = 0; i < n; ++i)
    {
        bypassDelay[0].push (l[i]);
        bypassDelay[1].push (r[i]);
        dryL[i] = bypassDelay[0].read (latency);
        dryR[i] = bypassDelay[1].read (latency);
    }

    const auto dc = SvfCoeffs::make (FilterType::HighPass, fs, 6.0, 0.7071);
    const float dcStart = dcMix;
    dcMix = approach (dcMix, params.on (P::in_dc) ? 1.0f : 0.0f, n, fs);
    inputGain.begin (dbToGain (params[P::in_trim]) * (params.on (P::in_phase) ? -1.0f : 1.0f), n);
    for (int i = 0; i < n; ++i)
    {
        const float g = inputGain.next();
        const float m = dcStart + (dcMix - dcStart) * (float) (i + 1) / (float) n;
        l[i] = g * (l[i] + m * (dcFilter[0].process (l[i], dc) - l[i]));
        r[i] = g * (r[i] + m * (dcFilter[1].process (r[i], dc) - r[i]));
    }

    tap.push (l, r, n);

    for (const auto id : order)
        runSlot (slots[(size_t) id], params.on (stageInfo[(int) id].enabled), l, r, n, info);

    outputGain.begin (dbToGain (params[P::out_gain]), n);
    for (int i = 0; i < n; ++i)
    {
        const float g = outputGain.next() * (fadeStart + (fade - fadeStart) * (float) (i + 1) / (float) n);
        l[i] *= g;
        r[i] *= g;
    }

    const float nextCeiling = dbToGain (params[P::lim_ceil]);
    limiter.process (l, r, n, ceiling, (nextCeiling - ceiling) / (float) n, params[P::lim_rel] * 0.001f, params.on (P::lim_on));
    ceiling = nextCeiling;

    const float bypassStart = bypassMix;
    bypassMix = approach (bypassMix, params.on (P::bypass) ? 1.0f : 0.0f, n, fs);
    if (bypassStart > 0.0f || bypassMix > 0.0f)
        for (int i = 0; i < n; ++i)
        {
            const float m = bypassStart + (bypassMix - bypassStart) * (float) (i + 1) / (float) n;
            l[i] = m >= 1.0f ? dryL[i] : l[i] + m * (dryL[i] - l[i]);
            r[i] = m >= 1.0f ? dryR[i] : r[i] + m * (dryR[i] - r[i]);
        }

    outputLevel.process (l, r, n, fs);
    loudness.process (l, r, n);
}

void VocalChain::process (float* l, float* r, int n, double bpm) noexcept
{
    if (resetLoudness.exchange (false))
        loudness.reset();

    const ProcessInfo info { params, bpm };
    const auto grOf = [&] (StageId id)
    {
        const auto& s = slots[(size_t) id];
        return s.mix > 0.0f ? s.stage->gainReductionDb() : 0.0f;
    };

    float repair = 0, compA = 0, compB = 0, deEsser = 0, limit = 0;
    for (int offset = 0; offset < n; offset += maxChunk)
    {
        processChunk (l + offset, r + offset, std::min (maxChunk, n - offset), info);
        repair = std::min (repair, grOf (StageId::Repair));
        compA = std::min (compA, grOf (StageId::CompA));
        compB = std::min (compB, grOf (StageId::CompB));
        deEsser = std::min (deEsser, grOf (StageId::DeEsser));
        limit = std::min (limit, limiter.reductionDb);
    }

    const auto relaxed = std::memory_order_relaxed;
    meters.inputPeakDb.store (inputLevel.peakDb(), relaxed);
    meters.inputRmsDb.store (inputLevel.rmsDb(), relaxed);
    meters.outputPeakDb.store (outputLevel.peakDb(), relaxed);
    meters.outputRmsDb.store (outputLevel.rmsDb(), relaxed);
    meters.repairGr.store (repair, relaxed);
    meters.compAGr.store (compA, relaxed);
    meters.compBGr.store (compB, relaxed);
    meters.deEsserGr.store (deEsser, relaxed);
    meters.limiterGr.store (limit, relaxed);
    meters.lufsMomentary.store (loudness.momentary, relaxed);
    meters.lufsShortTerm.store (loudness.shortTerm, relaxed);
    meters.lufsIntegrated.store (loudness.integrated, relaxed);
}

} // namespace refvox
