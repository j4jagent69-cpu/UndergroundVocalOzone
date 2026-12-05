#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

#include "LookAndFeel.h"

//==============================================================================
//  Widgets.h  (header-only)
//  Componenti riusabili dalle 6 schermate dei moduli:
//    - LevelMeter     : meter a barra con peak-hold (orizzontale o verticale)
//    - LabelledKnob   : titolo + manopola + valore editabile, collegata a un parametro
//    - LabelledChoice : titolo + menu a tendina collegato a un parametro Choice
//    - LabelledToggle : interruttore con testo collegato a un parametro Bool
//==============================================================================
namespace uvo
{
/** Fa mostrare allo slider il testo del parametro CON la sua unita' (dB, ms, %...)
    e permette di digitare i valori ("2.5k", "-6 dB"). */
inline void installParamText (juce::Slider& slider, juce::RangedAudioParameter* param)
{
    if (param == nullptr)
        return;

    slider.textFromValueFunction = [param] (double value)
    {
        const auto text = param->getText (param->convertTo0to1 ((float) value), 0);
        const auto unit = param->getLabel();
        return unit.isNotEmpty() ? text + " " + unit : text;
    };

    slider.valueFromTextFunction = [param] (const juce::String& text)
    {
        return (double) param->convertFrom0to1 (param->getValueForText (text));
    };

    slider.updateText();
}

//==============================================================================
class LevelMeter : public juce::Component
{
public:
    enum class Orientation { Horizontal, Vertical };

    explicit LevelMeter (Orientation o = Orientation::Horizontal, float minDbIn = -60.0f, float maxDbIn = 0.0f)
        : orientation (o), minDb (minDbIn), maxDb (maxDbIn), levelDb (minDbIn), holdDb (minDbIn)
    {
        setInterceptsMouseClicks (true, false);
    }

    /** Da chiamare a intervalli regolari con il picco lineare dall'ultima chiamata. */
    void pushPeak (float linearPeak, float dtSeconds)
    {
        const float inDb = linearPeak > 1.0e-6f ? juce::Decibels::gainToDecibels (linearPeak) : minDb;

        levelDb = juce::jmax (inDb, levelDb - 36.0f * dtSeconds);   // attacco istantaneo, caduta 36 dB/s

        if (inDb >= holdDb)
        {
            holdDb   = inDb;
            holdTime = 1.5f;
        }
        else
        {
            holdTime -= dtSeconds;
            if (holdTime <= 0.0f)
                holdDb = juce::jmax (minDb, holdDb - 20.0f * dtSeconds);
        }

        levelDb = juce::jlimit (minDb, maxDb + 6.0f, levelDb);
        repaint();
    }

    void mouseDown (const juce::MouseEvent&) override   // click = azzera il peak-hold / clip
    {
        holdDb = minDb;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto b     = getLocalBounds().toFloat();
        const auto inner = b.reduced (1.5f);
        const bool horizontal = (orientation == Orientation::Horizontal);
        const bool clipping   = holdDb >= -0.1f;

        g.setColour (theme::background.darker (0.35f));
        g.fillRoundedRectangle (b, 3.0f);

        const float prop     = dbToProp (levelDb);
        const float holdProp = dbToProp (holdDb);

        juce::ColourGradient grad = horizontal
            ? juce::ColourGradient (theme::cyan, inner.getX(), 0.0f, theme::pink, inner.getRight(), 0.0f, false)
            : juce::ColourGradient (theme::cyan, 0.0f, inner.getBottom(), theme::pink, 0.0f, inner.getY(), false);
        grad.addColour (0.65, theme::violet);

        g.setGradientFill (grad);

        if (horizontal)
            g.fillRoundedRectangle (inner.withWidth (inner.getWidth() * prop), 2.0f);
        else
            g.fillRoundedRectangle (inner.withTop (inner.getBottom() - inner.getHeight() * prop), 2.0f);

        // Tacche a -12 e -6 dB
        g.setColour (theme::background.withAlpha (0.55f));
        for (const float tick : { -12.0f, -6.0f })
        {
            const float p = dbToProp (tick);

            if (horizontal)
                g.fillRect (inner.getX() + inner.getWidth() * p - 0.5f, inner.getY(), 1.0f, inner.getHeight());
            else
                g.fillRect (inner.getX(), inner.getBottom() - inner.getHeight() * p - 0.5f, inner.getWidth(), 1.0f);
        }

        // Peak hold
        g.setColour (clipping ? theme::pink.brighter (0.4f) : theme::textMain.withAlpha (0.9f));

        if (horizontal)
            g.fillRect (inner.getX() + inner.getWidth() * holdProp - 1.0f, inner.getY(), 2.0f, inner.getHeight());
        else
            g.fillRect (inner.getX(), inner.getBottom() - inner.getHeight() * holdProp - 1.0f, inner.getWidth(), 2.0f);

        if (clipping)
        {
            g.setColour (theme::pink);
            g.drawRoundedRectangle (b.reduced (0.5f), 3.0f, 1.2f);
        }
    }

private:
    float dbToProp (float db) const noexcept
    {
        return juce::jlimit (0.0f, 1.0f, (db - minDb) / (maxDb - minDb));
    }

    Orientation orientation;
    float minDb, maxDb;
    float levelDb, holdDb, holdTime = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelMeter)
};

//==============================================================================
class LabelledKnob : public juce::Component
{
public:
    LabelledKnob (juce::AudioProcessorValueTreeState& apvts,
                  const juce::String& paramID,
                  const juce::String& titleText,
                  juce::Colour accent)
    {
        title.setText (titleText.toUpperCase(), juce::dontSendNotification);
        title.setJustificationType (juce::Justification::centred);
        title.setFont (theme::font (11.0f, true));
        title.setColour (juce::Label::textColourId, theme::textDim);
        title.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (title);

        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 82, 18);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider.setMouseDragSensitivity (200);
        addAndMakeVisible (slider);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramID, slider);

        if (auto* param = apvts.getParameter (paramID))
        {
            installParamText (slider, param);
            slider.setDoubleClickReturnValue (true, (double) param->convertFrom0to1 (param->getDefaultValue()));
        }
    }

    juce::Slider& getSlider() noexcept { return slider; }

    void resized() override
    {
        auto r = getLocalBounds();
        title.setBounds (r.removeFromTop (15));
        slider.setBounds (r);
    }

private:
    juce::Label title;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LabelledKnob)
};

//==============================================================================
class LabelledChoice : public juce::Component
{
public:
    LabelledChoice (juce::AudioProcessorValueTreeState& apvts,
                    const juce::String& paramID,
                    const juce::String& titleText,
                    juce::Colour accent)
    {
        title.setText (titleText.toUpperCase(), juce::dontSendNotification);
        title.setJustificationType (juce::Justification::centredLeft);
        title.setFont (theme::font (11.0f, true));
        title.setColour (juce::Label::textColourId, theme::textDim);
        title.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (title);

        if (auto* choiceParam = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramID)))
            combo.addItemList (choiceParam->choices, 1);

        combo.setColour (juce::ComboBox::focusedOutlineColourId, accent);
        addAndMakeVisible (combo);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, paramID, combo);
    }

    juce::ComboBox& getCombo() noexcept { return combo; }

    void resized() override
    {
        auto r = getLocalBounds();
        title.setBounds (r.removeFromTop (15));
        combo.setBounds (r.removeFromTop (26));
    }

private:
    juce::Label title;
    juce::ComboBox combo;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LabelledChoice)
};

//==============================================================================
class LabelledToggle : public juce::Component
{
public:
    LabelledToggle (juce::AudioProcessorValueTreeState& apvts,
                    const juce::String& paramID,
                    const juce::String& text,
                    juce::Colour accent)
    {
        button.setButtonText (text);
        button.setColour (juce::ToggleButton::tickColourId, accent);
        addAndMakeVisible (button);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, paramID, button);
    }

    juce::ToggleButton& getButton() noexcept { return button; }

    void resized() override { button.setBounds (getLocalBounds()); }

private:
    juce::ToggleButton button;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LabelledToggle)
};

} // namespace uvo
