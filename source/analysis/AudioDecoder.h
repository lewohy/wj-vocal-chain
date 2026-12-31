#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <functional>
#include <memory>
#include <vector>

namespace refvox
{

struct DecodedAudio
{
    juce::AudioBuffer<float> buffer;   // 1 또는 2채널
    double sampleRate = 0.0;
    juce::String decoderName;
};

/** 긴 작업이 중간에 멈출 수 있게 하는 취소 확인 함수. true면 멈춤. */
using CancelCheck = std::function<bool()>;

/** 디코더 추상화. 플랫폼 코덱이나 다른 라이브러리는 이 인터페이스를 구현해 AudioDecoder에 추가하면 됨. */
class DecoderBackend
{
public:
    virtual ~DecoderBackend() = default;
    virtual juce::String getName() const = 0;
    virtual juce::Result decode (const juce::File&, double maxSeconds, DecodedAudio&, const CancelCheck&) = 0;
};

/** 등록된 백엔드를 차례로 시도함. 기본값은 JUCE 내장 코덱이고, 실패하면 ffmpeg로 임시 WAV를 만들어 읽음. */
class AudioDecoder
{
public:
    AudioDecoder();
    explicit AudioDecoder (std::vector<std::unique_ptr<DecoderBackend>> backendsToUse);

    /** 백그라운드 스레드에서만 호출해야 함. */
    juce::Result decode (const juce::File&, DecodedAudio&, const CancelCheck&);

    static constexpr double maxSeconds = 600.0;

private:
    std::vector<std::unique_ptr<DecoderBackend>> backends;
};

std::unique_ptr<DecoderBackend> makeJuceBackend();
std::unique_ptr<DecoderBackend> makeFfmpegBackend();

} // namespace refvox
