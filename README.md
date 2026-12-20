# clap

clap lets a [Zane](https://github.com/zane-lang) project build a [CLAP](https://github.com/free-audio/clap) audio plugin. A plugin author writes an app type, a DSP type and a parameter type, and declares the plugin's facts as associated members of the app type. A plugin package then names the app type in one `export` line:

```zane
package synthclap;

import synth;

export clap[synth$Synth];
```

The repository holds two library packages:

| Package | Contents |
| --- | --- |
| `clap` | The parameterized package `clap[App AppKind]`: `AppKind`, `DspKind` and `ParamsKind`, which the plugin's types satisfy, the exported lambdas, the C code that implements the CLAP interface, and the code that runs a [tessera](https://github.com/zane-lang/tessera) app inside the host's window |
| `clapinfo` | `clapinfo$Parameter`, the facts of one parameter, which the plugin's package lists and `clap` reads |

clap is in the design stage: the repository holds its design and no code yet. [`docs/design.md`](docs/design.md) records the design, the decisions behind it and the order of implementation.

The app is the same type that tessera's desktop runner opens in a window. Its `frame` method returns a `gui$Drawn`, and clap draws that list in the host's window, so one app runs both as a desktop program and as a plugin.
