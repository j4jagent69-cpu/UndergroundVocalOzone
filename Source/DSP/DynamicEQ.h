#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

#include "ChainModule.h"
#include "../Parameters.h"

//==============================================================================
//  DynamicEQ - Modulo 1
//
//  5 bande (Bell / Low Shelf / High Shelf / Low Cut / High Cut), filtri biquad RBJ
//  in doppia precisione, processati in serie sul segnale stereo.
//
//  Dinamica per banda (stile Pro-Q):
//   - il sidechain e' il segnale d'ingresso dell'EQ (mono), filtrato attorno alla banda
//     (band-pass per Bell, low-pass per Low Shelf, high-pass per High Shelf);
//   - se il livello supera "Threshold", il gain della banda si sposta verso "Range"
//     (Range < 0 = taglia/comprime la risonanza, Range > 0 = alza/espande);
//   - Attack/Release (globali) governano il detector.
//
//  Tutto e' privo di allocazioni nel thread audio. I parametri vengono letti e
//  interpolati ogni 32 campioni (sub-block) per evitare zipper noise.
//
//  Per la GUI:
//   - getBandResponseDb / getTotalResponseDb  -> curva EQ (statica o con la dinamica attuale)
//   - getBandDynamicGainDb / getBandLevelDb   -> animazione dei pallini e meter per banda
//==============================================================================
namespace uvo
{
class DynamicEQ : public ChainModule
{
public:
    explicit DynamicEQ (juce::AudioProcessorValueTreeState& apvts);

    // ---- ChainModule ----------------------------------------------------------
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer) override;

    // ---- Coefficienti biquad (pubblici: li usa anche la GUI) --------------------
    struct Coeffs
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;   // a0 normalizzato a 1
    };

    static Coeffs makeBandCoeffs (EqBandType type, double freqHz, double gainDb, double q, double sampleRate) noexcept;
    static double magnitudeDb (const Coeffs& c, double freqHz, double sampleRate) noexcept;

    // ---- API per la GUI (thread-safe: legge solo parametri/atomici) --------------
    double getSampleRate() const noexcept { return sampleRate.load (std::memory_order_relaxed); }

    /** Risposta in dB di una singola banda alla frequenza data. 0 se la banda e' spenta. */
    double getBandResponseDb (int band, double freqHz, bool includeDynamic) const noexcept;

    /** Somma (in dB) delle risposte di tutte le bande. */
    double getTotalResponseDb (double freqHz, bool includeDynamic) const noexcept;

    /** Spostamento di gain dovuto alla dinamica, in dB (con segno). */
    float getBandDynamicGainDb (int band) const noexcept;

    /** Livello del detector della banda in dBFS (-120 se la dinamica e' spenta). */
    float getBandLevelDb (int band) const noexcept;

private:
    static constexpr int kSubBlock = 32;

    struct Biquad
    {
        double z1 = 0.0, z2 = 0.0;

        void reset() noexcept { z1 = z2 = 0.0; }

        double process (double x, const Coeffs& c) noexcept
        {
            const double y = c.b0 * x + z1;
            z1 = c.b1 * x - c.a1 * y + z2;
            z2 = c.b2 * x - c.a2 * y;
            return y;
        }
    };

    struct BandParams
    {
        std::atomic<float>* on = nullptr;
        std::atomic<float>* freq = nullptr;
        std::atomic<float>* gain = nullptr;
        std::atomic<float>* q = nullptr;
        std::atomic<float>* type = nullptr;
        std::atomic<float>* dyn = nullptr;
        std::atomic<float>* thresh = nullptr;
        std::atomic<float>* range = nullptr;
    };

    struct Band
    {
        Biquad filt[2];             // un filtro per canale
        Biquad det;                 // detector (mono)
        Coeffs coeffs, detCoeffs;

        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> freqSm { 1000.0f }, qSm { 1.0f };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         gainSm { 0.0f },   mixSm { 1.0f };

        double env       = 0.0;     // inviluppo del detector (lineare)
        float  dynGainDb = 0.0f;    // spostamento dinamico corrente

        float lastFreq = 0.0f, lastGain = 0.0f, lastQ = 0.0f;
        EqBandType lastType = EqBandType::Bell;
        bool valid = false, detValid = false, wasOff = true;

        void resetDsp() noexcept
        {
            filt[0].reset();
            filt[1].reset();
            det.reset();
            env = 0.0;
            dynGainDb = 0.0f;
            valid = false;
            detValid = false;
        }
    };

    void processBand (int band, float* left, float* right, const float* mono,
                      int numSamples, double attackCoef, double releaseCoef, double sr);

    static EqBandType readType (const std::atomic<float>* p) noexcept;

    std::array<BandParams, (size_t) kNumEqBands> params {};
    std::array<Band, (size_t) kNumEqBands>       bands;

    std::atomic<float>* attackParam  = nullptr;
    std::atomic<float>* releaseParam = nullptr;

    std::array<std::atomic<float>, (size_t) kNumEqBands> dynGainDbAtomic, levelDbAtomic;
    std::atomic<double> sampleRate { 48000.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DynamicEQ)
};

} // namespace uvo
