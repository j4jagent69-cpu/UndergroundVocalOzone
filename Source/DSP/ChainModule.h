#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

//==============================================================================
//  ChainModule.h
//  Interfaccia comune dei 6 moduli DSP.
//
//  CONTRATTO (valido per DynamicEQ, DeEsser, DualComp, Exciter, ImagerSpace, Maximizer):
//   - Ogni modulo ha un costruttore  explicit Modulo (juce::AudioProcessorValueTreeState&)
//     e si salva i puntatori std::atomic<float>* dei propri parametri.
//   - prepare()   : alloca TUTTO qui (mai nel thread audio). Chiamato prima di getLatencySamples().
//   - process()   : lavora IN PLACE su un buffer stereo di al massimo maximumBlockSize
//                   campioni. Niente allocazioni, niente lock, niente I/O.
//   - reset()     : azzera filtri, inviluppi, delay line (es. quando un modulo viene riattivato).
//   - getLatencySamples() : latenza COSTANTE dopo prepare() (non deve cambiare a runtime).
//   - setHostTempo(): chiamato a ogni blocco col BPM dell'host (120 se non disponibile).
//==============================================================================
namespace uvo
{
class ChainModule
{
public:
    virtual ~ChainModule() = default;

    virtual void prepare (const juce::dsp::ProcessSpec& spec) = 0;
    virtual void reset() = 0;
    virtual void process (juce::AudioBuffer<float>& buffer) = 0;

    virtual int  getLatencySamples() const { return 0; }
    virtual void setHostTempo (double /*bpm*/) {}
};

} // namespace uvo
