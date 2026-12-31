#include "VocalIsolator.h"
#include <juce_dsp/juce_dsp.h>
#include <complex>

namespace refvox
{

std::vector<float> PassThroughIsolator::isolate (const DecodedAudio& audio, const CancelCheck&)
{
    const int n = audio.buffer.getNumSamples(), channels = audio.buffer.getNumChannels();
    std::vector<float> mono ((size_t) n, 0.0f);
    for (int ch = 0; ch < channels; ++ch)
        juce::FloatVectorOperations::addWithMultiply (mono.data(), audio.buffer.getReadPointer (ch), 1.0f / (float) channels, n);
    return mono;
}

std::vector<float> CenterMaskIsolator::isolate (const DecodedAudio& audio, const CancelCheck& cancelled)
{
    const int n = audio.buffer.getNumSamples();
    const auto* left = audio.buffer.getReadPointer (0);
    const auto* right = audio.buffer.getReadPointer (audio.buffer.getNumChannels() - 1);

    const int order = audio.sampleRate > 60000.0 ? 13 : 12;
    const int size = 1 << order, hop = size / 4;
    juce::dsp::FFT fft (order);

    std::vector<float> window ((size_t) size);
    for (int i = 0; i < size; ++i)
        window[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size));

    // 보컬 대역 밖(110 Hz 아래, 14 kHz 위)은 부드럽게 줄임.
    std::vector<float> band ((size_t) (size / 2 + 1));
    for (size_t k = 0; k < band.size(); ++k)
    {
        const double f = (double) k * audio.sampleRate / size;
        const double low = f / 110.0, high = f / 14000.0;
        band[k] = (float) (std::pow (low, 4.0) / (1.0 + std::pow (low, 4.0)) / (1.0 + std::pow (high, 8.0)));
    }

    std::vector<float> result ((size_t) n, 0.0f), l ((size_t) (2 * size)), r ((size_t) (2 * size));
    std::vector<float> smoothed (band.size(), 0.0f);

    for (int start = -size + hop; start < n; start += hop)
    {
        if (cancelled())
            return {};

        for (int i = 0; i < size; ++i)
        {
            const int t = start + i;
            const bool inside = t >= 0 && t < n;
            l[(size_t) i] = inside ? left[t] * window[(size_t) i] : 0.0f;
            r[(size_t) i] = inside ? right[t] * window[(size_t) i] : 0.0f;
        }
        std::fill (l.begin() + size, l.end(), 0.0f);
        std::fill (r.begin() + size, r.end(), 0.0f);
        fft.performRealOnlyForwardTransform (l.data(), true);
        fft.performRealOnlyForwardTransform (r.data(), true);

        auto* a = reinterpret_cast<std::complex<float>*> (l.data());
        const auto* b = reinterpret_cast<const std::complex<float>*> (r.data());
        for (size_t k = 0; k < band.size(); ++k)
        {
            // 좌우가 완전히 같으면 1, 한쪽에만 있거나 역상이면 0이 되는 유사도임.
            const float total = std::norm (a[k]) + std::norm (b[k]) + 1.0e-12f;
            const float similarity = std::max (0.0f, 2.0f * (a[k].real() * b[k].real() + a[k].imag() * b[k].imag()) / total);
            const float mask = std::pow (similarity, 4.0f) * band[k];
            smoothed[k] = 0.5f * (smoothed[k] + mask);
            a[k] = 0.5f * (a[k] + b[k]) * smoothed[k];
        }
        for (size_t k = 1; k < (size_t) size / 2; ++k)
            a[(size_t) size - k] = std::conj (a[k]);
        fft.performRealOnlyInverseTransform (l.data());

        for (int i = 0; i < size; ++i)
            if (const int t = start + i; t >= 0 && t < n)
                result[(size_t) t] += 0.5f * l[(size_t) i] * window[(size_t) i];
    }
    return result;
}

} // namespace refvox
