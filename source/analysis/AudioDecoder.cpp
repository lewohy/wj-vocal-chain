#include "AudioDecoder.h"

namespace refvox
{

namespace
{
    juce::String text (const char* utf8)   { return juce::String::fromUTF8 (utf8); }

    class JuceBackend final : public DecoderBackend
    {
    public:
        JuceBackend()   { formats.registerBasicFormats(); }

        juce::String getName() const override   { return "JUCE"; }

        juce::Result decode (const juce::File& file, double maxSeconds, DecodedAudio& out, const CancelCheck& cancelled) override
        {
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
            if (reader == nullptr)
                return juce::Result::fail (text ("내장 코덱이 읽을 수 없는 형식입니다."));
            if (reader->sampleRate < 8000.0 || reader->sampleRate > 768000.0 || reader->numChannels == 0 || reader->lengthInSamples <= 0)
                return juce::Result::fail (text ("오디오 헤더가 올바르지 않습니다."));

            const auto length = (int) std::min ((double) reader->lengthInSamples, maxSeconds * reader->sampleRate);
            const int channels = (int) std::min (2u, reader->numChannels);
            out.buffer.setSize (channels, length);
            out.sampleRate = reader->sampleRate;

            constexpr int block = 1 << 16;
            for (int position = 0; position < length; position += block)
            {
                if (cancelled())
                    return juce::Result::fail ("cancelled");
                if (! reader->read (&out.buffer, position, std::min (block, length - position), position, true, true))
                    return juce::Result::fail (text ("파일을 읽는 중 오류가 났습니다."));
            }
            return juce::Result::ok();
        }

    private:
        juce::AudioFormatManager formats;
    };

    class FfmpegBackend final : public DecoderBackend
    {
    public:
        juce::String getName() const override   { return "ffmpeg"; }

        juce::Result decode (const juce::File& file, double maxSeconds, DecodedAudio& out, const CancelCheck& cancelled) override
        {
            const juce::TemporaryFile temporary (".wav");
            const auto wav = temporary.getFile();

            juce::ChildProcess process;
            const juce::StringArray command { findExecutable(), "-nostdin", "-v", "error", "-y", "-i", file.getFullPathName(),
                                              "-vn", "-t", juce::String (maxSeconds), "-c:a", "pcm_f32le", wav.getFullPathName() };
            if (! process.start (command, 0))
                return juce::Result::fail (text ("ffmpeg를 찾을 수 없습니다."));

            const auto deadline = juce::Time::getMillisecondCounter() + 120000u;
            while (process.isRunning())
            {
                if (cancelled() || juce::Time::getMillisecondCounter() > deadline)
                {
                    process.kill();
                    return juce::Result::fail (cancelled() ? "cancelled" : text ("ffmpeg 변환 시간이 초과되었습니다."));
                }
                juce::Thread::sleep (20);
            }

            if (! wav.existsAsFile() || wav.getSize() == 0)
                return juce::Result::fail (text ("ffmpeg가 이 파일을 변환하지 못했습니다."));
            return JuceBackend().decode (wav, maxSeconds, out, cancelled);
        }

    private:
        /** macOS의 DAW는 셸 PATH를 물려받지 않으므로 흔한 설치 위치도 확인함. */
        static juce::String findExecutable()
        {
           #if ! JUCE_WINDOWS
            for (auto* path : { "/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/usr/bin/ffmpeg" })
                if (juce::File (path).existsAsFile())
                    return path;
           #endif
            return "ffmpeg";
        }
    };
}

std::unique_ptr<DecoderBackend> makeJuceBackend()     { return std::make_unique<JuceBackend>(); }
std::unique_ptr<DecoderBackend> makeFfmpegBackend()   { return std::make_unique<FfmpegBackend>(); }

AudioDecoder::AudioDecoder()
{
    backends.push_back (makeJuceBackend());
    backends.push_back (makeFfmpegBackend());
}

AudioDecoder::AudioDecoder (std::vector<std::unique_ptr<DecoderBackend>> backendsToUse)
    : backends (std::move (backendsToUse)) {}

juce::Result AudioDecoder::decode (const juce::File& file, DecodedAudio& out, const CancelCheck& cancelled)
{
    if (! file.existsAsFile())
        return juce::Result::fail (text ("파일이 없습니다: ") + file.getFileName());

    juce::StringArray reasons;
    for (auto& backend : backends)
    {
        const auto result = backend->decode (file, maxSeconds, out, cancelled);
        if (result.wasOk())
        {
            out.decoderName = backend->getName();
            return result;
        }
        if (cancelled())
            return juce::Result::fail ("cancelled");
        reasons.add (backend->getName() + ": " + result.getErrorMessage());
    }

    return juce::Result::fail (text ("이 파일을 디코딩하지 못했습니다. WAV(16/24/32비트)로 변환한 뒤 다시 불러와 주세요.\n")
                               + reasons.joinIntoString ("\n"));
}

} // namespace refvox
