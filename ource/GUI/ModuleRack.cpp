#include "ModuleRack.h"

namespace uvo
{
//==============================================================================
//  ModuleTile
//==============================================================================
ModuleTile::ModuleTile (juce::AudioProcessorValueTreeState& apvts, int moduleIndex)
    : index (moduleIndex),
      accent (theme::moduleAccent (moduleIndex))
{
    // ---- Pulsante di accensione (acceso = modulo attivo = bypass OFF) --------------------
    powerButton.setComponentID ("power");
    powerButton.setColour (juce::TextButton::buttonOnColourId, accent);
    powerButton.setTooltip ("Modulo attivo / bypass");
    addAndMakeVisible (powerButton);

    // ---- Pulsante Solo -----------------------------------------------------------------------
    soloButton.setComponentID ("solo");
    soloButton.setColour (juce::TextButton::buttonOnColourId, accent);
    soloButton.setTooltip ("Solo: ascolta solo questo modulo");
    addAndMakeVisible (soloButton);

    if (auto* bypassParam = apvts.getParameter (moduleBypassId (moduleIndex)))
    {
        bypassAttachment = std::make_unique<juce::ParameterAttachment> (*bypassParam, [this] (float value)
        {
            bypassed = value >= 0.5f;
            powerButton.setToggleState (! bypassed, juce::dontSendNotification);
            repaint();
        });

        bypassAttachment->sendInitialUpdate();

        powerButton.onClick = [this]
        {
            bypassAttachment->setValueAsCompleteGesture (bypassed ? 0.0f : 1.0f);
        };
    }

    if (auto* soloParam = apvts.getParameter (moduleSoloId (moduleIndex)))
    {
        soloAttachment = std::make_unique<juce::ParameterAttachment> (*soloParam, [this] (float value)
        {
            soloed = value >= 0.5f;
            soloButton.setToggleState (soloed, juce::dontSendNotification);
            repaint();
        });

        soloAttachment->sendInitialUpdate();

        soloButton.onClick = [this]
        {
            soloAttachment->setValueAsCompleteGesture (soloed ? 0.0f : 1.0f);
        };
    }
}

void ModuleTile::setSelected (bool shouldBeSelected)
{
    if (selected != shouldBeSelected)
    {
        selected = shouldBeSelected;
        repaint();
    }
}

void ModuleTile::setMutedBySolo (bool shouldBeMuted)
{
    if (mutedBySolo != shouldBeMuted)
    {
        mutedBySolo = shouldBeMuted;
        repaint();
    }
}

void ModuleTile::mouseDown (const juce::MouseEvent&)
{
    if (onSelected != nullptr)
        onSelected (index);
}

void ModuleTile::resized()
{
    auto b = getLocalBounds().reduced (10, 8);

    b.removeFromTop (4);                       // spazio per la barretta d'accento
    nameArea = b.removeFromTop (24);

    auto bottom = b.removeFromBottom (26);
    soloButton.setBounds (bottom.removeFromRight (26));
    bottom.removeFromRight (6);
    powerButton.setBounds (bottom.removeFromRight (26));
    statusArea = bottom.withTrimmedRight (6);
}

void ModuleTile::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (4.0f);
    const bool dimmed = bypassed || mutedBySolo;
    const float alpha = dimmed ? 0.45f : 1.0f;

    // Sfondo
    juce::ColourGradient bg (selected ? theme::panelRaised : theme::panel, bounds.getX(), bounds.getY(),
                             theme::panel.darker (0.2f),                   bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (bounds, 8.0f);

    // Alone neon quando selezionata
    if (selected)
    {
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (accent.withAlpha (0.05f * (float) (4 - i)));
            g.drawRoundedRectangle (bounds.expanded ((float) i), 8.0f + (float) i, 1.5f);
        }
    }

    // Bordo
    g.setColour (selected ? accent : theme::stroke);
    g.drawRoundedRectangle (bounds, 8.0f, selected ? 1.6f : 1.0f);

    // Barretta d'accento in alto
    g.setColour (accent.withAlpha ((selected ? 1.0f : 0.55f) * alpha));
    g.fillRoundedRectangle (bounds.getX() + 12.0f, bounds.getY() + 5.0f, bounds.getWidth() - 24.0f, 3.0f, 1.5f);

    // Numero + nome
    auto name = nameArea;
    const auto number = name.removeFromLeft (22);

    g.setColour (theme::textDim.withMultipliedAlpha (alpha));
    g.setFont (theme::font (11.0f, true));
    g.drawText (juce::String (index + 1).paddedLeft ('0', 2), number, juce::Justification::centredLeft, false);

    g.setColour ((selected ? theme::textMain : theme::textMain.withAlpha (0.85f)).withMultipliedAlpha (alpha));
    g.setFont (theme::font (14.0f, true));
    g.drawText (kModuleNames[(size_t) index], name, juce::Justification::centredLeft, true);

    // Stato con LED
    juce::String status;
    juce::Colour statusColour;

    if (bypassed)         { status = "BYPASSED";     statusColour = theme::textDim; }
    else if (mutedBySolo) { status = "MUTED (SOLO)"; statusColour = theme::textDim; }
    else if (soloed)      { status = "SOLO";         statusColour = accent; }
    else                  { status = "ACTIVE";       statusColour = accent.withAlpha (0.85f); }

    auto led = statusArea;
    const auto ledArea = led.removeFromLeft (14).toFloat().withSizeKeepingCentre (6.0f, 6.0f);

    if (! dimmed)
    {
        g.setColour (statusColour.withAlpha (0.30f));
        g.fillEllipse (ledArea.expanded (3.0f));
    }

    g.setColour (statusColour);
    g.fillEllipse (ledArea);

    g.setFont (theme::font (10.5f, true));
    g.drawText (status, led, juce::Justification::centredLeft, true);
}

//==============================================================================
//  ModuleRack
//==============================================================================
ModuleRack::ModuleRack (juce::AudioProcessorValueTreeState& apvts)
{
    for (int i = 0; i < kNumModules; ++i)
    {
        auto tile = std::make_unique<ModuleTile> (apvts, i);

        tile->onSelected = [this] (int selectedIndex)
        {
            if (onModuleSelected != nullptr)
                onModuleSelected (selectedIndex);
        };

        addAndMakeVisible (*tile);
        tiles[(size_t) i] = std::move (tile);
    }
}

void ModuleRack::setSelected (int moduleIndex)
{
    for (int i = 0; i < kNumModules; ++i)
        tiles[(size_t) i]->setSelected (i == moduleIndex);
}

void ModuleRack::refreshAll()
{
    bool anySolo = false;

    for (auto& tile : tiles)
        anySolo = anySolo || tile->isSoloed();

    for (auto& tile : tiles)
        tile->setMutedBySolo (anySolo && ! tile->isSoloed());
}

void ModuleRack::resized()
{
    auto b = getLocalBounds();
    const int gap   = 4;
    const int tileW = (b.getWidth() - gap * (kNumModules - 1)) / kNumModules;

    for (int i = 0; i < kNumModules; ++i)
    {
        tiles[(size_t) i]->setBounds (i == kNumModules - 1 ? b : b.removeFromLeft (tileW));
        b.removeFromLeft (gap);
    }
}

} // namespace uvo
