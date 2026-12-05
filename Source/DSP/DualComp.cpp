#include "DualComp.h"

#include <cmath>

namespace uvo
{
namespace
{
    constexpr float kFetRefDb = -2.0f;   // soglia fissa del FET (l'Input la abbassa)

    inline float softKnee (float over, float knee) noexcept
    {
        if (over <= -0.5f * knee) return 0.0f;
        if (over >=  0.5f * knee) return over;

        const float t = over + 0.5f * knee;
        return t * t / (2.0f * knee);
    }
}

//==============================================================================
//  FET STAGE
//==============================================================================
void DualComp::FetStage::prepare (double sampleRate)
{
    sr = sampleRate;
    outGain.reset (sr, 0.020);
    reset();
}

void DualComp::FetStage::reset()
{
    grDb = 0.0f;
    outGain.setCurrentAndTargetValue (outGain.getTargetValue());
}

void DualComp::FetStage::setParams (float inputDb, float attackUs, float releaseMs,
                                    FetRatio ratioChoice, float outputDb)
{
    static constexpr float ratios[] = { 4.0f, 8.0f, 12.0f, 20.0f, 20.0f };

    const int idx = juce::jlimit (0, 4, (int) ratioChoice);
    const bool allButtons = (ratioChoice == FetRatio::All);

    thresholdDb = kFetRefDb - inputDb;
    ratio       = ratios[idx];
    kneeDb      = allButtons ? 0.0f : 3.0f;

    double atkSec = (double) attackUs * 1.0e-6;
    double relSec = (double) releaseMs * 1.0e-3;

    if (allButtons)
    {
        atkSec *= 0.5;
        relSec *= 0.5;
    }

    atkSec = juce::jmax (10.0e-6, atkSec);
    relSec = juce::jmax (5.0e-3,  relSec);

    attackCoef  = std::exp (-1.0 / (sr * atkSec));
    releaseCoef = std::exp (-1.0 / (sr * relSec));

    outGain.setTargetValue (juce::Decibels::decibelsToGain (outputDb));
}

void DualComp::FetStage::process (juce::AudioBuffer<float>& buffer, int n)
{
    float* l = buffer.getWritePointer (0);
    float* r = buffer.getWritePointer (1);

    float gr = grDb;
    const float slope = 1.0f - 1.0f / ratio;

    for (int i = 0; i < n; ++i)
    {
        // Detector di picco linkato stereo
        const float a = juce::jmax (std::abs (l[i]), std::abs (r[i]));

        float target = 0.0f;

        if (a > 1.0e-6f)
        {
            const float levelDb = juce::Decibels::gainToDecibels (a, -120.0f);
            const float over    = levelDb - thresholdDb;
            const float t       = kneeDb > 0.0f ? softKnee (over, kneeDb) : juce::jmax (0.0f, over);
            target = t * slope;
        }

        // Ballistica nel dominio dei dB: attacco quando la riduzione sale, rilascio quando scende
        const double c = target > gr ? attackCoef : releaseCoef;
        gr = (float) (c * (double) gr + (1.0 - c) * (double) target);

        float g = outGain.getNextValue();
        if (gr > 1.0e-4f)
            g *= juce::Decibels::decibelsToGain (-gr);

        l[i] *= g;
        r[i] *= g;
    }

    grDb = gr;
}

//==============================================================================
//  OPTO STAGE
//==============================================================================
void DualComp::OptoStage::prepare (double sampleRate)
{
    sr = sampleRate;

    detCoef     = (float) (1.0 - std::exp (-1.0 / (sr * 0.005)));   // RMS ~5 ms
    attackCoef  = (float) (1.0 - std::exp (-1.0 / (sr * 0.008)));   // attacco ~8 ms
    memRise     = (float) (1.0 - std::exp (-1.0 / (sr * 4.0)));     // la memoria sale in ~4 s
    memFall     = (float) (1.0 - std::exp (-1.0 / (sr * 8.0)));     // e scende in ~8 s

    outGain.reset (sr, 0.020);
    reset();
}

void DualComp::OptoStage::reset()
{
    meanSquare = 0.0f;
    cellDb     = 0.0f;
    memory     = 0.0f;
    counter    = 0;
    releaseCoef = (float) (1.0 - std::exp (-1.0 / (sr * 0.06)));

    outGain.setCurrentAndTargetValue (outGain.getTargetValue());
}

void DualComp::OptoStage::setParams (float peakReduction, OptoMode mode, float gainDb)
{
    thresholdDb = -0.45f * juce::jlimit (0.0f, 100.0f, peakReduction);

    if (mode == OptoMode::Limit)
    {
        ratio  = 10.0f;
        kneeDb = 8.0f;
    }
    else
    {
        ratio  = 3.0f;
        kneeDb = 12.0f;
    }

    outGain.setTargetValue (juce::Decibels::decibelsToGain (gainDb));
}

void DualComp::OptoStage::process (juce::AudioBuffer<float>& buffer, int n)
{
    float* l = buffer.getWritePointer (0);
    float* r = buffer.getWritePointer (1);

    float ms  = meanSquare;
    float cell = cellDb;
    float mem  = memory;

    const float slope = 1.0f - 1.0f / ratio;

    for (int i = 0; i < n; ++i)
    {
        // Detector RMS linkato stereo
        const float p = 0.5f * (l[i] * l[i] + r[i] * r[i]);
        ms += detCoef * (p - ms);

        float target = 0.0f;

        if (ms > 1.0e-12f)
        {
            const float levelDb = 10.0f * std::log10 (ms);
            target = softKnee (levelDb - thresholdDb, kneeDb) * slope;
        }

        // Cella ottica: attacco fisso, rilascio che dipende dalla memoria
        if (target > cell)
            cell += attackCoef * (target - cell);
        else
            cell += releaseCoef * (target - cell);

        if (cell < 1.0e-4f && target <= 0.0f)
            cell = 0.0f;

        // Memoria: cresce mentre comprime (piu' a fondo = piu' in fretta), decade lentamente
        if (cell > 0.5f)
            mem += (1.0f - mem) * memRise * juce::jmin (1.0f, cell / 6.0f);
        else
            mem -= mem * memFall;

        // Il coefficiente di rilascio viene aggiornato ogni 32 campioni
        if ((++counter & 31u) == 0u)
            releaseCoef = (float) (1.0 - std::exp (-1.0 / (sr * (0.06 + (double) mem * 1.6))));

        float g = outGain.getNextValue();
        if (cell > 1.0e-4f)
            g *= juce::Decibels::decibelsToGain (-cell);

        l[i] *= g;
        r[i] *= g;
    }

    meanSquare = ms;
    cellDb     = cell;
    memory     = mem;
}

//==============================================================================
//  DUAL COMP
//==============================================================================
DualComp::DualComp (juce::AudioProcessorValueTreeState& apvts)
{
    routingParam    = apvts.getRawParameterValue (pid::cmp::routing);
    mixParam        = apvts.getRawParameterValue (pid::cmp::mix);
    blendParam      = apvts.getRawParameterValue (pid::cmp::blend);
    fetInputParam   = apvts.getRawParameterValue (pid::cmp::fetInput);
    fetOutputParam  = apvts.getRawParameterValue (pid::cmp::fetOutput);
    fetAttackParam  = apvts.getRawParameterValue (pid::cmp::fetAttack);
    fetReleaseParam = apvts.getRawParameterValue (pid::cmp::fetRelease);
    fetRatioParam   = apvts.getRawParameterValue (pid::cmp::fetRatio);
    optoPeakParam   = apvts.getRawParameterValue (pid::cmp::optoPeak);
    optoGainParam   = apvts.getRawParameterValue (pid::cmp::optoGain);
    optoModeParam   = apvts.getRawParameterValue (pid::cmp::optoMode);

    jassert (routingParam && mixParam && blendParam && fetInputParam && fetOutputParam
             && fetAttackParam && fetReleaseParam && fetRatioParam
             && optoPeakParam && optoGainParam && optoModeParam);
}

void DualComp::computeWeights (float& wFet, float& wOpto, float& wSeries) const noexcept
{
    const float blend = juce::jlimit (0.0f, 1.0f, blendParam->load() * 0.01f);

    wFet = wOpto = wSeries = 0.0f;

    switch (static_cast<CompRouting> (juce::jlimit (0, 3, juce::roundToInt (routingParam->load()))))
    {
        case CompRouting::FetOnly:  wFet    = 1.0f;                       break;
        case CompRouting::OptoOnly: wOpto   = 1.0f;                       break;
        case CompRouting::Series:   wSeries = 1.0f;                       break;
        case CompRouting::Parallel: wFet = 1.0f - blend; wOpto = blend;   break;
    }
}

void DualComp::updateStageParams()
{
    fet.setParams (fetInputParam->load(),
                   fetAttackParam->load(),
                   fetReleaseParam->load(),
                   static_cast<FetRatio> (juce::jlimit (0, 4, juce::roundToInt (fetRatioParam->load()))),
                   fetOutputParam->load());

    const auto mode = static_cast<OptoMode> (juce::jlimit (0, 1, juce::roundToInt (optoModeParam->load())));

    optoParallel.setParams (optoPeakParam->load(), mode, optoGainParam->load());
    optoSeries.setParams   (optoPeakParam->load(), mode, optoGainParam->load());
}

//==============================================================================
void DualComp::prepare (const juce::dsp::ProcessSpec& spec)
{
    const int maxBlock = juce::jmax (1, (int) spec.maximumBlockSize);

    fetBuf.setSize (2, maxBlock, false, false, true);
    parBuf.setSize (2, maxBlock, false, false, true);
    serBuf.setSize (2, maxBlock, false, false, true);

    fet.prepare (spec.sampleRate);
    optoParallel.prepare (spec.sampleRate);
    optoSeries.prepare (spec.sampleRate);

    wFetSm.reset    (spec.sampleRate, 0.020);
    wOptoSm.reset   (spec.sampleRate, 0.020);
    wSeriesSm.reset (spec.sampleRate, 0.020);
    mixSm.reset     (spec.sampleRate, 0.020);

    reset();
}

void DualComp::reset()
{
    updateStageParams();

    fet.reset();
    optoParallel.reset();
    optoSeries.reset();

    float wF, wO, wS;
    computeWeights (wF, wO, wS);

    wFetSm.setCurrentAndTargetValue    (wF);
    wOptoSm.setCurrentAndTargetValue   (wO);
    wSeriesSm.setCurrentAndTargetValue (wS);
    mixSm.setCurrentAndTargetValue     (juce::jlimit (0.0f, 1.0f, mixParam->load() * 0.01f));

    fetGrDb.store (0.0f);
    optoGrDb.store (0.0f);
}

//==============================================================================
void DualComp::process (juce::AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();

    if (buffer.getNumChannels() < 2 || n <= 0)
        return;

    jassert (n <= fetBuf.getNumSamples());
    if (n > fetBuf.getNumSamples())
        return;

    updateStageParams();

    float wF, wO, wS;
    computeWeights (wF, wO, wS);

    wFetSm.setTargetValue    (wF);
    wOptoSm.setTargetValue   (wO);
    wSeriesSm.setTargetValue (wS);
    mixSm.setTargetValue     (juce::jlimit (0.0f, 1.0f, mixParam->load() * 0.01f));

    // 1) FET sul dry   2) Opto in parallelo sul dry   3) Opto in serie sull'uscita del FET
    for (int ch = 0; ch < 2; ++ch)
    {
        fetBuf.copyFrom (ch, 0, buffer, ch, 0, n);
        parBuf.copyFrom (ch, 0, buffer, ch, 0, n);
    }

    fet.process (fetBuf, n);

    for (int ch = 0; ch < 2; ++ch)
        serBuf.copyFrom (ch, 0, fetBuf, ch, 0, n);

    optoParallel.process (parBuf, n);
    optoSeries.process (serBuf, n);

    // Somma pesata dei percorsi + mix dry/wet (il dry e' ancora in "buffer")
    float* outL = buffer.getWritePointer (0);
    float* outR = buffer.getWritePointer (1);

    const float* fl = fetBuf.getReadPointer (0);
    const float* fr = fetBuf.getReadPointer (1);
    const float* pl = parBuf.getReadPointer (0);
    const float* pr = parBuf.getReadPointer (1);
    const float* sl = serBuf.getReadPointer (0);
    const float* sr = serBuf.getReadPointer (1);

    for (int i = 0; i < n; ++i)
    {
        const float wf = wFetSm.getNextValue();
        const float wo = wOptoSm.getNextValue();
        const float ws = wSeriesSm.getNextValue();
        const float mx = mixSm.getNextValue();

        const float yl = wf * fl[i] + wo * pl[i] + ws * sl[i];
        const float yr = wf * fr[i] + wo * pr[i] + ws * sr[i];

        outL[i] += mx * (yl - outL[i]);
        outR[i] += mx * (yr - outR[i]);
    }

    // Meter: l'Opto mostrato e' quello realmente in uso
    const bool seriesMode = static_cast<CompRouting> (juce::jlimit (0, 3, juce::roundToInt (routingParam->load())))
                                == CompRouting::Series;

    fetGrDb.store  (fet.getGainReductionDb(), std::memory_order_relaxed);
    optoGrDb.store (seriesMode ? optoSeries.getGainReductionDb() : optoParallel.getGainReductionDb(),
                    std::memory_order_relaxed);
}

} // namespace uvo
