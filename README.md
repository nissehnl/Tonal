# Tonal — Pitch Correction

**Real-time pitch correction for vocals and monophonic instruments, from invisible tuning to the hard, stepped "robot" sound of modern hip-hop and trap.**
VST3 plugin + standalone app for Windows. Works in FL Studio, Audacity, Ableton Live, Reaper, Cubase, Studio One and any other VST3 host.

[**⬇ Download the latest release**](https://github.com/nissehnl/Tonal/releases/latest)

![Tonal with the Hard Tune preset — grey: sung pitch, orange: corrected pitch](docs/hardtune.png)

---

## Contents

1. [Installation](#1-installation)
2. [Quick start](#2-quick-start)
3. [The interface](#3-the-interface)
4. [Controls in detail](#4-controls-in-detail)
5. [Presets](#5-presets)
6. [Recipes](#6-recipes)
7. [Using Tonal in FL Studio](#7-using-tonal-in-fl-studio)
8. [Using Tonal in Audacity](#8-using-tonal-in-audacity)
9. [Latency](#9-latency)
10. [Tips & troubleshooting](#10-tips--troubleshooting)
11. [How it works](#11-how-it-works)
12. [Building from source](#12-building-from-source)
13. [License](#13-license)

---

## 1. Installation

1. Download `Tonal-<version>-Windows-VST3.zip` from the [releases page](https://github.com/nissehnl/Tonal/releases/latest).
2. Unzip it. You get a folder called `Tonal.vst3`.
3. Copy the whole `Tonal.vst3` folder to
   `C:\Program Files\Common Files\VST3\`
   (Windows asks for administrator permission — that is normal for this folder).
4. Rescan plugins in your host (see [FL Studio](#7-using-tonal-in-fl-studio) / [Audacity](#8-using-tonal-in-audacity)).

Optional: `Tonal-<version>-Windows-Standalone.zip` contains `Tonal.exe`, a standalone app that processes your
microphone live — handy for trying settings without a DAW (choose your audio device under *Options*).

Requirements: Windows 10/11, 64-bit, a VST3 host.

## 2. Quick start

1. Put Tonal on your vocal track (as the **first** effect, before compression and reverb).
2. Set **Key** and **Scale** to the key of the song (e.g. *A* + *Minor*). Not sure? Choose **Chromatic** — every
   semitone becomes a target.
3. Set **Input Type** to the voice (Soprano for high voices, Alto/Tenor for most voices, Low Male for deep voices).
4. Choose how strong the effect should be with **Retune Speed**:
   * **0 ms** → hard tune / robot effect
   * **10–30 ms** → modern, polished pop/rap vocal
   * **50–150 ms** → natural, barely audible correction
5. Play your track. The graph shows what you sang (grey) and what comes out (orange).

## 3. The interface

![Tonal with the Transparent preset — the corrected pitch follows the natural performance](docs/transparent.png)

| Area | What you see |
|---|---|
| **Header** | Preset browser (‹ › to step through presets), **MIDI** target switch, current **latency**. |
| **Key bar** | Key, scale, input type and the **note strip**: filled notes are correction targets, the dot marks the root. |
| **Pitch graph** | Scrolling piano roll of the last 5 seconds. Grey = detected input pitch, orange = output pitch, the highlighted lane is the current target note. Note names on the left. |
| **Pitch panel** | The note you are singing right now with its deviation in cents, the **Correction** meter (how many cents Tonal is moving the voice, −100 … +100) and input/output level meters. |
| **Control deck** | All sound-shaping controls, grouped into Correction, Character, Vibrato and Output. |

Mouse tips: drag knobs up/down (or left/right), **double-click** a knob to reset it, **right-click** for host
automation options. Hover any control for a short explanation. The window can be resized from the bottom-right corner.

## 4. Controls in detail

### Key, Scale and the note strip
* **Key** — root note of the scale.
* **Scale** — Chromatic, Major, Minor, Harmonic Minor, Melodic Minor, Dorian, Phrygian, Phrygian Dominant, Lydian,
  Mixolydian, Locrian, Major Pentatonic, Minor Pentatonic, Blues, Hungarian Minor, Whole Tone.
* **Note strip** — click a filled note to **remove** it from the targets (it gets crossed out); click again to
  restore it. Removing notes is useful when a melody never uses a scale note and the voice keeps snapping to it.
  Note names switch automatically between sharps and flats depending on the key (C minor shows E♭, A♭, B♭).

### Input Type
Tells the pitch detector which range to expect. A narrower range tracks more reliably and has lower latency.

| Input Type | Range | Latency |
|---|---|---|
| Soprano | 150–1400 Hz | ~18 ms |
| Alto / Tenor | 80–1000 Hz | ~33 ms |
| Low Male | 55–600 Hz | ~48 ms |
| Instrument | 45–1800 Hz | ~58 ms |

### Correction
* **Retune Speed** (0–400 ms) — how quickly the voice is pulled onto the target note. At **0 ms** the pitch jumps
  instantly between notes: the classic hard-tune sound. Larger values let slides, scoops and vibrato through.
* **Humanize** (0–100 %) — makes the correction slower *on sustained notes only*. Short notes still snap, long
  notes keep their natural movement. Great together with a fast Retune Speed.
* **Flex Tune** (0–100 %) — leaves small deviations close to the note centre untouched (up to ±50 cents at 100 %).
  Only notes that are clearly off get corrected, so the performance keeps its character.

### Character
* **Formant** (−6 … +6 st) — changes the "size" of the voice without changing the pitch. Negative = darker,
  bigger, deeper throat; positive = brighter, smaller. Pitch correction and transposing already keep the formants
  natural — this control is for creative changes.
* **Transpose** (−12 … +12 st) — shifts the whole corrected voice in semitones (formant-preserving).
* **Detune** (−100 … +100 cents) — fine offset of the output pitch.

### Vibrato
* **Depth** (0–100 cents) — adds an artificial vibrato that fades in on sustained notes.
* **Rate** (2–9 Hz) — speed of the vibrato (5–6 Hz sounds natural).

### Output
* **Mix** — blend between the original (dry) and the corrected signal. The dry signal is delayed by the same
  latency, so both stay in time. Values around 50 % with Transpose or Detune give doubling/harmony effects.
* **Output** (−24 … +12 dB) — output level.

### MIDI target notes
Switch **MIDI** on and send MIDI notes to Tonal: while notes are held, *only their pitch classes* are used as
targets (the octave does not matter). Release all notes and the scale is used again. Held MIDI notes are outlined
in orange in the note strip. This lets you "play" the melody the voice should follow.

## 5. Presets

Presets change the Correction, Character, Vibrato and Mix controls. **Key, Scale and Input Type stay as they are.**

| Preset | Sound |
|---|---|
| Default | Fast, clean correction (Retune 20 ms) |
| Transparent | Natural correction that keeps slides and vibrato |
| Pop Polish | Tight modern pop vocal |
| Melodic Rap | Very fast, slightly human — melodic rap / afro / R&B |
| Hard Tune | Instant snapping, the full robot / trap effect |
| Hard Tune + Vibrato | Hard tune with an artificial vibrato on held notes |
| Octave Down Double | Voice one octave lower, blended 50 % with the original |
| Pitched Up | +7 semitones with brighter formants |
| Dark Formant | Deeper, darker voice at the same pitch |
| Chorus Detune | Slightly detuned copy blended in for width |

## 6. Recipes

**Hard autotune (trap / Deutschrap / T-Pain style)**
1. Preset **Hard Tune** (Retune 0 ms, Humanize 0 %, Flex Tune 0 %).
2. Set **Key and Scale to the beat** — this is the most important step. A wrong key makes the voice jump to wrong notes.
3. If the voice flips between two notes on long held tones, remove the note it should not go to in the note strip.
4. Sing with clear, sustained notes; the effect is strongest on legato melodies.

**Natural correction for a vocal take**
Preset **Transparent**, then lower Retune Speed until slightly off notes sit right but the voice does not sound processed.
Raise Humanize if long notes start sounding stiff.

**Modern pop vocal**
Retune 15–30 ms, Humanize 20–40 %, Flex Tune 0–20 %.

**Harmony / double**
Duplicate the track, put Tonal on the copy with Transpose +3, +4, +7 or −12 (in a matching scale) and Mix 100 %,
then lower the copy's volume. Or use Mix 50 % on one track.

## 7. Using Tonal in FL Studio

1. *Options → Manage plugins → Find installed plugins* (Tonal appears under the effects, manufacturer "Tonal Audio").
2. In the Mixer, select the vocal track's insert and add **Tonal** in the first effect slot.
3. FL Studio compensates the plugin latency automatically on playback (*Options → Audio settings → Plugin delay
   compensation* must be enabled, which is the default).
4. **Recording through Tonal live:** latency is heard while monitoring. Use Input Type *Soprano* if possible
   (lowest latency) or record dry and add Tonal afterwards.
5. **MIDI target notes in FL Studio:** in Tonal's plugin wrapper settings (cog icon → *Settings*), set a **MIDI
   input port** (e.g. 10). On a channel with *MIDI Out* (Channels → Add one → MIDI Out), set the same port and
   write the target notes into its piano roll. Then switch **MIDI** on in Tonal.

## 8. Using Tonal in Audacity

Audacity 3.2 or newer supports VST3.

1. *Effect → Plugin Manager*, click **Rescan** (or *Select All → Enable*), so Tonal is listed.
2. **Apply to a recording:** select the vocal clip, then *Effect → Tonal Audio → Tonal*. Adjust the settings
   (use *Preview*) and click **Apply**.
3. **Realtime:** click *Effects* on the track and add Tonal as a realtime effect.

Tip: for offline processing, Key/Scale and Retune Speed matter most; the graph only moves while audio plays (Preview).

## 9. Latency

Pitch detection needs to see a few periods of the voice before it can correct them, so Tonal works with a small,
**constant** delay (shown in the header). The delay is reported to the host, which compensates it during playback
and rendering, so corrected vocals stay in sync with the beat. Only when monitoring live through the plugin is the
delay audible. Lower voices need longer analysis windows → see the table under [Input Type](#input-type).

## 10. Tips & troubleshooting

* **Voice jumps to wrong notes** → Key/Scale doesn't match the song. Check the key, or remove notes in the strip.
* **Warbly / unstable sound** → Input Type is wrong (e.g. a deep voice set to Soprano), or the signal contains
  reverb, delay, noise or several voices. Put Tonal *before* reverb/delay and use a dry, single-voice recording.
* **Breaths, "s" and "t" sounds** are detected as unpitched and pass through unchanged — that's intended.
* **Correction meter stays at 0** → no pitched voice detected: check the input level (IN meter) and Input Type.
* **Sounds too robotic** → raise Retune Speed, Humanize or Flex Tune.
* **Not robotic enough** → Retune 0 ms, Humanize 0 %, Flex Tune 0 %, and use a scale with fewer notes
  (e.g. Minor Pentatonic) for bigger jumps.
* Stereo tracks are processed with shared pitch analysis, so the stereo image is kept.

## 11. How it works

* **Pitch detection:** YIN on a low-passed, ~8 kHz decimated signal every 2.7 ms, refined at full sample rate with
  sub-sample interpolation; median filtering plus onset/offset and octave-jump guards.
* **Correction:** nearest allowed note with hysteresis, smoothed by Retune Speed / Humanize / Flex Tune.
* **Pitch shifting:** pitch-synchronous overlap-add (TD-PSOLA) with sub-sample grain placement, correlation-refined
  analysis marks and analysis frames aligned in time with each grain — the formants stay where they are.
  Formant shifting resamples each grain independently of the pitch.
* **Measured accuracy** (synthetic voices sung 20–45 cents off, 44.1/48/96 kHz): hard-tune output within
  ~0.1 cent of the target (median); about 80× faster than real time for stereo at 48 kHz.
  The plugin passes [pluginval](https://github.com/Tracktion/pluginval) at strictness level 10.

## 12. Building from source

Requirements: Windows, Visual Studio 2022 (or Build Tools) with the *Desktop development with C++* workload.
CMake and Ninja from the Visual Studio installation are used by `build.ps1`.

```powershell
git clone --recursive https://github.com/nissehnl/Tonal.git
cd Tonal
.\build.ps1            # builds VST3, Standalone and the test tools (Release)
.\install.ps1          # as administrator: copies Tonal.vst3 to C:\Program Files\Common Files\VST3
```

Output: `build\Tonal_artefacts\Release\VST3\Tonal.vst3` and `build\Tonal_artefacts\Release\Standalone\Tonal.exe`.

Tests:
* `build\TonalOfflineTest_artefacts\Release\TonalOfflineTest.exe` — renders synthetic off-key vocals and checks
  pitch accuracy, level, dry alignment and CPU usage.
  `TonalOfflineTest.exe in.wav out.wav key scale retuneMs transpose` processes a WAV file offline.
* `build\TonalSnapshot_artefacts\Release\TonalSnapshot.exe out.png [scale] [preset]` renders the GUI to an image.

## 13. License

Tonal is released under the **GNU AGPL v3** (see [`LICENSE`](LICENSE)), as required by the open-source license of
the [JUCE](https://juce.com) framework it is built on. The Inter typeface is used under the SIL Open Font License
(`Resources/fonts/LICENSE.txt`).
