#include "LinearPhaseEq.h"

namespace refvox
{

void LinearPhaseEq::prepare (double sampleRate)
{
    fs = sampleRate;

    // 저역 해상도를 유지하려고 샘플레이트에 비례해 탭 수를 늘림.
    const int scale = sampleRate > 100000.0 ? 4 : (sampleRate > 50000.0 ? 2 : 1);
    taps = 4096 * scale;
    hop = 512 * scale;
    partitions = taps / hop;
    bins = hop + 1;

    designFft = std::make_unique<juce::dsp::FFT> (juce::roundToInt (std::log2 (taps)));
    hopFft = std::make_unique<juce::dsp::FFT> (juce::roundToInt (std::log2 (2 * hop)));

    window.resize ((size_t) taps);
    for (int i = 0; i < taps; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * pi * (float) i / (float) taps);

    designScratch.assign ((size_t) (2 * taps), 0.0f);
    scratch.assign ((size_t) (4 * hop), 0.0f);
    mixA.assign ((size_t) hop, 0.0f);
    mixB.assign ((size_t) hop, 0.0f);

    for (auto& v : input)    v.assign ((size_t) (2 * hop), 0.0f);
    for (auto& v : output)   v.assign ((size_t) hop, 0.0f);
    for (auto& v : spectra)  v.assign ((size_t) (partitions * bins), {});
    for (auto& v : kernels)  v.assign ((size_t) (partitions * bins), {});

    reset();
}

void LinearPhaseEq::reset() noexcept
{
    for (auto& v : input)    std::fill (v.begin(), v.end(), 0.0f);
    for (auto& v : output)   std::fill (v.begin(), v.end(), 0.0f);
    for (auto& v : spectra)  std::fill (v.begin(), v.end(), Complex {});
    position = historyIndex = 0;
    hasKernel = false;
}

void LinearPhaseEq::designKernel (const EqCoeffs& coeffs, std::vector<Complex>& destination) noexcept
{
    auto* d = designScratch.data();
    std::fill (designScratch.begin(), designScratch.end(), 0.0f);

    // 최소 위상 모드와 같은 디지털 진폭 응답을 위상 0으로 샘플링함.
    for (int k = 0; k <= taps / 2; ++k)
    {
        const double f = k * fs / taps;
        double m = 1.0;
        for (auto& c : coeffs)
            m *= c.magnitude (f, fs);
        d[2 * k] = (float) m;
        if (k > 0 && k < taps / 2)
            d[2 * (taps - k)] = (float) m;
    }
    designFft->performRealOnlyInverseTransform (d);

    // 가운데로 돌리고 창을 씌워 파티션별 스펙트럼으로 바꿈.
    for (int p = 0; p < partitions; ++p)
    {
        std::fill (scratch.begin(), scratch.end(), 0.0f);
        for (int i = 0; i < hop; ++i)
        {
            const int n = p * hop + i;
            scratch[(size_t) i] = d[(n + taps / 2) % taps] * window[(size_t) n];
        }
        hopFft->performRealOnlyForwardTransform (scratch.data(), true);
        std::memcpy (static_cast<void*> (destination.data() + p * bins), scratch.data(), sizeof (Complex) * (size_t) bins);
    }
}

void LinearPhaseEq::convolve (const std::vector<Complex>& kernel, int channel, std::vector<float>& destination) noexcept
{
    std::fill (scratch.begin(), scratch.end(), 0.0f);
    auto* sum = scratch.data();
    const auto& history = spectra[(size_t) channel];

    for (int p = 0; p < partitions; ++p)
    {
        const auto* x = reinterpret_cast<const float*> (history.data() + ((historyIndex - p + partitions) % partitions) * bins);
        const auto* h = reinterpret_cast<const float*> (kernel.data() + p * bins);
        for (int k = 0; k < bins; ++k)
        {
            sum[2 * k]     += x[2 * k] * h[2 * k]     - x[2 * k + 1] * h[2 * k + 1];
            sum[2 * k + 1] += x[2 * k] * h[2 * k + 1] + x[2 * k + 1] * h[2 * k];
        }
    }

    // 역변환이 전체 스펙트럼을 요구하는 FFT 엔진이 있어 켤레 대칭을 채움.
    for (int k = 1; k < hop; ++k)
    {
        sum[2 * (2 * hop - k)]     =  sum[2 * k];
        sum[2 * (2 * hop - k) + 1] = -sum[2 * k + 1];
    }

    hopFft->performRealOnlyInverseTransform (sum);
    std::copy_n (sum + hop, hop, destination.begin());
}

void LinearPhaseEq::runHop (const EqCoeffs& coeffs) noexcept
{
    std::array<float, numEqBands * 5> key {};
    for (size_t b = 0; b < coeffs.size(); ++b)
    {
        const auto& c = coeffs[b];
        const float parts[] = { c.a1, c.a2, c.m0, c.m1, c.m2 };
        std::copy_n (parts, 5, key.begin() + (std::ptrdiff_t) (b * 5));
    }

    bool crossfade = false;
    if (! hasKernel)
    {
        designKernel (coeffs, kernels[(size_t) activeKernel]);
        designedFor = key;
        hasKernel = true;
    }
    else if (key != designedFor)
    {
        designKernel (coeffs, kernels[(size_t) (1 - activeKernel)]);
        designedFor = key;
        crossfade = true;
    }

    historyIndex = (historyIndex + 1) % partitions;

    for (int ch = 0; ch < 2; ++ch)
    {
        auto& in = input[(size_t) ch];
        std::fill (scratch.begin(), scratch.end(), 0.0f);
        std::copy (in.begin(), in.end(), scratch.begin());
        hopFft->performRealOnlyForwardTransform (scratch.data(), true);
        std::memcpy (static_cast<void*> (spectra[(size_t) ch].data() + historyIndex * bins), scratch.data(), sizeof (Complex) * (size_t) bins);

        auto& out = output[(size_t) ch];
        convolve (kernels[(size_t) activeKernel], ch, mixA);
        if (crossfade)
        {
            convolve (kernels[(size_t) (1 - activeKernel)], ch, mixB);
            for (int i = 0; i < hop; ++i)
            {
                const float t = (float) (i + 1) / (float) hop;
                out[(size_t) i] = mixA[(size_t) i] + t * (mixB[(size_t) i] - mixA[(size_t) i]);
            }
        }
        else
        {
            std::copy (mixA.begin(), mixA.end(), out.begin());
        }

        std::copy (in.begin() + hop, in.end(), in.begin());
    }

    if (crossfade)
        activeKernel = 1 - activeKernel;
}

void LinearPhaseEq::process (float* l, float* r, int n, const EqCoeffs& coeffs) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        input[0][(size_t) (hop + position)] = l[i];
        input[1][(size_t) (hop + position)] = r[i];
        l[i] = output[0][(size_t) position];
        r[i] = output[1][(size_t) position];

        if (++position == hop)
        {
            position = 0;
            runHop (coeffs);
        }
    }
}

} // namespace refvox
