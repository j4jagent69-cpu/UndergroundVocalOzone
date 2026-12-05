#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include "ChainModule.h"
#include "../Parameters.h"

//==============================================================================
//  Maximizer - Modulo 6  (limiter finale + misuratore di loudness)
//
//  Catena:  Gain > Character (soft-clip) > Lookahead limiter > Ceiling
//
//   - Gain      : spinta in ingresso 0..+24 dB (piu' gain = piu' loudness).
//   - Character : soft-clip tanh riferito al ceiling, miscelato 0-100% prima del limiter
//                 (arrotonda i picchi, aggiunge densita'). Gira a frequenza base:
//                 a valori alti puo' produrre un po' di aliasing.
//   - Limiter   : brickwall con lookahead di 1.5 ms, stereo-linked.
//                 Il gain richiesto e' il minimo su una finestra di lookahead, ammorbidito
//                 da una media mobile (attacco senza distorsione); rilascio esponenziale
//                 (parametro Release). Un clamp finale al ceiling garantisce che nessun
//                 campione superi il tetto.
//   - True Peak : se attivo, il rilevamento stima i picchi inter-campione con
//                 interpolazione sinc a 4x (16 tappe, finestra Blackman). E' una stima
//                 (non un meter certificato ITU), quindi lascia circa 0.1-0.3 dB di margine
//                 se la piattaforma di destinazione e' severa.
//
//  Latenza COSTANTE (8 + lookahead - 1 campioni), uguale con True Peak on/off.
//
//  Loudness (ITU-R BS.1770 / EBU R128) misurato sull'USCITA: K-weighting,
//  momentary (400 ms), short-term (3 s) e integrated con gating (-70 LUFS assoluto,
//  -10 LU relativo). Valori in LUFS, -120 = nessun dato.
//
//  Per la GUI:
//   getGainReductionDb()  (dB positivi, massimo dell'ultimo blocco)
//   getOutputPeakDb()     (picco campione dell'uscita nell'ultimo blocco, dBFS: il peak-hold lo fa la GUI)
//   getMomentaryLufs() / getShortTermLufs() / getIntegratedLufs()
//   resetLoudness()       (azzera le misure di loudness, integrated compreso)
//==============================================================================
namespace uvo
{
class Maximizer : public ChainModule
{
public:
    explicit Maximizer (juce::AudioProcessorValueTreeState& apvts);

    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer) override;
    int  getLatencySamples() const override { return latency; }

    // ---- API per la GUI (thread-safe) -------------------------------------------
    float getGainReductionDb() const noexcept { return grDb.load (std::memory_order_relaxed); }
    float getOutputPeakDb()    const noexcept { return outPeakDb.load (std::memory_order_relaxed); }
    float getMomentaryLufs()   const noexcept { return momentaryLufs.load (std::memory_order_relaxed); }
    float getShortTermLufs()   const noexcept { return shortTermLufs.load (std::memory_order_relaxed); }
    float getIntegratedLufs()  const noexcept { return integratedLufs.load (std::memory_order_relaxed); }

    void resetLoudness() noexcept { loudnessResetRequested.store (true, std::memory_order_relaxed); }

private:
    static constexpr int kInterpTaps = 16;     // tappe del filtro sinc (per fase)
    static constexpr int kHistBins   = 801;    // istogramma per l'integrated: -70..+10 LUFS, passo 0.1

    struct Coeffs
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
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

    void onLoudnessBlock();
    void clearLoudness();

    // ---- Parametri ---------------------------------------------------------------
    std::atomic<float>* gainParam      = nullptr;
    std::atomic<float>* ceilingParam   = nullptr;
    std::atomic<float>* releaseParam   = nullptr;
    std::atomic<float>* characterParam = nullptr;
    std::atomic<float>* truePeakParam  = nullptr;

    double sr = 48000.0;
    int    latency = 0, attackSamples = 1;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> gainSm { 1.0f };

    // ---- Ring del segnale (dopo gain/character): serve a rilevare i picchi e a ritardare l'audio
    std::array<std::vector<float>, 2> ring;
    std::uint32_t mask = 0, wr = 0;
    std::array<std::array<float, kInterpTaps>, 3> interpCoef {};   // fasi 1/4, 2/4, 3/4 (indice = offset all'indietro)

    // ---- Stato del limiter -----------------------------------------------------------
    std::vector<float> reqRing, holdRing;
    int    reqIdx = 0, minPos = 0, holdIdx = 0;
    float  curMin = 1.0f, relState = 1.0f;
    double holdSum = 0.0;

    // ---- Loudness ----------------------------------------------------------------------------
    Coeffs kShelf, kHighPass;
    std::array<std::array<Biquad, 2>, 2> kw;        // [canale][stadio]
    double blockEnergy = 0.0;
    int    blockCount = 0, blockLen = 4800;
    std::array<double, 30> energyRing {};
    int    energyIdx = 0, energyFilled = 0;
    std::array<double, kHistBins> histEnergy {}, histCount {};

    // ---- Meter (atomici, letti dalla GUI) -------------------------------------------------------
    std::atomic<float> grDb { 0.0f }, outPeakDb { -120.0f };
    std::atomic<float> momentaryLufs { -120.0f }, shortTermLufs { -120.0f }, integratedLufs { -120.0f };
    std::atomic<bool>  loudnessResetRequested { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Maximizer)
};

} // namespace uvo
