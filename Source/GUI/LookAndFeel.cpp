#include "LookAndFeel.h"

namespace uvo
{
//==============================================================================
LookAndFeel::LookAndFeel()
{
    using namespace theme;

    const auto clear = juce::Colours::transparentBlack;

    setColour (juce::ResizableWindow::backgroundColourId, background);

    // Label
    setColour (juce::Label::textColourId,       textMain);
    setColour (juce::Label::backgroundColourId, clear);
    setColour (juce::Label::outlineColourId,    clear);

    // Slider
    setColour (juce::Slider::rotarySliderFillColourId,    cyan);
    setColour (juce::Slider::rotarySliderOutlineColourId, stroke);
    setColour (juce::Slider::thumbColourId,               textMain);
    setColour (juce::Slider::trackColourId,               cyan);
    setColour (juce::Slider::backgroundColourId,          stroke);
    setColour (juce::Slider::textBoxTextColourId,         textMain);
    setColour (juce::Slider::textBoxBackgroundColourId,   clear);
    setColour (juce::Slider::textBoxOutlineColourId,      clear);
    setColour (juce::Slider::textBoxHighlightColourId,    cyan.withAlpha (0.35f));

    // Editing del testo nelle caselle dei valori
    setColour (juce::TextEditor::backgroundColourId,      panelRaised);
    setColour (juce::TextEditor::textColourId,            textMain);
    setColour (juce::TextEditor::highlightColourId,       cyan.withAlpha (0.35f));
    setColour (juce::TextEditor::highlightedTextColourId, textMain);
    setColour (juce::TextEditor::outlineColourId,         stroke);
    setColour (juce::TextEditor::focusedOutlineColourId,  cyan);
    setColour (juce::CaretComponent::caretColourId,       cyan);

    // Bottoni
    setColour (juce::TextButton::buttonColourId,   panelRaised);
    setColour (juce::TextButton::buttonOnColourId, cyan);
    setColour (juce::TextButton::textColourOffId,  textDim);
    setColour (juce::TextButton::textColourOnId,   textMain);

    setColour (juce::ToggleButton::textColourId,         textMain);
    setColour (juce::ToggleButton::tickColourId,         cyan);
    setColour (juce::ToggleButton::tickDisabledColourId, textDim);

    // ComboBox e menu a tendina
    setColour (juce::ComboBox::backgroundColourId,     panelRaised);
    setColour (juce::ComboBox::outlineColourId,        stroke);
    setColour (juce::ComboBox::focusedOutlineColourId, cyan);
    setColour (juce::ComboBox::textColourId,           textMain);
    setColour (juce::ComboBox::arrowColourId,          textDim);

    setColour (juce::PopupMenu::backgroundColourId,            panelRaised);
    setColour (juce::PopupMenu::textColourId,                  textMain);
    setColour (juce::PopupMenu::headerTextColourId,            textDim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, cyan.withAlpha (0.25f));
    setColour (juce::PopupMenu::highlightedTextColourId,       textMain);

    // Tooltip
    setColour (juce::TooltipWindow::backgroundColourId, panelRaised);
    setColour (juce::TooltipWindow::textColourId,       textMain);
    setColour (juce::TooltipWindow::outlineColourId,    stroke);
}

//==============================================================================
void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                    float pos, float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds   = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (2.0f);
    const float radius  = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre   = bounds.getCentre();

    const float thickness = juce::jmax (2.5f, radius * 0.14f);
    const float arcRadius = radius - thickness * 0.5f;

    const auto accent  = slider.findColour (juce::Slider::rotarySliderFillColourId);
    const bool enabled = slider.isEnabled();
    const bool hot     = slider.isMouseOverOrDragging();
    const float angle  = startAngle + pos * (endAngle - startAngle);

    const juce::PathStrokeType roundStroke (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // Traccia di fondo
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (theme::stroke);
    g.strokePath (track, roundStroke);

    // Arco del valore (dallo zero se il range e' bipolare)
    if (enabled)
    {
        float fromAngle = startAngle;

        if (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0)
            fromAngle = startAngle + (float) slider.valueToProportionOfLength (0.0) * (endAngle - startAngle);

        const float a0 = juce::jmin (fromAngle, angle);
        const float a1 = juce::jmax (fromAngle, angle);

        if (a1 - a0 > 0.002f)
        {
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, a0, a1, true);

            // alone neon
            g.setColour (accent.withAlpha (hot ? 0.34f : 0.22f));
            g.strokePath (value, juce::PathStrokeType (thickness * 2.2f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
            g.setColour (hot ? accent.brighter (0.25f) : accent);
            g.strokePath (value, roundStroke);
        }
    }

    // Corpo della manopola
    const float bodyR = radius * 0.64f;

    juce::ColourGradient body (theme::panelRaised.brighter (0.18f), centre.x, centre.y - bodyR,
                               theme::panel.darker (0.25f),         centre.x, centre.y + bodyR, false);
    g.setGradientFill (body);
    g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);

    g.setColour (theme::stroke.brighter (hot ? 0.5f : 0.15f));
    g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.0f);

    // Indicatore
    juce::Path pointer;
    pointer.addRoundedRectangle (-1.6f, -bodyR * 0.88f, 3.2f, bodyR * 0.46f, 1.6f);

    g.setColour (enabled ? accent : theme::textDim);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
}

//==============================================================================
void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                    float sliderPos, float minSliderPos, float maxSliderPos,
                                    juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal && style != juce::Slider::LinearVertical)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
        return;
    }

    const bool horizontal = (style == juce::Slider::LinearHorizontal);
    const auto accent     = slider.findColour (juce::Slider::trackColourId);
    const float thickness = 4.0f;

    const juce::Rectangle<float> track = horizontal
        ? juce::Rectangle<float> ((float) x, (float) y + (float) height * 0.5f - thickness * 0.5f, (float) width, thickness)
        : juce::Rectangle<float> ((float) x + (float) width * 0.5f - thickness * 0.5f, (float) y, thickness, (float) height);

    g.setColour (theme::stroke);
    g.fillRoundedRectangle (track, thickness * 0.5f);

    const auto fill = horizontal ? track.withRight (sliderPos) : track.withTop (sliderPos);

    g.setColour (accent.withAlpha (0.25f));
    g.fillRoundedRectangle (fill.expanded (horizontal ? 0.0f : 2.0f, horizontal ? 2.0f : 0.0f), thickness);
    g.setColour (accent);
    g.fillRoundedRectangle (fill, thickness * 0.5f);

    const float thumbR = 7.0f;
    const auto thumbC  = horizontal ? juce::Point<float> (sliderPos, track.getCentreY())
                                    : juce::Point<float> (track.getCentreX(), sliderPos);

    g.setColour (theme::background);
    g.fillEllipse (thumbC.x - thumbR - 1.5f, thumbC.y - thumbR - 1.5f, (thumbR + 1.5f) * 2.0f, (thumbR + 1.5f) * 2.0f);
    g.setColour (slider.isMouseOverOrDragging() ? accent.brighter (0.3f) : accent);
    g.fillEllipse (thumbC.x - thumbR, thumbC.y - thumbR, thumbR * 2.0f, thumbR * 2.0f);
}

//==============================================================================
void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                        bool highlighted, bool down)
{
    const auto id     = button.getComponentID();
    const bool on     = button.getToggleState();
    const auto accent = button.findColour (juce::TextButton::buttonOnColourId);
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);

    // ---- Pulsante di accensione del modulo -------------------------------------------------
    if (id == "power")
    {
        const auto c = bounds.getCentre();
        const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 1.0f;

        g.setColour (on ? accent.withAlpha (0.18f) : theme::panelRaised);
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);

        g.setColour (on ? accent : theme::stroke.brighter (0.25f));
        g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.2f);

        const float ir = r * 0.5f;
        juce::Path icon;
        icon.addCentredArc (c.x, c.y, ir, ir, 0.0f, 0.65f, juce::MathConstants<float>::twoPi - 0.65f, true);
        icon.startNewSubPath (c.x, c.y - ir * 1.2f);
        icon.lineTo (c.x, c.y - ir * 0.1f);

        if (on)
        {
            g.setColour (accent.withAlpha (0.30f));
            g.strokePath (icon, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        g.setColour (on ? accent : theme::textDim);
        g.strokePath (icon, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (highlighted || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.14f : 0.07f));
            g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        }
        return;
    }

    // ---- Pulsante Solo -------------------------------------------------------------------------
    if (id == "solo")
    {
        g.setColour (on ? accent : theme::panelRaised);
        g.fillRoundedRectangle (bounds, 6.0f);

        g.setColour (on ? accent.brighter (0.3f) : theme::stroke.brighter (0.25f));
        g.drawRoundedRectangle (bounds, 6.0f, 1.2f);

        g.setColour (on ? theme::background : theme::textDim);
        g.setFont (theme::font (juce::jmin (13.0f, bounds.getHeight() * 0.6f), true));
        g.drawText ("S", bounds.toNearestInt(), juce::Justification::centred, false);

        if (highlighted || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.14f : 0.07f));
            g.fillRoundedRectangle (bounds, 6.0f);
        }
        return;
    }

    // ---- Bottone generico -------------------------------------------------------------------------
    g.setColour (on ? accent.withAlpha (0.20f) : theme::panelRaised);
    g.fillRoundedRectangle (bounds, 6.0f);

    g.setColour (on ? accent : theme::stroke);
    g.drawRoundedRectangle (bounds, 6.0f, on ? 1.4f : 1.0f);

    if (highlighted || down)
    {
        g.setColour (juce::Colours::white.withAlpha (down ? 0.12f : 0.06f));
        g.fillRoundedRectangle (bounds, 6.0f);
    }
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    const auto id = button.getComponentID();

    if (id == "power" || id == "solo")
        return;   // gia' disegnati in drawButtonBackground

    g.setFont (getTextButtonFont (button, button.getHeight()));

    const auto colour = button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                                   : juce::TextButton::textColourOffId);
    g.setColour (colour.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    g.drawText (button.getButtonText(), button.getLocalBounds().reduced (4, 2), juce::Justification::centred, true);
}

//==============================================================================
void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const bool on     = button.getToggleState();
    const auto accent = button.findColour (juce::ToggleButton::tickColourId);

    const float h = juce::jmin (18.0f, bounds.getHeight() - 2.0f);
    const float w = h * 1.8f;
    const juce::Rectangle<float> sw (bounds.getX() + 1.0f, bounds.getCentreY() - h * 0.5f, w, h);

    g.setColour (on ? accent.withAlpha (0.28f) : theme::panelRaised);
    g.fillRoundedRectangle (sw, h * 0.5f);

    g.setColour (on ? accent : theme::stroke.brighter (highlighted ? 0.4f : 0.15f));
    g.drawRoundedRectangle (sw, h * 0.5f, 1.2f);

    const float thumbD = h - 6.0f;
    const float thumbX = on ? sw.getRight() - 3.0f - thumbD : sw.getX() + 3.0f;

    if (on)
    {
        g.setColour (accent.withAlpha (0.35f));
        g.fillEllipse (thumbX - 2.0f, sw.getCentreY() - thumbD * 0.5f - 2.0f, thumbD + 4.0f, thumbD + 4.0f);
    }

    g.setColour (on ? accent : theme::textDim);
    g.fillEllipse (thumbX, sw.getCentreY() - thumbD * 0.5f, thumbD, thumbD);

    g.setColour (button.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    g.setFont (theme::font (12.5f));
    g.drawText (button.getButtonText(),
                bounds.withTrimmedLeft (w + 8.0f).toNearestInt(),
                juce::Justification::centredLeft, true);
}

//==============================================================================
void LookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                                int, int, int, int, juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);

    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (bounds, 6.0f);

    const bool focused = box.hasKeyboardFocus (true) || isButtonDown;
    g.setColour (focused ? box.findColour (juce::ComboBox::focusedOutlineColourId)
                         : box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (bounds, 6.0f, 1.2f);

    const float ax = (float) width - 14.0f;
    const float ay = (float) height * 0.5f;

    juce::Path arrow;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);

    g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 1.0f : 0.4f));
    g.fillPath (arrow);
}

//==============================================================================
juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return theme::font (13.0f);
}

juce::Font LookAndFeel::getPopupMenuFont()
{
    return theme::font (14.0f);
}

juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int)
{
    return theme::font (12.5f, true);
}

juce::Label* LookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    label->setFont (theme::font (12.0f));
    return label;
}

} // namespace uvo
