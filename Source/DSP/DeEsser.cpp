#include "DeEsser.h"

#include <cmath>
#include <complex>

namespace uvo
{
namespace
{
    constexpr float  kKneeDb       = 4.0f;     // morbidezza attorno alla soglia
    constexpr float  kSlope        = 0.85f;    // ~ 6.5:1 sopra la soglia
    constexpr double kAttackSec    = 0.0003;   // 0.3 ms
    constexpr double kReleaseSec   = 0.040;    // 40 ms

    inline float softKnee (float over, float knee) noexcept
    {
        if (over <= -0.5f * knee) return 0.0f;
        if (over >=  0.5f * knee) return over;

        const float t = over + 0.5f * knee;
        return t * t / (2.0f * knee);
    }
}

//==============================================================================
DeEsser::DeEsser (juce::AudioProcessorValueTreeState& apvts)
{
    thresholdParam = apvts.getRawParameterValue (pid::des::threshold);
    freqParam      = apvts.getRawParameterValue (pid::des::freq);
    qParam         = apvts.getRawParameterValue (pid::des::q);
    rangeParam     = apvts.getRawParameterValue (pid::des::range);
    modeParam      = apvts.getRawParameterValue (pid::des::mode);
    listenParam    = apvts.getRawParameterValue (pid::des::listen);

    jassert (thresholdParam && freqParam && qParam && rangeParam && modeParam && listenParam);
}

//==============================================================================
DeEsser::Coeffs DeEsser::makeBandPass (double freqHz, double q, double sr) noexcept
{
    const double f     = juce::jlimit (20.0, 0.45 * sr, freqHz);
    const double w0    = juce::MathConstants<double>::twoPi * f / sr;
    const double cosw  = std::cos (w0);
    const double alpha = std::sin (w0) / (2.0 * juce::jlimit (0.1, 18.0, q));
    const double a0    = 1.0 + alpha;

    Coeffs c;
    c.b0 =  alpha / a0;          // band-pass con picco a 0 dB
    c.b1 =  0.0;
    c.b2 = -alpha / a0;
    c.a1 = -2.0 * cosw / a0;
    c.a2 = (1.0 - alpha) / a0;
    return c;
}

//==============================================================================
void DeEsser::prepare (const juce::dsp::ProcessSpec& spec)
{
    sampleRate.store (spec.sampleRate);

    freqSm.reset   (spec.sampleRate, 0.020);
    qSm.reset      (spec.sampleRate, 0.020);
    listenSm.reset (spec.sampleRate, 0.010);

    reset();
}

void DeEsser::reset()
{
    for (auto& f : bp)
        f.reset();

    env = 0.0;
    coeffsValid = false;

    freqSm.setCurrentAndTargetValue   (freqParam->load());
    qSm.setCurrentAndTargetValue      (qParam->load());
    listenSm.setCurrentAndTargetValue (listenParam->load() >= 0.5f ? 1.0f : 0.0f);

    reductionDb.store (0.0f);
    bandLevelDb.store (-120.0f);
}

//==============================================================================
void DeEsser::process (juce::AudioBuffer<float>& buffer)
{
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());

    if (numChannels <= 0 || numSamples <= 0)
        return;

    float* L = buffer.getWritePointer (0);
    float* R = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

    const double sr = sampleRate.load (std::memory_order_relaxed);

    const double attackCoef  = std::exp (-1.0 / (sr * kAttackSec));
    const double releaseCoef = std::exp (-1.0 / (sr * kReleaseSec));

    const float threshold = thresholdParam->load();
    const float range     = juce::jmax (0.0f, rangeParam->load());
    const bool  split     = juce::roundToInt (modeParam->load()) == (int) DeEssMode::SplitBand;

    // Sotto questo livello (inizio del knee) non c'e' riduzione: evita il calcolo del log
    const double lowLin = (double) juce::Decibels::decibelsToGain (threshold - 0.5f * kKneeDb);

    float maxReduction = 0.0f;

    for (int start = 0; start < numSamples; start += kSubBlock)
    {
        const int n = juce::jmin (kSubBlock, numSamples - start);

        freqSm.setTargetValue (juce::jmax (1.0f, freqParam->load()));
        qSm.setTargetValue    (juce::jmax (0.05f, qParam->load()));
        listenSm.setTargetValue (listenParam->load() >= 0.5f ? 1.0f : 0.0f);

        const float f  = freqSm.skip (n);
        const float q  = qSm.skip (n);
        const float lm = listenSm.skip (n);   // 0 = audio normale, 1 = ascolto del detector

        if (! coeffsValid || f != lastFreq || q != lastQ)
        {
            coeffs      = makeBandPass ((double) f, (double) q, sr);
            lastFreq    = f;
            lastQ       = q;
            coeffsValid = true;
        }

        float* l = L + start;
        float* r = R != nullptr ? R + start : nullptr;

        for (int i = 0; i < n; ++i)
        {
            const double xl = (double) l[i];
            const double bl = bp[0].process (xl, coeffs);

            double xr = xl, br = bl;
            if (r != nullptr)
            {
                xr = (double) r[i];
                br = bp[1].process (xr, coeffs);
            }

            // Detector linkato stereo, inseguitore di picco
            const double a = juce::jmax (std::abs (bl), std::abs (br));
            const double c = a > env ? attackCoef : releaseCoef;
            env = c * env + (1.0 - c) * a;

            float reduction = 0.0f;

            if (env > lowLin)
            {
                const float levelDb = juce::Decibels::gainToDecibels ((float) env, -120.0f);
                const float over    = softKnee (levelDb - threshold, kKneeDb);
                reduction = juce::jmin (range, over * kSlope);
            }

            maxReduction = juce::jmax (maxReduction, reduction);

            const double g = reduction > 0.0f ? juce::Decibels::decibelsToGain (-(double) reduction) : 1.0;

            double outL, outR = 0.0;

            if (split)
            {
                outL = xl + (g - 1.0) * bl;
                outR = xr + (g - 1.0) * br;
            }
            else
            {
                outL = xl * g;
                outR = xr * g;
            }

            if (lm > 0.0f)   // Listen: sostituisce l'uscita col segnale del detector
            {
                outL += (double) lm * (bl - outL);
                outR += (double) lm * (br - outR);
            }

            l[i] = (float) outL;
            if (r != nullptr)
                r[i] = (float) outR;
        }
    }

    reductionDb.store (maxReduction, std::memory_order_relaxed);
    bandLevelDb.store (juce::Decibels::gainToDecibels ((float) env, -120.0f), std::memory_order_relaxed);
}

//==============================================================================
namespace
{
    std::complex<double> evalH (double b0, double b1, double b2, double a1, double a2,
                                double freqHz, double sr) noexcept
    {
        const double w = juce::MathConstants<double>::twoPi * freqHz / sr;
        const std::complex<double> z1 = std::polar (1.0, -w);
        const std::complex<double> z2 = std::polar (1.0, -2.0 * w);

        return (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
    }
}

double DeEsser::getDetectorResponseDb (double freqHz) const noexcept
{
    const double sr = getSampleRate();
    const auto c = makeBandPass ((double) freqParam->load(), (double) qParam->load(), sr);
    const auto h = evalH (c.b0, c.b1, c.b2, c.a1, c.a2, freqHz, sr);

    return 20.0 * std::log10 (juce::jmax (1.0e-9, std::abs (h)));
}

double DeEsser::getEffectiveResponseDb (double freqHz) const noexcept
{
    const double red = (double) getReductionDb();

    if (juce::roundToInt (modeParam->load()) != (int) DeEssMode::SplitBand)
        return -red;                                   // wide-band: riduzione piatta

    const double sr = getSampleRate();
    const auto c = makeBandPass ((double) freqParam->load(), (double) qParam->load(), sr);
    const auto h = evalH (c.b0, c.b1, c.b2, c.a1, c.a2, freqHz, sr);

    const double g = juce::Decibels::decibelsToGain (-red);
    const auto total = 1.0 + (g - 1.0) * h;            // 1 + (g-1) * H_bp

    return 20.0 * std::log10 (juce::jmax (1.0e-9, std::abs (total)));
}

} // namespace uvo
