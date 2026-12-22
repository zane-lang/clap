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
| `clap` | The parameterized package `clap[App AppKind]`: `AppKind`, `DspKind` and `ParamsKind`, which the plugin's types satisfy, the exported lambdas, the C code that implements the CLAP interface, and the code that runs a [tessera](https://github.com/zane-lang/tessera) app inside the host's window |
| `clapinfo` | `clapinfo$Parameter`, the facts of one parameter, which the plugin's package lists and `clap` reads |

[`docs/design.md`](docs/design.md) records the design, the decisions behind it and the order of implementation. The repository builds step 1 of the design's §11: `clapinfo$Parameter`, the kinds `AppKind`, `DspKind` and `ParamsKind`, and the type `Descriptor`, which holds the plugin's facts. A project cannot build a plugin with it yet.

The app is the same type that tessera's desktop runner opens in a window. Its `frame` method returns a `gui$Drawn`, and clap draws that list in the host's window, so one app runs both as a desktop program and as a plugin.

## Building and testing

clap builds with the [`zane`](https://github.com/zane-lang/zane) command; [`.github/workflows/test.yml`](.github/workflows/test.yml) shows how CI installs it. The `zane-version` row of `zane.coda` pins the compiler, and `zane` fetches the standard library and tessera from source:

```sh
zane toolchain install "$(awk '$1 == "zane-version" { print $2 }' zane.coda)"
zane test
```

The test package `test/clap` declares a fake plugin and checks what `clap` reads from its types.

## License

clap is under the [MIT No Attribution](LICENSE) license, so a program may include it without a notice.
