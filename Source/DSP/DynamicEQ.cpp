#include "DynamicEQ.h"

#include <cmath>
#include <complex>

namespace uvo
{
namespace
{
    constexpr float kKneeDb   = 6.0f;    // morbidezza attorno alla soglia
    constexpr float kDynSlope = 0.75f;   // ~ rapporto 4:1 sopra la soglia

    enum class Shape { Peak, LowShelf, HighShelf, LowPass, HighPass, BandPass };

    // Formule RBJ "Audio EQ Cookbook", coefficienti normalizzati (a0 = 1)
    DynamicEQ::Coeffs design (Shape shape, double f, double gainDb, double q, double sr) noexcept
    {
        const double w0    = juce::MathConstants<double>::twoPi * f / sr;
        const double cosw  = std::cos (w0);
        const double sinw  = std::sin (w0);
        const double alpha = sinw / (2.0 * q);
        const double A     = std::pow (10.0, gainDb / 40.0);
        const double sqrtA = std::sqrt (A);

        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;

        switch (shape)
        {
            case Shape::Peak:
                b0 = 1.0 + alpha * A;   b1 = -2.0 * cosw;   b2 = 1.0 - alpha * A;
                a0 = 1.0 + alpha / A;   a1 = -2.0 * cosw;   a2 = 1.0 - alpha / A;
                break;

            case Shape::LowShelf:
                b0 =        A * ((A + 1.0) - (A - 1.0) * cosw + 2.0 * sqrtA * alpha);
                b1 =  2.0 * A * ((A - 1.0) - (A + 1.0) * cosw);
                b2 =        A * ((A + 1.0) - (A - 1.0) * cosw - 2.0 * sqrtA * alpha);
                a0 =             (A + 1.0) + (A - 1.0) * cosw + 2.0 * sqrtA * alpha;
                a1 = -2.0 *     ((A - 1.0) + (A + 1.0) * cosw);
                a2 =             (A + 1.0) + (A - 1.0) * cosw - 2.0 * sqrtA * alpha;
                break;

            case Shape::HighShelf:
                b0 =        A * ((A + 1.0) + (A - 1.0) * cosw + 2.0 * sqrtA * alpha);
                b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosw);
                b2 =        A * ((A + 1.0) + (A - 1.0) * cosw - 2.0 * sqrtA * alpha);
                a0 =             (A + 1.0) - (A - 1.0) * cosw + 2.0 * sqrtA * alpha;
                a1 =  2.0 *     ((A - 1.0) - (A + 1.0) * cosw);
                a2 =             (A + 1.0) - (A - 1.0) * cosw - 2.0 * sqrtA * alpha;
                break;

            case Shape::LowPass:
                b0 = (1.0 - cosw) * 0.5;   b1 = 1.0 - cosw;    b2 = (1.0 - cosw) * 0.5;
                a0 = 1.0 + alpha;          a1 = -2.0 * cosw;   a2 = 1.0 - alpha;
                break;

            case Shape::HighPass:
                b0 = (1.0 + cosw) * 0.5;   b1 = -(1.0 + cosw); b2 = (1.0 + cosw) * 0.5;
                a0 = 1.0 + alpha;          a1 = -2.0 * cosw;   a2 = 1.0 - alpha;
                break;

            case Shape::BandPass:   // picco a 0 dB
                b0 = alpha;                b1 = 0.0;           b2 = -alpha;
                a0 = 1.0 + alpha;          a1 = -2.0 * cosw;   a2 = 1.0 - alpha;
                break;
        }

        DynamicEQ::Coeffs c;
        c.b0 = b0 / a0;
        c.b1 = b1 / a0;
        c.b2 = b2 / a0;
        c.a1 = a1 / a0;
        c.a2 = a2 / a0;
        return c;
    }

    // Detector: seleziona la porzione di spettro che "comanda" la dinamica della banda
    DynamicEQ::Coeffs makeDetectorCoeffs (EqBandType type, double freq, double q, double sr) noexcept
    {
        const double f  = juce::jlimit (10.0, 0.45 * sr, freq);
        const double qq = juce::jlimit (0.5, 8.0, q);

        switch (type)
        {
            case EqBandType::LowShelf:  return design (Shape::LowPass,  f, 0.0, 0.707, sr);
            case EqBandType::HighShelf: return design (Shape::HighPass, f, 0.0, 0.707, sr);
            default:                    return design (Shape::BandPass, f, 0.0, qq,    sr);
        }
    }

    inline float softKnee (float over, float knee) noexcept
    {
        if (over <= -0.5f * knee) return 0.0f;
        if (over >=  0.5f * knee) return over;

        const float t = over + 0.5f * knee;
        return t * t / (2.0f * knee);
    }

    inline bool isCutType (EqBandType t) noexcept
    {
        return t == EqBandType::LowCut || t == EqBandType::HighCut;
    }
}

//==============================================================================
DynamicEQ::DynamicEQ (juce::AudioProcessorValueTreeState& apvts)
{
    for (int b = 0; b < kNumEqBands; ++b)
    {
        auto& p = params[(size_t) b];

        p.on     = apvts.getRawParameterValue (eqBandId (b, pid::eq::bandOn));
        p.freq   = apvts.getRawParameterValue (eqBandId (b, pid::eq::bandFreq));
        p.gain   = apvts.getRawParameterValue (eqBandId (b, pid::eq::bandGain));
        p.q      = apvts.getRawParameterValue (eqBandId (b, pid::eq::bandQ));
        p.type   = apvts.getRawParameterValue (eqBandId (b, pid::eq::bandType));
        p.dyn    = apvts.getRawParameterValue (eqBandId (b, pid::eq::bandDyn));
        p.thresh = apvts.getRawParameterValue (eqBandId (b, pid::eq::bandThresh));
        p.range  = apvts.getRawParameterValue (eqBandId (b, pid::eq::bandRange));

        jassert (p.on && p.freq && p.gain && p.q && p.type && p.dyn && p.thresh && p.range);

        dynGainDbAtomic[(size_t) b].store (0.0f);
        levelDbAtomic[(size_t) b].store (-120.0f);
    }

    attackParam  = apvts.getRawParameterValue (pid::eq::attack);
    releaseParam = apvts.getRawParameterValue (pid::eq::release);

    jassert (attackParam && releaseParam);
}

EqBandType DynamicEQ::readType (const std::atomic<float>* p) noexcept
{
    return static_cast<EqBandType> (juce::jlimit (0, 4, juce::roundToInt (p->load())));
}

//==============================================================================
void DynamicEQ::prepare (const juce::dsp::ProcessSpec& spec)
{
    sampleRate.store (spec.sampleRate);

    for (auto& band : bands)
    {
        band.freqSm.reset (spec.sampleRate, 0.020);
        band.qSm.reset    (spec.sampleRate, 0.020);
        band.gainSm.reset (spec.sampleRate, 0.020);
        band.mixSm.reset  (spec.sampleRate, 0.020);
    }

    reset();
}

void DynamicEQ::reset()
{
    for (int b = 0; b < kNumEqBands; ++b)
    {
        auto& band = bands[(size_t) b];
        auto& p    = params[(size_t) b];

        band.resetDsp();
        band.wasOff = true;

        band.freqSm.setCurrentAndTargetValue (p.freq->load());
        band.qSm.setCurrentAndTargetValue    (p.q->load());
        band.gainSm.setCurrentAndTargetValue (p.gain->load());
        band.mixSm.setCurrentAndTargetValue  (p.on->load() >= 0.5f ? 1.0f : 0.0f);

        dynGainDbAtomic[(size_t) b].store (0.0f);
        levelDbAtomic[(size_t) b].store (-120.0f);
    }
}

//==============================================================================
void DynamicEQ::process (juce::AudioBuffer<float>& buffer)
{
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());

    if (numChannels <= 0 || numSamples <= 0)
        return;

    float* left  = buffer.getWritePointer (0);
    float* right = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

    const double sr = sampleRate.load (std::memory_order_relaxed);

    const double attackMs  = juce::jmax (0.1, (double) attackParam->load());
    const double releaseMs = juce::jmax (1.0, (double) releaseParam->load());
    const double attackCoef  = std::exp (-1.0 / (sr * 0.001 * attackMs));
    const double releaseCoef = std::exp (-1.0 / (sr * 0.001 * releaseMs));

    float mono[kSubBlock];

    for (int start = 0; start < numSamples; start += kSubBlock)
    {
        const int n = juce::jmin (kSubBlock, numSamples - start);

        // Sidechain mono PRE-EQ (uguale per tutte le bande)
        for (int i = 0; i < n; ++i)
            mono[i] = right != nullptr ? 0.5f * (left[start + i] + right[start + i])
                                       : left[start + i];

        for (int b = 0; b < kNumEqBands; ++b)
            processBand (b, left + start, right != nullptr ? right + start : nullptr,
                         mono, n, attackCoef, releaseCoef, sr);
    }
}

void DynamicEQ::processBand (int b, float* l, float* r, const float* mono,
                             int n, double attackCoef, double releaseCoef, double sr)
{
    auto& bp = params[(size_t) b];
    auto& st = bands[(size_t) b];

    const bool on    = bp.on->load() >= 0.5f;
    const auto type  = readType (bp.type);
    const bool isCut = isCutType (type);
    const bool dynOn = ! isCut && bp.dyn->load() >= 0.5f;

    // ---- Parametri interpolati -------------------------------------------------
    st.freqSm.setTargetValue (juce::jmax (1.0f, bp.freq->load()));
    st.qSm.setTargetValue    (juce::jmax (0.05f, bp.q->load()));
    st.gainSm.setTargetValue (bp.gain->load());
    st.mixSm.setTargetValue  (on ? 1.0f : 0.0f);

    const float freq = st.freqSm.skip (n);
    const float q    = st.qSm.skip (n);
    const float gain = st.gainSm.skip (n);
    const float mix  = st.mixSm.skip (n);

    // ---- Banda completamente spenta: zero CPU -----------------------------------
    if (! on && mix <= 0.0f)
    {
        st.wasOff = true;
        dynGainDbAtomic[(size_t) b].store (0.0f, std::memory_order_relaxed);
        levelDbAtomic[(size_t) b].store (-120.0f, std::memory_order_relaxed);
        return;
    }

    if (st.wasOff)
    {
        st.resetDsp();
        st.wasOff = false;
    }

    const bool shapeChanged = ! st.valid || freq != st.lastFreq || q != st.lastQ || type != st.lastType;

    // ---- Detector dinamico ---------------------------------------------------------
    float dynTarget = 0.0f;
    float levelDb   = -120.0f;

    if (dynOn)
    {
        if (shapeChanged || ! st.detValid)
        {
            st.detCoeffs = makeDetectorCoeffs (type, freq, q, sr);
            st.detValid  = true;
        }

        double env = st.env;

        for (int i = 0; i < n; ++i)
        {
            const double a = std::abs (st.det.process ((double) mono[i], st.detCoeffs));
            const double c = a > env ? attackCoef : releaseCoef;
            env = c * env + (1.0 - c) * a;
        }

        st.env  = env;
        levelDb = juce::Decibels::gainToDecibels ((float) env, -120.0f);

        const float over  = softKnee (levelDb - bp.thresh->load(), kKneeDb);
        const float range = bp.range->load();
        const float mag   = juce::jmin (std::abs (range), over * kDynSlope);

        dynTarget = range < 0.0f ? -mag : mag;
    }
    else
    {
        st.det.reset();
        st.env      = 0.0;
        st.detValid = false;
    }

    // Smoothing breve (~3 ms) del gain dinamico (anche per tornare a 0 quando si spegne la dinamica)
    const float dynCoef = 1.0f - std::exp (-(float) n / (float) (sr * 0.003));
    st.dynGainDb += (dynTarget - st.dynGainDb) * dynCoef;

    // ---- Coefficienti del filtro --------------------------------------------------
    const float effGain = isCut ? 0.0f : juce::jlimit (-36.0f, 36.0f, gain + st.dynGainDb);

    if (shapeChanged || effGain != st.lastGain)
        st.coeffs = makeBandCoeffs (type, freq, effGain, q, sr);

    st.valid    = true;
    st.lastFreq = freq;
    st.lastGain = effGain;
    st.lastQ    = q;
    st.lastType = type;

    // ---- Filtraggio (con crossfade on/off della banda) ------------------------------
    const double m = (double) mix;

    auto runChannel = [&] (float* data, Biquad& f)
    {
        if (m >= 0.9999)
        {
            for (int i = 0; i < n; ++i)
                data[i] = (float) f.process ((double) data[i], st.coeffs);
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                const double x = (double) data[i];
                const double y = f.process (x, st.coeffs);
                data[i] = (float) (x + m * (y - x));
            }
        }
    };

    runChannel (l, st.filt[0]);
    if (r != nullptr)
        runChannel (r, st.filt[1]);

    // ---- Dati per la GUI --------------------------------------------------------------
    dynGainDbAtomic[(size_t) b].store (st.dynGainDb, std::memory_order_relaxed);
    levelDbAtomic[(size_t) b].store (levelDb, std::memory_order_relaxed);
}

//==============================================================================
DynamicEQ::Coeffs DynamicEQ::makeBandCoeffs (EqBandType type, double freqHz, double gainDb,
                                             double q, double sr) noexcept
{
    const double f  = juce::jlimit (10.0, 0.45 * sr, freqHz);
    const double g  = juce::jlimit (-36.0, 36.0, gainDb);
    double qq = juce::jlimit (0.1, 18.0, q);

    switch (type)
    {
        case EqBandType::Bell:
            return design (Shape::Peak, f, g, qq, sr);

        case EqBandType::LowShelf:
            return design (Shape::LowShelf, f, g, juce::jlimit (0.3, 3.0, qq), sr);

        case EqBandType::HighShelf:
            return design (Shape::HighShelf, f, g, juce::jlimit (0.3, 3.0, qq), sr);

        case EqBandType::LowCut:
            return design (Shape::HighPass, f, 0.0, qq, sr);

        case EqBandType::HighCut:
            return design (Shape::LowPass, f, 0.0, qq, sr);
    }

    return {};
}

double DynamicEQ::magnitudeDb (const Coeffs& c, double freqHz, double sr) noexcept
{
    const double w = juce::MathConstants<double>::twoPi * freqHz / sr;

    const std::complex<double> z1 = std::polar (1.0, -w);
    const std::complex<double> z2 = std::polar (1.0, -2.0 * w);

    const auto num = c.b0 + c.b1 * z1 + c.b2 * z2;
    const auto den = 1.0  + c.a1 * z1 + c.a2 * z2;

    const double mag = std::abs (num) / juce::jmax (1.0e-12, std::abs (den));
    return 20.0 * std::log10 (juce::jmax (1.0e-9, mag));
}

//==============================================================================
double DynamicEQ::getBandResponseDb (int band, double freqHz, bool includeDynamic) const noexcept
{
    if (band < 0 || band >= kNumEqBands)
        return 0.0;

    const auto& bp = params[(size_t) band];

    if (bp.on->load() < 0.5f)
        return 0.0;

    const auto type  = readType (bp.type);
    const bool isCut = isCutType (type);

    double gain = isCut ? 0.0 : (double) bp.gain->load();

    if (includeDynamic && ! isCut && bp.dyn->load() >= 0.5f)
        gain += (double) dynGainDbAtomic[(size_t) band].load (std::memory_order_relaxed);

    const double sr = getSampleRate();
    const auto c = makeBandCoeffs (type, (double) bp.freq->load(), gain, (double) bp.q->load(), sr);

    return magnitudeDb (c, freqHz, sr);
}

double DynamicEQ::getTotalResponseDb (double freqHz, bool includeDynamic) const noexcept
{
    double sum = 0.0;

    for (int b = 0; b < kNumEqBands; ++b)
        sum += getBandResponseDb (b, freqHz, includeDynamic);

    return sum;
}

float DynamicEQ::getBandDynamicGainDb (int band) const noexcept
{
    return (band >= 0 && band < kNumEqBands) ? dynGainDbAtomic[(size_t) band].load (std::memory_order_relaxed) : 0.0f;
}

float DynamicEQ::getBandLevelDb (int band) const noexcept
{
    return (band >= 0 && band < kNumEqBands) ? levelDbAtomic[(size_t) band].load (std::memory_order_relaxed) : -120.0f;
}

} // namespace uvo
