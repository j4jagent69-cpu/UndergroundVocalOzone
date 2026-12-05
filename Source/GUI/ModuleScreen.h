#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"
#include "LookAndFeel.h"

//==============================================================================
//  ModuleScreen.h
//  Classe base delle 6 schermate centrali. L'editor ne tiene una per modulo e
//  mostra solo quella selezionata nella barra in alto.
//
//  Per realizzare una schermata vera:
//    1) derivare da uvo::ModuleScreen (es. class DynamicEQScreen : public ModuleScreen)
//    2) creare i widget (Widgets.h) collegandoli ad audioProcessor.getAPVTS()
//    3) fare override di resized() e, se serve animazione/meter, di refresh()
//       (viene chiamata a 30 Hz SOLO mentre la schermata e' visibile)
//    4) in PluginEditor.cpp, createScreen(), sostituire PlaceholderScreen con la nuova classe
//==============================================================================
namespace uvo
{
class ModuleScreen : public juce::Component
{
public:
    ModuleScreen (UndergroundVocalOzoneAudioProcessor& p, ModuleId id)
        : audioProcessor (p), moduleId (id) {}

    ModuleId     getModuleId() const noexcept { return moduleId; }
    juce::Colour getAccent()   const           { return theme::moduleAccent ((int) moduleId); }

    /** Chiamata a 30 Hz dall'editor quando la schermata e' visibile (leggi meter, aggiorna grafici). */
    virtual void refresh() {}

protected:
    UndergroundVocalOzoneAudioProcessor& audioProcessor;
    const ModuleId moduleId;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModuleScreen)
};

//==============================================================================
/** Schermata provvisoria: descrive cosa ospitera' e mostra i valori DSP in tempo reale,
    utile per verificare subito che la catena audio funzioni. */
class PlaceholderScreen : public ModuleScreen
{
public:
    using ModuleScreen::ModuleScreen;

    void paint (juce::Graphics&) override;
    void refresh() override;

private:
    juce::String liveText;
};

} // namespace uvo
