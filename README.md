# clap

clap lets a [Zane](https://github.com/zane-lang) project build a [CLAP](https://github.com/free-audio/clap) audio plugin. A plugin author writes an app type, a DSP type and a parameter type, and declares the plugin's facts as associated members of the app type. A plugin package then names the app type in one `export` line:

```zane
package synthclap;

import synth;

export clap.clap[synth$Synth];
```

The first `clap` is the key that the project's `zane.coda` gives this library, and the second is the package.

The repository holds four library packages:

| Package | Contents |
| --- | --- |
| `clap` | The parameterized package `clap[App AppKind]`: `AppKind`, `DspKind` and `ParamsKind`, which the plugin's types satisfy, `Descriptor`, which reads the facts that the app type declares, and the C code that implements CLAP |
| `clapinfo` | `clapinfo$Parameter`, the facts of one parameter, which the plugin's package lists and `clap` reads, `clapinfo$Note`, a note that the user plays in the plugin's window, and `bytesOf` and `numbersOf`, which write and read the numbers that a plugin saves besides its parameters |
| `widgets` | GUI controls for audio plugins, such as knobs, faders, meters and a piano roll; it does not import `clap`, so a desktop program can use them too |
| `signal` | Levels, loudness, spectra, pitch and filters, which a DSP computes for the displays in `widgets` |

[`docs/design.md`](docs/design.md) records the design, the decisions behind it and the order of implementation. A host lists a plugin built with clap, processes audio through it, sends it notes and automation, shows and sets its parameters, saves and loads its state, and embeds its GUI in a window. Hosts embed the GUI on Windows, and through X11 on Linux. Nobody has tried it on macOS yet.

The app is the same type that [tessera](https://github.com/zane-lang/tessera)'s desktop runner opens in a window. Its `frame` method returns a `gui$Drawn`, and clap draws that list in the host's window, so one app runs both as a desktop program and as a plugin.

## Widgets

| Group | Widgets in `widgets` |
| --- | --- |
| One value | `Knob`, `StripKnob` (a knob from a picture), `Fader`, `PitchWheel`, `ModWheel`, `ValueBox`, `ParamToggle`, `ParamSelect`, `PresetBar` |
| Every parameter | `ParamList`, a finished GUI from a plugin's parameter list |
| Several values | `XYPad`, `Envelope`, `ModRange`, `ModMatrix`, `MultiSlider`, `StepSequencer` |
| Curves | `Curve`, `FilterCurve`, `Plot` |
| Notes | `Keyboard`, `PianoRoll` |
| Levels | `Meter`, `ReductionMeter`, `LoudnessMeter`, `Led`, `Marks` |
| Signals | `Waveform`, `Scope`, `Spectrum`, `Spectrogram`, `Goniometer`, `Tuner` |

Buttons, text fields, menus and layouts come from tessera's `gui`. The [design document](docs/design.md) describes how the widgets take a style (§3.6), and how a display receives numbers from the audio thread (§8.4), and how a project saves settings that are no parameters, such as the points of a `Curve`, and the DSP receives them (§9.2).

## Your first plugin

clap needs compiler v0.68 or later. `zane init` creates the project. clap's functions take types from std and tessera, so your project pins the same versions of both as [`zane.coda`](zane.coda) does here. No release of the three publishes prebuilt objects, so `zane` compiles them from source. Pin std and tessera before you add clap, because `zane add` refuses clap without them:

```sh
zane init gain --yes
cd gain
zane update std v0.22
zane add https://github.com/zane-lang/tessera v0.2 --from-source
zane add https://github.com/zane-lang/clap v0.2 --from-source
```

Then replace `bin/gain/main.zn` with the three files of this repository's example, [`bin/gain`](bin/gain). The example imports clap's packages from its own repository. Your project reaches them through the key `clap`, so change these lines:

| File | In this repository | In your project |
| --- | --- | --- |
| `plugin.zn` | `export clap[Gain];` | `export clap.clap[Gain];` |
| `plugin.zn` and `params.zn` | `import clapinfo;` | `import clap.clapinfo;` |
| `dsp.zn` | `import signal;` | `import clap.signal;` |
| `plugin.zn` | `import widgets;` | `import clap.widgets;` |

Give the plugin its own `Gain.id`, which must differ from the id of every other plugin. On Linux, install the X11 development files, which the plugin links:

```sh
sudo apt-get install libx11-dev libxcursor-dev libxrandr-dev libxext-dev
```

`zane build` puts the plugin into `out/host/gain.so`, or `gain.dylib` on macOS and `gain.dll` on Windows. A host looks for files that end in `.clap`, so install it under such a name. On Linux:

```sh
zane build
mkdir -p ~/.clap
cp out/host/gain.so ~/.clap/gain.clap
```

On Windows, in PowerShell:

```powershell
zane build
$dir = "$env:LOCALAPPDATA\Programs\Common\CLAP"
New-Item -ItemType Directory -Force $dir
Copy-Item out\host\gain.dll "$dir\gain.clap"
```

On macOS, a CLAP plugin is a bundle, a directory that ends in `.clap`, and `zane` does not create one.

## Building and testing

clap builds with the [`zane`](https://github.com/zane-lang/zane) command; [`.github/workflows/test.yml`](.github/workflows/test.yml) shows how CI installs it. The `zane-version` row of `zane.coda` pins the compiler, and `zane` fetches the standard library and tessera from source. On Linux, a plugin needs the X11 development files. The tests also need a Vulkan driver and an X11 display. On a machine without a display, `xvfb-run` starts one. On Debian and Ubuntu:

```sh
sudo apt-get install libx11-dev libxcursor-dev libxrandr-dev libxext-dev mesa-vulkan-drivers xvfb
zane toolchain install "$(awk '$1 == "zane-version" { print $2 }' zane.coda)"
xvfb-run zane test
```

The test package `test/clap` declares a fake plugin, checks what `clap` reads from its types, and holds a small host in C that loads the plugin through `clap_entry` and opens its window. The tests run on Linux and Windows.

The test package `test/signal` checks the measurements of `signal`. The test package `test/widgets` draws each widget with tessera's CPU renderer and compares the image with a PNG file in `test/widgets/golden/`. A check fails when a channel of any pixel differs by more than 2, and then writes the image it drew as `NAME.actual.png` beside the golden image. When the golden image is missing, the check writes it from the run and fails, so a person looks at every new image before it becomes the reference.

[`bin/gain`](bin/gain) is an example plugin with a knob and a meter, and `zane build gain` builds it. CI runs [clap-validator](https://github.com/free-audio/clap-validator) on it.

## License

clap is under the [MIT No Attribution](LICENSE) license, so a program may include it without a notice. The CLAP headers in [`lib/clap/vendor/clap`](lib/clap/vendor/clap) keep their own [MIT license](lib/clap/vendor/clap/LICENSE).
