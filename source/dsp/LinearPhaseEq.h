#pragma once

#include "Primitives.h"

namespace refvox
{

constexpr int numEqBands = 6;
using EqCoeffs = std::array<SvfCoeffs, numEqBands>;

/** 주파수 분할 overlap-save 컨볼루션으로 만든 선형 위상 EQ.
    커널 설계까지 오디오 스레드에서 홉마다 최대 한 번만 하고 메모리는 prepare에서 모두 잡음.
    다른 스레드에 기대지 않으므로 오프라인 렌더에서도 오토메이션이 정확함. */
class LinearPhaseEq
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    int latency() const noexcept   { return hop + taps / 2; }

    void process (float* l, float* r, int n, const EqCoeffs& coeffs) noexcept;

private:
    using Complex = std::complex<float>;

    void designKernel (const EqCoeffs& coeffs, std::vector<Complex>& destination) noexcept;
    void convolve (const std::vector<Complex>& kernel, int channel, std::vector<float>& destination) noexcept;
    void runHop (const EqCoeffs& coeffs) noexcept;

    double fs = 48000.0;
    int taps = 4096, hop = 512, partitions = 8, bins = 513;
    int position = 0, historyIndex = 0, activeKernel = 0;
    bool hasKernel = false;
    std::array<float, numEqBands * 5> designedFor {};

    std::unique_ptr<juce::dsp::FFT> designFft, hopFft;
    std::vector<float> window, scratch, designScratch, mixA, mixB;
    std::array<std::vector<float>, 2> input, output;
    std::array<std::vector<Complex>, 2> spectra;   // 채널별 [파티션][빈]
    std::array<std::vector<Complex>, 2> kernels;   // 현재와 다음 커널
};

} // namespace refvox
