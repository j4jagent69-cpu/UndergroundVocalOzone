#include "ModuleScreen.h"

namespace uvo
{
namespace
{
    const char* const kDescriptions[kNumModules] =
    {
        "Spettro in tempo reale con curva EQ, 5 punti trascinabili (Frequenza / Gain / Q) e soglia dinamica per banda.",
        "Grafico delle sibilanti 5-10 kHz con Threshold, Listen e Reduction meter.",
        "1176 + LA-2A in serie o in parallelo, con VU meter animato della Gain Reduction.",
        "Saturazione armonica Tape / Tube e Air shelf sopra i 10 kHz.",
        "Stereo widener, bass mono, delay (sync) e riverbero corto, con vettorscopio.",
        "Limiter finale con ceiling, character e misuratore di loudness."
    };

    juce::String db (float v, int decimals = 1)
    {
        return juce::String (v, decimals) + " dB";
    }

    juce::String lufs (float v)
    {
        return v <= -119.0f ? juce::String ("--") : juce::String (v, 1) + " LUFS";
    }
}

//==============================================================================
void PlaceholderScreen::paint (juce::Graphics& g)
{
    const auto accent = getAccent();
    auto area = getLocalBounds().reduced (30, 26);

    // Titolo
    g.setColour (accent);
    g.setFont (theme::font (30.0f, true));
    g.drawText (kModuleNames[(size_t) moduleId], area.removeFromTop (38), juce::Justification::centredLeft, false);

    g.setColour (accent.withAlpha (0.8f));
    g.fillRoundedRectangle ((float) area.getX(), (float) area.getY() + 2.0f, 64.0f, 3.0f, 1.5f);
    area.removeFromTop (16);

    // Descrizione
    g.setColour (theme::textDim);
    g.setFont (theme::font (14.0f));
    g.drawFittedText (kDescriptions[(size_t) moduleId], area.removeFromTop (44), juce::Justification::topLeft, 3);

    area.removeFromTop (14);

    // Stato
    g.setColour (theme::textMain.withAlpha (0.55f));
    g.setFont (theme::font (11.0f, true));
    g.drawText ("SCHERMATA IN ARRIVO  -  VALORI DSP IN TEMPO REALE", area.removeFromTop (18),
                juce::Justification::centredLeft, false);
    area.removeFromTop (6);

    auto box = area.removeFromTop (juce::jmin (area.getHeight(), 190));

    g.setColour (theme::background.withAlpha (0.55f));
    g.fillRoundedRectangle (box.toFloat(), 8.0f);
    g.setColour (theme::stroke);
    g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 8.0f, 1.0f);

    g.setColour (accent.withAlpha (0.95f));
    g.setFont (theme::monoFont (13.0f));
    g.drawFittedText (liveText, box.reduced (16, 12), juce::Justification::topLeft, 12);
}

//==============================================================================
void PlaceholderScreen::refresh()
{
    juce::String t;

    switch (moduleId)
    {
        case ModuleId::DynamicEQ:
        {
            auto& eq = audioProcessor.getDynamicEQ();

            for (int b = 0; b < kNumEqBands; ++b)
                t << "Banda " << (b + 1)
                  << "   dinamica " << db (eq.getBandDynamicGainDb (b)).paddedLeft (' ', 9)
                  << "   livello " << db (eq.getBandLevelDb (b), 0).paddedLeft (' ', 8) << "\n";
            break;
        }

        case ModuleId::DeEsser:
        {
            auto& d = audioProcessor.getDeEsser();

            t << "Riduzione        " << db (d.getReductionDb()) << "\n"
              << "Livello banda    " << db (d.getBandLevelDb(), 0) << "\n";
            break;
        }

        case ModuleId::DualComp:
        {
            auto& c = audioProcessor.getDualComp();

            t << "FET  gain reduction    " << db (c.getFetGainReductionDb()) << "\n"
              << "Opto gain reduction    " << db (c.getOptoGainReductionDb()) << "\n";
            break;
        }

        case ModuleId::Exciter:
        {
            auto& e = audioProcessor.getExciter();

            t << "Air shelf @ 12 kHz     " << db ((float) e.getAirResponseDb (12000.0)) << "\n"
              << "Air shelf @ 16 kHz     " << db ((float) e.getAirResponseDb (16000.0)) << "\n"
              << "Latenza oversampler    " << e.getLatencySamples() << " campioni\n";
            break;
        }

        case ModuleId::ImagerSpace:
        {
            auto& im = audioProcessor.getImagerSpace();

            t << "Correlazione stereo    " << juce::String (im.getStereoCorrelation(), 2) << "\n"
              << "Tempo di delay         " << juce::String (im.getDelayTimeMs(), 0) << " ms\n";
            break;
        }

        case ModuleId::Maximizer:
        {
            auto& m = audioProcessor.getMaximizer();

            t << "Gain reduction         " << db (m.getGainReductionDb()) << "\n"
              << "Picco uscita           " << db (m.getOutputPeakDb(), 1) << "\n"
              << "Momentary              " << lufs (m.getMomentaryLufs()) << "\n"
              << "Short-term             " << lufs (m.getShortTermLufs()) << "\n"
              << "Integrated             " << lufs (m.getIntegratedLufs()) << "\n";
            break;
        }

        case ModuleId::Count:
            break;
    }

    if (t != liveText)
    {
        liveText = t;
        repaint();
    }
}

} // namespace uvo
