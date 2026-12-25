# QDelay

A WCLAP port of [QDelay](https://github.com/tiagolr/qdelay) by tilr (GPL-3.0, release v1.2.3). It is not an official build.

Build: `scripts/build-port.sh ../qdelay` in `circuit-forge`. No submodules are needed.

## What works

Tried by script in the kit's test page, in Chromium, WebKit and Firefox:

- all 26 presets with the arrows, their parameters in the module compared with the preset files
- linked and separate delay times, changing from the tempo to seconds at 120 and 90 bpm
- the settings menu, the UI scale, the tabs, the equalizer, the meters, the spectrum, ducking
- saving a preset, importing one, the User menu, also after reopening the editor
- loading a state with the editor open, reopening, editing before the host runs any audio

The editor was compared with pictures the unchanged original drew natively, as `doc/qdelay.png` shows an older version.

The sound was compared natively with the unchanged original: 390 renders and the states are identical to the bit. The built
module was compared with it as well: with the initial preset identical, without a transport, stopped and playing at 120 and
90 bpm. All 26 presets, tape included, are identical to the bit in 15 settings each when the native build uses what the module
uses: musl's maths, JUCE's own FFT, denormals kept, and the same random numbers. With the Mac's own maths and FFT, and tape off,
they differ by rounding, at most -75 dB (Octaver).

## What doesn't

- Saved presets, the UI scale and "Draw Spectrum" are only kept between sessions if the host gives the plugin a folder.
- There is no way to delete a preset, as in the original, where one deletes the file.
- Levels and spectrum are updated about 30 times a second.
- Without a tempo from the host a beat lasts 0.1 s, as in the original.
- Changing some settings allocates memory on the audio thread, as in the original.

Not tested: the page in a native host, long sessions, keeping presets in a host's folder, editing in Firefox before audio runs.

## What was changed

- `createEditor()` returns nothing with `QDELAY_HEADLESS`: `module.wasm` plays and has no editor, `ui.wasm` holds a second
  processor that is only edited and shown.
- Only in the web editor: saving asks for a name, downloads the file and adds it to the User menu, which also has "Import...".
  The original opens a file dialog in its presets folder. Characters that aren't allowed in file names are left out of a
  preset's name, and it is cut at 124 characters. Saving replaces a preset of the same name. Importing replaces none: if another
  one has the name, it becomes "MyPreset 2".
- A value that is "nan" in a preset or state becomes the parameter's default.

The engine is unchanged.

## Licences in the source tree

- The Ubuntu font is under the Ubuntu Font Licence 1.0.
- The author names what the engine is based on: Saike's JSFX, Signal Crusher and JClones TapeHead (MIT), Theo Niessink's
  zdf_filter (WTFPL), Vital and CHOW Tape Model (GPL-3.0). The notices are in `port.toml`.
- The frequency shifter comes from `saikedrums_freq_shift.jsfx-inc` in [Saike's JSFX](https://github.com/JoepVanlier/JSFX) (MIT).
