# clap

clap lets a [Zane](https://github.com/zane-lang) project build a [CLAP](https://github.com/free-audio/clap) audio plugin. A plugin author writes the plugin's main widget, which is its GUI, a DSP type and a parameter type. A plugin type names them and declares the plugin's facts as associated members. A plugin package then names the plugin type in one `export` line:

```zane
package synthclap;

import synth;

export clap.clap[synth$Synth];
```

The first `clap` is the key that the project's `zane.coda` gives this library, and the second is the package.

The repository holds four library packages:

| Package | Contents |
| --- | --- |
| `clap` | The parameterized package `clap[Plugin PluginKind]`: `PluginKind`, `MainKind`, `DspKind` and `ParamsKind`, which the plugin's types satisfy, `Descriptor`, which reads the facts that the plugin type declares, and the C code that implements CLAP |
| `clapinfo` | `clapinfo$Parameter`, the facts of one parameter, which the plugin's package lists and `clap` reads, `clapinfo$Note`, a note that the user plays in the plugin's window, and `bytesOf` and `numbersOf`, which write and read the numbers that a plugin saves besides its parameters |
| `widgets` | GUI controls for audio plugins, such as knobs, faders, meters and a piano roll; it does not import `clap`, so a desktop program can use them too |
| `signal` | Levels, loudness, spectra, pitch and filters, which a DSP computes for the displays in `widgets` |

[`docs/design.md`](docs/design.md) records the design, the decisions behind it and the order of implementation. A host lists a plugin built with clap, processes audio through it, sends it notes and automation, shows and sets its parameters, saves and loads its state, and embeds its GUI in a window. Hosts embed the GUI on Windows, and through X11 on Linux. Nobody has tried it on macOS yet.

The main widget is an ordinary [tessera](https://github.com/zane-lang/tessera) widget with a few more methods, which connect its controls to the host and the DSP. clap draws it in the host's window, tessera's desktop runner opens it in a window of its own, and another widget may hold it in a field.

## Widgets

| Group | Widgets in `widgets` |
| --- | --- |
| One value | `Knob`, `StripKnob` (a knob from a picture), `Fader`, `PitchWheel`, `ModWheel`, `ValueBox`, `ParamToggle`, `ParamSelect`, `PresetBar` |
| Every parameter | `ParamList`, a finished GUI from a plugin's parameter list |
| Several values | `XYPad`, `Envelope`, `ModRange`, `ModMatrix`, `MultiSlider`, `StepSequencer` |
| Curves | `Curve`, `FilterCurve` |
| Notes | `Keyboard`, `PianoRoll` |
| Levels | `Meter`, `ReductionMeter`, `LoudnessMeter`, `Led`, `Marks` |
| Signals | `Waveform`, `Scope`, `Spectrum`, `Spectrogram`, `Goniometer`, `Tuner` |

Buttons, text fields, menus and layouts come from tessera's `gui`, and graphs of data and functions from its `plot`. The [design document](docs/design.md) describes how the widgets take a style (§3.7), how a display receives numbers from the audio thread (§8.4), and how a project saves settings that are no parameters, such as the points of a `Curve`, and the DSP receives them (§9.2).

## Your first plugin

clap needs compiler v0.72 or later. `zane new` creates a project from the template [`templates/gain`](templates/gain), a plugin with a knob and a meter:

```sh
zane new https://github.com/zane-lang/clap gain
cd gain
```

If `zane` does not know the command `new`, `zane self update` installs a version that has it. If the compiler is not installed, `zane new` prints the command that installs it.

The project pins clap, and the versions of std and tessera that clap works with. It names them as `release`, so a program that pins the same compiler links their prebuilt objects. For a plugin, `zane` compiles them from source, because a dynamic library cannot use those objects. `zane new` names the template's package `gain`, which is in `bin/gain/`, after the new directory, or after `--name`.

The template's `plugin.zn` holds the plugin type `Gain`, `panel.zn` the main widget `Panel`, `dsp.zn` the DSP and `params.zn` the parameter.

Give the plugin its own `Gain.id` in `plugin.zn`, which must differ from the id of every other plugin. On Linux, install the X11 development files, which the plugin links:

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

On macOS, a CLAP plugin is a bundle, a directory that ends in `.clap`, and `zane` does not create one. The project's release workflow does.

The project has two GitHub Actions workflows, **Release minor** and **Release major**, which build the plugin for Linux, macOS and Windows and publish it as a GitHub release. [`package-clap.sh`](templates/gain/.github/package-clap.sh) gives each plugin its `.clap` name and makes the bundle for macOS. The bundle has no developer's signature, so macOS warns about a downloaded plugin. The workflows take the release's version from its tag and do not change `Gain.version`, which hosts show, so set that yourself before a release.

## Building and testing

clap builds with the [`zane`](https://github.com/zane-lang/zane) command; [`.github/workflows/test.yml`](.github/workflows/test.yml) shows how CI installs it. The `zane-version` row of `zane.coda` pins the compiler, and `zane` fetches the releases of the standard library and tessera. On Linux, a plugin needs the X11 development files. The tests also need a Vulkan driver and an X11 display. On a machine without a display, `xvfb-run` starts one. On Debian and Ubuntu:

```sh
sudo apt-get install libx11-dev libxcursor-dev libxrandr-dev libxext-dev mesa-vulkan-drivers xvfb
zane toolchain install "$(awk '$1 == "zane-version" { print $2 }' zane.coda)"
xvfb-run zane test
```

The test package `test/clap` declares a fake plugin, checks what `clap` reads from its types, and holds a small host in C that loads the plugin through `clap_entry` and opens its window. The tests run on Linux and Windows, and those of `signal` and `widgets` on macOS too.

The test package `test/signal` checks the measurements of `signal`. The test package `test/widgets` draws each widget with tessera's CPU renderer and compares the image with a PNG file in `test/widgets/golden/`. A check fails when a channel of any pixel differs by more than 2, and then writes the image it drew as `NAME.actual.png` beside the golden image. When the golden image is missing, the check writes it from the run and fails, so a person looks at every new image before it becomes the reference.

[`templates/gain`](templates/gain) is an example plugin with a knob and a meter, and the template that `zane new` copies. It is a project of its own whose manifest names this checkout as `../..`, so `zane build` in that directory builds it with clap's current code. CI runs [clap-validator](https://github.com/free-audio/clap-validator) on it. When a change here moves `std`, `tessera` or the compiler to another version, change the template's `zane.coda` and `zane-lock.coda` too, because clap and the template must use the same versions.

## Releasing

Open **Actions → Release minor → Run workflow** and choose `main`. The workflow works out the next tag, such as `v0.8` after `v0.7`, tests clap on Linux and Windows, and the packages `signal` and `widgets` on macOS too, and packs its objects. It then adds a commit with their checksums, in `zane-artifacts.coda`, to `main`, and publishes the release with that commit tagged. **Release major** does the same for the next major, once you type its tag, such as `v1.0`, to confirm. Do not make a tag by hand: it has no prebuilt objects, and nothing checks its version. [`project-releases.md`](https://github.com/zane-lang/zane/blob/main/docs/project-releases.md) describes each step and the recovery from a failed run.

## License

clap is under the [MIT No Attribution](LICENSE) license, so a program may include it without a notice. The CLAP headers in [`lib/clap/vendor/clap`](lib/clap/vendor/clap) keep their own [MIT license](lib/clap/vendor/clap/LICENSE).
