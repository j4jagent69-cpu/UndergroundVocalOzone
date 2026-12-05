#include "ImagerSpace.h"

#include <cmath>

namespace uvo
{
namespace
{
    constexpr float kReverbWet   = 0.35f;     // livello interno del Freeverb (circa unitario)
    constexpr double kFbHpHz     = 120.0;     // high-pass nel feedback del delay
    constexpr double kRevHpHz    = 150.0;     // high-pass sulla mandata del reverb
    constexpr double kButterQ    = 0.7071;    // Q Butterworth (due stadi = Linkwitz-Riley)

    // Durata in "quarti" (beats) per ogni valore di DelaySync
    constexpr double kSyncBeats[] = { 0.0, 1.0, 0.5, 0.75, 0.25, 1.0 / 3.0 };
}

//==============================================================================
ImagerSpace::ImagerSpace (juce::AudioProcessorValueTreeState& apvts)
{
    widthParam      = apvts.getRawParameterValue (pid::img::width);
    monoOnParam     = apvts.getRawParameterValue (pid::img::monoOn);
    monoFreqParam   = apvts.getRawParameterValue (pid::img::monoFreq);
    delayMixParam   = apvts.getRawParameterValue (pid::img::delayMix);
    delaySyncParam  = apvts.getRawParameterValue (pid::img::delaySync);
    delayTimeParam  = apvts.getRawParameterValue (pid::img::delayTime);
    delayFbParam    = apvts.getRawParameterValue (pid::img::delayFb);
    delayPingParam  = apvts.getRawParameterValue (pid::img::delayPing);
    delayDampParam  = apvts.getRawParameterValue (pid::img::delayDamp);
    reverbMixParam  = apvts.getRawParameterValue (pid::img::reverbMix);
    reverbSizeParam = apvts.getRawParameterValue (pid::img::reverbSize);
    reverbDampParam = apvts.getRawParameterValue (pid::img::reverbDamp);
    reverbPreParam  = apvts.getRawParameterValue (pid::img::reverbPre);

    jassert (widthParam && monoOnParam && monoFreqParam && delayMixParam && delaySyncParam
             && delayTimeParam && delayFbParam && delayPingParam && delayDampParam
             && reverbMixParam && reverbSizeParam && reverbDampParam && reverbPreParam);

    for (auto& s : scopeL) s.store (0.0f, std::memory_order_relaxed);
    for (auto& s : scopeR) s.store (0.0f, std::memory_order_relaxed);
}

//==============================================================================
double ImagerSpace::delaySecondsFromParams() const noexcept
{
    const int sync = juce::jlimit (0, 5, juce::roundToInt (delaySyncParam->load()));

    if (sync == (int) DelaySync::Free)
        return (double) delayTimeParam->load() * 0.001;

    return kSyncBeats[sync] * 60.0 / juce::jmax (20.0, hostBpm);
}

//==============================================================================
void ImagerSpace::prepare (const juce::dsp::ProcessSpec& spec)
{
    const double sr = spec.sampleRate;
    sampleRate.store (sr);

    maxDelaySamples = (int) (kMaxDelaySec * sr) + 4;
    delayL.prepare (maxDelaySamples);
    delayR.prepare (maxDelaySamples);

    const int maxPre = (int) (kMaxPreSec * sr) + 4;
    preL.prepare (maxPre);
    preR.prepare (maxPre);

    reverb.prepare ({ sr, (juce::uint32) juce::jmax (kSubBlock, (int) spec.maximumBlockSize), 2 });
    reverbBuf.setSize (2, kSubBlock, false, false, true);

    const double twoPi = juce::MathConstants<double>::twoPi;
    aHpFb  = (float) (1.0 - std::exp (-twoPi * kFbHpHz  / sr));
    aHpRev = (float) (1.0 - std::exp (-twoPi * kRevHpHz / sr));

    widthSm.reset      (sr, 0.020);
    monoBlendSm.reset  (sr, 0.020);
    monoFreqSm.reset   (sr, 0.020);
    delayMixSm.reset   (sr, 0.020);
    delayFbSm.reset    (sr, 0.020);
    delayDampSm.reset  (sr, 0.020);
    delayTimeSm.reset  (sr, 0.080);     // glide del tempo di delay
    reverbMixSm.reset  (sr, 0.020);
    reverbPreSm.reset  (sr, 0.050);

    reset();
}

void ImagerSpace::reset()
{
    const double sr = getSampleRate();

    for (auto& b : sideHp)
        b.reset();
    monoValid = false;

    delayL.clear();
    delayR.clear();
    preL.clear();
    preR.clear();
    reverb.reset();
    fbHpLow = { 0.0f, 0.0f };  fbLp = { 0.0f, 0.0f };  rvHpLow = { 0.0f, 0.0f };

    delayWasIdle  = true;
    reverbWasIdle = true;
    lastRoom = lastDamp = -1.0f;

    widthSm.setCurrentAndTargetValue     (widthParam->load() * 0.01f);
    monoBlendSm.setCurrentAndTargetValue (monoOnParam->load() >= 0.5f ? 1.0f : 0.0f);
    monoFreqSm.setCurrentAndTargetValue  (juce::jmax (20.0f, monoFreqParam->load()));
    delayMixSm.setCurrentAndTargetValue  (delayMixParam->load() * 0.01f);
    delayFbSm.setCurrentAndTargetValue   (juce::jmin (0.9f, delayFbParam->load() * 0.01f));
    delayDampSm.setCurrentAndTargetValue (juce::jmax (100.0f, delayDampParam->load()));
    delayTimeSm.setCurrentAndTargetValue ((float) juce::jlimit (1.0, (double) (maxDelaySamples - 2),
                                                                delaySecondsFromParams() * sr));
    reverbMixSm.setCurrentAndTargetValue (reverbMixParam->load() * 0.01f);
    reverbPreSm.setCurrentAndTargetValue ((float) (reverbPreParam->load() * 0.001 * sr));

    correlationState = 1.0f;
    correlation.store (1.0f);
}

//==============================================================================
void ImagerSpace::process (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();

    if (buffer.getNumChannels() < 2 || numSamples <= 0)
        return;

    const double sr = getSampleRate();

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    const bool pingPong = delayPingParam->load() >= 0.5f;

    const double delaySec = delaySecondsFromParams();
    const float  targetDelaySamples = (float) juce::jlimit (1.0, (double) (maxDelaySamples - 2), delaySec * sr);
    delayTimeMs.store ((float) (delaySec * 1000.0), std::memory_order_relaxed);

    std::uint32_t scopeW = scopeWrite.load (std::memory_order_relaxed);
    double sumLL = 0.0, sumRR = 0.0, sumLR = 0.0;

    for (int start = 0; start < numSamples; start += kSubBlock)
    {
        const int n = juce::jmin (kSubBlock, numSamples - start);

        // ---- Target dei parametri -----------------------------------------------------
        widthSm.setTargetValue     (juce::jlimit (0.0f, 2.0f, widthParam->load() * 0.01f));
        monoBlendSm.setTargetValue (monoOnParam->load() >= 0.5f ? 1.0f : 0.0f);
        monoFreqSm.setTargetValue  (juce::jmax (20.0f, monoFreqParam->load()));
        delayMixSm.setTargetValue  (juce::jlimit (0.0f, 1.0f, delayMixParam->load() * 0.01f));
        delayFbSm.setTargetValue   (juce::jlimit (0.0f, 0.9f, delayFbParam->load() * 0.01f));
        delayDampSm.setTargetValue (juce::jmax (100.0f, delayDampParam->load()));
        reverbMixSm.setTargetValue (juce::jlimit (0.0f, 1.0f, reverbMixParam->load() * 0.01f));

        const float width = widthSm.skip (n);
        const float blend = monoBlendSm.skip (n);
        const float monoF = monoFreqSm.skip (n);
        const float dMix  = delayMixSm.skip (n);
        const float dFb   = delayFbSm.skip (n);
        const float dDamp = delayDampSm.skip (n);

        // ---- Bass mono: coefficienti ----------------------------------------------------
        if (! monoValid || monoF != lastMonoFreq)
        {
            monoCoeffs   = DynamicEQ::makeBandCoeffs (EqBandType::LowCut, (double) monoF, 0.0, kButterQ, sr);
            lastMonoFreq = monoF;
            monoValid    = true;
        }

        // ---- Delay: stato attivo/idle ------------------------------------------------------
        const bool delayIdle = (dMix <= 0.0001f && delayMixSm.getTargetValue() <= 0.0f);

        if (delayIdle)
        {
            if (! delayWasIdle)
            {
                delayL.clear();
                delayR.clear();
                fbHpLow = { 0.0f, 0.0f };
                fbLp    = { 0.0f, 0.0f };
                delayWasIdle = true;
            }
        }
        else if (delayWasIdle)
        {
            delayTimeSm.setCurrentAndTargetValue (targetDelaySamples);   // niente glide da valori vecchi
            delayWasIdle = false;
        }

        if (! delayIdle)
            delayTimeSm.setTargetValue (targetDelaySamples);

        const float aDamp = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi
                                                       * juce::jmin ((double) dDamp, 0.45 * sr) / sr));

        float* l = L + start;
        float* r = R + start;

        // ---- Per campione: Width + Bass mono, poi Delay ------------------------------------
        for (int i = 0; i < n; ++i)
        {
            float inL = l[i], inR = r[i];

            const float mid  = 0.5f * (inL + inR);
            float       side = 0.5f * (inL - inR);

            const float sideHighPassed = (float) sideHp[1].process (sideHp[0].process ((double) side, monoCoeffs), monoCoeffs);

            side += blend * (sideHighPassed - side);   // Bass mono (crossfade on/off)
            side *= width;                     // Width

            inL = mid + side;
            inR = mid - side;

            // Dati per correlazione e vettorscopio
            sumLL += (double) inL * (double) inL;
            sumRR += (double) inR * (double) inR;
            sumLR += (double) inL * (double) inR;

            scopeL[(size_t) (scopeW & (std::uint32_t) (kScopeSize - 1))].store (inL, std::memory_order_relaxed);
            scopeR[(size_t) (scopeW & (std::uint32_t) (kScopeSize - 1))].store (inR, std::memory_order_relaxed);
            ++scopeW;

            // ---- Delay ----------------------------------------------------------------------
            if (! delayIdle)
            {
                const float dt = delayTimeSm.getNextValue();

                const float rl = delayL.read (dt);
                const float rr = delayR.read (dt);

                // Feedback: high-pass + low-pass "damping"
                auto fbFilter = [&] (float x, size_t c)
                {
                    fbHpLow[c] += aHpFb * (x - fbHpLow[c]);
                    const float hp = x - fbHpLow[c];
                    fbLp[c] += aDamp * (hp - fbLp[c]);
                    return fbLp[c];
                };

                const float fl = fbFilter (rl, 0);
                const float fr = fbFilter (rr, 1);

                if (pingPong)
                {
                    delayL.write (0.5f * (inL + inR) + fr * dFb);   // l'ingresso entra a sinistra,
                    delayR.write (fl * dFb);                        // gli echi rimbalzano L <-> R
                }
                else
                {
                    delayL.write (inL + fl * dFb);
                    delayR.write (inR + fr * dFb);
                }

                inL += dMix * rl;
                inR += dMix * rr;
            }

            l[i] = inL;
            r[i] = inR;
        }

        // ---- Reverb (per sub-block) -----------------------------------------------------------
        const float rMix = reverbMixSm.skip (n);
        const bool reverbIdle = (rMix <= 0.0001f && reverbMixSm.getTargetValue() <= 0.0f);

        if (reverbIdle)
        {
            if (! reverbWasIdle)
            {
                reverb.reset();
                preL.clear();
                preR.clear();
                rvHpLow = { 0.0f, 0.0f };
                reverbWasIdle = true;
            }

            reverbPreSm.skip (n);
            continue;
        }

        if (reverbWasIdle)
        {
            reverbPreSm.setCurrentAndTargetValue ((float) (reverbPreParam->load() * 0.001 * sr));
            reverbWasIdle = false;
        }

        // Parametri del Freeverb (aggiornati solo se cambiano)
        const float room = 0.10f + 0.60f * juce::jlimit (0.0f, 1.0f, reverbSizeParam->load() * 0.01f);
        const float damp = juce::jlimit (0.0f, 1.0f, reverbDampParam->load() * 0.01f);

        if (room != lastRoom || damp != lastDamp)
        {
            juce::dsp::Reverb::Parameters p;
            p.roomSize   = room;
            p.damping    = damp;
            p.wetLevel   = kReverbWet;
            p.dryLevel   = 0.0f;
            p.width      = 1.0f;
            p.freezeMode = 0.0f;
            reverb.setParameters (p);

            lastRoom = room;
            lastDamp = damp;
        }

        reverbPreSm.setTargetValue ((float) (juce::jlimit (0.0f, (float) (kMaxPreSec * 1000.0), reverbPreParam->load())
                                              * 0.001 * sr));

        float* rb0 = reverbBuf.getWritePointer (0);
        float* rb1 = reverbBuf.getWritePointer (1);

        for (int i = 0; i < n; ++i)
        {
            const float pd = juce::jmax (1.0f, reverbPreSm.getNextValue());

            rvHpLow[0] += aHpRev * (l[i] - rvHpLow[0]);
            rvHpLow[1] += aHpRev * (r[i] - rvHpLow[1]);

            const float inL = l[i] - rvHpLow[0];
            const float inR = r[i] - rvHpLow[1];

            rb0[i] = preL.read (pd);
            rb1[i] = preR.read (pd);

            preL.write (inL);
            preR.write (inR);
        }

        juce::dsp::AudioBlock<float> rvBlock (reverbBuf);
        auto rvSub = rvBlock.getSubBlock (0, (size_t) n);
        reverb.process (juce::dsp::ProcessContextReplacing<float> (rvSub));

        for (int i = 0; i < n; ++i)
        {
            l[i] += rMix * rb0[i];
            r[i] += rMix * rb1[i];
        }
    }

    // ---- Aggiorna i dati per la GUI --------------------------------------------------------------
    scopeWrite.store (scopeW, std::memory_order_release);

    const double denom = std::sqrt (sumLL * sumRR);
    if (denom > 1.0e-12)
        correlationState += 0.3f * ((float) (sumLR / denom) - correlationState);

    correlation.store (juce::jlimit (-1.0f, 1.0f, correlationState), std::memory_order_relaxed);
}

//==============================================================================
void ImagerSpace::copyScope (float* left, float* right, int numSamples) const noexcept
{
    numSamples = juce::jmin (numSamples, kScopeSize);

    const std::uint32_t mask  = (std::uint32_t) (kScopeSize - 1);
    const std::uint32_t end   = scopeWrite.load (std::memory_order_acquire);
    const std::uint32_t start = end - (std::uint32_t) numSamples;

    for (int i = 0; i < numSamples; ++i)
    {
        const size_t idx = (size_t) ((start + (std::uint32_t) i) & mask);
        left[i]  = scopeL[idx].load (std::memory_order_relaxed);
        right[i] = scopeR[idx].load (std::memory_order_relaxed);
    }
}

} // namespace uvo
