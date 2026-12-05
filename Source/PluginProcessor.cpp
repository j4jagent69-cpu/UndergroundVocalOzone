#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // Aggiorna il picco "dall'ultima lettura" (max-hold, la GUI lo azzera con exchange)
    void updatePeak (std::atomic<float>& target, const juce::AudioBuffer<float>& buffer) noexcept
    {
        float peak = 0.0f;
        const int n = buffer.getNumSamples();

        for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
            peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, n));

        if (peak > target.load (std::memory_order_relaxed))
            target.store (peak, std::memory_order_relaxed);
    }
}

//==============================================================================
UndergroundVocalOzoneAudioProcessor::UndergroundVocalOzoneAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts       (*this, nullptr, "UVO_STATE", uvo::createParameterLayout()),
      dynamicEQ   (apvts),
      deEsser     (apvts),
      dualComp    (apvts),
      exciter     (apvts),
      imagerSpace (apvts),
      maximizer   (apvts)
{
    // Ordine della catena = ordine della barra moduli (vedi uvo::ModuleId)
    modules[(size_t) uvo::ModuleId::DynamicEQ]   = &dynamicEQ;
    modules[(size_t) uvo::ModuleId::DeEsser]     = &deEsser;
    modules[(size_t) uvo::ModuleId::DualComp]    = &dualComp;
    modules[(size_t) uvo::ModuleId::Exciter]     = &exciter;
    modules[(size_t) uvo::ModuleId::ImagerSpace] = &imagerSpace;
    modules[(size_t) uvo::ModuleId::Maximizer]   = &maximizer;

    masterBypassParam = apvts.getRawParameterValue (uvo::pid::masterBypass);
    inGainParam       = apvts.getRawParameterValue (uvo::pid::inGain);
    outGainParam      = apvts.getRawParameterValue (uvo::pid::outGain);

    for (int m = 0; m < uvo::kNumModules; ++m)
    {
        bypassParams[(size_t) m] = apvts.getRawParameterValue (uvo::moduleBypassId (m));
        soloParams  [(size_t) m] = apvts.getRawParameterValue (uvo::moduleSoloId (m));
        jassert (bypassParams[(size_t) m] != nullptr && soloParams[(size_t) m] != nullptr);
    }

    jassert (masterBypassParam != nullptr && inGainParam != nullptr && outGainParam != nullptr);
}

//==============================================================================
void UndergroundVocalOzoneAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlockSize = juce::jmax (1, samplesPerBlock);

    const juce::dsp::ProcessSpec spec { sampleRate,
                                        (juce::uint32) maxBlockSize,
                                        (juce::uint32) 2 };

    inputGain.prepare (spec);
    outputGain.prepare (spec);
    inputGain.setRampDurationSeconds (0.02);
    outputGain.setRampDurationSeconds (0.02);
    inputGain.setGainDecibels (inGainParam->load());
    outputGain.setGainDecibels (outGainParam->load());
    inputGain.reset();
    outputGain.reset();

    // 1) prepara i moduli  2) leggi la latenza  3) prepara gli stadi di bypass
    int totalLatency = 0;

    for (auto* module : modules)
    {
        module->prepare (spec);
        totalLatency += module->getLatencySamples();
    }

    for (size_t m = 0; m < modules.size(); ++m)
        stages[m].prepare (spec, modules[m]->getLatencySamples());

    masterStage.prepare (spec, totalLatency);

    setLatencySamples (totalLatency);

    analyzerInput.clear();
    analyzerPostEQ.clear();
    analyzerOutput.clear();
    inputPeak.store (0.0f);
    outputPeak.store (0.0f);
}

void UndergroundVocalOzoneAudioProcessor::releaseResources()
{
}

bool UndergroundVocalOzoneAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Solo stereo -> stereo (Imager e delay ping-pong richiedono due canali)
    return layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

//==============================================================================
void UndergroundVocalOzoneAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalIn    = getTotalNumInputChannels();
    const int totalOut   = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int ch = totalIn; ch < totalOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (buffer.getNumChannels() < 2 || numSamples <= 0 || maxBlockSize <= 0)
        return;

    // Tempo dell'host (per il delay sincronizzato)
    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
            if (auto bpm = position->getBpm())
                if (*bpm > 1.0)
                    hostBpm = *bpm;

    for (auto* module : modules)
        module->setHostTempo (hostBpm);

    // Se l'host manda blocchi piu' grandi di quelli dichiarati in prepareToPlay,
    // li spezziamo: tutti i moduli possono cosi' assumere n <= maximumBlockSize.
    int pos = 0;

    while (pos < numSamples)
    {
        const int n = juce::jmin (maxBlockSize, numSamples - pos);

        juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(), 2, pos, n);
        processChunk (chunk);

        pos += n;
    }
}

void UndergroundVocalOzoneAudioProcessor::processChunk (juce::AudioBuffer<float>& chunk)
{
    // Meter e analizzatore d'ingresso: segnale grezzo, prima di tutto
    updatePeak (inputPeak, chunk);
    analyzerInput.push (chunk);

    // Bypass globale (con crossfade e dry compensato in latenza)
    const bool masterActive = masterBypassParam->load() < 0.5f;

    if (masterActive && masterStage.isFullyBypassed())
        resetChain();

    masterStage.process (chunk, masterActive,
                         [this] (juce::AudioBuffer<float>& b) { processChain (b); });

    // Meter e analizzatore d'uscita: segnale finale del plugin
    updatePeak (outputPeak, chunk);
    analyzerOutput.push (chunk);
}

void UndergroundVocalOzoneAudioProcessor::processChain (juce::AudioBuffer<float>& buffer)
{
    // ---- Input gain ------------------------------------------------------------
    {
        inputGain.setGainDecibels (inGainParam->load());
        juce::dsp::AudioBlock<float> block (buffer);
        inputGain.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    // ---- Solo: se almeno un modulo e' in solo, processano SOLO i moduli in solo ----
    bool anySolo = false;
    for (auto* s : soloParams)
        anySolo = anySolo || (s->load() >= 0.5f);

    // ---- Moduli in serie: EQ > De-Esser > Comp > Exciter > Imager/Space > Maximizer
    for (size_t m = 0; m < modules.size(); ++m)
    {
        const bool bypassed = bypassParams[m]->load() >= 0.5f;
        const bool soloed   = soloParams[m]->load()   >= 0.5f;
        const bool active   = ! bypassed && (! anySolo || soloed);

        auto* module = modules[m];

        // Riattivazione dopo un bypass completo: lo stato interno e' vecchio, azzeralo
        if (active && stages[m].isFullyBypassed())
            module->reset();

        stages[m].process (buffer, active,
                           [module] (juce::AudioBuffer<float>& b) { module->process (b); });

        // Tap post-EQ per la curva "dopo" dell'analizzatore
        if (m == (size_t) uvo::ModuleId::DynamicEQ)
            analyzerPostEQ.push (buffer);
    }

    // ---- Output gain -------------------------------------------------------------
    {
        outputGain.setGainDecibels (outGainParam->load());
        juce::dsp::AudioBlock<float> block (buffer);
        outputGain.process (juce::dsp::ProcessContextReplacing<float> (block));
    }
}

void UndergroundVocalOzoneAudioProcessor::resetChain()
{
    for (auto* module : modules)
        module->reset();

    inputGain.reset();
    outputGain.reset();
}

//==============================================================================
juce::AudioProcessorEditor* UndergroundVocalOzoneAudioProcessor::createEditor()
{
    return new UndergroundVocalOzoneAudioProcessorEditor (*this);
}

juce::AudioProcessorParameter* UndergroundVocalOzoneAudioProcessor::getBypassParameter() const
{
    return apvts.getParameter (uvo::pid::masterBypass);
}

//==============================================================================
void UndergroundVocalOzoneAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void UndergroundVocalOzoneAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
int UndergroundVocalOzoneAudioProcessor::getSelectedModule() const
{
    return juce::jlimit (0, uvo::kNumModules - 1, (int) apvts.state.getProperty ("selectedModule", 0));
}

void UndergroundVocalOzoneAudioProcessor::setSelectedModule (int moduleIndex)
{
    apvts.state.setProperty ("selectedModule",
                             juce::jlimit (0, uvo::kNumModules - 1, moduleIndex),
                             nullptr);
}

juce::Point<int> UndergroundVocalOzoneAudioProcessor::getSavedEditorSize() const
{
    return { juce::jlimit (900,  2400, (int) apvts.state.getProperty ("editorW", 1180)),
             juce::jlimit (560,  1500, (int) apvts.state.getProperty ("editorH", 740)) };
}

void UndergroundVocalOzoneAudioProcessor::setSavedEditorSize (int width, int height)
{
    apvts.state.setProperty ("editorW", width,  nullptr);
    apvts.state.setProperty ("editorH", height, nullptr);
}

//==============================================================================
// Entry point richiesto da JUCE
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new UndergroundVocalOzoneAudioProcessor();
}
