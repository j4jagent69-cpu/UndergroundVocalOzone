#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <memory>

//==============================================================================
//  Parameters.h
//  Tutti gli ID dei parametri, le enum delle scelte e il layout APVTS.
//  Questo file e' la "fonte di verita'": DSP e GUI leggono gli ID da qui.
//==============================================================================
namespace uvo
{
//==============================================================================
inline constexpr int kParamVersion = 1;   // versione dei parametri (per compatibilita' preset futuri)
inline constexpr int kNumEqBands   = 5;

//==============================================================================
// Moduli, nell'ordine della barra in alto E dell'ordine di processing
enum class ModuleId : int
{
    DynamicEQ = 0,
    DeEsser,
    DualComp,
    Exciter,
    ImagerSpace,
    Maximizer,
    Count
};

inline constexpr int kNumModules = static_cast<int> (ModuleId::Count);

inline constexpr std::array<const char*, kNumModules> kModuleNames
{
    "DYNAMIC EQ", "DE-ESSER", "DUAL COMP", "EXCITER & AIR", "IMAGER & SPACE", "MAXIMIZER"
};

inline constexpr std::array<const char*, kNumModules> kModulePrefixes
{
    "eq", "des", "cmp", "exc", "img", "max"
};

inline juce::String moduleBypassId (int moduleIndex)
{
    return juce::String (kModulePrefixes[(size_t) moduleIndex]) + "_bypass";
}

inline juce::String moduleSoloId (int moduleIndex)
{
    return juce::String (kModulePrefixes[(size_t) moduleIndex]) + "_solo";
}

//==============================================================================
// Enum delle scelte (l'indice coincide con l'indice del parametro Choice)
enum class EqBandType  : int { Bell = 0, LowShelf, HighShelf, LowCut, HighCut };
enum class DeEssMode   : int { WideBand = 0, SplitBand };
enum class CompRouting : int { FetOnly = 0, OptoOnly, Series, Parallel };
enum class FetRatio    : int { R4 = 0, R8, R12, R20, All };
enum class OptoMode    : int { Compress = 0, Limit };
enum class ExciterType : int { Tape = 0, Tube };
enum class DelaySync   : int { Free = 0, Quarter, Eighth, EighthDotted, Sixteenth, EighthTriplet };

inline juce::StringArray eqTypeChoices()      { return { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut" }; }
inline juce::StringArray deEssModeChoices()   { return { "Wide-band", "Split-band" }; }
inline juce::StringArray compRoutingChoices() { return { "FET only", "Opto only", "FET > Opto", "Parallel" }; }
inline juce::StringArray fetRatioChoices()    { return { "4:1", "8:1", "12:1", "20:1", "All" }; }
inline juce::StringArray optoModeChoices()    { return { "Compress", "Limit" }; }
inline juce::StringArray exciterTypeChoices() { return { "Tape", "Tube" }; }
inline juce::StringArray delaySyncChoices()   { return { "Free", "1/4", "1/8", "1/8 dotted", "1/16", "1/8 triplet" }; }

//==============================================================================
// ID dei parametri
namespace pid
{
    inline constexpr const char* masterBypass = "master_bypass";
    inline constexpr const char* inGain       = "in_gain";
    inline constexpr const char* outGain      = "out_gain";

    // ---- Modulo 1: DYNAMIC EQ ------------------------------------------------
    // Parametri per banda: usare eqBandId (bandIndex0Based, pid::eq::bandXxx)
    //   Semantica dinamica: gain effettivo = gain + range * amount
    //   dove amount (0..1) cresce quando il livello della banda supera "thresh".
    //   range < 0  => comprime/taglia la banda quando sale (anti-risonanza)
    //   range > 0  => espande/alza la banda quando sale
    //   Per LowCut/HighCut gain e dinamica sono ignorati.
    namespace eq
    {
        inline constexpr const char* attack   = "eq_attack";    // ms, globale
        inline constexpr const char* release  = "eq_release";   // ms, globale
        inline constexpr const char* analyzer = "eq_analyzer";  // bool, mostra spettro

        inline constexpr const char* bandOn     = "on";
        inline constexpr const char* bandFreq   = "freq";
        inline constexpr const char* bandGain   = "gain";
        inline constexpr const char* bandQ      = "q";
        inline constexpr const char* bandType   = "type";
        inline constexpr const char* bandDyn    = "dyn";      // bool: dinamica attiva
        inline constexpr const char* bandThresh = "thresh";   // dB
        inline constexpr const char* bandRange  = "range";    // dB (con segno)
    }

    // ---- Modulo 2: DE-ESSER --------------------------------------------------
    namespace des
    {
        inline constexpr const char* threshold = "des_threshold"; // dB
        inline constexpr const char* freq      = "des_freq";      // Hz
        inline constexpr const char* q         = "des_q";
        inline constexpr const char* range     = "des_range";     // dB massimi di riduzione
        inline constexpr const char* mode      = "des_mode";      // DeEssMode
        inline constexpr const char* listen    = "des_listen";    // ascolta il sidechain
    }

    // ---- Modulo 3: DUAL COMP (1176 + LA-2A) ---------------------------------
    namespace cmp
    {
        inline constexpr const char* routing    = "cmp_routing";     // CompRouting
        inline constexpr const char* mix        = "cmp_mix";         // % dry/wet del modulo
        inline constexpr const char* blend      = "cmp_blend";       // % (0=FET, 100=Opto) solo in Parallel
        inline constexpr const char* fetInput   = "cmp_fetInput";    // dB
        inline constexpr const char* fetOutput  = "cmp_fetOutput";   // dB
        inline constexpr const char* fetAttack  = "cmp_fetAttack";   // microsecondi (20..800)
        inline constexpr const char* fetRelease = "cmp_fetRelease";  // ms (50..1100)
        inline constexpr const char* fetRatio   = "cmp_fetRatio";    // FetRatio
        inline constexpr const char* optoPeak   = "cmp_optoPeak";    // 0..100 (Peak Reduction)
        inline constexpr const char* optoGain   = "cmp_optoGain";    // dB makeup
        inline constexpr const char* optoMode   = "cmp_optoMode";    // OptoMode
    }

    // ---- Modulo 4: EXCITER & AIR --------------------------------------------
    namespace exc
    {
        inline constexpr const char* type    = "exc_type";     // ExciterType
        inline constexpr const char* drive   = "exc_drive";    // %
        inline constexpr const char* tone    = "exc_tone";     // -100..100
        inline constexpr const char* mix     = "exc_mix";      // %
        inline constexpr const char* airGain = "exc_airGain";  // dB
        inline constexpr const char* airFreq = "exc_airFreq";  // Hz
        inline constexpr const char* output  = "exc_output";   // dB
    }

    // ---- Modulo 5: IMAGER & SPACE -------------------------------------------
    namespace img
    {
        inline constexpr const char* width        = "img_width";         // % (0..200)
        inline constexpr const char* monoOn       = "img_monoOn";        // bass mono on/off
        inline constexpr const char* monoFreq     = "img_monoFreq";      // Hz
        inline constexpr const char* delayMix     = "img_delayMix";      // %
        inline constexpr const char* delaySync    = "img_delaySync";     // DelaySync
        inline constexpr const char* delayTime    = "img_delayTime";     // ms (se Free)
        inline constexpr const char* delayFb      = "img_delayFeedback"; // %
        inline constexpr const char* delayPing    = "img_delayPingPong"; // bool
        inline constexpr const char* delayDamp    = "img_delayDamp";     // Hz (lowpass nel feedback)
        inline constexpr const char* reverbMix    = "img_reverbMix";     // %
        inline constexpr const char* reverbSize   = "img_reverbSize";    // %
        inline constexpr const char* reverbDamp   = "img_reverbDamp";    // %
        inline constexpr const char* reverbPre    = "img_reverbPreDelay";// ms
    }

    // ---- Modulo 6: MAXIMIZER -------------------------------------------------
    namespace lim
    {
        inline constexpr const char* gain      = "max_gain";       // dB (spinta in ingresso)
        inline constexpr const char* ceiling   = "max_ceiling";    // dBFS
        inline constexpr const char* release   = "max_release";    // ms
        inline constexpr const char* character = "max_character"; // % soft-clip prima del limiter
        inline constexpr const char* truePeak  = "max_truePeak";   // bool
    }
}

// ID completo di un parametro di banda EQ (band: 0..4), es. "eq_b3_freq"
inline juce::String eqBandId (int band, const char* suffix)
{
    return "eq_b" + juce::String (band + 1) + "_" + suffix;
}

//==============================================================================
namespace detail
{
    inline juce::String freqToText (float v, int)
    {
        return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz"
                            : juce::String (juce::roundToInt (v)) + " Hz";
    }

    inline float textToFreq (const juce::String& text)
    {
        const auto s = text.trim().toLowerCase();
        float v = s.getFloatValue();
        if (s.contains ("k"))
            v *= 1000.0f;
        return v;
    }

    inline std::unique_ptr<juce::AudioParameterFloat> makeFloat (const juce::String& id,
                                                                 const juce::String& name,
                                                                 float lo, float hi, float def,
                                                                 const juce::String& unit,
                                                                 int decimals = 1,
                                                                 float centre = -1.0f,
                                                                 float step = 0.01f)
    {
        juce::NormalisableRange<float> range (lo, hi, step);
        if (centre > lo && centre < hi)
            range.setSkewForCentre (centre);

        auto attrs = juce::AudioParameterFloatAttributes()
                        .withLabel (unit)
                        .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); })
                        .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });

        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, kParamVersion },
                                                            name, range, def, attrs);
    }

    inline std::unique_ptr<juce::AudioParameterFloat> makeFreq (const juce::String& id,
                                                                const juce::String& name,
                                                                float lo, float hi, float def, float centre)
    {
        juce::NormalisableRange<float> range (lo, hi, 0.01f);
        range.setSkewForCentre (centre);

        auto attrs = juce::AudioParameterFloatAttributes()
                        .withStringFromValueFunction (&freqToText)
                        .withValueFromStringFunction (&textToFreq);

        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, kParamVersion },
                                                            name, range, def, attrs);
    }

    inline std::unique_ptr<juce::AudioParameterBool> makeBool (const juce::String& id,
                                                               const juce::String& name,
                                                               bool def)
    {
        return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, kParamVersion }, name, def);
    }

    inline std::unique_ptr<juce::AudioParameterChoice> makeChoice (const juce::String& id,
                                                                   const juce::String& name,
                                                                   const juce::StringArray& choices,
                                                                   int defIndex)
    {
        return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, kParamVersion },
                                                             name, choices, defIndex);
    }
}

//==============================================================================
inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace detail;
    using Group = juce::AudioProcessorParameterGroup;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // ---- Globali --------------------------------------------------------------
    layout.add (makeBool  (pid::masterBypass, "Bypass", false));
    layout.add (makeFloat (pid::inGain,  "Input Gain",  -24.0f, 24.0f, 0.0f, "dB"));
    layout.add (makeFloat (pid::outGain, "Output Gain", -24.0f, 12.0f, 0.0f, "dB"));

    // ---- Helper per i gruppi --------------------------------------------------
    auto makeGroup = [] (ModuleId m)
    {
        const auto i = (size_t) m;
        return std::make_unique<Group> (juce::String (kModulePrefixes[i]),
                                        juce::String ((int) i + 1) + " " + kModuleNames[i],
                                        "|");
    };

    auto addSwitches = [] (Group& g, ModuleId m)
    {
        const auto name = juce::String (kModuleNames[(size_t) m]);
        g.addChild (makeBool (moduleBypassId ((int) m), name + " Bypass", false));
        g.addChild (makeBool (moduleSoloId   ((int) m), name + " Solo",   false));
    };

    //==========================================================================
    // 1) DYNAMIC EQ
    //==========================================================================
    {
        auto g = makeGroup (ModuleId::DynamicEQ);
        addSwitches (*g, ModuleId::DynamicEQ);

        const float defFreq[kNumEqBands] = { 80.0f, 250.0f, 1200.0f, 4000.0f, 11000.0f };
        const float defQ[kNumEqBands]    = { 0.71f, 1.0f, 1.2f, 1.2f, 0.71f };
        const int   defType[kNumEqBands] = { (int) EqBandType::LowCut,
                                             (int) EqBandType::Bell,
                                             (int) EqBandType::Bell,
                                             (int) EqBandType::Bell,
                                             (int) EqBandType::HighShelf };

        for (int b = 0; b < kNumEqBands; ++b)
        {
            const auto n = "EQ B" + juce::String (b + 1) + " ";

            g->addChild (makeBool   (eqBandId (b, pid::eq::bandOn),     n + "On", true));
            g->addChild (makeChoice (eqBandId (b, pid::eq::bandType),   n + "Type", eqTypeChoices(), defType[b]));
            g->addChild (makeFreq   (eqBandId (b, pid::eq::bandFreq),   n + "Freq", 20.0f, 20000.0f, defFreq[b], 1000.0f));
            g->addChild (makeFloat  (eqBandId (b, pid::eq::bandGain),   n + "Gain", -18.0f, 18.0f, 0.0f, "dB", 1, -1.0f, 0.1f));
            g->addChild (makeFloat  (eqBandId (b, pid::eq::bandQ),      n + "Q", 0.1f, 18.0f, defQ[b], "", 2, 1.0f));
            g->addChild (makeBool   (eqBandId (b, pid::eq::bandDyn),    n + "Dynamic", false));
            g->addChild (makeFloat  (eqBandId (b, pid::eq::bandThresh), n + "Threshold", -60.0f, 0.0f, -24.0f, "dB", 1, -1.0f, 0.1f));
            g->addChild (makeFloat  (eqBandId (b, pid::eq::bandRange),  n + "Range", -24.0f, 24.0f, -6.0f, "dB", 1, -1.0f, 0.1f));
        }

        g->addChild (makeFloat (pid::eq::attack,  "EQ Dyn Attack",  0.5f, 200.0f, 15.0f,  "ms", 1, 20.0f));
        g->addChild (makeFloat (pid::eq::release, "EQ Dyn Release", 5.0f, 2000.0f, 150.0f, "ms", 0, 150.0f));
        g->addChild (makeBool  (pid::eq::analyzer, "EQ Analyzer", true));

        layout.add (std::move (g));
    }

    //==========================================================================
    // 2) DE-ESSER
    //==========================================================================
    {
        auto g = makeGroup (ModuleId::DeEsser);
        addSwitches (*g, ModuleId::DeEsser);

        g->addChild (makeFloat  (pid::des::threshold, "De-Ess Threshold", -60.0f, 0.0f, -28.0f, "dB", 1, -1.0f, 0.1f));
        g->addChild (makeFreq   (pid::des::freq,      "De-Ess Frequency", 3000.0f, 12000.0f, 6500.0f, 7000.0f));
        g->addChild (makeFloat  (pid::des::q,         "De-Ess Q", 0.5f, 4.0f, 1.4f, "", 2));
        g->addChild (makeFloat  (pid::des::range,     "De-Ess Range", 0.0f, 24.0f, 10.0f, "dB", 1, -1.0f, 0.1f));
        g->addChild (makeChoice (pid::des::mode,      "De-Ess Mode", deEssModeChoices(), (int) DeEssMode::SplitBand));
        g->addChild (makeBool   (pid::des::listen,    "De-Ess Listen", false));

        layout.add (std::move (g));
    }

    //==========================================================================
    // 3) DUAL COMP (1176 + LA-2A)
    //==========================================================================
    {
        auto g = makeGroup (ModuleId::DualComp);
        addSwitches (*g, ModuleId::DualComp);

        g->addChild (makeChoice (pid::cmp::routing,    "Comp Routing", compRoutingChoices(), (int) CompRouting::Series));
        g->addChild (makeFloat  (pid::cmp::mix,        "Comp Mix",   0.0f, 100.0f, 100.0f, "%", 0, -1.0f, 1.0f));
        g->addChild (makeFloat  (pid::cmp::blend,      "Comp Parallel Blend", 0.0f, 100.0f, 50.0f, "%", 0, -1.0f, 1.0f));

        g->addChild (makeFloat  (pid::cmp::fetInput,   "FET Input",   0.0f, 48.0f, 16.0f, "dB", 1, -1.0f, 0.1f));
        g->addChild (makeFloat  (pid::cmp::fetOutput,  "FET Output", -24.0f, 12.0f, 0.0f, "dB", 1, -1.0f, 0.1f));
        g->addChild (makeFloat  (pid::cmp::fetAttack,  "FET Attack",  20.0f, 800.0f, 150.0f, "us", 0, 150.0f));
        g->addChild (makeFloat  (pid::cmp::fetRelease, "FET Release", 50.0f, 1100.0f, 250.0f, "ms", 0, 250.0f));
        g->addChild (makeChoice (pid::cmp::fetRatio,   "FET Ratio", fetRatioChoices(), (int) FetRatio::R4));

        g->addChild (makeFloat  (pid::cmp::optoPeak,   "Opto Peak Reduction", 0.0f, 100.0f, 40.0f, "", 0, -1.0f, 1.0f));
        g->addChild (makeFloat  (pid::cmp::optoGain,   "Opto Gain", -12.0f, 24.0f, 0.0f, "dB", 1, -1.0f, 0.1f));
        g->addChild (makeChoice (pid::cmp::optoMode,   "Opto Mode", optoModeChoices(), (int) OptoMode::Compress));

        layout.add (std::move (g));
    }

    //==========================================================================
    // 4) EXCITER & AIR
    //==========================================================================
    {
        auto g = makeGroup (ModuleId::Exciter);
        addSwitches (*g, ModuleId::Exciter);

        g->addChild (makeChoice (pid::exc::type,    "Exciter Type", exciterTypeChoices(), (int) ExciterType::Tape));
        g->addChild (makeFloat  (pid::exc::drive,   "Exciter Drive", 0.0f, 100.0f, 25.0f, "%", 0, -1.0f, 1.0f));
        g->addChild (makeFloat  (pid::exc::tone,    "Exciter Tone", -100.0f, 100.0f, 0.0f, "", 0, -1.0f, 1.0f));
        g->addChild (makeFloat  (pid::exc::mix,     "Exciter Mix", 0.0f, 100.0f, 30.0f, "%", 0, -1.0f, 1.0f));
        g->addChild (makeFloat  (pid::exc::airGain, "Air Gain", 0.0f, 12.0f, 3.0f, "dB", 1, -1.0f, 0.1f));
        g->addChild (makeFreq   (pid::exc::airFreq, "Air Frequency", 8000.0f, 16000.0f, 10000.0f, 11500.0f));
        g->addChild (makeFloat  (pid::exc::output,  "Exciter Output", -12.0f, 12.0f, 0.0f, "dB", 1, -1.0f, 0.1f));

        layout.add (std::move (g));
    }

    //==========================================================================
    // 5) IMAGER & SPACE
    //==========================================================================
    {
        auto g = makeGroup (ModuleId::ImagerSpace);
        addSwitches (*g, ModuleId::ImagerSpace);

        g->addChild (makeFloat  (pid::img::width,    "Width", 0.0f, 200.0f, 100.0f, "%", 0, -1.0f, 1.0f));
        g->addChild (makeBool   (pid::img::monoOn,   "Bass Mono", true));
        g->addChild (makeFreq   (pid::img::monoFreq, "Bass Mono Freq", 20.0f, 500.0f, 120.0f, 120.0f));

        g->addChild (makeFloat  (pid::img::delayMix,  "Delay Mix", 0.0f, 100.0f, 10.0f, "%", 0, -1.0f, 1.0f));
        g->addChild (makeChoice (pid::img::delaySync, "Delay Sync", delaySyncChoices(), (int) DelaySync::Eighth));
        g->addChild (makeFloat  (pid::img::delayTime, "Delay Time", 1.0f, 1000.0f, 250.0f, "ms", 0, 250.0f));
        g->addChild (makeFloat  (pid::img::delayFb,   "Delay Feedback", 0.0f, 90.0f, 30.0f, "%", 0, -1.0f, 1.0f));
        g->addChild (makeBool   (pid::img::delayPing, "Delay Ping-Pong", true));
        g->addChild (makeFreq   (pid::img::delayDamp, "Delay Damping", 500.0f, 16000.0f, 5000.0f, 3500.0f));

        g->addChild (makeFloat  (pid::img::reverbMix,  "Reverb Mix", 0.0f, 100.0f, 10.0f, "%", 0, -1.0f, 1.0f));
        g->addChild (makeFloat  (pid::img::reverbSize, "Reverb Size", 0.0f, 100.0f, 35.0f, "%", 0, -1.0f, 1.0f));
        g->addChild (makeFloat  (pid::img::reverbDamp, "Reverb Damping", 0.0f, 100.0f, 50.0f, "%", 0, -1.0f, 1.0f));
        g->addChild (makeFloat  (pid::img::reverbPre,  "Reverb Pre-Delay", 0.0f, 100.0f, 15.0f, "ms", 0, -1.0f, 1.0f));

        layout.add (std::move (g));
    }

    //==========================================================================
    // 6) MAXIMIZER
    //==========================================================================
    {
        auto g = makeGroup (ModuleId::Maximizer);
        addSwitches (*g, ModuleId::Maximizer);

        g->addChild (makeFloat (pid::lim::gain,      "Maximizer Gain", 0.0f, 24.0f, 3.0f, "dB", 1, -1.0f, 0.1f));
        g->addChild (makeFloat (pid::lim::ceiling,   "Maximizer Ceiling", -12.0f, 0.0f, -0.3f, "dBFS", 1, -1.0f, 0.1f));
        g->addChild (makeFloat (pid::lim::release,   "Maximizer Release", 10.0f, 1000.0f, 80.0f, "ms", 0, 100.0f));
        g->addChild (makeFloat (pid::lim::character, "Maximizer Character", 0.0f, 100.0f, 25.0f, "%", 0, -1.0f, 1.0f));
        g->addChild (makeBool  (pid::lim::truePeak,  "Maximizer True Peak", true));

        layout.add (std::move (g));
    }

    return layout;
}

} // namespace uvo
