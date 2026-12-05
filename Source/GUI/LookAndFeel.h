#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_graphics/juce_graphics.h>

//==============================================================================
//  LookAndFeel.h
//  Tema dark "underground": sfondo antracite #181A1F, accenti ciano/viola neon.
//  Tutti i colori e i font passano da qui (namespace uvo::theme).
//==============================================================================
namespace uvo
{
namespace theme
{
    // ---- Superfici -------------------------------------------------------------
    inline const juce::Colour background  { 0xff181A1F };   // sfondo principale (antracite)
    inline const juce::Colour panel       { 0xff1F2229 };   // pannelli
    inline const juce::Colour panelRaised { 0xff282C35 };   // elementi in rilievo (bottoni, combo)
    inline const juce::Colour stroke      { 0xff353B49 };   // bordi e tracce spente

    // ---- Testo -------------------------------------------------------------------
    inline const juce::Colour textMain    { 0xffE8EBF2 };
    inline const juce::Colour textDim     { 0xff8A93A6 };

    // ---- Accenti neon ----------------------------------------------------------------
    inline const juce::Colour cyan        { 0xff19E3FF };
    inline const juce::Colour violet      { 0xffA06BFF };
    inline const juce::Colour pink        { 0xffFF4FD8 };
    inline const juce::Colour blue        { 0xff4D9CFF };
    inline const juce::Colour purple      { 0xffC45BFF };
    inline const juce::Colour teal        { 0xff00D9B8 };

    /** Colore d'accento di ciascun modulo (indice = uvo::ModuleId). */
    inline juce::Colour moduleAccent (int moduleIndex)
    {
        static const juce::Colour accents[6] = { cyan,      // Dynamic EQ
                                                 violet,    // De-Esser
                                                 blue,      // Dual Comp
                                                 purple,    // Exciter & Air
                                                 teal,      // Imager & Space
                                                 pink };    // Maximizer

        return accents[juce::jlimit (0, 5, moduleIndex)];
    }

    inline juce::Font font (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline juce::Font monoFont (float height)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height, juce::Font::plain));
    }
}

//==============================================================================
/** LookAndFeel del plugin.

    Convenzioni usate dai widget:
     - manopole: l'accento e' Slider::rotarySliderFillColourId (partono dallo zero se bipolari)
     - TextButton con componentID "power": icona di accensione (accento = buttonOnColourId)
     - TextButton con componentID "solo":  quadratino con la S   (accento = buttonOnColourId)
     - ToggleButton: interruttore a scorrimento (accento = ToggleButton::tickColourId)
*/
class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                           bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;

    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    juce::Label* createSliderTextBox (juce::Slider&) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LookAndFeel)
};

} // namespace uvo
