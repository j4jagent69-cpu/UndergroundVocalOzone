#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

#include "ChainModule.h"
#include "../Parameters.h"

//==============================================================================
//  DeEsser - Modulo 2
//
//  Detector: filtro band-pass (frequenza + Q regolabili, tipicamente 5-10 kHz)
//  applicato a entrambi i canali, con rilevazione linkata stereo (max dei due canali).
//
//  Modalita':
//   - Wide-band : la riduzione di gain viene applicata a tutto il segnale.
//   - Split-band: la riduzione agisce SOLO sulla banda delle sibilanti.
//                 out = in + (g - 1) * bandpass(in)
//                 Con g = 0 diventa un notch perfetto, con g = 1 e' trasparente.
//
//  Reduction: soglia morbida (knee 4 dB), pendenza ~ 6.5:1, limitata dal parametro Range.
//  Listen: ascolta il segnale del detector (band-pass) per trovare la frequenza giusta.
//
//  Nessuna latenza (niente lookahead): attacco del detector ~0.3 ms.
//
//  Per la GUI:
//   - getReductionDb()            -> reduction meter (dB positivi, massimo dell'ultimo blocco)
//   - getBandLevelDb()            -> livello del detector in dBFS (per mostrarlo vs Threshold)
//   - getDetectorResponseDb(f)    -> forma del filtro del detector (0 dB al centro)
//   - getEffectiveResponseDb(f)   -> curva effettiva applicata ora (per il grafico 5-10 kHz)
//==============================================================================
namespace uvo
{
class DeEsser : public ChainModule
{
public:
    explicit DeEsser (juce::AudioProcessorValueTreeState& apvts);

    // ---- ChainModule ----------------------------------------------------------
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer) override;

    // ---- API per la GUI (thread-safe) -------------------------------------------
    double getSampleRate() const noexcept { return sampleRate.load (std::memory_order_relaxed); }

    float getReductionDb() const noexcept { return reductionDb.load (std::memory_order_relaxed); }
    float getBandLevelDb() const noexcept { return bandLevelDb.load (std::memory_order_relaxed); }

    double getDetectorResponseDb (double freqHz) const noexcept;
    double getEffectiveResponseDb (double freqHz) const noexcept;

private:
    static constexpr int kSubBlock = 32;

    struct Coeffs
    {
        double b0 = 0.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    };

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

    static Coeffs makeBandPass (double freqHz, double q, double sr) noexcept;

    std::atomic<float>* thresholdParam = nullptr;
    std::atomic<float>* freqParam      = nullptr;
    std::atomic<float>* qParam         = nullptr;
    std::atomic<float>* rangeParam     = nullptr;
    std::atomic<float>* modeParam      = nullptr;
    std::atomic<float>* listenParam    = nullptr;

    std::array<Biquad, 2> bp;
    Coeffs coeffs;
    float  lastFreq = 0.0f, lastQ = 0.0f;
    bool   coeffsValid = false;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> freqSm { 7000.0f }, qSm { 1.4f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         listenSm { 0.0f };

    double env = 0.0;

    std::atomic<double> sampleRate { 48000.0 };
    std::atomic<float>  reductionDb { 0.0f }, bandLevelDb { -120.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeEsser)
};

} // namespace uvo
