#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>

#include "PluginProcessor.h"
#include "GUI/LookAndFeel.h"
#include "GUI/Widgets.h"
#include "GUI/ModuleScreen.h"
#include "GUI/ModuleRack.h"

//==============================================================================
//  PluginEditor
//
//  +--------------------------------------------------------------------------+
//  |  UNDERGROUND VOCAL OZONE            IN  (o) -12.0 dB [meter]  OUT ...  [BYPASS] |  header
//  +--------------------------------------------------------------------------+
//  | [1 DYNAMIC EQ][2 DE-ESSER][3 DUAL COMP][4 EXCITER][5 IMAGER][6 MAXIMIZER] |  barra moduli
//  +--------------------------------------------------------------------------+
//  |                                                                          |
//  |                 area centrale: schermata del modulo selezionato          |
//  |                                                                          |
//  +--------------------------------------------------------------------------+
//  |  UndergroundVocalOzone v0.1.0                       Latency ... | 48 kHz |  footer
//  +--------------------------------------------------------------------------+
//
//  Le 6 schermate sono istanze di uvo::ModuleScreen. Per ora sono PlaceholderScreen:
//  si sostituiscono una alla volta in createScreen() (PluginEditor.cpp).
//==============================================================================
class UndergroundVocalOzoneAudioProcessorEditor : public juce::AudioProcessorEditor,
                                                  private juce::Timer
{
public:
    explicit UndergroundVocalOzoneAudioProcessorEditor (UndergroundVocalOzoneAudioProcessor&);
    ~UndergroundVocalOzoneAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct GainControl
    {
        juce::Label caption;
        juce::Slider slider;
        uvo::LevelMeter meter;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void timerCallback() override;

    void setupGain (GainControl&, const juce::String& caption, const char* paramID, juce::Colour accent);
    void selectModule (int moduleIndex);
    void updateFooter();

    //==========================================================================
    UndergroundVocalOzoneAudioProcessor& audioProcessor;

    uvo::LookAndFeel lookAndFeel;                    // dichiarato per primo: distrutto per ultimo
    juce::TooltipWindow tooltipWindow { this, 600 };

    // Header
    GainControl inControl, outControl;
    juce::TextButton bypassButton { "BYPASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;

    // Barra moduli + schermate
    uvo::ModuleRack rack;
    std::array<std::unique_ptr<uvo::ModuleScreen>, (size_t) uvo::kNumModules> screens;
    int selectedModule = 0;

    // Layout
    juce::Rectangle<int> headerArea, screenArea, footerArea;
    juce::String footerRight;
    int footerTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UndergroundVocalOzoneAudioProcessorEditor)
};
