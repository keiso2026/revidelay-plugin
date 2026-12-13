// Headless tests for ReviDelay v1.0.0.
// Build with -DREVIDELAY_BUILD_TESTS=ON.
// Sections: generic skeleton checks, ReviDelay DSP checks (SPEC
// section 9), editor sequence checks (preset menu open / select /
// edit / reselect restores / dismiss changes nothing / reopen),
// and a CPU measurement at 48 kHz stereo.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/ParameterSnapshot.h"
#include <chrono>
#include <cmath>
#include <cstdio>
namespace {
constexpr double SR = 48000.0;
int failures = 0; int checks = 0;
void check (bool ok, const char* what) { ++checks; std::printf ("%s %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++failures; }
using P = ReviDelayAudioProcessor;
void setParam (P& p, const char* id, float v) { if (auto* pr = p.getValueTreeState().getParameter (id)) pr->setValueNotifyingHost (pr->convertTo0to1 (v)); }
float getParam (P& p, const char* id) { return p.getValueTreeState().getRawParameterValue (id)->load(); }

struct FakePlayHead final : juce::AudioPlayHead
{
    double bpm = 120.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo pos;
        pos.setBpm (bpm);
        pos.setIsPlaying (true);
        return pos;
    }
};

struct Run { double peak = 0, rms = 0; bool finite = true; double maxDiff = 0; };
// Renders a sine (amp 0 = silence) into both channels, keeping the
// processor's DSP state across calls.
Run render (P& proc, double seconds, double freq, double amp, long long& sampleIdx, const float* reference = nullptr)
{
    const int bs = 512; int blocks = (int) std::ceil (seconds * SR / bs); juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m; Run r; double sum = 0; long long tot = 0;
    for (int b = 0; b < blocks; ++b) { buf.clear(); for (int n = 0; n < bs; ++n) { float s = (float) (amp * std::sin (2 * 3.141592653589793 * freq * sampleIdx / SR)); buf.setSample (0, n, s); buf.setSample (1, n, s); ++sampleIdx; } proc.processBlock (buf, m); for (int n = 0; n < bs; ++n) { float l = buf.getSample (0, n); if (! std::isfinite (l)) r.finite = false; r.peak = std::max (r.peak, (double) std::abs (l)); sum += (double) l * l; ++tot; if (reference != nullptr) r.maxDiff = std::max (r.maxDiff, (double) std::abs (l - reference[tot - 1])); } }
    r.rms = std::sqrt (sum / (double) std::max<long long> (1, tot)); return r;
}

// Baseline: all taps off, wide-open filters, no duck/mod, Mix 100%.
void configureBase (P& p)
{
    for (int i = 0; i < 3; ++i)
    {
        setParam (p, P::tapOnParameterIDs[i], 0.0f);
        setParam (p, P::tapSyncParameterIDs[i], 0.0f);
        setParam (p, P::tapLevelParameterIDs[i], 0.0f);
    }
    setParam (p, P::feedbackParameterID, 0.0f);
    setParam (p, P::hpfParameterID, 20.0f);
    setParam (p, P::lpfParameterID, 18000.0f);
    setParam (p, P::duckParameterID, 0.0f);
    setParam (p, P::modParameterID, 0.0f);
    setParam (p, P::mixParameterID, 100.0f);
    setParam (p, P::outputParameterID, 0.0f);
    setParam (p, P::bypassParameterID, 0.0f);
}
void setTap (P& p, int tap, bool on, bool sync, float timeMs, int division, float levelDb)
{
    setParam (p, P::tapOnParameterIDs[tap], on ? 1.0f : 0.0f);
    setParam (p, P::tapSyncParameterIDs[tap], sync ? 1.0f : 0.0f);
    setParam (p, P::tapTimeParameterIDs[tap], timeMs);
    setParam (p, P::tapDivisionParameterIDs[tap], (float) division);
    setParam (p, P::tapLevelParameterIDs[tap], levelDb);
}

// Renders `seconds` with an impulse (amp 1) at sample 0 into the
// chosen input channels; returns {L, R} sample vectors.
std::pair<std::vector<float>, std::vector<float>> renderImpulse (P& proc, double seconds,
                                                                 bool inL = true, bool inR = true)
{
    const int bs = 512;
    const int total = (int) std::ceil (seconds * SR / bs) * bs;
    std::vector<float> outL ((size_t) total), outR ((size_t) total);
    juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m;
    for (int start = 0; start < total; start += bs)
    {
        buf.clear();
        if (start == 0)
        {
            if (inL) buf.setSample (0, 0, 1.0f);
            if (inR) buf.setSample (1, 0, 1.0f);
        }
        proc.processBlock (buf, m);
        for (int n = 0; n < bs; ++n)
        {
            outL[(size_t) (start + n)] = buf.getSample (0, n);
            outR[(size_t) (start + n)] = buf.getSample (1, n);
        }
    }
    return { outL, outR };
}
int peakIndex (const std::vector<float>& v, int from, int to)
{
    int best = from; float bestVal = -1.0f;
    for (int i = from; i < juce::jmin (to, (int) v.size()); ++i)
        if (std::abs (v[(size_t) i]) > bestVal) { bestVal = std::abs (v[(size_t) i]); best = i; }
    return best;
}
double peakIn (const std::vector<float>& v, int from, int to)
{
    return std::abs (v[(size_t) peakIndex (v, from, to)]);
}
double rmsIn (const std::vector<float>& v, int from, int to)
{
    double sum = 0; int count = 0;
    for (int i = from; i < juce::jmin (to, (int) v.size()); ++i) { sum += (double) v[(size_t) i] * v[(size_t) i]; ++count; }
    return std::sqrt (sum / std::max (1, count));
}
bool allFinite (const std::vector<float>& v)
{
    for (float s : v) if (! std::isfinite (s)) return false;
    return true;
}
int ms (double milliseconds) { return (int) std::lround (milliseconds * SR / 1000.0); }
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const bool benchOnly = argc > 1 && juce::String (argv[1]) == "--bench";

    if (! benchOnly)
    {
    // ================= generic skeleton checks =================
    {
        P p;
        int count = 0;
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p.getValueTreeState().getParameter (P::presetParameterID))) count = choice->choices.size();
        check (count == 20, "factory presets == 20");
    }
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::bypassParameterID, 1.0f);
        long long idx = 0; render (p, 1.2, 1000.0, 0.5, idx); // bypass crossfade settle
        const int total = 5120; // multiple of the 512 block size
        std::vector<float> ref ((size_t) total);
        long long refIdx = idx; for (int n = 0; n < total; ++n) { ref[(size_t) n] = (float) (0.5 * std::sin (2 * 3.141592653589793 * 1000.0 * refIdx / SR)); ++refIdx; }
        auto r = render (p, total / SR, 1000.0, 0.5, idx, ref.data());
        std::printf ("   bypass maxDiff %.6f peak %.3f\n", r.maxDiff, r.peak);
        check (r.finite && r.maxDiff < 1.0e-4, "bypass output == dry input");
    }
    {
        P p; p.prepareToPlay (SR, 512);
        long long idx = 0; auto r = render (p, 1.2, 1000.0, 0.5, idx); // default 1/4 @120 = 500 ms echo
        check (r.finite, "active path output is finite (no NaN/inf)");
        check (r.peak > 0.05, "active path output is not silent");
    }
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::mixParameterID, 33.0f);
        auto snap = p.captureParameterSnapshot();
        setParam (p, P::mixParameterID, 77.0f);
        p.applyParameterSnapshot (snap);
        check (std::abs (getParam (p, P::mixParameterID) - 33.0f) < 0.01f, "snapshot round-trip restores values");
    }
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::mixParameterID, 25.0f);
        p.copyABSlotAToB();
        check (p.getABSlot (1).initialised, "A/B copy initialises slot B");
        setParam (p, P::mixParameterID, 60.0f);
        p.setActiveABSlot (1);
        check (std::abs (getParam (p, P::mixParameterID) - 25.0f) < 0.01f, "switching to B restores the copied values");
        p.setActiveABSlot (0);
        check (std::abs (getParam (p, P::mixParameterID) - 60.0f) < 0.01f, "switching back to A restores A's edits");
    }
    {
        P p; p.prepareToPlay (SR, 512);
        const juce::String name = "Template Self Test";
        keisoplug::deleteUserPreset (name);
        setParam (p, P::mixParameterID, 42.0f);
        check (p.saveUserPreset (name), "user preset save");
        check (p.userPresetExists (name), "user preset exists after save");
        setParam (p, P::mixParameterID, 5.0f);
        check (p.loadUserPreset (name) && std::abs (getParam (p, P::mixParameterID) - 42.0f) < 0.01f, "user preset load restores values");
        check (p.deleteUserPreset (name), "user preset delete");
    }
    const int genericChecks = checks;
    std::printf ("-- generic: %d checks --\n", genericChecks);

    // ================= ReviDelay DSP checks =================
    // ms timing + center tap equal in L/R.
    {
        P p; configureBase (p); setTap (p, 1, true, false, 100.0f, 2, 0.0f);
        p.prepareToPlay (SR, 512);
        auto [l, r] = renderImpulse (p, 0.4);
        const int pk = peakIndex (l, ms (50), ms (200));
        std::printf ("   center 100 ms peak at %.2f ms, amp %.3f\n", pk * 1000.0 / SR, peakIn (l, ms (50), ms (200)));
        check (std::abs (pk - ms (100)) <= 3, "ms timing: center echo at 100 ms");
        double maxDiff = 0;
        for (size_t i = 0; i < l.size(); ++i) maxDiff = std::max (maxDiff, (double) std::abs (l[i] - r[i]));
        check (maxDiff < 1.0e-6 && peakIn (l, ms (50), ms (200)) > 0.5,
               "center tap is equal in L and R");
        check (peakIn (l, 0, ms (90)) < 0.01, "no wet before the delay time (Mix 100%)");
    }
    // Sync timing at a known BPM (fake play head), two tempos.
    for (double bpm : { 120.0, 60.0 })
    {
        P p; configureBase (p); setTap (p, 1, true, true, 250.0f, 3, 0.0f); // 1/8.
        FakePlayHead playHead; playHead.bpm = bpm; p.setPlayHead (&playHead);
        p.prepareToPlay (SR, 512);
        const double expectedMs = 0.75 * 60000.0 / bpm;
        auto [l, r] = renderImpulse (p, expectedMs / 1000.0 + 0.3);
        const int pk = peakIndex (l, ms (expectedMs - 60), ms (expectedMs + 60));
        char msg[96];
        std::snprintf (msg, sizeof (msg), "sync timing: 1/8. at %.0f BPM = %.0f ms (peak %.1f ms)",
                       bpm, expectedMs, pk * 1000.0 / SR);
        check (std::abs (pk - ms (expectedMs)) <= 3, msg);
        check (std::abs (p.getCurrentBpm() - bpm) < 0.01, "host BPM is tracked for the GUI");
    }
    // Side taps stay in their own channel; stereo different times.
    {
        P p; configureBase (p);
        setTap (p, 0, true, false, 100.0f, 3, 0.0f);
        setTap (p, 2, true, false, 200.0f, 2, 0.0f);
        p.prepareToPlay (SR, 512);
        auto [l, r] = renderImpulse (p, 0.5);
        check (std::abs (peakIndex (l, ms (50), ms (150)) - ms (100)) <= 3
               && peakIn (r, ms (50), ms (150)) < 0.01,
               "left tap echoes at 100 ms in L only");
        check (std::abs (peakIndex (r, ms (150), ms (250)) - ms (200)) <= 3
               && peakIn (l, ms (150), ms (250)) < 0.01,
               "right tap echoes at 200 ms in R only");
    }
    // Tap level: -12 dB side tap vs 0 dB.
    {
        auto peakForLevel = [] (float levelDb)
        {
            P p; configureBase (p); setTap (p, 1, true, false, 100.0f, 2, levelDb);
            p.prepareToPlay (SR, 512);
            auto [l, r] = renderImpulse (p, 0.3);
            return peakIn (l, ms (50), ms (150));
        };
        const double ratio = peakForLevel (-12.0f) / peakForLevel (0.0f);
        std::printf ("   level -12 dB ratio %.3f (expect ~0.251)\n", ratio);
        check (ratio > 0.22 && ratio < 0.28, "tap Level scales the echo (-12 dB)");
    }
    // Feedback decay: repeats at 100/200/300 ms, ratio ~ feedback.
    {
        P p; configureBase (p); setTap (p, 1, true, false, 100.0f, 2, 0.0f);
        setParam (p, P::feedbackParameterID, 50.0f);
        p.prepareToPlay (SR, 512);
        auto [l, r] = renderImpulse (p, 0.6);
        const double p1 = peakIn (l, ms (90), ms (110));
        const double p2 = peakIn (l, ms (190), ms (210));
        const double p3 = peakIn (l, ms (290), ms (310));
        std::printf ("   feedback 50%% repeats %.3f %.3f %.3f (ratios %.2f %.2f)\n",
                     p1, p2, p3, p2 / p1, p3 / p2);
        check (p2 / p1 > 0.35 && p2 / p1 < 0.65 && p3 / p2 > 0.35 && p3 / p2 < 0.65,
               "feedback repeats decay by about the feedback amount");
    }
    // In-loop filters: first repeat already band-limited, and later
    // repeats get progressively darker (HF proxy = diff RMS / RMS).
    {
        auto firstPeak = [] (float lpf)
        {
            P p; configureBase (p); setTap (p, 1, true, false, 100.0f, 2, 0.0f);
            setParam (p, P::lpfParameterID, lpf);
            p.prepareToPlay (SR, 512);
            auto [l, r] = renderImpulse (p, 0.3);
            return peakIn (l, ms (90), ms (130));
        };
        const double bright = firstPeak (18000.0f), dark = firstPeak (1000.0f);
        std::printf ("   first repeat peak LPF 18k %.3f vs LPF 1k %.3f\n", bright, dark);
        check (bright > 0.7 && dark < 0.35, "LPF band-limits already the first repeat");

        P p; configureBase (p); setTap (p, 1, true, false, 100.0f, 2, 0.0f);
        setParam (p, P::feedbackParameterID, 70.0f);
        setParam (p, P::lpfParameterID, 1500.0f);
        p.prepareToPlay (SR, 512);
        auto [l, r] = renderImpulse (p, 0.7);
        auto hfRatio = [&l] (int from, int to)
        {
            double diffSum = 0, sum = 0;
            for (int i = from + 1; i < to; ++i)
            {
                const double d = (double) l[(size_t) i] - l[(size_t) i - 1];
                diffSum += d * d; sum += (double) l[(size_t) i] * l[(size_t) i];
            }
            return std::sqrt (diffSum / std::max (1.0e-12, sum));
        };
        const double hf1 = hfRatio (ms (95), ms (140));
        const double hf3 = hfRatio (ms (295), ms (340));
        std::printf ("   HF ratio repeat1 %.3f repeat3 %.3f\n", hf1, hf3);
        check (hf3 < hf1 * 0.75, "repeats darken progressively (in-loop LPF)");
    }
    // Ducking: GR while the input is present, recovery after it
    // stops, and feedback keeps regenerating while ducked.
    {
        auto wetRms = [] (float duck, double fromSec, double toSec)
        {
            P p; configureBase (p); setTap (p, 1, true, false, 400.0f, 2, 0.0f);
            setParam (p, P::duckParameterID, duck);
            p.prepareToPlay (SR, 512);
            // Sine 0.5 amp for 0.5 s, then silence; echo runs 0.4-0.9 s.
            const int bs = 512; juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m;
            std::vector<float> out;
            long long idx = 0;
            const int totalBlocks = (int) (1.2 * SR / bs);
            for (int b = 0; b < totalBlocks; ++b)
            {
                buf.clear();
                for (int n = 0; n < bs; ++n, ++idx)
                {
                    const float s = idx < (long long) (0.5 * SR)
                        ? (float) (0.5 * std::sin (2 * 3.141592653589793 * 440.0 * idx / SR)) : 0.0f;
                    buf.setSample (0, n, s); buf.setSample (1, n, s);
                }
                p.processBlock (buf, m);
                for (int n = 0; n < bs; ++n) out.push_back (buf.getSample (0, n));
            }
            return rmsIn (out, ms (fromSec * 1000), ms (toSec * 1000));
        };
        const double duckedEarly = wetRms (100.0f, 0.45, 0.50) / wetRms (0.0f, 0.45, 0.50);
        const double recovered = wetRms (100.0f, 0.80, 0.88) / wetRms (0.0f, 0.80, 0.88);
        std::printf ("   duck ratio while singing %.3f, after gap %.3f\n", duckedEarly, recovered);
        check (duckedEarly < 0.45, "Duck reduces the wet while the input is present");
        check (recovered > 0.6, "Duck recovers in the gap (tail blooms)");

        auto tailRms = [] (float feedback)
        {
            P p; configureBase (p); setTap (p, 1, true, false, 100.0f, 2, 0.0f);
            setParam (p, P::feedbackParameterID, feedback);
            setParam (p, P::duckParameterID, 100.0f);
            p.prepareToPlay (SR, 512);
            long long idx = 0;
            render (p, 0.2, 440.0, 0.5, idx);
            // Silence afterwards; measure the tail at 0.7-0.9 s.
            std::vector<float> tail;
            const int bs = 512; juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m;
            for (int b = 0; b < (int) (0.8 * SR / bs); ++b)
            {
                buf.clear(); p.processBlock (buf, m);
                for (int n = 0; n < bs; ++n) tail.push_back (buf.getSample (0, n));
            }
            return rmsIn (tail, ms (500), ms (700));
        };
        const double tailFb = tailRms (60.0f), tailNoFb = tailRms (0.0f);
        std::printf ("   ducked tail RMS feedback60 %.5f feedback0 %.5f\n", tailFb, tailNoFb);
        check (tailFb > tailNoFb * 5.0 && tailFb > 0.001,
               "feedback keeps regenerating while ducked");
    }
    // Mod: depth scaling + measurable echo-time shift.
    {
        using DSP = keisoplug::PluginDSP;
        check (std::abs (DSP::modDepthMsFor (500.0f, 100.0f) - 6.0f) < 0.001f
               && DSP::modDepthMsFor (500.0f, 0.0f) < 0.001f
               && DSP::modDepthMsFor (20.0f, 100.0f) < DSP::modDepthMsFor (500.0f, 100.0f) * 0.2f,
               "Mod depth: +/-6 ms max, scaled down at short times");
        auto echoPeakMs = [] (float mod)
        {
            P p; configureBase (p); setTap (p, 0, true, false, 500.0f, 3, 0.0f);
            setParam (p, P::modParameterID, mod);
            p.prepareToPlay (SR, 512);
            auto [l, r] = renderImpulse (p, 0.8);
            return peakIndex (l, ms (450), ms (550)) * 1000.0 / SR;
        };
        const double plain = echoPeakMs (0.0f), modulated = echoPeakMs (100.0f);
        std::printf ("   left echo peak mod0 %.1f ms mod100 %.1f ms\n", plain, modulated);
        check (std::abs (plain - 500.0) < 1.0 && modulated > plain + 2.0,
               "Mod shifts the echo time (0.3 Hz LFO)");
    }
    // Feedback 95%: no runaway, finite, tail decays after input stops.
    {
        P p; configureBase (p);
        setTap (p, 0, true, false, 173.0f, 3, -3.0f);
        setTap (p, 1, true, false, 250.0f, 2, 0.0f);
        setTap (p, 2, true, false, 311.0f, 2, -3.0f);
        setParam (p, P::feedbackParameterID, 95.0f);
        setParam (p, P::hpfParameterID, 150.0f);
        setParam (p, P::lpfParameterID, 5500.0f);
        p.prepareToPlay (SR, 512);
        long long idx = 0;
        auto loud = render (p, 0.5, 440.0, 0.8, idx);
        std::vector<float> tail;
        const int bs = 512; juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m;
        for (int b = 0; b < (int) (3.0 * SR / bs); ++b)
        {
            buf.clear(); p.processBlock (buf, m);
            for (int n = 0; n < bs; ++n) tail.push_back (buf.getSample (0, n));
        }
        const double lastPeak = peakIn (tail, ms (2000), ms (3000));
        std::printf ("   FB95 loud peak %.2f, tail peak at 2-3 s %.3f\n", loud.peak, lastPeak);
        check (loud.finite && allFinite (tail) && lastPeak < 1.5,
               "Feedback 95% does not run away");
    }
    // Extremes stay finite.
    {
        P p; configureBase (p);
        setTap (p, 0, true, false, 5.0f, 3, 0.0f);
        setTap (p, 1, true, false, 5.0f, 2, 0.0f);
        setTap (p, 2, true, false, 2000.0f, 2, 0.0f);
        setParam (p, P::feedbackParameterID, 95.0f);
        setParam (p, P::hpfParameterID, 1000.0f);
        setParam (p, P::lpfParameterID, 800.0f);
        setParam (p, P::duckParameterID, 100.0f);
        setParam (p, P::modParameterID, 100.0f);
        p.prepareToPlay (SR, 512);
        long long idx = 0;
        auto r = render (p, 1.0, 997.0, 1.0, idx);
        check (r.finite && r.peak < 4.0, "knob extremes stay finite and bounded");
    }
    // Mono input -> stereo out (center echo in both), dry stereo kept.
    {
        P p; configureBase (p); setTap (p, 1, true, false, 100.0f, 2, 0.0f);
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        check (p.setBusesLayout (layout), "mono-in / stereo-out layout accepted");
        p.prepareToPlay (SR, 512);
        auto [l, r] = renderImpulse (p, 0.3, true, false);
        check (peakIn (l, ms (90), ms (110)) > 0.5 && peakIn (r, ms (90), ms (110)) > 0.5,
               "mono input gives a stereo center echo");
    }
    {
        P p; configureBase (p); setTap (p, 1, true, false, 100.0f, 2, 0.0f);
        setParam (p, P::mixParameterID, 0.0f);
        p.prepareToPlay (SR, 512);
        auto [l, r] = renderImpulse (p, 0.3, true, false);
        check (std::abs (l[0] - 1.0f) < 1.0e-4 && peakIn (r, 0, ms (300)) < 1.0e-6,
               "Mix 0% passes the dry stereo image untouched");
    }
    // Factory presets: values land, Mix/Output untouched, all finite.
    {
        P p; p.prepareToPlay (SR, 512);
        long long idx = 0; render (p, 0.05, 440.0, 0.2, idx); // settle lastPreset
        setParam (p, P::mixParameterID, 37.0f);
        setParam (p, P::outputParameterID, -5.0f);
        setParam (p, P::presetParameterID, 13.0f); // Ducking Dotted Stereo
        render (p, 0.05, 440.0, 0.2, idx);
        check (std::abs (getParam (p, P::duckParameterID) - 80.0f) < 0.01f
               && (int) getParam (p, P::tapDivisionParameterIDs[0]) == 3
               && std::abs (getParam (p, P::tapLevelParameterIDs[1]) + 6.0f) < 0.01f
               && std::abs (getParam (p, P::feedbackParameterID) - 48.0f) < 0.01f,
               "factory preset values are applied");
        check (std::abs (getParam (p, P::mixParameterID) - 37.0f) < 0.01f
               && std::abs (getParam (p, P::outputParameterID) + 5.0f) < 0.01f,
               "factory presets do not touch Mix / Output");
    }
    {
        bool allOk = true;
        for (int preset = 0; preset < 20; ++preset)
        {
            P p; p.prepareToPlay (SR, 512);
            long long idx = 0; render (p, 0.02, 440.0, 0.0, idx);
            setParam (p, P::presetParameterID, (float) preset);
            render (p, 0.02, 440.0, 0.0, idx); // applies the preset
            auto [l, r] = renderImpulse (p, 1.4);
            const double pk = std::max (peakIn (l, 0, (int) l.size()), peakIn (r, 0, (int) r.size()));
            if (! allFinite (l) || ! allFinite (r) || pk < 0.01 || pk > 4.0)
            {
                std::printf ("   preset %d peak %.3f finite %d\n", preset, pk, (int) (allFinite (l) && allFinite (r)));
                allOk = false;
            }
        }
        check (allOk, "all 20 factory presets produce a finite, audible echo");
    }
    // State round-trip of plugin parameters.
    {
        P p; configureBase (p);
        setTap (p, 0, true, true, 123.0f, 4, -7.5f);
        setParam (p, P::feedbackParameterID, 44.0f);
        setParam (p, P::duckParameterID, 55.0f);
        juce::MemoryBlock state; p.getStateInformation (state);
        P q; q.prepareToPlay (SR, 512);
        q.setStateInformation (state.getData(), (int) state.getSize());
        check (getParam (q, P::tapOnParameterIDs[0]) > 0.5f
               && (int) getParam (q, P::tapDivisionParameterIDs[0]) == 4
               && std::abs (getParam (q, P::tapTimeParameterIDs[0]) - 123.0f) < 0.5f
               && std::abs (getParam (q, P::feedbackParameterID) - 44.0f) < 0.1f
               && std::abs (getParam (q, P::duckParameterID) - 55.0f) < 0.1f,
               "state round-trip restores plugin parameters");
    }
    const int dspChecks = checks - genericChecks;
    std::printf ("-- DSP: %d checks --\n", dspChecks);

    // ================= editor sequence checks =================
    {
        P p; p.prepareToPlay (SR, 512);
        long long idx = 0; render (p, 0.05, 440.0, 0.2, idx); // settle lastPreset
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* editor = dynamic_cast<ReviDelayAudioProcessorEditor*> (ed.get());
        check (editor != nullptr, "editor created for sequence test");
        if (editor != nullptr)
        {
            std::function<void (int)> menuCallback;
            editor->setPresetMenuPresenter ([&menuCallback] (juce::PopupMenu, std::function<void (int)> cb) { menuCallback = std::move (cb); });
            // Open and choose "Stereo Slap" (factory index 3, menu id 4).
            editor->openPresetMenu();
            check (menuCallback != nullptr, "preset menu opens (1st time)");
            if (menuCallback) menuCallback (4);
            render (p, 0.05, 440.0, 0.2, idx);
            check (std::abs (getParam (p, P::tapTimeParameterIDs[0]) - 95.0f) < 0.5f
                   && std::abs (getParam (p, P::tapTimeParameterIDs[2]) - 140.0f) < 0.5f
                   && getParam (p, P::tapOnParameterIDs[1]) < 0.5f
                   && std::abs (getParam (p, P::feedbackParameterID) - 12.0f) < 0.01f,
                   "menu selection applies Stereo Slap values");
            // Edit Feedback away, then reselect the same preset.
            setParam (p, P::feedbackParameterID, 77.0f);
            editor->openPresetMenu();
            if (menuCallback) menuCallback (4);
            render (p, 0.05, 440.0, 0.2, idx);
            check (std::abs (getParam (p, P::feedbackParameterID) - 12.0f) < 0.01f,
                   "reselecting current preset restores its values");
            // Open again and dismiss: nothing changes.
            setParam (p, P::feedbackParameterID, 33.0f);
            editor->openPresetMenu();
            if (menuCallback) menuCallback (0);
            render (p, 0.05, 440.0, 0.2, idx);
            check (std::abs (getParam (p, P::feedbackParameterID) - 33.0f) < 0.01f,
                   "dismissing preset menu changes nothing");
            check (editor->getPresetMenuOpenCount() == 3, "preset menu opens repeatedly (no latch)");
        }
    }
    std::printf ("-- editor sequences: %d checks --\n", checks - genericChecks - dspChecks);
    } // if (! benchOnly)

    // ================= CPU measurement (48 kHz stereo) =================
    {
        P p; configureBase (p);
        setTap (p, 0, true, true, 375.0f, 3, -6.0f);
        setTap (p, 1, true, true, 250.0f, 2, 0.0f);
        setTap (p, 2, true, true, 375.0f, 1, -6.0f);
        setParam (p, P::feedbackParameterID, 50.0f);
        setParam (p, P::hpfParameterID, 150.0f);
        setParam (p, P::lpfParameterID, 5500.0f);
        setParam (p, P::duckParameterID, 50.0f);
        setParam (p, P::modParameterID, 50.0f);
        p.prepareToPlay (SR, 512);
        const int bs = 512;
        const int blocks = benchOnly ? (int) (SR * 20 / bs) : (int) (SR * 4 / bs);
        juce::AudioBuffer<float> source (2, bs), buf (2, bs);
        for (int n = 0; n < bs; ++n)
        {
            const float s = (float) (0.3 * std::sin (2 * 3.141592653589793 * 440.0 * n / SR)
                                   + 0.1 * std::sin (2 * 3.141592653589793 * 5230.0 * n / SR));
            source.setSample (0, n, s); source.setSample (1, n, s * 0.9f);
        }
        juce::MidiBuffer m;
        // Warm-up (preset poll, smoothing snap).
        buf.makeCopyOf (source); p.processBlock (buf, m);
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b)
        {
            buf.makeCopyOf (source);
            p.processBlock (buf, m);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double> (t1 - t0).count();
        const double audioSeconds = blocks * bs / SR;
        const double cpuPercent = 100.0 * elapsed / audioSeconds;
        std::printf ("CPU: %.3f %% of one core (48 kHz stereo, all taps + duck + mod, %.0f s audio in %.3f s)\n",
                     cpuPercent, audioSeconds, elapsed);
        if (! benchOnly)
            check (cpuPercent < 5.0, "CPU load is low (< 5% of one core)");
    }

    std::printf ("%d checks, %d failures\n", checks, failures);
    std::printf (failures == 0 ? "ALL CHECKS PASSED\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
