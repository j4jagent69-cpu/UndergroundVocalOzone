#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

#include "ChainModule.h"
#include "../Parameters.h"

//==============================================================================
//  DualComp - Modulo 3  (stile 1176 + LA-2A)
//
//  Routing (parametro cmp_routing):
//    FET only | Opto only | FET > Opto (serie) | Parallel (blend FET/Opto)
//  Tutti e tre gli stadi girano SEMPRE (restano "caldi"): cambiare routing e'
//  un crossfade di 20 ms fra i percorsi, senza click.
//  Mix finale dry/wet = compressione parallela "New York".
//
//  Stadio FET (1176, modello comportamentale):
//   - Input = quanto il segnale "spinge" dentro una soglia fissa (-2 dBFS).
//     NB: il livello NON viene alzato (l'Input abbassa la soglia effettiva),
//     quindi Input alto = piu' compressione senza esplosioni di volume.
//     Il make-up si fa con Output.
//   - Attack 20-800 us, Release 50-1100 ms, rapporti 4/8/12/20.
//   - "All": rapporto 20:1, knee duro, attacco/rilascio dimezzati (caratteristico "all buttons").
//   - Detector di picco linkato stereo, riduzione smussata in dB.
//
//  Stadio Opto (LA-2A, modello comportamentale):
//   - Peak Reduction 0-100 sposta la soglia (0 dBFS -> -45 dB RMS).
//   - Detector RMS (~5 ms), attacco ~8 ms, knee molto morbido.
//   - Compress ~3:1 / Limit ~10:1.
//   - Rilascio dipendente dal programma: ~60 ms su compressioni brevi, fino a
//     ~1.7 s dopo compressioni lunghe e profonde (memoria della "cella ottica").
//
//  Nessuna saturazione analogica qui (ci pensa l'Exciter). Nessuna latenza.
//
//  Per la GUI (VU meter): getFetGainReductionDb(), getOptoGainReductionDb()
//  -> dB positivi di riduzione (valore corrente a fine blocco).
//==============================================================================
namespace uvo
{
class DualComp : public ChainModule
{
public:
    explicit DualComp (juce::AudioProcessorValueTreeState& apvts);

    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer) override;

    float getFetGainReductionDb()  const noexcept { return fetGrDb.load (std::memory_order_relaxed); }
    float getOptoGainReductionDb() const noexcept { return optoGrDb.load (std::memory_order_relaxed); }

private:
    //==========================================================================
    class FetStage
    {
    public:
        void prepare (double sampleRate);
        void reset();
        void setParams (float inputDb, float attackUs, float releaseMs, FetRatio ratioChoice, float outputDb);
        void process (juce::AudioBuffer<float>& buffer, int numSamples);
        float getGainReductionDb() const noexcept { return grDb; }

    private:
        double sr = 48000.0;
        float  thresholdDb = -18.0f, ratio = 4.0f, kneeDb = 3.0f;
        double attackCoef = 0.0, releaseCoef = 0.0;
        float  grDb = 0.0f;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outGain { 1.0f };
    };

    //==========================================================================
    class OptoStage
    {
    public:
        void prepare (double sampleRate);
        void reset();
        void setParams (float peakReduction, OptoMode mode, float gainDb);
        void process (juce::AudioBuffer<float>& buffer, int numSamples);
        float getGainReductionDb() const noexcept { return cellDb; }

    private:
        double sr = 48000.0;
        float  thresholdDb = -18.0f, ratio = 3.0f, kneeDb = 12.0f;

        float  meanSquare = 0.0f;   // detector RMS
        float  cellDb     = 0.0f;   // riduzione corrente ("cella ottica")
        float  memory     = 0.0f;   // 0..1: quanto a lungo/profondamente ha compresso
        unsigned int counter = 0;

        float detCoef = 0.0f, attackCoef = 0.0f, releaseCoef = 0.0f;
        float memRise = 0.0f, memFall = 0.0f;

        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outGain { 1.0f };
    };

    //==========================================================================
    void updateStageParams();
    void computeWeights (float& wFet, float& wOpto, float& wSeries) const noexcept;

    std::atomic<float>* routingParam   = nullptr;
    std::atomic<float>* mixParam       = nullptr;
    std::atomic<float>* blendParam     = nullptr;
    std::atomic<float>* fetInputParam  = nullptr;
    std::atomic<float>* fetOutputParam = nullptr;
    std::atomic<float>* fetAttackParam = nullptr;
    std::atomic<float>* fetReleaseParam= nullptr;
    std::atomic<float>* fetRatioParam  = nullptr;
    std::atomic<float>* optoPeakParam  = nullptr;
    std::atomic<float>* optoGainParam  = nullptr;
    std::atomic<float>* optoModeParam  = nullptr;

    FetStage  fet;
    OptoStage optoParallel;   // riceve il segnale dry (Opto only / Parallel)
    OptoStage optoSeries;     // riceve l'uscita del FET (FET > Opto)

    juce::AudioBuffer<float> fetBuf, parBuf, serBuf;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wFetSm { 0.0f }, wOptoSm { 0.0f },
                                                                  wSeriesSm { 1.0f }, mixSm { 1.0f };

    std::atomic<float> fetGrDb { 0.0f }, optoGrDb { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DualComp)
};

} // namespace uvo
