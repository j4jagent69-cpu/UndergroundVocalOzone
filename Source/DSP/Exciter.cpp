#include "Exciter.h"

#include <cmath>

namespace uvo
{
namespace
{
    constexpr float kRefAmp    = 0.3f;    // livello di riferimento per la compensazione (~ -10 dBFS)
    constexpr float kTubeBias  = 0.2f;    // asimmetria della valvola
    constexpr float kAirQ      = 0.6;     // Q dello shelf Air
    constexpr double kDcBlockHz = 10.0;
    constexpr double kToneHz    = 1000.0;
    constexpr double kTapeLossHz = 14000.0;

    const float kTanhBias = std::tanh (kTubeBias);
}

//==============================================================================
Exciter::Exciter (juce::AudioProcessorValueTreeState& apvts)
{
    typeParam    = apvts.getRawParameterValue (pid::exc::type);
    driveParam   = apvts.getRawParameterValue (pid::exc::drive);
    toneParam    = apvts.getRawParameterValue (pid::exc::tone);
    mixParam     = apvts.getRawParameterValue (pid::exc::mix);
    airGainParam = apvts.getRawParameterValue (pid::exc::airGain);
    airFreqParam = apvts.getRawParameterValue (pid::exc::airFreq);
    outputParam  = apvts.getRawParameterValue (pid::exc::output);

    jassert (typeParam && driveParam && toneParam && mixParam && airGainParam && airFreqParam && outputParam);
}

//==============================================================================
// Compensazione di livello: a kRefAmp il segnale saturato esce a kRefAmp
float Exciter::compTape (float k) noexcept
{
    return kRefAmp / std::tanh (k * kRefAmp);
}

float Exciter::compTube (float k) noexcept
{
    const float pos = std::tanh ( k * kRefAmp + kTubeBias) - kTanhBias;   // > 0
    const float neg = std::tanh (-k * kRefAmp + kTubeBias) - kTanhBias;   // < 0
    return kRefAmp / (0.5f * (pos - neg));
}

//==============================================================================
void Exciter::prepare (const juce::dsp::ProcessSpec& spec)
{
    const double sr = spec.sampleRate;
    sampleRate.store (sr);

    oversampler.initProcessing ((size_t) kSubBlock);
    latencySamples = juce::roundToInt (oversampler.getLatencyInSamples());

    dryDelay.prepare (latencySamples);
    wetBuf.setSize (2, kSubBlock, false, false, true);

    const double twoPi = juce::MathConstants<double>::twoPi;
    dcR   = (float) (1.0 - twoPi * kDcBlockHz / sr);
    aTone = (float) (1.0 - std::exp (-twoPi * kToneHz / sr));
    aTape = (float) (1.0 - std::exp (-twoPi * juce::jmin (kTapeLossHz, 0.45 * sr) / sr));

    driveSm.reset   (sr, 0.020);
    toneSm.reset    (sr, 0.020);
    mixSm.reset     (sr, 0.020);
    typeSm.reset    (sr, 0.020);
    airGainSm.reset (sr, 0.020);
    airFreqSm.reset (sr, 0.020);
    outDbSm.reset   (sr, 0.020);

    reset();
}

void Exciter::reset()
{
    oversampler.reset();
    dryDelay.reset();

    dcX1 = { 0.0f, 0.0f };  dcY1 = { 0.0f, 0.0f };
    tapeLp = { 0.0f, 0.0f };  toneLp = { 0.0f, 0.0f };

    for (auto& b : airBq)
        b.reset();

    const float drive = driveParam->load() * 0.01f;
    const bool  tube  = juce::roundToInt (typeParam->load()) == (int) ExciterType::Tube;

    driveSm.setCurrentAndTargetValue   (drive);
    toneSm.setCurrentAndTargetValue    (toneParam->load() * 0.01f);
    mixSm.setCurrentAndTargetValue     (mixParam->load() * 0.01f);
    typeSm.setCurrentAndTargetValue    (tube ? 1.0f : 0.0f);
    airGainSm.setCurrentAndTargetValue (airGainParam->load());
    airFreqSm.setCurrentAndTargetValue (juce::jmax (1.0f, airFreqParam->load()));
    outDbSm.setCurrentAndTargetValue   (outputParam->load());

    kPrev        = 1.0f + 8.0f * drive;
    compTapePrev = compTape (kPrev);
    compTubePrev = compTube (kPrev);
    tPrev        = tube ? 1.0f : 0.0f;

    airValid = false;
}

//==============================================================================
void Exciter::process (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();

    if (buffer.getNumChannels() < 2 || numSamples <= 0)
        return;

    const double sr = sampleRate.load (std::memory_order_relaxed);

    for (int start = 0; start < numSamples; start += kSubBlock)
    {
        const int n = juce::jmin (kSubBlock, numSamples - start);

        // ---- Parametri interpolati ------------------------------------------------
        driveSm.setTargetValue   (juce::jlimit (0.0f, 1.0f, driveParam->load() * 0.01f));
        toneSm.setTargetValue    (juce::jlimit (-1.0f, 1.0f, toneParam->load() * 0.01f));
        mixSm.setTargetValue     (juce::jlimit (0.0f, 1.0f, mixParam->load() * 0.01f));
        typeSm.setTargetValue    (juce::roundToInt (typeParam->load()) == (int) ExciterType::Tube ? 1.0f : 0.0f);
        airGainSm.setTargetValue (airGainParam->load());
        airFreqSm.setTargetValue (juce::jmax (1.0f, airFreqParam->load()));
        outDbSm.setTargetValue   (outputParam->load());

        const float drive = driveSm.skip (n);
        const float tone  = toneSm.skip (n);
        const float mix   = mixSm.skip (n);
        const float t1    = typeSm.skip (n);
        const float airG  = airGainSm.skip (n);
        const float airF  = airFreqSm.skip (n);
        const float outG  = juce::Decibels::decibelsToGain (outDbSm.skip (n));

        const float k1         = 1.0f + 8.0f * drive;
        const float compTape1  = compTape (k1);
        const float compTube1  = compTube (k1);

        // ---- Saturazione con oversampling 2x ---------------------------------------
        for (int ch = 0; ch < 2; ++ch)
            wetBuf.copyFrom (ch, 0, buffer, ch, start, n);

        juce::dsp::AudioBlock<float> wetBlock (wetBuf);
        auto sub = wetBlock.getSubBlock (0, (size_t) n);

        auto up = oversampler.processSamplesUp (sub);

        const size_t upN   = up.getNumSamples();
        const float  invUp = 1.0f / (float) upN;

        const bool onlyTape = (tPrev <= 0.0f && t1 <= 0.0f);
        const bool onlyTube = (tPrev >= 1.0f && t1 >= 1.0f);

        for (size_t ch = 0; ch < 2; ++ch)
        {
            float* x = up.getChannelPointer (ch);

            for (size_t i = 0; i < upN; ++i)
            {
                const float f = ((float) i + 0.5f) * invUp;

                const float k  = kPrev        + (k1        - kPrev)        * f;
                const float ct = compTapePrev + (compTape1 - compTapePrev) * f;

                const float arg = k * x[i];

                if (onlyTape)
                {
                    x[i] = std::tanh (arg) * ct;
                }
                else
                {
                    const float cu   = compTubePrev + (compTube1 - compTubePrev) * f;
                    const float tube = (std::tanh (arg + kTubeBias) - kTanhBias) * cu;

                    if (onlyTube)
                    {
                        x[i] = tube;
                    }
                    else
                    {
                        const float tape = std::tanh (arg) * ct;
                        const float t    = tPrev + (t1 - tPrev) * f;
                        x[i] = tape + t * (tube - tape);
                    }
                }
            }
        }

        oversampler.processSamplesDown (sub);

        kPrev        = k1;
        compTapePrev = compTape1;
        compTubePrev = compTube1;
        tPrev        = t1;

        // ---- Air shelf: coefficienti ------------------------------------------------
        if (! airValid || airG != lastAirGain || airF != lastAirFreq)
        {
            airCoeffs = DynamicEQ::makeBandCoeffs (EqBandType::HighShelf, (double) airF, (double) airG,
                                                   (double) kAirQ, sr);
            lastAirGain = airG;
            lastAirFreq = airF;
            airValid    = true;
        }

        // ---- Post-processing, mix col dry, Air, Output --------------------------------
        const float gHigh = std::pow (10.0f, tone * 6.0f / 20.0f);
        const float gLow  = 1.0f / gHigh;

        for (int ch = 0; ch < 2; ++ch)
        {
            float*       data = buffer.getWritePointer (ch) + start;
            const float* wet  = wetBuf.getReadPointer (ch);

            const size_t c = (size_t) ch;

            for (int i = 0; i < n; ++i)
            {
                const float dryD = dryDelay.process (ch, data[i]);

                float x = wet[i];

                // DC blocker (la valvola asimmetrica genera offset)
                const float y = x - dcX1[c] + dcR * dcY1[c];
                dcX1[c] = x;
                dcY1[c] = y;
                x = y;

                // Perdita di alte tipica del nastro (si dissolve passando a Tube)
                tapeLp[c] += aTape * (x - tapeLp[c]);
                x += (1.0f - t1) * (tapeLp[c] - x);

                // Tone: tilt attorno a 1 kHz (low + high = segnale originale)
                toneLp[c] += aTone * (x - toneLp[c]);
                const float lo = toneLp[c];
                const float hi = x - lo;
                x = lo * gLow + hi * gHigh;

                const float mixed = dryD + mix * (x - dryD);
                const float air   = (float) airBq[c].process ((double) mixed, airCoeffs);

                data[i] = air * outG;
            }
        }
    }
}

//==============================================================================
double Exciter::getAirResponseDb (double freqHz) const noexcept
{
    const double sr = getSampleRate();

    const auto c = DynamicEQ::makeBandCoeffs (EqBandType::HighShelf,
                                              (double) airFreqParam->load(),
                                              (double) airGainParam->load(),
                                              (double) kAirQ, sr);

    return DynamicEQ::magnitudeDb (c, freqHz, sr);
}

} // namespace uvo
