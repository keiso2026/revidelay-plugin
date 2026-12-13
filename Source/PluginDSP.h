#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <vector>

// =====================================================================
// ReviDelay DSP core (SPEC.md v0.1, approved 2026-12-13).
//
// Three independent taps (0 = Left, 1 = Center, 2 = Right), each with
// its own delay line, ON/OFF fade, time and level. The delay feed is
// a mono sum of the input (the processor mirrors a mono input into
// both channels, so (L+R)/2 is the mono signal itself). Left tap ->
// wet L only, Right tap -> wet R only, Center tap -> both equally.
// Common to all taps: one Feedback amount, one-pole HPF/LPF inside
// each feedback loop (first repeat already band-limited, repeats
// darken progressively), Duck (wet-only gain reduction from the
// input envelope; feedback keeps regenerating) and Mod (0.3 Hz,
// Left/Right in opposite phase, Center at half depth).
// No oversampling, zero latency, no allocations in process().
// =====================================================================
namespace keisoplug
{

// Tempo divisions, longest first. Beats are quarter-note units.
inline constexpr std::array<double, 10> divisionBeats {
    2.0, 1.5, 1.0, 0.75, 2.0 / 3.0, 0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0
};
inline constexpr std::array<const char*, 10> divisionNames {
    "1/2", "1/4.", "1/4", "1/8.", "1/4T", "1/8", "1/16.", "1/8T", "1/16", "1/16T"
};

class PluginDSP
{
public:
    static constexpr int numTaps = 3;
    static constexpr int tapLeft = 0, tapCenter = 1, tapRight = 2;

    struct TapParams
    {
        bool on = false;
        float timeMs = 375.0f;   // already resolved (ms or sync)
        float levelDb = -6.0f;
    };

    void prepare (double newSampleRate, int /*maxBlockSize*/)
    {
        sampleRate = newSampleRate;
        const int size = (int) std::ceil (5.0 * sampleRate) + 64; // 5 s lines
        for (auto& tap : taps)
            tap.buffer.assign ((size_t) size, 0.0f);
        // Smoothing coefficients (one-pole, per sample).
        smoothAlpha = alphaForTau (0.005);   // ~5 ms parameter smoothing
        delayAlpha  = alphaForTau (0.012);   // read-position glide, settles ~50 ms
        onAlpha     = alphaForTau (0.007);   // tap ON/OFF fade ~20 ms
        duckGainAlpha = alphaForTau (0.010);
        envAttackAlpha  = alphaForTau (0.005);
        envReleaseAlpha = alphaForTau (0.100); // ~100 ms: with the low
        // threshold at high Duck settings a 250 ms release kept the
        // tail suppressed ~0.9 s into a phrase gap (measured); 100 ms
        // blooms within a typical gap while staying smooth
        modPhaseInc = juce::MathConstants<double>::twoPi * 0.3 / sampleRate;
        reset();
    }

    void reset()
    {
        for (auto& tap : taps)
        {
            std::fill (tap.buffer.begin(), tap.buffer.end(), 0.0f);
            tap.lpState = 0.0f;
            tap.hpState = 0.0f;
        }
        writePos = 0;
        envelope = 0.0f;
        duckGain = 1.0f;
        modPhase = 0.0;
        initialised = false; // next setParameters() snaps (no start-up glide)
    }

    // Called once per block by the processor with plain parameter
    // values; everything audible is smoothed per sample in process().
    void setParameters (const std::array<TapParams, numTaps>& tapParams,
                        float feedbackPercent, float hpfHz, float lpfHz,
                        float duckPercent, float modPercent)
    {
        for (int i = 0; i < numTaps; ++i)
        {
            auto& tap = taps[(size_t) i];
            tap.targetOnGain = tapParams[(size_t) i].on ? 1.0f : 0.0f;
            tap.targetTimeMs = juce::jlimit (1.0f, 4500.0f, tapParams[(size_t) i].timeMs);
            tap.targetDelaySamples = (float) (tap.targetTimeMs * 0.001 * sampleRate);
            tap.targetLevelGain = juce::Decibels::decibelsToGain (tapParams[(size_t) i].levelDb);
        }
        targetFeedback = juce::jlimit (0.0f, 0.95f, feedbackPercent * 0.01f);
        targetAlphaHP = alphaForFreq (hpfHz);
        targetAlphaLP = alphaForFreq (lpfHz);
        targetDuck = juce::jlimit (0.0f, 1.0f, duckPercent * 0.01f);
        targetMod  = juce::jlimit (0.0f, 1.0f, modPercent * 0.01f);

        if (! initialised)
        {
            for (auto& tap : taps)
            {
                tap.onGain = tap.targetOnGain;
                tap.delaySamples = tap.targetDelaySamples;
                tap.levelGain = tap.targetLevelGain;
            }
            feedback = targetFeedback;
            alphaHP = targetAlphaHP;
            alphaLP = targetAlphaLP;
            duckAmount = targetDuck;
            modAmount = targetMod;
            initialised = true;
        }
    }

    // Mod depth in ms for a given tap time / Mod amount. Full depth
    // is +/-6 ms; short times scale down so slap/doubler settings do
    // not detune wildly (SPEC section 4).
    static float modDepthMsFor (float timeMs, float modPercent) noexcept
    {
        const float scale = juce::jmin (1.0f, timeMs / 200.0f);
        return 6.0f * juce::jlimit (0.0f, 1.0f, modPercent * 0.01f) * scale;
    }

    // In-place stereo: buffer holds a copy of the input on entry and
    // the wet signal on exit (the processor blends dry/wet and
    // applies Mix / Output / bypass around this).
    void process (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        if (taps[0].buffer.empty())
            return;
        const int bufferSize = (int) taps[0].buffer.size();
        float* outL = buffer.getWritePointer (0);
        float* outR = buffer.getWritePointer (1);

        for (int n = 0; n < numSamples; ++n)
        {
            const float mono = 0.5f * (outL[n] + outR[n]);

            // --- common parameter smoothing ---
            feedback   += (targetFeedback - feedback) * smoothAlpha;
            alphaHP    += (targetAlphaHP - alphaHP) * smoothAlpha;
            alphaLP    += (targetAlphaLP - alphaLP) * smoothAlpha;
            duckAmount += (targetDuck - duckAmount) * smoothAlpha;
            modAmount  += (targetMod - modAmount) * smoothAlpha;

            // --- ducking envelope (from the input, wet only) ---
            const float absIn = std::abs (mono);
            envelope += (absIn - envelope) * (absIn > envelope ? envAttackAlpha : envReleaseAlpha);
            float targetDuckGain = 1.0f;
            if (duckAmount > 0.001f)
            {
                // One knob: threshold -12 -> -36 dBFS and max
                // reduction 0 -> -18 dB as Duck goes 0 -> 100%.
                const float thresholdDb = -12.0f - 24.0f * duckAmount;
                const float envDb = juce::Decibels::gainToDecibels (envelope, -90.0f);
                const float overDb = envDb - thresholdDb;
                if (overDb > 0.0f)
                {
                    const float grDb = juce::jmin (18.0f * duckAmount, 0.5f * overDb);
                    targetDuckGain = juce::Decibels::decibelsToGain (-grDb);
                }
            }
            duckGain += (targetDuckGain - duckGain) * duckGainAlpha;

            // --- modulation offsets (Left/Right opposite, Center half) ---
            const float modSin = (float) std::sin (modPhase);
            const float modCos = (float) std::cos (modPhase);
            modPhase += modPhaseInc;
            if (modPhase >= juce::MathConstants<double>::twoPi)
                modPhase -= juce::MathConstants<double>::twoPi;
            const float modShape[numTaps] = { modSin, 0.5f * modCos, -modSin };

            float wetL = 0.0f, wetR = 0.0f;
            for (int i = 0; i < numTaps; ++i)
            {
                auto& tap = taps[(size_t) i];
                tap.onGain       += (tap.targetOnGain - tap.onGain) * onAlpha;
                tap.delaySamples += (tap.targetDelaySamples - tap.delaySamples) * delayAlpha;
                tap.levelGain    += (tap.targetLevelGain - tap.levelGain) * smoothAlpha;

                const float depthSamples = modDepthMsFor (tap.targetTimeMs, modAmount * 100.0f)
                                           * 0.001f * (float) sampleRate;
                const float readDelay = juce::jlimit (1.0f, (float) bufferSize - 4.0f,
                                                      tap.delaySamples + modShape[i] * depthSamples);
                const float delayed = readCubic (tap.buffer, bufferSize, (float) writePos - readDelay);

                // In-loop one-pole HPF -> LPF.
                tap.hpState += alphaHP * (delayed - tap.hpState);
                const float hpOut = delayed - tap.hpState;
                tap.lpState += alphaLP * (hpOut - tap.lpState);
                const float filtered = tap.lpState;
                if (std::abs (tap.hpState) < 1.0e-15f) tap.hpState = 0.0f;
                if (std::abs (tap.lpState) < 1.0e-15f) tap.lpState = 0.0f;

                // Feedback return, soft-clipped only near full
                // scale as a runaway safety (not a saturation feature).
                // Gated by the tap's ON fade: an off tap neither
                // regenerates nor keeps capturing input.
                const float fbSignal = softClip (feedback * filtered);
                tap.buffer[(size_t) writePos] = tap.onGain * (mono + fbSignal);

                const float tapOut = filtered * tap.levelGain * tap.onGain;
                if (i == tapLeft)       wetL += tapOut;
                else if (i == tapRight) wetR += tapOut;
                else { wetL += tapOut; wetR += tapOut; }
            }

            outL[n] = wetL * duckGain;
            outR[n] = wetR * duckGain;

            if (++writePos >= bufferSize)
                writePos = 0;
        }
    }

    int getLatencySamples() const { return 0; }

    // For tests / diagnostics.
    float getCurrentDuckGainDb() const noexcept
    {
        return juce::Decibels::gainToDecibels (duckGain, -90.0f);
    }

private:
    struct Tap
    {
        std::vector<float> buffer;
        float lpState = 0.0f, hpState = 0.0f;
        float onGain = 0.0f, targetOnGain = 0.0f;
        float delaySamples = 0.0f, targetDelaySamples = 0.0f;
        float targetTimeMs = 375.0f;
        float levelGain = 0.0f, targetLevelGain = 0.0f;
    };

    float alphaForTau (double tauSeconds) const noexcept
    {
        return (float) (1.0 - std::exp (-1.0 / (tauSeconds * sampleRate)));
    }
    float alphaForFreq (float hz) const noexcept
    {
        return (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi
                                         * juce::jlimit (1.0f, (float) (sampleRate * 0.49), hz) / sampleRate));
    }
    static float softClip (float x) noexcept
    {
        const float a = std::abs (x);
        if (a <= 0.9f)
            return x;
        return std::copysign (0.9f + 0.1f * std::tanh ((a - 0.9f) / 0.1f), x);
    }
    static float readCubic (const std::vector<float>& buf, int size, float pos) noexcept
    {
        // Catmull-Rom interpolation at fractional position pos.
        float wrapped = std::fmod (pos, (float) size);
        if (wrapped < 0.0f)
            wrapped += (float) size;
        const int i1 = (int) wrapped;
        const float frac = wrapped - (float) i1;
        const int i0 = (i1 + size - 1) % size;
        const int i2 = (i1 + 1) % size;
        const int i3 = (i1 + 2) % size;
        const float y0 = buf[(size_t) i0], y1 = buf[(size_t) i1];
        const float y2 = buf[(size_t) i2], y3 = buf[(size_t) i3];
        return y1 + 0.5f * frac * (y2 - y0
               + frac * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3
               + frac * (3.0f * (y1 - y2) + y3 - y0)));
    }

    std::array<Tap, numTaps> taps;
    int writePos = 0;
    double sampleRate = 44100.0;
    bool initialised = false;

    float feedback = 0.0f, targetFeedback = 0.0f;
    float alphaHP = 0.0f, targetAlphaHP = 0.0f;
    float alphaLP = 1.0f, targetAlphaLP = 1.0f;
    float duckAmount = 0.0f, targetDuck = 0.0f;
    float modAmount = 0.0f, targetMod = 0.0f;
    float envelope = 0.0f, duckGain = 1.0f;
    double modPhase = 0.0, modPhaseInc = 0.0;

    float smoothAlpha = 0.0f, delayAlpha = 0.0f, onAlpha = 0.0f;
    float duckGainAlpha = 0.0f, envAttackAlpha = 0.0f, envReleaseAlpha = 0.0f;
};

} // namespace keisoplug
