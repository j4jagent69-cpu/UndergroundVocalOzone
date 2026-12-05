#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>

#include "../Parameters.h"
#include "LookAndFeel.h"

//==============================================================================
//  ModuleRack.h
//  Barra orizzontale in alto, stile Ozone: 6 "tile" cliccabili, una per modulo.
//  Ogni tile ha:  nome, stato (ACTIVE / BYPASSED / SOLO / MUTED), pulsante di
//  accensione (bypass) e pulsante Solo, entrambi collegati ai parametri.
//  Cliccando sul corpo della tile si seleziona la schermata centrale.
//==============================================================================
namespace uvo
{
class ModuleTile : public juce::Component
{
public:
    ModuleTile (juce::AudioProcessorValueTreeState& apvts, int moduleIndex);

    std::function<void (int)> onSelected;

    void setSelected (bool shouldBeSelected);
    void setMutedBySolo (bool shouldBeMuted);

    bool isSoloed() const noexcept   { return soloed; }
    bool isBypassed() const noexcept { return bypassed; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    const int index;
    const juce::Colour accent;

    juce::TextButton powerButton, soloButton;
    std::unique_ptr<juce::ParameterAttachment> bypassAttachment, soloAttachment;

    bool selected = false, bypassed = false, soloed = false, mutedBySolo = false;

    juce::Rectangle<int> nameArea, statusArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModuleTile)
};

//==============================================================================
class ModuleRack : public juce::Component
{
public:
    explicit ModuleRack (juce::AudioProcessorValueTreeState& apvts);

    std::function<void (int)> onModuleSelected;

    void setSelected (int moduleIndex);

    /** Da chiamare periodicamente (30 Hz): aggiorna l'oscuramento dei moduli quando c'e' un Solo attivo. */
    void refreshAll();

    void resized() override;

private:
    std::array<std::unique_ptr<ModuleTile>, (size_t) kNumModules> tiles;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModuleRack)
};

} // namespace uvo
