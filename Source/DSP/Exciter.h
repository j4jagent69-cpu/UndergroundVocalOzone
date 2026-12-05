#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>

#include "ChainModule.h"
#include "DynamicEQ.h"          // riusa makeBandCoeffs / magnitudeDb per lo shelf "Air"
#include "../Parameters.h"

//==============================================================================
//  Exciter - Modulo 4  (EXCITER & AIR)
//
//  Catena:
//    dry ──────────────────────────────┐ (ritardato della latenza dell'oversampler)
//    └─> sat 2x oversampling ──> DC block ──> HF loss (Tape) ──> Tone tilt ──┤
//                                                                   mix ────┴─> Air shelf ─> Output
//
//   - Saturazione: tanh simmetrica (Tape) o asimmetrica con bias (Tube, ricca di 2a armonica),
//     con crossfade fra i due tipi. Drive 0-100% => k = 1..9, con compensazione di livello
//     attorno a -10 dBFS (non esplode di volume alzando il drive).
//   - Oversampling 2x FIR equiripple (latenza intera, compensata sul percorso dry).
//   - Tone: tilt attorno a 1 kHz, +/-6 dB, applicato solo al segnale saturato.
//   - Air: high-shelf (Q 0.6) a "Air Frequency" (8-16 kHz), 0..+12 dB.
//   - Mix: quantita' di segnale saturato mescolato al dry.
//
//  Per la GUI: getAirResponseDb(freqHz) -> curva dello shelf Air.
//==============================================================================
namespace uvo
{
class Exciter : public ChainModule
{
public:
    explicit Exciter (juce::AudioProcessorValueTreeState& apvts);

    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer) override;
    int  getLatencySamples() const override { return latencySamples; }

    double getSampleRate() const noexcept { return sampleRate.load (std::memory_order_relaxed); }

    /** Risposta in dB dello shelf Air con i parametri correnti. */
    double getAirResponseDb (double freqHz) const noexcept;

private:
    static constexpr int kSubBlock = 32;

    using Coeffs = DynamicEQ::Coeffs;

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

    struct DryDelay
    {
        std::array<std::vector<float>, 2> buf;
        std::array<int, 2> pos { 0, 0 };
        int length = 0;

        void prepare (int latency)
        {
            length = juce::jmax (0, latency);
            for (auto& b : buf)
                b.assign ((size_t) juce::jmax (1, length), 0.0f);
            pos = { 0, 0 };
        }

        void reset()
        {
            for (auto& b : buf)
                std::fill (b.begin(), b.end(), 0.0f);
            pos = { 0, 0 };
        }

        float process (int ch, float x) noexcept
        {
            if (length <= 0)
                return x;

            auto& b = buf[(size_t) ch];
            int&  p = pos[(size_t) ch];

            const float y = b[(size_t) p];
            b[(size_t) p] = x;

            if (++p >= length)
                p = 0;

            return y;
        }
    };

    static float compTape (float k) noexcept;
    static float compTube (float k) noexcept;

    // Parametri
    std::atomic<float>* typeParam    = nullptr;
    std::atomic<float>* driveParam   = nullptr;
    std::atomic<float>* toneParam    = nullptr;
    std::atomic<float>* mixParam     = nullptr;
    std::atomic<float>* airGainParam = nullptr;
    std::atomic<float>* airFreqParam = nullptr;
    std::atomic<float>* outputParam  = nullptr;

    // Oversampling 2x (1 stadio), latenza intera
    juce::dsp::Oversampling<float> oversampler { 2, 1,
                                                 juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
                                                 false, true };
    int latencySamples = 0;

    DryDelay dryDelay;
    juce::AudioBuffer<float> wetBuf;

    // Smoothing
    using LinearSm = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;
    LinearSm driveSm { 0.25f }, toneSm { 0.0f }, mixSm { 0.3f }, typeSm { 0.0f },
             airGainSm { 3.0f }, outDbSm { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> airFreqSm { 10000.0f };

    // Valori a fine sub-block precedente (per le rampe nel dominio oversampled)
    float kPrev = 3.0f, compTapePrev = 1.0f, compTubePrev = 1.0f, tPrev = 0.0f;

    // Stati del post-processing del segnale saturato
    std::array<float, 2> dcX1 { 0.0f, 0.0f }, dcY1 { 0.0f, 0.0f };
    std::array<float, 2> tapeLp { 0.0f, 0.0f }, toneLp { 0.0f, 0.0f };
    float dcR = 0.999f, aTape = 0.5f, aTone = 0.1f;

    // Air shelf
    std::array<Biquad, 2> airBq;
    Coeffs airCoeffs;
    float  lastAirGain = 0.0f, lastAirFreq = 0.0f;
    bool   airValid = false;

    std::atomic<double> sampleRate { 48000.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Exciter)
};

} // namespace uvo
