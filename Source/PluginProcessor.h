#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <cstdint>

#include "Parameters.h"

#include "DSP/ChainModule.h"
#include "DSP/BypassableStage.h"

// Moduli DSP (implementati nei prossimi step)
#include "DSP/DynamicEQ.h"
#include "DSP/DeEsser.h"
#include "DSP/DualComp.h"
#include "DSP/Exciter.h"
#include "DSP/ImagerSpace.h"
#include "DSP/Maximizer.h"

//==============================================================================
/** Buffer circolare lock-free (mono) per l'analizzatore di spettro.
    Il thread audio scrive, la GUI legge gli ultimi N campioni. */
class AnalyzerRing
{
public:
    static constexpr int kSize = 16384;               // potenza di 2
    static constexpr std::uint32_t kMask = (std::uint32_t) kSize - 1u;

    AnalyzerRing() { clear(); }

    void clear() noexcept
    {
        for (auto& s : samples)
            s.store (0.0f, std::memory_order_relaxed);
        writeIndex.store (0u, std::memory_order_relaxed);
    }

    /** Thread audio: aggiunge il downmix mono del buffer. */
    void push (const juce::AudioBuffer<float>& buffer) noexcept
    {
        const int n   = buffer.getNumSamples();
        const int nch = buffer.getNumChannels();
        if (nch <= 0 || n <= 0)
            return;

        const float* l = buffer.getReadPointer (0);
        const float* r = nch > 1 ? buffer.getReadPointer (1) : l;

        std::uint32_t w = writeIndex.load (std::memory_order_relaxed);

        for (int i = 0; i < n; ++i)
        {
            samples[(size_t) (w & kMask)].store (0.5f * (l[i] + r[i]), std::memory_order_relaxed);
            ++w;
        }

        writeIndex.store (w, std::memory_order_release);
    }

    /** Thread GUI: copia gli ultimi numSamples campioni (in ordine temporale) in dest. */
    void copyLatest (float* dest, int numSamples) const noexcept
    {
        numSamples = juce::jmin (numSamples, kSize);

        const std::uint32_t end   = writeIndex.load (std::memory_order_acquire);
        const std::uint32_t start = end - (std::uint32_t) numSamples;

        for (int i = 0; i < numSamples; ++i)
            dest[i] = samples[(size_t) ((start + (std::uint32_t) i) & kMask)].load (std::memory_order_relaxed);
    }

private:
    std::array<std::atomic<float>, (size_t) kSize> samples;
    std::atomic<std::uint32_t> writeIndex { 0u };
};

//==============================================================================
class UndergroundVocalOzoneAudioProcessor : public juce::AudioProcessor
{
public:
    using APVTS = juce::AudioProcessorValueTreeState;

    UndergroundVocalOzoneAudioProcessor();
    ~UndergroundVocalOzoneAudioProcessor() override = default;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==========================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==========================================================================
    const juce::String getName() const override { return JucePlugin_Name; }
    bool   acceptsMidi() const override  { return false; }
    bool   producesMidi() const override { return false; }
    bool   isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }   // delay + reverb

    int  getNumPrograms() override    { return 1; }
    int  getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Collega il pulsante Bypass dell'host al nostro bypass globale. */
    juce::AudioProcessorParameter* getBypassParameter() const override;

    //==========================================================================
    //  Accesso per la GUI
    //==========================================================================
    APVTS& getAPVTS() noexcept { return apvts; }

    // Moduli DSP (la GUI legge i meter: gain reduction, loudness, ecc.)
    uvo::DynamicEQ&   getDynamicEQ()   noexcept { return dynamicEQ; }
    uvo::DeEsser&     getDeEsser()     noexcept { return deEsser; }
    uvo::DualComp&    getDualComp()    noexcept { return dualComp; }
    uvo::Exciter&     getExciter()     noexcept { return exciter; }
    uvo::ImagerSpace& getImagerSpace() noexcept { return imagerSpace; }
    uvo::Maximizer&   getMaximizer()   noexcept { return maximizer; }

    // Tap per l'analizzatore di spettro
    const AnalyzerRing& getAnalyzerInput()  const noexcept { return analyzerInput; }
    const AnalyzerRing& getAnalyzerPostEQ() const noexcept { return analyzerPostEQ; }
    const AnalyzerRing& getAnalyzerOutput() const noexcept { return analyzerOutput; }

    /** Picco (lineare) dall'ultima lettura: la GUI lo consuma e applica il proprio decay. */
    float consumeInputPeak()  noexcept { return inputPeak.exchange (0.0f, std::memory_order_relaxed); }
    float consumeOutputPeak() noexcept { return outputPeak.exchange (0.0f, std::memory_order_relaxed); }

    // Stato dell'interfaccia salvato insieme al preset/progetto
    int  getSelectedModule() const;
    void setSelectedModule (int moduleIndex);
    juce::Point<int> getSavedEditorSize() const;
    void setSavedEditorSize (int width, int height);

private:
    void processChunk (juce::AudioBuffer<float>& chunk);
    void processChain (juce::AudioBuffer<float>& buffer);
    void resetChain();

    //==========================================================================
    // NB: apvts deve essere dichiarato PRIMA dei moduli (che lo usano nel costruttore)
    APVTS apvts;

    uvo::DynamicEQ   dynamicEQ;
    uvo::DeEsser     deEsser;
    uvo::DualComp    dualComp;
    uvo::Exciter     exciter;
    uvo::ImagerSpace imagerSpace;
    uvo::Maximizer   maximizer;

    std::array<uvo::ChainModule*, (size_t) uvo::kNumModules>    modules {};
    std::array<uvo::BypassableStage, (size_t) uvo::kNumModules> stages;
    uvo::BypassableStage masterStage;

    juce::dsp::Gain<float> inputGain, outputGain;

    // Parametri globali (puntatori atomici cached)
    std::atomic<float>* masterBypassParam = nullptr;
    std::atomic<float>* inGainParam       = nullptr;
    std::atomic<float>* outGainParam      = nullptr;
    std::array<std::atomic<float>*, (size_t) uvo::kNumModules> bypassParams {};
    std::array<std::atomic<float>*, (size_t) uvo::kNumModules> soloParams {};

    // Analisi / meter
    AnalyzerRing analyzerInput, analyzerPostEQ, analyzerOutput;
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };

    int    maxBlockSize = 0;
    double hostBpm      = 120.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UndergroundVocalOzoneAudioProcessor)
};
