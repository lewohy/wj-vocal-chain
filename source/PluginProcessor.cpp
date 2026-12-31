#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "presets/FactoryPresets.h"

namespace refvox
{

namespace
{
    const juce::Identifier stateId { "RefVoxState" }, paramsId { "Params" }, versionId { "version" }, orderId { "order" },
                           referenceId { "reference" }, sourceId { "source" }, deltasId { "Deltas" }, slotId { "OtherSlot" },
                           activeSlotId { "activeSlot" };
    constexpr int stateVersion = 1;
}

RefVoxProcessor::RefVoxProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, paramsId, createParameterLayout()),
      params (state),
      chain (params),
      engine (chain.tap)
{
    monoScratch.calloc (maxChunk);
    factoryPresets();   // 정적 테이블을 메시지 스레드에서 미리 만들어 둠.
    engine.addChangeListener (this);
    startTimerHz (15);
}

RefVoxProcessor::~RefVoxProcessor()
{
    stopTimer();
    engine.removeChangeListener (this);
}

void RefVoxProcessor::prepareToPlay (double sampleRate, int)
{
    if (engine.isLearning())
        engine.cancel();   // 샘플레이트가 섞인 Learn 데이터는 쓸 수 없음.
    chain.prepare (sampleRate);
    setLatencySamples (chain.latencySamples());
}

void RefVoxProcessor::reset()   { chain.reset(); }

bool RefVoxProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo);
}

void RefVoxProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), channels = buffer.getNumChannels();
    if (n == 0 || channels == 0)
        return;

    double bpm = 120.0;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            bpm = position->getBpm().orFallback (120.0);

    auto* left = buffer.getWritePointer (0);
    if (channels >= 2)
    {
        auto* right = buffer.getWritePointer (1);
        if (getTotalNumInputChannels() == 1)
            juce::FloatVectorOperations::copy (right, left, n);
        chain.process (left, right, n, bpm);
        for (int ch = 2; ch < channels; ++ch)
            buffer.clear (ch, 0, n);
        return;
    }

    // 모노 출력: 내부는 스테레오로 돌리고 합침. 호스트 블록이 커도 고정 크기 버퍼로 나눠 처리함.
    for (int offset = 0; offset < n; offset += maxChunk)
    {
        const int count = std::min (maxChunk, n - offset);
        juce::FloatVectorOperations::copy (monoScratch.get(), left + offset, count);
        chain.process (left + offset, monoScratch.get(), count, bpm);
        juce::FloatVectorOperations::add (left + offset, monoScratch.get(), count);
        juce::FloatVectorOperations::multiply (left + offset, 0.5f, count);
    }
}

double RefVoxProcessor::getTailLengthSeconds() const
{
    const auto value = [this] (P p) { return (double) params.effective (p); };
    if (value (P::sp_on) < 0.5)
        return 0.1;
    const double feedback = value (P::dl_fb) * 0.01;
    const double repeats = feedback > 0.01 ? std::min (100.0, std::log (0.001) / std::log (feedback)) : 1.0;
    // 싱크 상태에서는 템포를 알 수 없어 최대 지연으로 잡음.
    const double delay = value (P::dl_sync) >= 0.5 ? SpaceStage::maxDelaySeconds : value (P::dl_time) * 0.001;
    return value (P::rv_pre) * 0.001 + value (P::rv_decay) + (value (P::dl_mix) > 0.0 ? delay * (repeats + 1.0) : 0.0);
}

juce::AudioProcessorParameter* RefVoxProcessor::getBypassParameter() const
{
    return state.getParameter (spec (P::bypass).id);
}

//==============================================================================
juce::ValueTree RefVoxProcessor::captureState()
{
    juce::ValueTree tree (stateId);
    tree.setProperty (versionId, stateVersion, nullptr);
    tree.setProperty (orderId, juce::String::toHexString ((int) packOrder (chain.getOrder())), nullptr);
    if (const auto r = engine.getReference())
        tree.setProperty (referenceId, r->toJson(), nullptr);
    if (const auto s = engine.getSource())
        tree.setProperty (sourceId, s->toJson(), nullptr);

    juce::ValueTree deltas (deltasId);
    const auto values = params.getMatchDeltas();
    for (size_t i = 0; i < values.size(); ++i)
        if (! juce::exactlyEqual (values[i], 0.0f))
            deltas.setProperty (paramSpecs()[i].id, values[i], nullptr);
    tree.appendChild (deltas, nullptr);
    tree.appendChild (state.copyState(), nullptr);
    return tree;
}

void RefVoxProcessor::restoreState (const juce::ValueTree& tree)
{
    if (! tree.hasType (stateId))
        return;

    if (auto stored = tree.getChildWithName (paramsId); stored.isValid())
    {
        // 저장 파일에 없는(나중 버전에서 추가된) 파라미터는 기본값으로 채움. 그러지 않으면 이전 값이 남음.
        for (int i = 0; i < numParams; ++i)
        {
            const auto& s = paramSpecs()[(size_t) i];
            auto entry = stored.getChildWithProperty ("id", s.id);
            const float value = entry.isValid() ? (float) entry.getProperty ("value", s.def) : s.def;
            setParamValue (static_cast<P> (i), std::isfinite (value) ? value : s.def);
        }
    }

    chain.setOrder (unpackOrder ((juce::uint32) tree.getProperty (orderId).toString().getHexValue32()));

    const auto profile = [&] (const juce::Identifier& id) -> std::optional<ReferenceProfile>
    {
        ReferenceProfile p;
        const auto json = tree.getProperty (id).toString();
        return json.isNotEmpty() && ReferenceProfile::fromJson (json, p).wasOk() ? std::optional (p) : std::nullopt;
    };
    engine.setProfiles (profile (referenceId), profile (sourceId));

    MatchDeltas deltas {};
    const auto stored = tree.getChildWithName (deltasId);
    for (size_t i = 0; i < deltas.size(); ++i)
        deltas[i] = (float) stored.getProperty (paramSpecs()[i].id, 0.0f);
    params.setMatchDeltas (deltas);
    ++revision;
}

void RefVoxProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    auto tree = captureState();
    tree.setProperty (activeSlotId, activeSlot, nullptr);
    if (const auto& other = slots[(size_t) (1 - activeSlot)]; other.isValid())
    {
        juce::ValueTree holder (slotId);
        holder.appendChild (other.createCopy(), nullptr);
        tree.appendChild (holder, nullptr);
    }
    if (const auto xml = tree.createXml())
        copyXmlToBinary (*xml, destination);
}

void RefVoxProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr)
        return;
    const auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.hasType (stateId))
        return;

    activeSlot = juce::jlimit (0, 1, (int) tree.getProperty (activeSlotId, 0));
    slots = {};
    if (const auto other = tree.getChildWithName (slotId).getChild (0); other.isValid())
        slots[(size_t) (1 - activeSlot)] = other.createCopy();
    restoreState (tree);
}

//==============================================================================
void RefVoxProcessor::setParamValue (P p, float value)
{
    auto* parameter = state.getParameter (spec (p).id);
    const float target = parameter->convertTo0to1 (value);
    if (juce::exactlyEqual (target, parameter->getValue()))
        return;
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost (target);
    parameter->endChangeGesture();
}

void RefVoxProcessor::applyFactoryPreset (int presetIndex)
{
    const auto& presets = factoryPresets();
    if (! juce::isPositiveAndBelow (presetIndex, (int) presets.size()))
        return;

    std::array<float, numParams> values;
    for (size_t i = 0; i < values.size(); ++i)
        values[i] = paramSpecs()[i].def;
    for (const auto& [p, v] : presets[(size_t) presetIndex].values)
        values[(size_t) index (p)] = v;
    for (int i = 0; i < numParams; ++i)
        if (! isPresetNeutral (static_cast<P> (i)))
            setParamValue (static_cast<P> (i), values[(size_t) i]);

    chain.setOrder (defaultOrder);
    recomputeMatch();
    ++revision;
}

juce::File RefVoxProcessor::presetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RefVox").getChildFile ("Presets");
}

juce::Result RefVoxProcessor::savePreset (const juce::File& file)
{
    const auto xml = captureState().createXml();
    if (const auto made = file.getParentDirectory().createDirectory(); made.failed())
        return made;
    return xml != nullptr && xml->writeTo (file) ? juce::Result::ok()
                                                 : juce::Result::fail (juce::String::fromUTF8 ("프리셋을 저장하지 못했습니다."));
}

juce::Result RefVoxProcessor::loadPreset (const juce::File& file)
{
    const auto xml = juce::parseXML (file);
    const auto tree = xml != nullptr ? juce::ValueTree::fromXml (*xml) : juce::ValueTree();
    if (! tree.hasType (stateId))
        return juce::Result::fail (juce::String::fromUTF8 ("RefVox 프리셋 파일이 아닙니다."));
    restoreState (tree);
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    return juce::Result::ok();
}

void RefVoxProcessor::setStageOrder (const StageOrder& order)
{
    chain.setOrder (order);
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void RefVoxProcessor::moveStage (int from, int to)
{
    auto order = chain.getOrder();
    if (from == to || ! juce::isPositiveAndBelow (from, numStages) || ! juce::isPositiveAndBelow (to, numStages))
        return;
    const auto begin = order.begin();
    if (from < to)
        std::rotate (begin + from, begin + from + 1, begin + to + 1);
    else
        std::rotate (begin + to, begin + from, begin + from + 1);
    setStageOrder (order);
}

void RefVoxProcessor::switchSlot()
{
    slots[(size_t) activeSlot] = captureState();
    activeSlot = 1 - activeSlot;
    if (slots[(size_t) activeSlot].isValid())
        restoreState (slots[(size_t) activeSlot]);
    ++revision;
}

void RefVoxProcessor::copyToOtherSlot()   { slots[(size_t) (1 - activeSlot)] = captureState(); }

//==============================================================================
void RefVoxProcessor::recomputeMatch()
{
    const auto reference = engine.getReference();
    if (! reference)
        return;

    MatchMapper::Settings settings;
    settings.sampleRate = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    settings.eqMode = juce::roundToInt (params.raw (P::eq_mode));
    settings.compAIsFet = params.raw (P::ca_model) >= 0.5f;

    const auto source = engine.getSource();
    const auto result = MatchMapper::map (*reference, source ? *source : ReferenceProfile::neutralVocal(), settings);
    params.setMatchDeltas (result.deltasFrom ([this] (P p) { return params.raw (p); }));

    matchNotes = result.notes;
    if (! source)
        matchNotes.insert (0, juce::String::fromUTF8 ("내 보컬 Learn 전: 일반 보컬 기준으로 계산함"));

    // 꺼진 모듈은 매치가 적용돼도 들리지 않으므로 알려 줌. 사용자가 끈 것을 마음대로 켜지는 않음.
    juce::StringArray disabled;
    for (const auto id : { StageId::CompA, StageId::Saturation, StageId::CompB, StageId::DeEsser, StageId::Eq, StageId::Space })
        if (params.raw (stageSwitch (id)) < 0.5f)
            disabled.add (stageName (id));
    if (! disabled.isEmpty())
        matchNotes.add (juce::String::fromUTF8 ("꺼져 있어 매치가 들리지 않는 모듈: ") + disabled.joinIntoString (", "));

    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    ++revision;
}

void RefVoxProcessor::clearMatch()
{
    engine.setProfiles (std::nullopt, engine.getSource());
    params.setMatchDeltas ({});
    matchNotes.clear();
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    ++revision;
}

void RefVoxProcessor::bakeMatchIntoKnobs()
{
    std::array<float, numParams> values;
    for (int i = 0; i < numParams; ++i)
        values[(size_t) i] = params.effective (static_cast<P> (i));
    params.setMatchDeltas ({});
    for (int i = 0; i < numParams; ++i)
        if (paramSpecs()[(size_t) i].section != Section::None)
            setParamValue (static_cast<P> (i), values[(size_t) i]);
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    ++revision;
}

bool RefVoxProcessor::hasMatch() const
{
    const auto deltas = params.getMatchDeltas();
    return std::any_of (deltas.begin(), deltas.end(), [] (float d) { return ! juce::exactlyEqual (d, 0.0f); });
}

void RefVoxProcessor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (engine.consumeNewResult())
        recomputeMatch();
    ++revision;
}

void RefVoxProcessor::timerCallback()
{
    // 오디오 스레드에서 호스트에 직접 알리면 잠금이 걸릴 수 있어 여기서 확인함.
    if (const int latency = chain.latencySamples(); latency != getLatencySamples())
        setLatencySamples (latency);
}

juce::AudioProcessorEditor* RefVoxProcessor::createEditor()   { return new RefVoxEditor (*this); }

} // namespace refvox

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()   { return new refvox::RefVoxProcessor(); }
