# Tonal — Pitch Correction (VST3 / Standalone)

Real-time pitch correction from subtle to hard "robot" tuning. Works in FL Studio,
Audacity (as a destructive effect or a realtime effect) and any other VST3 host.

## Install / rebuild

```powershell
.\build.ps1            # builds VST3, Standalone, test tools (Release)
.\install.ps1          # as administrator: copies Tonal.vst3 to C:\Program Files\Common Files\VST3
```

Built files: `build\Tonal_artefacts\Release\VST3\Tonal.vst3`, `build\Tonal_artefacts\Release\Standalone\Tonal.exe`

## Controls

| Control | What it does |
|---|---|
| Key / Scale | Target notes (16 scales incl. Phrygian Dominant, Blues, Hungarian Minor). Click a note in the strip to remove/restore it. |
| Input Type | Pitch range of the source. Sets detection range and latency (Soprano ~18 ms, Alto/Tenor ~33 ms, Low Male ~48 ms, Instrument ~58 ms). |
| Retune Speed | 0 ms = hard tune (stepped, robotic), 5–20 ms = modern rap/pop, 50+ ms = transparent. |
| Humanize | Slower correction on sustained notes, keeps long notes natural. |
| Flex Tune | Leaves small deviations near the note centre untouched. |
| Formant | ±6 st formant shift, independent of pitch (pitch shifting itself keeps formants). |
| Transpose / Detune | ±12 semitones / ±100 cents, formant-preserving. |
| Vibrato Depth / Rate | Synthetic vibrato that fades in on sustained notes. |
| Mix / Output | Dry/wet (latency-aligned) and output level. |
| MIDI | Held MIDI notes become the targets (FL Studio: send MIDI to the effect's input port). |

Hard "Deutschrap / trap" sound: preset **Hard Tune** (Retune 0, Humanize 0, Flex 0), set the key/scale of the beat.

## How it works

* Pitch detection: YIN on an ~8 kHz decimated, low-passed signal every 2.7 ms, refined at
  full rate with sub-sample interpolation; transient/onset guards and median filtering.
* Correction: nearest allowed note with hysteresis, smoothed by Retune Speed / Humanize / Flex.
* Pitch shifting: pitch-synchronous overlap-add (TD-PSOLA) with sub-sample grain placement,
  correlation-refined analysis marks and time-aligned analysis frames — formants stay put.
* Constant latency is reported to the host, so FL Studio / Audacity compensate it.

## Tests

`build\TonalOfflineTest_artefacts\Release\TonalOfflineTest.exe` renders synthetic off-key vocals
(44.1/48/96 kHz, all input types) and checks accuracy, level, dry alignment and CPU. Results at
the time of writing: hard-tune median error ≈ 0.1 cent (input was ±20–45 cents off),
~80x realtime for stereo at 48 kHz. `TonalOfflineTest.exe in.wav out.wav key scale retuneMs transpose`
processes a file offline. The plugin also passes pluginval at strictness 10.

## License

Tonal is released under the GNU AGPL v3 (see `LICENSE`), as required by the JUCE framework's
open-source license. Inter font: SIL Open Font License (`Resources/fonts/LICENSE.txt`).
