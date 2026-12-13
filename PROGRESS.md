# ReviDelay - Progress

## Status
- v1.0.0 source implemented, verified locally on Linux (see below).
- **Mac build succeeded 2026-12-13** (GitHub keiso2026/revidelay-plugin,
  Actions Run #1, 5m 37s, artifact ReviDelay-macOS 12.5 MB containing
  ReviDelay.vst3 and ReviDelay.component, verified by downloading and
  listing the artifact; vtool minos Intel 10.13 / Apple Silicon 11.0
  for VST3, AU and Standalone). DAW check pending.
- Identifiers: name ReviDelay, plugin code RVDL, manufacturer code
  Keis, vendor keiso, bundle ID com.keiso.ReviDelay, version 1.0.0,
  minimum macOS Intel 10.13 / Apple Silicon 11 (deployment target
  10.13 in CMakeLists.txt before project() and in the workflow).

## 2026-12-13 - spec approved, v1.0.0 source implemented
- User approved SPEC.md v0.1 decision points 1-8 all as recommended
  (name/code, per-tap Level, per-tap Sync, Duck knob, Mod knob with
  fixed 0.3 Hz rate, independent feedback loops/no ping-pong,
  in-loop one-pole filters, 20 vocal-first factory presets).
- Started from ~/workspace/vst-template/ copy; all placeholders
  replaced (grep for remaining placeholders: none).
- DSP (Source/PluginDSP.h): 3 independent taps (Left/Center/Right),
  mono-sum delay feed, dry stereo preserved, cubic-interpolated
  5 s delay lines, per-tap ON fade ~20 ms / time glide ~50 ms,
  common Feedback 0-95% with soft-clip runaway safety, in-loop
  one-pole HPF (20-1000 Hz) / LPF (800-18000 Hz), Duck (wet only,
  threshold/depth linked to one knob, feedback keeps regenerating),
  Mod (0.3 Hz, L/R opposite phase, Center half depth, max +/-6 ms
  scaled down at short times). No oversampling, zero latency.
- Parameters: per tap ON / Sync / Time 5-2000 ms / Division (10:
  1/2, 1/4., 1/4, 1/8., 1/4T, 1/8, 1/16., 1/8T, 1/16, 1/16T) /
  Level -24..0 dB; common Feedback / HPF / LPF / Duck / Mod;
  Mix default 100% (send premise), Output -24..+12 dB trims the
  wet only, ON/OFF ~40 ms crossfade (template).
- Factory presets: 20 as listed in SPEC section 5; they set taps /
  Feedback / HPF / LPF / Duck / Mod only, never Mix/Output/ON.
  Taps a preset does not use are set off at -6 dB with a sensible
  time (not specified in the SPEC; chosen for predictable behaviour
  when switched on afterwards).
- GUI 820x500: Left/Center/Right columns (Center emphasised), each
  with ON + Sync toggles, time display (division + ms equivalent in
  Sync), ms knob and Note knob (inactive one dimmed/disabled, no
  attachment rebinding), Level slider; bottom row Feedback / HPF /
  LPF / Duck / Mod / Mix / Output; BPM readout in the selector row;
  title is the plugin name only, version label bottom-right.
  Layout budget verified arithmetically in PluginEditor.cpp.
- User presets + A/B comparison (with ">" copy button) are the
  template standard, unchanged.

## Verification (Linux local check, 2026-12-13)
- Build: Linux VST3 / Standalone / Test / Capture all built
  (Release; local configure used -DJUCE_USE_XRANDR=0 because this
  VM lacks the Xrandr headers - local flag only, not in CMakeLists).
- Tests: 46 checks, 0 failures (test.log): generic skeleton 12,
  DSP 27 (ms/sync timing at 120 and 60 BPM, center L/R equality,
  side taps channel-isolated, tap level, feedback decay ratio 0.45
  at 50%, first-repeat band-limiting and progressive darkening,
  Duck GR ratio 0.19 while singing / 0.94 after a gap, feedback
  regenerating while ducked, Mod depth scaling and echo shift
  500.0 -> 504.9 ms, Feedback 95% bounded, knob extremes, mono-in,
  dry stereo at Mix 0%, preset values + Mix/Output untouched, all
  20 presets finite/audible, state round-trip), editor sequences 6
  (menu opens, Stereo Slap selection applies, edit + reselect same
  preset restores, dismiss changes nothing, menu reopens - no
  latch), CPU check 1.
- CPU: about 1.0% of one core at 48 kHz stereo on this VM (all taps
  + Duck + Mod, 20 s bench: 1.009%).
- UI capture: ui-capture.png (1640x1000) in this folder, checked
  visually: no overflow, overlap or clipped labels; inactive
  ms/Note knob dimmed per Sync state, Center column emphasised,
  version label v1.0.0 bottom-right.
- Tuning note: Duck envelope release changed from the SPEC's
  ~250 ms to ~100 ms after measurement showed the tail stayed
  suppressed ~0.9 s into a phrase gap at high Duck settings
  (recovery ratio 0.35 at 300 ms after input stop; 0.94 after the
  change). SPEC section 4 updated with the reason.
- This is a code check only; it does not prove the macOS build.

## Pending
- [x] GitHub upload + Mac build (2026-12-13, browser route,
      Run #1 succeeded in 5m 37s; the job page display lagged and
      made it look stalled in Configure, but it had completed)
- [x] vtool minos verification (Intel 10.13 / Apple Silicon 11.0,
      all formats)
- [x] Artifact contains VST3 and AU (downloaded and listed)
- [ ] User DAW check (send/aux use, presets, Duck/Mod feel,
      preset re-selection)
