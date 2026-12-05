#include "PluginEditor.h"

namespace
{
    constexpr int kMinWidth  = 960;
    constexpr int kMinHeight = 600;
    constexpr int kMaxWidth  = 2400;
    constexpr int kMaxHeight = 1500;

    /** Punto unico in cui nascono le 6 schermate.
        Quando una schermata vera e' pronta (es. DynamicEQScreen), basta sostituire
        il PlaceholderScreen del relativo modulo con la nuova classe. */
    std::unique_ptr<uvo::ModuleScreen> createScreen (UndergroundVocalOzoneAudioProcessor& processor, int moduleIndex)
    {
        const auto id = static_cast<uvo::ModuleId> (moduleIndex);

        switch (id)
        {
            case uvo::ModuleId::DynamicEQ:   // TODO: DynamicEQScreen
            case uvo::ModuleId::DeEsser:     // TODO: DeEsserScreen
            case uvo::ModuleId::DualComp:    // TODO: DualCompScreen
            case uvo::ModuleId::Exciter:     // TODO: ExciterScreen
            case uvo::ModuleId::ImagerSpace: // TODO: ImagerSpaceScreen
            case uvo::ModuleId::Maximizer:   // TODO: MaximizerScreen
            default:
                return std::make_unique<uvo::PlaceholderScreen> (processor, id);
        }
    }
}

//==============================================================================
UndergroundVocalOzoneAudioProcessorEditor::UndergroundVocalOzoneAudioProcessorEditor (UndergroundVocalOzoneAudioProcessor& p)
    : AudioProcessorEditor (p),
      audioProcessor (p),
      rack (p.getAPVTS())
{
    setLookAndFeel (&lookAndFeel);

    // ---- Header: gain in/out con meter, bypass globale ----------------------------------
    setupGain (inControl,  "IN",  uvo::pid::inGain,  uvo::theme::cyan);
    setupGain (outControl, "OUT", uvo::pid::outGain, uvo::theme::violet);

    bypassButton.setClickingTogglesState (true);
    bypassButton.setColour (juce::TextButton::buttonOnColourId, uvo::theme::pink);
    bypassButton.setColour (juce::TextButton::textColourOnId,   uvo::theme::textMain);
    bypassButton.setTooltip ("Bypass globale del plugin");
    addAndMakeVisible (bypassButton);

    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.getAPVTS(), uvo::pid::masterBypass, bypassButton);

    // ---- Barra moduli + schermate centrali -----------------------------------------------------
    rack.onModuleSelected = [this] (int index) { selectModule (index); };
    addAndMakeVisible (rack);

    for (int i = 0; i < uvo::kNumModules; ++i)
    {
        screens[(size_t) i] = createScreen (audioProcessor, i);
        addChildComponent (*screens[(size_t) i]);
    }

    // ---- Dimensioni (ridimensionabile, la misura viene salvata nel progetto) ----------------------
    setResizable (true, true);
    setResizeLimits (kMinWidth, kMinHeight, kMaxWidth, kMaxHeight);

    const auto saved = audioProcessor.getSavedEditorSize();
    setSize (juce::jlimit (kMinWidth,  kMaxWidth,  saved.x),
             juce::jlimit (kMinHeight, kMaxHeight, saved.y));

    selectModule (audioProcessor.getSelectedModule());
    updateFooter();

    startTimerHz (30);
}

UndergroundVocalOzoneAudioProcessorEditor::~UndergroundVocalOzoneAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void UndergroundVocalOzoneAudioProcessorEditor::setupGain (GainControl& c, const juce::String& caption,
                                                           const char* paramID, juce::Colour accent)
{
    c.caption.setText (caption, juce::dontSendNotification);
    c.caption.setFont (uvo::theme::font (11.0f, true));
    c.caption.setColour (juce::Label::textColourId, uvo::theme::textDim);
    c.caption.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (c.caption);

    c.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    c.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 20);
    c.slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    c.slider.setMouseDragSensitivity (200);
    addAndMakeVisible (c.slider);

    auto& apvts = audioProcessor.getAPVTS();

    c.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramID, c.slider);
    uvo::installParamText (c.slider, apvts.getParameter (paramID));
    c.slider.setDoubleClickReturnValue (true, 0.0);   // 0 dB

    addAndMakeVisible (c.meter);
}

//==============================================================================
void UndergroundVocalOzoneAudioProcessorEditor::selectModule (int moduleIndex)
{
    selectedModule = juce::jlimit (0, uvo::kNumModules - 1, moduleIndex);

    for (int i = 0; i < uvo::kNumModules; ++i)
        screens[(size_t) i]->setVisible (i == selectedModule);

    rack.setSelected (selectedModule);
    audioProcessor.setSelectedModule (selectedModule);

    repaint();
}

void UndergroundVocalOzoneAudioProcessorEditor::updateFooter()
{
    const int    latency = audioProcessor.getLatencySamples();
    const double sr      = audioProcessor.getSampleRate();

    juce::String text;

    if (sr > 0.0)
        text = juce::String::formatted ("Latency %d smp (%.1f ms)   |   %.1f kHz",
                                        latency, 1000.0 * (double) latency / sr, sr / 1000.0);

    if (text != footerRight)
    {
        footerRight = text;
        repaint (footerArea);
    }
}

void UndergroundVocalOzoneAudioProcessorEditor::timerCallback()
{
    constexpr float dt = 1.0f / 30.0f;

    inControl.meter.pushPeak  (audioProcessor.consumeInputPeak(),  dt);
    outControl.meter.pushPeak (audioProcessor.consumeOutputPeak(), dt);

    rack.refreshAll();

    if (auto& screen = screens[(size_t) selectedModule]; screen != nullptr)
        screen->refresh();

    if (++footerTick >= 15)   // ~ ogni mezzo secondo
    {
        footerTick = 0;
        updateFooter();
    }
}

//==============================================================================
void UndergroundVocalOzoneAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace uvo::theme;

    const auto accent = moduleAccent (selectedModule);

    // Sfondo antracite con un bagliore del colore del modulo attivo
    g.fillAll (background);

    juce::ColourGradient glow (accent.withAlpha (0.09f), (float) getWidth() * 0.5f, 0.0f,
                               accent.withAlpha (0.0f),  (float) getWidth() * 0.5f, 360.0f, true);
    g.setGradientFill (glow);
    g.fillRect (0, 0, getWidth(), 360);

    // Header
    g.setColour (panel);
    g.fillRoundedRectangle (headerArea.toFloat(), 10.0f);
    g.setColour (stroke);
    g.drawRoundedRectangle (headerArea.toFloat().reduced (0.5f), 10.0f, 1.0f);

    auto titleArea = headerArea.reduced (18, 7);
    auto titleRow  = titleArea.removeFromTop (26);

    g.setGradientFill (juce::ColourGradient (cyan,   (float) titleRow.getX(),         0.0f,
                                             violet, (float) titleRow.getX() + 300.0f, 0.0f, false));
    g.setFont (font (21.0f, true));
    g.drawText ("UNDERGROUND VOCAL OZONE", titleRow.withWidth (420), juce::Justification::centredLeft, false);

    g.setColour (textDim);
    g.setFont (font (10.5f));
    g.drawText ("VOCAL CHAIN  /  UNDERGROUND TRAP MELODICO", titleArea.withWidth (420),
                juce::Justification::centredLeft, true);

    // Pannello centrale
    g.setColour (panel);
    g.fillRoundedRectangle (screenArea.toFloat(), 10.0f);
    g.setColour (stroke);
    g.drawRoundedRectangle (screenArea.toFloat().reduced (0.5f), 10.0f, 1.0f);

    g.setColour (accent.withAlpha (0.85f));
    g.fillRoundedRectangle ((float) screenArea.getX() + 14.0f, (float) screenArea.getY(),
                            (float) screenArea.getWidth() - 28.0f, 2.0f, 1.0f);

    // Footer
    g.setColour (textDim);
    g.setFont (font (11.0f));
    g.drawText ("UndergroundVocalOzone  v" + juce::String (JucePlugin_VersionString),
                footerArea, juce::Justification::centredLeft, false);
    g.drawText (footerRight, footerArea, juce::Justification::centredRight, false);
}

void UndergroundVocalOzoneAudioProcessorEditor::resized()
{
    auto r = getLocalBounds().reduced (14, 12);

    headerArea = r.removeFromTop (52);
    r.removeFromTop (10);

    auto rackArea = r.removeFromTop (80);
    r.removeFromTop (10);

    footerArea = r.removeFromBottom (20);
    r.removeFromBottom (6);

    screenArea = r;

    // ---- Header: [titolo ..........] [IN] [OUT] [BYPASS] ------------------------------------
    auto layoutGain = [] (GainControl& c, juce::Rectangle<int> area)
    {
        c.caption.setBounds (area.removeFromLeft (26));
        area.removeFromLeft (4);
        c.slider.setBounds (area.removeFromLeft (100));
        area.removeFromLeft (6);
        c.meter.setBounds (area.withSizeKeepingCentre (area.getWidth(), 12));
    };

    auto h = headerArea.reduced (14, 8);

    bypassButton.setBounds (h.removeFromRight (92).withSizeKeepingCentre (92, 28));
    h.removeFromRight (18);
    layoutGain (outControl, h.removeFromRight (216));
    h.removeFromRight (14);
    layoutGain (inControl, h.removeFromRight (216));

    // ---- Barra moduli e schermate -------------------------------------------------------------
    rack.setBounds (rackArea);

    for (auto& screen : screens)
        if (screen != nullptr)
            screen->setBounds (screenArea.reduced (1));

    audioProcessor.setSavedEditorSize (getWidth(), getHeight());
}
