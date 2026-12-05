#include "Maximizer.h"

#include <cmath>

namespace uvo
{
namespace
{
    constexpr double kPi = juce::MathConstants<double>::pi;

    inline double lufsFromEnergy (double energy) noexcept
    {
        return -0.691 + 10.0 * std::log10 (juce::jmax (energy, 1.0e-12));
    }

    inline double sinc (double u) noexcept
    {
        return std::abs (u) < 1.0e-9 ? 1.0 : std::sin (kPi * u) / (kPi * u);
    }

    // Finestra di Blackman centrata, definita su |u| <= N/2
    inline double blackman (double u, double N) noexcept
    {
        if (std::abs (u) >= 0.5 * N)
            return 0.0;

        return 0.42 + 0.5 * std::cos (2.0 * kPi * u / N) + 0.08 * std::cos (4.0 * kPi * u / N);
    }
}

//==============================================================================
Maximizer::Maximizer (juce::AudioProcessorValueTreeState& apvts)
{
    gainParam      = apvts.getRawParameterValue (pid::lim::gain);
    ceilingParam   = apvts.getRawParameterValue (pid::lim::ceiling);
    releaseParam   = apvts.getRawParameterValue (pid::lim::release);
    characterParam = apvts.getRawParameterValue (pid::lim::character);
    truePeakParam  = apvts.getRawParameterValue (pid::lim::truePeak);

    jassert (gainParam && ceilingParam && releaseParam && characterParam && truePeakParam);
}

//==============================================================================
void Maximizer::prepare (const juce::dsp::ProcessSpec& spec)
{
    sr = spec.sampleRate;

    // Lookahead 1.5 ms; latenza = meta' del filtro sinc + (lookahead - 1)
    attackSamples = juce::jmax (8, juce::roundToInt (0.0015 * sr));
    latency       = kInterpTaps / 2 + attackSamples - 1;

    const int ringSize = juce::nextPowerOfTwo (latency + kInterpTaps + 8);

    for (auto& r : ring)
        r.assign ((size_t) ringSize, 0.0f);

    mask = (std::uint32_t) (ringSize - 1);

    reqRing.assign  ((size_t) attackSamples, 1.0f);
    holdRing.assign ((size_t) attackSamples, 1.0f);

    // ---- Interpolatore sinc 4x: pesi per le fasi 1/4, 2/4, 3/4 ----------------------------
    // L'indice j e' l'offset (all'indietro) dal campione piu' recente n.
    // Il punto interpolato sta fra m = n - N/2 e m + 1.
    for (int p = 0; p < 3; ++p)
    {
        const double frac = (double) (p + 1) * 0.25;
        double sum = 0.0;

        for (int j = 0; j < kInterpTaps; ++j)
        {
            const double kk = (double) (kInterpTaps / 2 - j);   // posizione relativa a m
            const double u  = kk - frac;
            const double w  = sinc (u) * blackman (u, (double) kInterpTaps);

            interpCoef[(size_t) p][(size_t) j] = (float) w;
            sum += w;
        }

        for (int j = 0; j < kInterpTaps; ++j)
            interpCoef[(size_t) p][(size_t) j] = (float) ((double) interpCoef[(size_t) p][(size_t) j] / sum);
    }

    // ---- K-weighting (ITU-R BS.1770), coefficienti per qualsiasi sample rate ------------------
    {
        const double f0 = 1681.9744509555319, G = 3.99984385397, Q = 0.7071752369554193;
        const double K  = std::tan (kPi * f0 / sr);
        const double Vh = std::pow (10.0, G / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;

        kShelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
        kShelf.b1 = 2.0 * (K * K - Vh) / a0;
        kShelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        kShelf.a1 = 2.0 * (K * K - 1.0) / a0;
        kShelf.a2 = (1.0 - K / Q + K * K) / a0;
    }
    {
        const double f0 = 38.13547087613982, Q = 0.5003270373253953;
        const double K  = std::tan (kPi * f0 / sr);
        const double a0 = 1.0 + K / Q + K * K;

        kHighPass.b0 = 1.0;
        kHighPass.b1 = -2.0;
        kHighPass.b2 = 1.0;
        kHighPass.a1 = 2.0 * (K * K - 1.0) / a0;
        kHighPass.a2 = (1.0 - K / Q + K * K) / a0;
    }

    blockLen = juce::jmax (1, juce::roundToInt (0.1 * sr));   // blocchi da 100 ms

    gainSm.reset (sr, 0.020);

    reset();
}

void Maximizer::reset()
{
    for (auto& r : ring)
        std::fill (r.begin(), r.end(), 0.0f);

    wr = 0;

    std::fill (reqRing.begin(),  reqRing.end(),  1.0f);
    std::fill (holdRing.begin(), holdRing.end(), 1.0f);

    reqIdx = holdIdx = minPos = 0;
    curMin   = 1.0f;
    relState = 1.0f;
    holdSum  = (double) attackSamples;

    gainSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainParam->load()));

    for (auto& ch : kw)
        for (auto& stage : ch)
            stage.reset();

    clearLoudness();

    grDb.store (0.0f);
    outPeakDb.store (-120.0f);
}

void Maximizer::clearLoudness()
{
    blockEnergy = 0.0;
    blockCount  = 0;
    energyRing.fill (0.0);
    energyIdx = 0;
    energyFilled = 0;
    histEnergy.fill (0.0);
    histCount.fill (0.0);

    momentaryLufs.store (-120.0f);
    shortTermLufs.store (-120.0f);
    integratedLufs.store (-120.0f);
}

//==============================================================================
void Maximizer::process (juce::AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();

    if (buffer.getNumChannels() < 2 || n <= 0)
        return;

    if (loudnessResetRequested.exchange (false, std::memory_order_relaxed))
        clearLoudness();

    const float ceilLin   = juce::Decibels::decibelsToGain (ceilingParam->load());
    const float invCeil   = 1.0f / juce::jmax (1.0e-4f, ceilLin);
    const float character = juce::jlimit (0.0f, 1.0f, characterParam->load() * 0.01f);
    const bool  truePeak  = truePeakParam->load() >= 0.5f;
    const float relCoef   = (float) (1.0 - std::exp (-1.0 / (sr * 0.001 * (double) juce::jmax (1.0f, releaseParam->load()))));

    gainSm.setTargetValue (juce::Decibels::decibelsToGain (gainParam->load()));

    float* d0 = buffer.getWritePointer (0);
    float* d1 = buffer.getWritePointer (1);

    float* r0 = ring[0].data();
    float* r1 = ring[1].data();

    constexpr std::uint32_t kHalf = (std::uint32_t) (kInterpTaps / 2);

    float minGain = 1.0f, outPeak = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        // ---- 1) Gain + Character ----------------------------------------------------------
        const float g = gainSm.getNextValue();
        float s0 = d0[i] * g;
        float s1 = d1[i] * g;

        if (character > 0.0f)
        {
            s0 += character * (ceilLin * std::tanh (s0 * invCeil) - s0);
            s1 += character * (ceilLin * std::tanh (s1 * invCeil) - s1);
        }

        r0[wr & mask] = s0;
        r1[wr & mask] = s1;

        // ---- 2) Rilevamento del picco al tempo m = n - N/2 ----------------------------------
        const std::uint32_t mIdx = (wr - kHalf) & mask;
        float pk = juce::jmax (std::abs (r0[mIdx]), std::abs (r1[mIdx]));

        if (truePeak)
        {
            for (size_t p = 0; p < 3; ++p)
            {
                const auto& cf = interpCoef[p];
                float a0 = 0.0f, a1 = 0.0f;

                for (int j = 0; j < kInterpTaps; ++j)
                {
                    const std::uint32_t idx = (wr - (std::uint32_t) j) & mask;
                    a0 += cf[(size_t) j] * r0[idx];
                    a1 += cf[(size_t) j] * r1[idx];
                }

                pk = juce::jmax (pk, std::abs (a0), std::abs (a1));
            }
        }

        // ---- 3) Gain richiesto, minimo su finestra, media mobile, rilascio ---------------------
        const float required = pk > ceilLin ? ceilLin / pk : 1.0f;

        reqRing[(size_t) reqIdx] = required;

        if (required <= curMin)
        {
            curMin = required;
            minPos = reqIdx;
        }
        else if (minPos == reqIdx)   // il minimo e' appena uscito dalla finestra: ricalcola
        {
            curMin = reqRing[0];
            minPos = 0;

            for (int k = 1; k < attackSamples; ++k)
            {
                if (reqRing[(size_t) k] <= curMin)
                {
                    curMin = reqRing[(size_t) k];
                    minPos = k;
                }
            }
        }

        if (++reqIdx >= attackSamples)
            reqIdx = 0;

        const float hold = curMin;

        holdSum += (double) hold - (double) holdRing[(size_t) holdIdx];
        holdRing[(size_t) holdIdx] = hold;

        if (++holdIdx >= attackSamples)
            holdIdx = 0;

        const float smoothed = juce::jlimit (0.0f, 1.0f, (float) (holdSum / (double) attackSamples));

        if (smoothed < relState)
            relState = smoothed;                               // attacco: gia' ammorbidito dalla media mobile
        else
            relState += (smoothed - relState) * relCoef;       // rilascio esponenziale

        const float gain = relState;
        minGain = juce::jmin (minGain, gain);

        // ---- 4) Audio ritardato * gain, poi clamp di sicurezza al ceiling ---------------------------
        const std::uint32_t outIdx = (wr - (std::uint32_t) latency) & mask;

        const float y0 = juce::jlimit (-ceilLin, ceilLin, r0[outIdx] * gain);
        const float y1 = juce::jlimit (-ceilLin, ceilLin, r1[outIdx] * gain);

        d0[i] = y0;
        d1[i] = y1;

        outPeak = juce::jmax (outPeak, std::abs (y0), std::abs (y1));

        // ---- 5) Loudness (K-weighting sull'uscita) ----------------------------------------------------
        const double k0 = kw[0][1].process (kw[0][0].process ((double) y0, kShelf), kHighPass);
        const double k1 = kw[1][1].process (kw[1][0].process ((double) y1, kShelf), kHighPass);

        blockEnergy += k0 * k0 + k1 * k1;

        if (++blockCount >= blockLen)
            onLoudnessBlock();

        ++wr;
    }

    grDb.store (juce::jmax (0.0f, -juce::Decibels::gainToDecibels (minGain, -60.0f)), std::memory_order_relaxed);
    outPeakDb.store (juce::Decibels::gainToDecibels (outPeak, -120.0f), std::memory_order_relaxed);
}

//==============================================================================
void Maximizer::onLoudnessBlock()
{
    const double energy = blockEnergy / (double) blockLen;
    blockEnergy = 0.0;
    blockCount  = 0;

    energyRing[(size_t) energyIdx] = energy;
    energyIdx = (energyIdx + 1) % 30;
    energyFilled = juce::jmin (30, energyFilled + 1);

    auto meanOfLast = [this] (int count)
    {
        count = juce::jmin (count, energyFilled);
        double s = 0.0;

        for (int k = 1; k <= count; ++k)
            s += energyRing[(size_t) ((energyIdx - k + 30) % 30)];

        return count > 0 ? s / (double) count : 0.0;
    };

    const double eMomentary = meanOfLast (4);    // 400 ms
    const double eShort     = meanOfLast (30);   // 3 s

    momentaryLufs.store ((float) lufsFromEnergy (eMomentary), std::memory_order_relaxed);
    shortTermLufs.store ((float) lufsFromEnergy (eShort),     std::memory_order_relaxed);

    // ---- Integrated: gating assoluto a -70 LUFS e relativo a -10 LU ----------------------------
    if (energyFilled < 4)
        return;

    const double lm = lufsFromEnergy (eMomentary);

    if (lm <= -70.0)
        return;

    const int bin = juce::jlimit (0, kHistBins - 1, juce::roundToInt ((lm + 70.0) * 10.0));
    histCount[(size_t) bin]  += 1.0;
    histEnergy[(size_t) bin] += eMomentary;

    double cnt = 0.0, en = 0.0;

    for (int b = 0; b < kHistBins; ++b)
    {
        cnt += histCount[(size_t) b];
        en  += histEnergy[(size_t) b];
    }

    if (cnt <= 0.0)
        return;

    const double relThreshold = lufsFromEnergy (en / cnt) - 10.0;

    double cnt2 = 0.0, en2 = 0.0;

    for (int b = 0; b < kHistBins; ++b)
    {
        const double lowerEdge = -70.0 + 0.1 * (double) b;

        if (lowerEdge >= relThreshold)
        {
            cnt2 += histCount[(size_t) b];
            en2  += histEnergy[(size_t) b];
        }
    }

    const double integrated = cnt2 > 0.0 ? lufsFromEnergy (en2 / cnt2) : lufsFromEnergy (en / cnt);
    integratedLufs.store ((float) integrated, std::memory_order_relaxed);
}

} // namespace uvo
