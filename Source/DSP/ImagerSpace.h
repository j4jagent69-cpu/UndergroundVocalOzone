#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include "ChainModule.h"
#include "DynamicEQ.h"          // riusa makeBandCoeffs (filtro low-cut del bass mono)
#include "../Parameters.h"

//==============================================================================
//  ImagerSpace - Modulo 5  (IMAGER & SPACE)
//
//  Ordine interno:  Width (M/S) + Bass Mono  >  Delay  >  Reverb corto
//
//  Imager (stile Ozone Imager):
//   - Width 0-200%: scala il canale Side (0% = mono, 100% = neutro, 200% = doppio).
//   - Bass Mono: toglie il Side sotto la frequenza scelta (Linkwitz-Riley 24 dB/oct),
//     cosi' il low-end resta centrato e mono-compatibile.
//
//  Delay:
//   - Sync sul BPM dell'host (1/4, 1/8, 1/8 puntato, 1/16, 1/8 terzina) o tempo libero in ms.
//   - Ping-pong opzionale, feedback fino al 90%, nel feedback c'e' un high-pass (120 Hz)
//     e un low-pass "Damping" per echi morbidi stile nastro.
//   - Il tempo viene interpolato (glide) quando cambia: niente click.
//   - Mix = livello di mandata (il dry resta invariato).
//
//  Reverb corto: riverbero algoritmico (Freeverb di JUCE) con pre-delay, high-pass
//  a 150 Hz sulla mandata e Damping. Riceve dry + eco, cosi' anche gli echi "sfumano".
//  Mix = livello di mandata.
//
//  Delay e reverb con Mix a 0 non consumano CPU (le code vengono svuotate).
//
//  Per la GUI:
//   - getStereoCorrelation() : -1..+1 (misuratore di fase)
//   - copyScope()            : ultimi campioni L/R dopo il Width (per il vettorscopio)
//   - getDelayTimeMs()       : tempo di delay effettivo (utile con il sync)
//==============================================================================
namespace uvo
{
class ImagerSpace : public ChainModule
{
public:
    explicit ImagerSpace (juce::AudioProcessorValueTreeState& apvts);

    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer) override;
    void setHostTempo (double bpm) override { hostBpm = bpm; }

    // ---- API per la GUI (thread-safe) -------------------------------------------
    static constexpr int kScopeSize = 2048;

    double getSampleRate() const noexcept { return sampleRate.load (std::memory_order_relaxed); }
    float  getStereoCorrelation() const noexcept { return correlation.load (std::memory_order_relaxed); }
    float  getDelayTimeMs() const noexcept { return delayTimeMs.load (std::memory_order_relaxed); }

    /** Copia gli ultimi numSamples campioni L/R (in ordine temporale). */
    void copyScope (float* left, float* right, int numSamples) const noexcept;

private:
    static constexpr int    kSubBlock    = 32;
    static constexpr double kMaxDelaySec = 2.0;
    static constexpr double kMaxPreSec   = 0.1;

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

    /** Delay line con lettura frazionaria (interpolazione lineare). Si legge PRIMA di scrivere:
        con d campioni di ritardo (d >= 1) read() restituisce il campione scritto d passi fa. */
    struct Line
    {
        std::vector<float> buf;
        int size = 0, w = 0;

        void prepare (int maxDelaySamples)
        {
            size = maxDelaySamples + 4;
            buf.assign ((size_t) size, 0.0f);
            w = 0;
        }

        void clear()
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            w = 0;
        }

        void write (float x) noexcept
        {
            buf[(size_t) w] = x;
            if (++w >= size)
                w = 0;
        }

        float read (float d) const noexcept
        {
            float p = (float) w - d;

            while (p < 0.0f)
                p += (float) size;
            if (p >= (float) size)
                p -= (float) size;

            const int   i0   = (int) p;
            const float frac = p - (float) i0;
            const int   i1   = (i0 + 1 >= size) ? 0 : i0 + 1;

            return buf[(size_t) i0] + frac * (buf[(size_t) i1] - buf[(size_t) i0]);
        }
    };

    double delaySecondsFromParams() const noexcept;

    // ---- Parametri ---------------------------------------------------------------
    std::atomic<float>* widthParam      = nullptr;
    std::atomic<float>* monoOnParam     = nullptr;
    std::atomic<float>* monoFreqParam   = nullptr;
    std::atomic<float>* delayMixParam   = nullptr;
    std::atomic<float>* delaySyncParam  = nullptr;
    std::atomic<float>* delayTimeParam  = nullptr;
    std::atomic<float>* delayFbParam    = nullptr;
    std::atomic<float>* delayPingParam  = nullptr;
    std::atomic<float>* delayDampParam  = nullptr;
    std::atomic<float>* reverbMixParam  = nullptr;
    std::atomic<float>* reverbSizeParam = nullptr;
    std::atomic<float>* reverbDampParam = nullptr;
    std::atomic<float>* reverbPreParam  = nullptr;

    // ---- Smoothing ------------------------------------------------------------------
    using LinearSm = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;
    using MultSm   = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative>;

    LinearSm widthSm { 1.0f }, monoBlendSm { 1.0f }, delayMixSm { 0.1f }, delayFbSm { 0.3f },
             delayTimeSm { 12000.0f }, reverbMixSm { 0.1f }, reverbPreSm { 700.0f };
    MultSm   monoFreqSm { 120.0f }, delayDampSm { 5000.0f };

    // ---- Width / Bass mono -------------------------------------------------------------
    std::array<Biquad, 2> sideHp;       // due biquad in cascata = LR4 sul Side
    Coeffs monoCoeffs;
    float  lastMonoFreq = 0.0f;
    bool   monoValid = false;

    // ---- Delay --------------------------------------------------------------------------
    Line delayL, delayR;
    std::array<float, 2> fbHpLow { 0.0f, 0.0f }, fbLp { 0.0f, 0.0f };
    float aHpFb = 0.01f;
    bool  delayWasIdle = true;
    int   maxDelaySamples = 0;
    double hostBpm = 120.0;

    // ---- Reverb ---------------------------------------------------------------------------
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> reverbBuf;
    Line preL, preR;
    std::array<float, 2> rvHpLow { 0.0f, 0.0f };
    float aHpRev = 0.02f;
    float lastRoom = -1.0f, lastDamp = -1.0f;
    bool  reverbWasIdle = true;

    // ---- Dati per la GUI ----------------------------------------------------------------------
    std::array<std::atomic<float>, (size_t) kScopeSize> scopeL, scopeR;
    std::atomic<std::uint32_t> scopeWrite { 0u };
    std::atomic<float> correlation { 1.0f }, delayTimeMs { 250.0f };
    float correlationState = 1.0f;

    std::atomic<double> sampleRate { 48000.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ImagerSpace)
};

} // namespace uvo
