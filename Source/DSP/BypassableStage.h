#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>

//==============================================================================
//  BypassableStage.h
//  Gestisce Bypass/Solo di un modulo (e il bypass globale) SENZA click:
//   - crossfade di 20 ms tra segnale processato e segnale "dry";
//   - il percorso dry e' ritardato della latenza del modulo, cosi' la latenza
//     totale del plugin resta costante e non ci sono comb-filter nel crossfade;
//   - quando e' completamente bypassato la funzione di processing NON viene chiamata
//     (zero CPU). Chi lo usa deve chiamare reset() del modulo alla riattivazione
//     (vedi isFullyBypassed()).
//==============================================================================
namespace uvo
{
class BypassableStage
{
public:
    void prepare (const juce::dsp::ProcessSpec& spec, int latencySamples)
    {
        numChannels = juce::jmax (1, (int) spec.numChannels);
        maxBlock    = juce::jmax (1, (int) spec.maximumBlockSize);
        latency     = juce::jmax (0, latencySamples);

        dryBuffer.setSize (numChannels, maxBlock, false, false, true);
        dryBuffer.clear();

        ring.setSize (numChannels, juce::jmax (1, latency), false, false, true);
        ring.clear();
        writePos = 0;

        rampValues.assign ((size_t) maxBlock, 1.0f);

        mix.reset (spec.sampleRate, 0.020);
        mix.setCurrentAndTargetValue (1.0f);
    }

    void reset()
    {
        ring.clear();
        writePos = 0;
        mix.setCurrentAndTargetValue (mix.getTargetValue());
    }

    /** true se lo stadio e' fermo in stato "bypassato" (nessun crossfade in corso). */
    bool isFullyBypassed() const noexcept
    {
        return ! mix.isSmoothing() && mix.getTargetValue() <= 0.0f;
    }

    /** buffer: al massimo maxBlock campioni. fn(buffer) processa il modulo in place. */
    template <typename ProcessFn>
    void process (juce::AudioBuffer<float>& buffer, bool active, ProcessFn&& fn)
    {
        const int n   = buffer.getNumSamples();
        const int nch = juce::jmin (buffer.getNumChannels(), numChannels);

        jassert (n <= maxBlock);

        mix.setTargetValue (active ? 1.0f : 0.0f);

        const bool  smoothing = mix.isSmoothing();
        const float target    = mix.getTargetValue();

        // ---- Stato stabile: bypassato -------------------------------------------
        if (! smoothing && target <= 0.0f)
        {
            if (latency > 0)
            {
                captureDry (buffer, nch, n);
                for (int ch = 0; ch < nch; ++ch)
                    buffer.copyFrom (ch, 0, dryBuffer, ch, 0, n);
            }
            return;
        }

        // ---- Stato stabile: attivo ----------------------------------------------
        if (! smoothing)
        {
            if (latency > 0)
                captureDry (buffer, nch, n);   // tiene "calda" la delay line

            fn (buffer);
            return;
        }

        // ---- Transizione: crossfade dry <-> wet -----------------------------------
        captureDry (buffer, nch, n);
        fn (buffer);

        for (int i = 0; i < n; ++i)
            rampValues[(size_t) i] = mix.getNextValue();

        for (int ch = 0; ch < nch; ++ch)
        {
            auto*       wet = buffer.getWritePointer (ch);
            const auto* dry = dryBuffer.getReadPointer (ch);

            for (int i = 0; i < n; ++i)
                wet[i] = dry[i] + rampValues[(size_t) i] * (wet[i] - dry[i]);
        }
    }

private:
    // Copia il segnale in ingresso in dryBuffer, ritardato di "latency" campioni.
    void captureDry (const juce::AudioBuffer<float>& in, int nch, int n)
    {
        if (latency <= 0)
        {
            for (int ch = 0; ch < nch; ++ch)
                dryBuffer.copyFrom (ch, 0, in, ch, 0, n);
            return;
        }

        const int startPos = writePos;

        for (int ch = 0; ch < nch; ++ch)
        {
            int         p   = startPos;
            const auto* src = in.getReadPointer (ch);
            auto*       dst = dryBuffer.getWritePointer (ch);
            auto*       r   = ring.getWritePointer (ch);

            for (int i = 0; i < n; ++i)
            {
                dst[i] = r[p];
                r[p]   = src[i];
                if (++p >= latency)
                    p = 0;
            }
        }

        writePos = (startPos + n) % latency;
    }

    juce::SmoothedValue<float> mix { 1.0f };
    juce::AudioBuffer<float>   dryBuffer, ring;
    std::vector<float>         rampValues;

    int numChannels = 2;
    int maxBlock    = 512;
    int latency     = 0;
    int writePos    = 0;
};

} // namespace uvo
