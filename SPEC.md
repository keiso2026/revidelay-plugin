# ReviDelay - Specification v0.1 (draft)

Status: APPROVED 2026-12-13 (all 8 decision points as recommended).
v1.0.0 implemented, verified locally on Linux, and Mac build
succeeded on GitHub Actions 2026-12-13 (keiso2026/revidelay-plugin);
DAW check pending.
Date: 2026-12-13

## 1. Basic Information
- Name: ReviDelay
- Series: Revi series (effects)
- Type: 3-tap (Left / Center / Right) delay, designed mainly for
  vocals on a send/aux track, in the spirit of a simple hybrid
  delay (the user named Waves H-Delay as the reference feel).
  The product name and GUI do NOT use any other product's trademark;
  the reference is mentioned only in this internal specification.
- Vendor: keiso (internal metadata only. GUI shows the plugin name only)
- Manufacturer code: Keis (unchanged) / Plugin code: RVDL
- Formats: VST3 / AU / Standalone, JUCE 8.0.10, GitHub Actions
  (macos-15-intel; if that runner fails to start, do not re-queue the
  same runner indefinitely)
- Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later,
  fixed in both CMakeLists.txt (before project()) and the workflow;
  verified with vtool after the build. An empty/unparseable vtool
  result counts as unverified, not passed.
- Universal binary (do not switch to Intel-only)
- Bundle ID: com.keiso.ReviDelay
- Repository (planned): keiso2026/revidelay-plugin (Public, needed
  for free GitHub Actions builds)
- Version display: small version label in the bottom-right corner of
  the GUI, taken from the project version definition (no hard-coded copy)
- Licence: AGPLv3 from the start (LICENSE file and README licence
  section, same as all other keiso plugins)

## 2. Concept
A deliberately simple vocal delay for a send track (Mix defaults to
100% Wet). Three independent taps - Left, Center, Right - each with
its own ON/OFF, delay time and level, so one plugin covers:
- mono delay (Center only),
- stereo delay (Left/Right at different times),
- center-plus-sides "triple tap" vocal delay (main echo in the
  center, quieter rhythmic echoes at the sides).
Everything else is common to the three taps: one Feedback knob, one
HPF, one LPF, plus Duck and Mod (section 4). No ping-pong routing,
no reverse, no saturation stage, no oversampling: the CPU load
should be negligible (3 delay lines + 6 one-pole filters + 1
envelope follower; verify by measurement, do not just claim it).
Colour, when wanted, comes from the in-loop filters, or from
chaining ReviOpAmp / ReviTape before or after this plugin.

## 3. Signal flow / DSP
```
input (mono or stereo)
  |- dry path (stereo preserved as-is) -----------------> Mix
  '- mono sum ((L+R)/2; mono input as-is)
       |- Left tap:   delay -> HPF -> LPF -> level -> wet L
       |- Center tap: delay -> HPF -> LPF -> level -> wet L+R
       '- Right tap:  delay -> HPF -> LPF -> level -> wet R
       each tap: filtered output x Feedback -> back into its own
       delay line (independent loops, no cross-feed / ping-pong)
wet -> Duck gain (from input envelope) -> Mix -> Output
```
- The delay feed is a mono sum so a vocal sent to a stereo aux
  behaves predictably; the dry path keeps the input stereo image
  when Mix < 100% (insert use).
- Bus layouts: mono-in/stereo-out and stereo-in/stereo-out.
- Filters sit after the delay read, before both the wet output and
  the feedback return, so the first repeat is already band-limited
  (sits behind the vocal) and each further repeat gets darker and
  thinner. One-pole (6 dB/oct) per filter per tap: gentle, and the
  progressive effect over repeats does the work.
- Feedback 0-95%, common to all taps. A soft clipper in each loop
  only engages near full scale, as a safety against runaway at high
  feedback; it is not a saturation feature.
- Delay lines: 5 s buffers (memory is trivial), cubic interpolation
  on the read. ms range 5-2000 ms; sync times are clamped to
  4500 ms effective. No oversampling, zero reported latency.
- Delay-time changes are smoothed (read position glides over about
  50 ms, a slight tape-like pitch bend, no clicks). Tap ON/OFF
  fades over about 20 ms; turning a tap off also stops its feedback
  so it does not keep regenerating silently.
- Tempo: host BPM for sync divisions; 120 BPM fallback when the
  host reports none (Standalone). The GUI shows the current BPM.
- Sample rates: 44.1 kHz to 192 kHz (coefficients recomputed).
- Denormal protection included.
- ON/OFF: about 40 ms crossfade, DSP keeps running while bypassed
  (common rule for all keiso plugins).
- Parameter smoothing on every parameter that affects the sound.

## 4. Parameters
Per tap (Left / Center / Right), grouped in one column each:
| Parameter | Range | Default | Notes |
|---|---|---|---|
| Tap ON | ON/OFF | Center ON, L/R OFF | 20 ms fade |
| Sync | ON/OFF | Center ON, L/R OFF | per tap (decision point 3) |
| Time (ms) | 5-2000 ms | 375 / 250 / 375 | log-skew knob, numeric entry; kept while in Sync |
| Division | 1/2, 1/4., 1/4, 1/8., 1/4T, 1/8, 1/16., 1/8T, 1/16, 1/16T | 1/8. / 1/4 / 1/4 | stepped knob in Sync; GUI also shows the ms equivalent at the current BPM |
| Level | -24 to 0 dB | L/R -6, C 0 | decision point 2: needed so sides can support under a center main echo |

Common:
| Parameter | Range | Default | Notes |
|---|---|---|---|
| Feedback | 0-95 % | 30 % | one knob for all taps (user request) |
| HPF | 20-1000 Hz | 150 Hz | log knob, in-loop |
| LPF | 800-18000 Hz | 5500 Hz | log knob, in-loop |
| Duck | 0-100 % | 0 % | decision point 4. Wet-only gain reduction from the input envelope (attack ~5 ms, release ~100 ms (tuned from ~250 ms during implementation: measured recovery was too slow to bloom in phrase gaps)); turning it up lowers the threshold (about -12 to -36 dBFS) and deepens the reduction (up to about -18 dB), so one knob works at different send levels. Feedback keeps regenerating while ducked, so the tail blooms in the gaps between phrases |
| Mod | 0-100 % | 0 % | decision point 5. One depth knob, rate fixed at 0.3 Hz; Left/Right in opposite phase, Center at half depth. Depth max about +/-6 ms, scaled down for short delay times so slap/doubler presets do not detune wildly |
| Mix | 0-100 % | 100 % | send use is the premise (user request) |
| Output | -24 to +12 dB | 0 dB | wet trim; presets do not touch Mix/Output |
| ON/OFF | - | ON | 40 ms crossfade |

Not in v1.0: ping-pong cross-feedback (the 3 independent taps cover
the stereo-rhythm need more predictably), reverse delay, freeze/hold,
tap tempo (host sync covers it), saturation/analog mode (use
ReviOpAmp / ReviTape in the chain), diffusion/reverb smear, separate
feedback or filters per tap (against the simplicity request).

## 5. Presets (20 factory presets, vocal-first)
Factory presets set taps / Feedback / HPF / LPF / Duck / Mod only;
they do not touch Mix, Output or ON/OFF. Levels are tap levels in dB.
Sync divisions assume the host tempo; ms presets are tempo-free.

1. Init Vocal Quarter - C 1/4 (0), FB 30, HP 150, LP 5500
2. Vocal Slap - C 110 ms (0), FB 10, HP 150, LP 5000
3. Rockabilly Slap - C 145 ms (0), FB 18, HP 180, LP 4200, Mod 10
4. Stereo Slap - L 95 ms (-3), R 140 ms (-3), FB 12, HP 150, LP 5000, Mod 15
5. Wide Doubler - L 17 ms (-6), R 26 ms (-6), FB 0, HP 120, LP 9000, Mod 25
6. Tight Eighth - C 1/8 (0), FB 25, HP 180, LP 6000, Duck 30
7. Dotted Eighth Vocal - C 1/8. (0), FB 35, HP 150, LP 5500, Duck 20
8. Quarter + Dotted Sides - C 1/4 (0), L 1/8. (-10), R 1/4. (-10), FB 32, HP 150, LP 5000
9. Stereo Dotted Wide - L 1/8. (-3), R 1/4 (-3), FB 38, HP 150, LP 5200, Mod 20
10. Triple Tap Pop - C 1/8. (0), L 1/8 (-8), R 1/4 (-8), FB 30, HP 160, LP 7500, Duck 40
11. Ballad Long - C 1/2 (0), FB 42, HP 200, LP 3800, Duck 35, Mod 15
12. Ambient Wash - C 1/4. (-3), L 1/2 (-8), R 1/4 (-8), FB 55, HP 250, LP 2800, Duck 50, Mod 40
13. Ducking Quarter - C 1/4 (0), FB 45, HP 170, LP 5000, Duck 75
14. Ducking Dotted Stereo - C 1/4 (-6), L 1/8. (-4), R 1/4 (-4), FB 48, HP 170, LP 4800, Duck 80
15. Dark Analog Echo - C 320 ms (0), FB 42, HP 250, LP 2200, Mod 30
16. Bright Pop Echo - C 1/8. (0), L 1/8 (-10), R 1/4. (-10), FB 28, HP 120, LP 9500, Duck 25
17. Telephone Echo - C 1/4 (0), FB 35, HP 650, LP 2100
18. Dub Throw - C 1/4. (0), L 1/2 (-9), R 1/4 (-9), FB 72, HP 300, LP 2600, Mod 35
   (for send-automation throws; high feedback by design)
19. Whisper Space - C 1/2 (-2), L 1/4. (-10), R 1/2 (-10), FB 50, HP 400, LP 3400, Duck 60, Mod 45
20. Chorus Wide Echo - C 1/8. (-4), L 23 ms (-7), R 31 ms (-7), FB 15, HP 150, LP 7000, Mod 70

Plus the series-standard features (standing user rule, 2026-12-03),
already in the template code - do not re-implement:
- User presets: save current settings under a user-given name, shown
  in the same preset menu below a separator as "User: <name>", with
  save / delete. Stored as one JSON file per preset in the user's
  application data folder under keiso/ReviDelay/User Presets.
  No file IO on the audio thread.
- A/B comparison: two snapshots A and B, edits auto-kept in the
  selected side, one-button toggle, A->B copy button (label ">",
  ASCII, 28 px), contents stored in the plugin state so they survive
  DAW project save/load.

## 6. GUI (draft)
```
+--------------------------------------------------------------+
| ReviDelay        [preset menu]        A [>] B     [ON]       |
|   LEFT            CENTER             RIGHT                   |
|   [ON]            [ON]               [ON]                    |
|   time display    time display       time display            |
|   (knob)          (knob)             (knob)                  |
|   [Sync]          [Sync]             [Sync]                  |
|   Level slider    Level slider       Level slider            |
|  Feedback  HPF  LPF  Duck  Mod  Mix  Output      BPM 120     |
+--------------------------------------------------------------+
```
- Columns in spatial order Left / Center / Right, Center visually
  emphasised. Time display shows "1/8." plus ms equivalent in Sync,
  or ms in free mode; click to type a value in ms mode.
- Title: "ReviDelay" only (no developer name, no trademark).
- Window size: about 820 x 500 - verify the layout budget
  arithmetically before the build so nothing overflows.

## 7. Decision points （決定ポイント）
The user approves the spec by answering these. Recommended options
are marked ★.
1. Name / plugin code: ReviDelay / RVDL ★ as proposed
2. Per-tap Level: add a small Level per tap ★ (without it, center
   and sides are always equally loud and triple-tap presets get
   messy) / no level, ON/OFF only as first sketched
3. Sync switch: per tap ★ (e.g. center on 1/4 while sides run in
   ms for width) / one global Sync for all taps
4. Duck knob: add ★ (one knob, vocal tails bloom in phrase gaps;
   default 0 so it never surprises) / leave out for maximum simplicity
5. Mod knob: add one depth knob, rate fixed 0.3 Hz ★ (the H-Delay
   feel, stereo widening) / leave out / add rate knob too
6. Feedback: independent loop per tap, no ping-pong, max 95% ★ /
   add a ping-pong cross-feed switch
7. Filters: one-pole HPF/LPF inside the feedback loop ★ (first
   repeat already band-limited, repeats darken progressively) /
   filters on the wet output only (first repeat full-range)
8. Factory presets: 20 vocal-first presets as listed ★ / fewer

## 8. Standard features checklist （標準搭載チェックリスト）
All of these come from ~/workspace/vst-template/ - tick when verified
in this plugin's source, do not rewrite them:
- [x] Started from the template copy (placeholders all replaced)
- [x] User presets (save / delete, "User: <name>") - template code
- [x] A/B comparison + A->B copy (">" 28 px) - template code
- [x] ON/OFF ~40 ms crossfade, DSP runs while bypassed - template code
- [x] GUI title is the plugin name only; version label bottom-right
      from the project version - template code
- [x] 10 or more factory presets (20 planned)
- [x] Mix default 100% (send premise)
- [x] AGPLv3 LICENSE + README licence section
- [x] README 手順 1-5 with copy-paste xattr commands (real paths)
- [x] Deployment target 10.13 in CMakeLists (before project()) and
      in the workflow; vtool check fails on empty values

## 9. Verification before delivery
- Linux local build first (VST3 / Standalone) as a code check only.
- DSP tests (Test/TestMain.cpp): tap timing in ms and in sync at a
  known BPM, center tap equal in L/R, side taps only in their own
  channel, feedback decay rate, filter darkening over repeats,
  ducking gain reduction and recovery, mod depth scaling, no
  runaway at Feedback 95%, CPU load measurement at 48 kHz stereo.
- UI capture at the Linux check: render the editor without a window
  frame to ui-capture.png in the project folder, present it in this
  chat, and check the capture itself for overflow / overlap /
  clipped labels (standing rule, 2026-12-07).
- GUI layout budget verified arithmetically before the Mac build.
- Mac build on GitHub Actions (only on the user's separate
  instruction); vtool minos reported separately for Intel and
  Apple Silicon.
- Artifact confirmed to contain VST3 and AU before delivery.
- DAW check by the user is still required after delivery; do not call
  the plugin finished before that confirmation.
