# clap

clap lets a [Zane](https://github.com/zane-lang) project build a [CLAP](https://github.com/free-audio/clap) audio plugin. A plugin author writes an app type, a DSP type and a parameter type, and declares the plugin's facts as associated members of the app type. A plugin package then names the app type in one `export` line:

```zane
package synthclap;

import synth;

export clap.clap[synth$Synth];
```

The first `clap` is the key that the project's `zane.coda` gives this library, and the second is the package.

The repository holds two library packages:

| Package | Contents |
| --- | --- |
| `clap` | The parameterized package `clap[App AppKind]`: `AppKind`, `DspKind` and `ParamsKind`, which the plugin's types satisfy, `Descriptor`, which reads the facts that the app type declares, and the C code that implements CLAP |
| `clapinfo` | `clapinfo$Parameter`, the facts of one parameter, which the plugin's package lists and `clap` reads |

[`docs/design.md`](docs/design.md) records the design, the decisions behind it and the order of implementation. The repository builds steps 1 to 3 of the design's §11. A host lists a plugin built with it, processes audio through it, and sends it notes and automation. The plugin does not offer the host its list of parameters yet, saves no state and opens no window.

The app is the same type that [tessera](https://github.com/zane-lang/tessera)'s desktop runner opens in a window. Its `frame` method returns a `gui$Drawn`, and the design has clap draw that list in the host's window, so one app runs both as a desktop program and as a plugin.

## Building and testing

clap builds with the [`zane`](https://github.com/zane-lang/zane) command; [`.github/workflows/test.yml`](.github/workflows/test.yml) shows how CI installs it. The `zane-version` row of `zane.coda` pins the compiler, and `zane` fetches the standard library and tessera from source:

```sh
zane toolchain install "$(awk '$1 == "zane-version" { print $2 }' zane.coda)"
zane test
```

The test package `test/clap` declares a fake plugin, checks what `clap` reads from its types, and holds a small host in C that loads the plugin through `clap_entry`.

[`bin/gain`](bin/gain) is an example plugin with one knob. `zane build` puts it into `out/host/gain.so`, or `gain.dylib` on macOS and `gain.dll` on Windows. A host looks for files that end in `.clap`, so install it under such a name:

```sh
zane build gain
mkdir -p ~/.clap
cp out/host/gain.so ~/.clap/gain.clap
```

CI runs [clap-validator](https://github.com/free-audio/clap-validator) on it.

## License

clap is under the [MIT No Attribution](LICENSE) license, so a program may include it without a notice. The CLAP headers in [`lib/clap/vendor/clap`](lib/clap/vendor/clap) keep their own [MIT license](lib/clap/vendor/clap/LICENSE).
