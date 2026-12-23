# clap design

This document records the design of the `clap`, `clapinfo`, `widgets` and `signal` packages, the decisions behind it and the order of implementation. The repository implements every step of §11.

## 1. Goals and scope

- A plugin author writes the plugin's main widget, its DSP and its parameters, a type with the plugin's facts, and one `export` line, and the build produces a CLAP plugin.
- The plugin's GUI is an ordinary [tessera](https://github.com/zane-lang/tessera) widget. The same widget runs in a window of its own with tessera's desktop runner, and another widget may hold it in a field.
- The author writes no C. clap's own C code implements the CLAP interface and calls clap's exported lambdas.
- The plugin keeps CLAP's threading: the host's main thread makes the GUI calls and its audio thread processes audio, at the same time, on one plugin instance.

The first version supports one main audio input port and one main audio output port, note input, parameters, saved state and an embedded GUI. Other CLAP extensions, such as note output, latency reporting and voice info, come later.

## 2. Decisions

| Question | Decision |
| --- | --- |
| How does a plugin name its types? | `clap` is a parameterized package, `clap[Plugin PluginKind]`, that takes the plugin type alone and reaches the other types through the associated aliases `Plugin.Main`, `Plugin.Dsp` and `Plugin.Main.Params` ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §2.6) |
| What may `clap` call on the plugin's types? | Exactly the requirements of four kinds that `clap` declares, `PluginKind`, `MainKind`, `DspKind` and `ParamsKind` (§3) |
| Where do the plugin's facts live? | On a plugin type of their own, which names the main widget and the DSP. The main widget holds no facts about CLAP, so other programs can use it (§3.1) |
| Is the main widget a value type or a reference type? | A value type: `MainKind` contains tessera's `gui$Widget`, which is within `Type`, so one widget serves both runners (§3.2) |
| Which types cross between the plugin's package and `clap`? | Only `core`, `gui` and `clapinfo` types. The plugin's package cannot import its own instance of `clap`, so every requirement names types both sides can import, and `clapinfo` holds the two types `clap` adds to them (§3.5) |
| How does the host get the plugin's facts? | From associated constants: `Plugin.id`, `Plugin.name` and the other descriptor facts, and the parameter list `Plugin.Main.Params.list` of `clapinfo$Parameter` values (§4) |
| How does the DSP learn parameter values? | One value at a time, by parameter ID, through `automate`, for the host's automation and the user's edits alike (§6.2, §7.2) |
| How do notes reach the DSP? | As calls at their sample positions; clap splits each block at every note and parameter event (§6.2) |
| What does a saved project hold? | The parameter value, through `params:save()` and `Plugin.Main.Params.load(bytes)`, and the main widget's data, through `data` and `restore` (§9) |
| How do settings that are no parameters, such as the points of a curve, reach the DSP? | As bytes that the main widget returns from `data` and clap hands to the DSP's `receive` whenever they change (§9.2) |
| How does the GUI draw? | The main widget's `draw` method returns a `gui$Drawn`, and clap draws it into the host's window with tessera's renderer (§8) |
| How many frame exports? | One, `zane_clap_frame`. The host's timer calls it, and the frame takes every event since the previous frame. The main widget caches any state it needs between calls (§8.2) |
| How does clap report the start and the end of a drag? | The main widget lists the parameters whose widgets the user holds, through `held`, and clap turns each change of that list into a gesture event (§7.2) |
| How do the notes of an on-screen keyboard reach the DSP? | The main widget lists the notes that the user holds, through `playing`, and clap calls `noteOn` and `noteOff` for each change of that list (§7.4) |
| How do meters and scopes get their numbers? | The DSP returns them from `readings` after each block, and clap hands them to the main widget's `hear` before the next frame (§8.4) |
| Who reports GUI changes to the host? | clap, by comparing the main widget's parameters after `show` with its parameters after `draw` (§7.2) |

## 3. The types of a plugin

`clap` reaches the plugin's types only through the requirements of `PluginKind`, `MainKind`, `DspKind` and `ParamsKind` ([`generics.md`](https://github.com/zane-lang/spec/blob/main/spec/generics.md) §3.8, §3.11). A type satisfies a kind when its home package declares a match for each requirement ([`generics.md`](https://github.com/zane-lang/spec/blob/main/spec/generics.md) §3.12). A plugin type that does not satisfy `PluginKind`, or one of whose aliases names a type that does not satisfy `MainKind`, `DspKind` or `ParamsKind`, is a wrong-kind argument, which the compiler reports in the plugin package's `export` line and names the missing requirement ([`generics.md`](https://github.com/zane-lang/spec/blob/main/spec/generics.md) §3.6).

### 3.1 `PluginKind`

The plugin type names the plugin's parts and carries its facts as associated members (§4). `clap` makes no value of it, so a `struct` without fields is enough.

```zane
package clap[Plugin PluginKind];

import std.core$;
import tessera.gui;
import clapinfo;

kind PluginKind = Type;
alias PluginKind.Main = MainKind;
alias PluginKind.Dsp = DspKind;

PluginKind.id String;
// ... the other facts of §4.1
```

### 3.2 `MainKind`

The main widget is the GUI. It holds the plugin's controls, and its state lives as long as the plugin instance, also while the host keeps the window closed.

```zane
kind MainKind = gui$Widget;
alias MainKind.Params = ParamsKind;

MainKind();
MainKind.Params params(this MainKind);
Unit show(this MainKind, shown MainKind.Params) mut;
List[Int] held(this MainKind);
List[U8] data(this MainKind);
Unit restore(this MainKind, data List[U8]) mut;
List[clapinfo$Note] playing(this MainKind);
Unit hear(this MainKind, readings List[F32]) mut;
```

| Requirement | `clap` calls it when |
| --- | --- |
| `MainKind()` | The host creates the plugin instance |
| `draw`, from `gui$Widget` | The host's timer fires while the window is open (§8.2) |
| `size`, from `gui$Widget` | Never: the host sets the window's size. A parent calls it when another widget holds the main widget |
| `params` | Before and after each frame, to find the parameters that the user edited in it (§7.2) |
| `show` | Before each frame, with the current values (§7.1) |
| `held` | After each frame, to find the parameters whose widgets the user holds (§7.2) |
| `data` | After the main widget is made, after each frame, and after `restore`, to find the settings that a project saves besides the parameters (§9.2) |
| `restore` | The host loads a state (§9) |
| `playing` | After each frame, to find the notes that the user holds on the widget's own keyboard (§7.4) |
| `hear` | Before each frame, with the DSP's readings after the last block (§8.4) |

`gui$Widget` is the kind that tessera's desktop runner and its containers take ([tessera's design](https://github.com/zane-lang/tessera/blob/main/docs/design.md) §6). A desktop program therefore runs the main widget with `desktop!run(Panel(), "Synth")`, and a widget such as `gui$Scroll` may hold it.

`gui$Widget` is within `Type`, so the main widget is a value type. A value type holds no reference-type field ([`types.md`](https://github.com/zane-lang/spec/blob/main/spec/types.md) §2.2), so a widget reaches foreign resources, such as images and fonts, through IDs into tables that tessera's renderer owns. The `Instance` that holds the main widget is a reference type (§5), so the widget lives in a field of it and keeps its place across calls.

### 3.3 `DspKind`

The DSP type renders audio on the host's audio thread. It is a reference type, so it may hold buffers, handles and other reference-type state.

```zane
kind DspKind = #Type;

DspKind(rate Float, maxFrames Int);
Unit automate(this DspKind, id Int, value Float) mut;
Unit receive(this DspKind, data List[U8]) mut;
Unit noteOn(this DspKind, key Int, channel Int, velocity Float) mut;
Unit noteOff(this DspKind, key Int, channel Int, velocity Float) mut;
Unit choke(this DspKind, key Int, channel Int) mut;
List[F32] render(this DspKind, frames Int, input List[F32]) mut;
Float value(this DspKind, id Int);
List[F32] readings(this DspKind);
```

| Requirement | `clap` calls it when |
| --- | --- |
| `DspKind(rate, maxFrames)` | The host activates the plugin, with the sample rate and the largest block size |
| `automate` | The parameter with the ID `id` changes: at a parameter event from the host, at its sample position (§6.2), at the start of a block when the user edited it or the host loaded a state (§7.1), and once for each parameter after activation |
| `receive` | The main widget's data changed (§9.2): at the start of the next block, before the block's calls of `automate`, and once after activation and after a reset |
| `noteOn`, `noteOff`, `choke` | At a note event from the host, at its sample position (§6.2). `noteOn` and `noteOff` also at the start of a block, when the user played a note in the plugin's window (§7.4) |
| `render` | For each part of a block between events (§6.2) |
| `value` | At the end of each block, to read the value the DSP uses for each parameter (§7.1) |
| `readings` | At the end of each block, for the main widget's displays (§8.4) |

A host may end notes without naming each one: a `key` or a `channel` of -1 in `noteOff` and `choke` stands for every key or every channel. CLAP defines the number, and clap passes it on. A host may also give a note an ID and end it by the ID alone. The DSP knows a note by its key and its channel, so clap holds the last ID of each key and channel and passes on the key and the channel that belong to the ID.

A requirement of `DspKind` names no other kind ([`generics.md`](https://github.com/zane-lang/spec/blob/main/spec/generics.md) §3.11), so the DSP never receives a `Plugin.Main.Params` value. It receives every parameter value through `automate`, one value at a time, and reports each through `value`. It receives the main widget's data as bytes for the same reason. One verb therefore handles the host's automation and the user's edits, and the DSP type depends on no other type of the plugin.

`render` takes the part's length in sample frames and the main input port's samples as one `List[F32]`, the channels one after another, and returns the output port's samples in the same layout. The samples stay 32-bit floats, as the host passes them, so clap copies them without converting. The DSP's own package knows the plugin's channel counts, which it also declares on the plugin type (§4.1).

### 3.4 `ParamsKind`

The parameter type is a value with one field for each parameter. The GUI and the audio side each read the other's copy as a snapshot ([`concurrency.md`](https://github.com/zane-lang/spec/blob/main/spec/concurrency.md) §4.7). A snapshot of a flat value is one fixed-size copy, while a snapshot of a value with lists walks and copies the whole value, so a parameter type should hold no list.

```zane
kind ParamsKind = Type;

ParamsKind();
ParamsKind.load(bytes List[U8]);
Float value(this ParamsKind, id Int);
Unit set(this ParamsKind, id Int, value Float) mut;
List[U8] save(this ParamsKind);

ParamsKind.list List[clapinfo$Parameter];
```

| Requirement | Does |
| --- | --- |
| `ParamsKind()` | Makes the default values |
| `ParamsKind.load(bytes)` | Decodes saved values (§9) |
| `value` and `set` | Read and write the value of the parameter with the ID `id` |
| `save` | Encodes the values for a saved project (§9) |
| `ParamsKind.list` | Lists the parameters' facts, in the order the host lists the parameters (§4.2) |

The parameter list is an associated constant, so it belongs to the type and needs no value of it. `clap` reads it when the host loads the plugin's file, before any instance exists, and takes the parameter IDs from it wherever it walks every parameter (§6.2).

`clap` reaches a value of `Plugin.Main.Params` only through these requirements ([`generics.md`](https://github.com/zane-lang/spec/blob/main/spec/generics.md) §3.8), never through its fields, so `value` and `set` are how `clap` reads and writes one parameter. Adding a parameter takes a field, an entry in `list`, and one case each in `value` and `set`.

### 3.5 Only `core`, `gui` and `clapinfo` types cross

The plugin's package, `synth` in the examples, declares the matches for the requirements. It cannot import `clap`: every import of a parameterized package writes the package's full argument list ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §3.10), and the only list that makes sense, `clap[synth$Synth]`, names `synth`'s own type, so `synth` and `clap` would import each other. Every requirement therefore names only types that both packages import: `core`'s `Int`, `Float`, `Bool`, `String`, `F32`, `U8` and `List`, `gui`'s `Drawn`, `Input`, `Size` and `Px`, `clapinfo$Parameter` (§4.2) and `clapinfo$Note` (§7.4). `clapinfo` also holds the functions that write numbers as bytes and read them (§9.2). It is a plain package that takes no parameters, so `synth` and `clap` both import it.

### 3.6 An example plugin

```zane
package synth;

import std.core$;
import tessera.gui;
import clap.clapinfo;
import clap.widgets;

type Panel = struct { volume widgets$Knob[widgets$AudioStyle]; cutoff widgets$Knob[widgets$AudioStyle]; }
type Params = struct { volume Float; cutoff Float; }
type Dsp = #struct { _rate Float; _volume Float; _cutoff Float; }

type Synth = struct {}

alias Panel.Params = Params;
alias Synth.Main = Panel;
alias Synth.Dsp = Dsp;
Synth.id String("org.example.synth");
Synth.name String("Synth");
// ... the other facts of §4.1, the verbs of §3.2 to §3.4
```

### 3.7 The `widgets` package

`widgets` holds the controls and displays that audio plugins need and most other programs do not. General controls, such as buttons and text fields, belong to tessera's `gui`, and graphs of data and functions to its `plot`. Each widget follows tessera's protocol ([tessera's design](https://github.com/zane-lang/tessera/blob/main/docs/design.md) §3): it is a value `struct` with a `size` and a `draw` method, and it reports its value through a field.

| Group | Widgets |
| --- | --- |
| One value | `Knob`, `StripKnob`, `Fader`, `PitchWheel`, `ModWheel`, `ValueBox`, `ParamToggle`, `ParamSelect`, `PresetBar` |
| Every parameter | `ParamList` |
| Several values | `XYPad`, `Envelope`, `ModRange`, `ModMatrix`, `MultiSlider`, `StepSequencer` |
| Curves | `Curve`, `FilterCurve` |
| Notes | `Keyboard`, `PianoRoll` |
| Levels | `Meter`, `ReductionMeter`, `LoudnessMeter`, `Led`, `Marks` |
| Signals | `Waveform`, `Scope`, `Spectrum`, `Spectrogram`, `Goniometer`, `Tuner` |

`widgets` imports `gui`, `plot`, `clapinfo` and `signal`, and not `clap`. A plugin's package can therefore import it, although it cannot import `clap` (§3.5), and a desktop program can use a knob without building the CLAP code. A widget holds plain values and no parameter ID: the main widget copies the values between its widgets and `Plugin.Main.Params` in `params` and `show` (§3.2). `ParamList` is the exception. It takes `Plugin.Main.Params.list` and makes a control for each entry, so the main widget reads and writes its values by parameter ID, through `value` and `set`.

A control that the user drags has a `dragging` method, and a control with several values has a `held` method that returns the numbers of the values the user holds. The main widget builds the result of its own `held` from them (§3.2), and leaves a held widget alone in `show`.

The value of a control is a position from 0 to 1. A `widgets$Scale` maps the position to the parameter's value, and writes and reads the value as text. A scale is linear, stepped, in decibels or in hertz:

```zane
cutoff widgets$Scale = widgets$Scale.frequency(Float(20), Float(20000));
text String = cutoff:widgets$text(cutoff:widgets$value(Float(0.5)));   // "632 Hz"
```

Each widget takes its look from a style, as tessera's widgets do ([tessera's design](https://github.com/zane-lang/tessera/blob/main/docs/design.md) §5.7). `KnobStyle`, `DisplayStyle`, `MeterStyle`, `KeyStyle`, `RollStyle` and `ParamStyle` are kinds that list the colours and boxes that the widgets read. `AudioStyle` satisfies all of them and the kinds of tessera's own widgets, and it is the default: `widgets$Knob(0.5)` is a `widgets$Knob[widgets$AudioStyle]`. A plugin with a look of its own declares a style type and passes a value of it as the last argument.

`AudioStyle` also satisfies `plot$PlotStyle`, so a plot can look like the displays beside it. This example draws the graph of a waveshaper, whose list `heights` holds its output for inputs from -1 to 1. It needs the import `tessera.plot`:

```zane
line plot$Series = plot$Series.samples(heights, ~Float(1), Float(1)):plot$filledTo(Float(0));
shaper plot$Plot[widgets$AudioStyle] = plot$Plot(List([line]), widgets$AudioStyle());
```

### 3.8 The `signal` package

`signal` measures audio for the displays and computes the filters of an equalizer. It imports only std, so a DSP type can use it on the audio thread:

| Name | Does |
| --- | --- |
| `decibels`, `amplitude` | Convert between an amplitude and a level |
| `Peak` | Follows the peak level of a channel, for `widgets$Meter` |
| `Trail` | Keeps the last samples, for `widgets$Scope` and `widgets$Spectrum` |
| `Loudness` | Measures the momentary, short-term and integrated loudness in LUFS (ITU-R BS.1770), for `widgets$LoudnessMeter` |
| `Filter` | A second-order filter in one of the `FilterShape`s. `next` filters a sample, and `gainAt` returns the response that `widgets$FilterCurve` draws |
| `spectrum`, `pitch` | The level of each frequency, and the frequency of a tone, for `widgets$Spectrum` and `widgets$Tuner` |

## 4. The plugin's facts

### 4.1 The descriptor

`PluginKind` requires the plugin's fixed facts as associated constants:

```zane
PluginKind.id String;
PluginKind.name String;
PluginKind.vendor String;
PluginKind.url String;
PluginKind.version String;
PluginKind.description String;
PluginKind.features List[String];
PluginKind.inputs Int;
PluginKind.outputs Int;
PluginKind.notes Bool;
PluginKind.width gui$Px;
PluginKind.height gui$Px;
PluginKind.resizable Bool;
```

- `features` lists CLAP feature names, such as `"instrument"` and `"synthesizer"`.
- `inputs` and `outputs` are the channel counts of the main audio ports, where `0` means that the plugin has no such port.
- `notes` is whether the plugin has a note input port. A host sends notes only to a plugin that declares one, and shows the port to the user.
- `width`, `height` and `resizable` are the window's default size in logical pixels and whether the host may resize it.

`clap` assembles its own `Descriptor` value from these constants. The `Descriptor` type lives in `clap`, because only `clap` builds one.

### 4.2 The parameter list

`clapinfo`, a plain package that both the plugin's package and `clap` import (§3.5), declares the type of one parameter's facts. It also declares `clapinfo$Note` (§7.4).

```zane
package clapinfo;

import std.core$;

type Parameter = struct {
    id Int;
    name String;
    module String;
    min Float;
    max Float;
    default Float;
    stepped Bool;
    automatable Bool;
}

Parameter{
    id Int;
    name String;
    module String("");
    min Float;
    max Float;
    default Float;
    stepped Bool(false);
    automatable Bool(true);
} => init{id; name; module; min; max; default; stepped; automatable;}
```

A parameter's entry may leave out `module`, `stepped` and `automatable`, whose constructor entries give defaults ([`types.md`](https://github.com/zane-lang/spec/blob/main/spec/types.md) §3.3). The fields hold:

- `id`, the ID by which `clap` reads and writes the value (§3.4);
- `name`, the name a host shows;
- `module`, the group path a host shows the parameter under, such as `"Filter"`;
- `min`, `max` and `default`, the range and the default value;
- `stepped` and `automatable`, two flags.

The parameter type lists its parameters in one associated constant:

```zane
Params.list List([
    clapinfo$Parameter{id = 1; name = "Volume"; min = 0.0; max = 1.0; default = 0.8;},
    clapinfo$Parameter{id = 2; name = "Cutoff"; module = "Filter"; min = 20.0; max = 20000.0; default = 1000.0;}
]);
```

`clap` copies each entry into the parameter info it hands the host. The IDs are stable across plugin versions, because hosts save automation by ID. Each parameter has its own ID, from 0 to 4294967294, because CLAP holds an ID in 32 bits and reserves the largest number.

## 5. Objects and threads

clap keeps a plugin instance in two C-held objects ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §8.5), one for each of the host's threads:

```zane
type Instance = #struct {
    _main Plugin.Main;
    _request _Request;
    _data _Data;                // the main widget's data (§9.2)
    _window desktop$Embedded;   // the main widget's window, open or closed (§8.1)
    ...                         // the last frame's time, and what the host does not know yet
}

type _Data = struct {      // written by main-thread calls, read by process
    bytes List[U8];
    revision Int;          // the number of times the data changed
}

type _Request = struct {   // written by main-thread calls, read by process
    values Plugin.Main.Params;
    edits List[Int];       // the revision of each parameter's last edit (§7.1)
    loaded Int;            // the revision of the last state load
    revision Int;          // the last revision given out
    reported Int;          // the last revision whose edits clap has reported
    held List[Bool];       // whether the user holds each parameter's widget
    holds List[Int];       // the revision at which that last changed
    data Int;              // the revision of the `_Data` that belongs to the values
    playing List[clapinfo$Note]; // the notes that the user holds
    notes List[_Played];   // the note calls that the DSP may still need
}

type Audio = #struct {
    _dsp Plugin.Dsp;
    _shown _Shown;
    _data _Data;           // the data that the DSP received last
    _readings List[F32];   // the DSP's readings after the last block (§8.4)
    ...                    // the sample rate and the largest block size
}

type _Shown = struct {     // written by process, read by main-thread calls
    values Plugin.Main.Params;
    revision Int;          // the revision that the DSP has followed
}
```

The host creates the `Instance` when it creates the plugin instance, and an `Audio` each time it activates the plugin. It destroys the `Audio` when it deactivates the plugin. CLAP's threading rules match the host rule ([`concurrency.md`](https://github.com/zane-lang/spec/blob/main/spec/concurrency.md) §4.7):

| Object | Borrowed mutably by | Read as a snapshot by |
| --- | --- | --- |
| `Instance` | Main-thread calls: GUI, parameters while the plugin is inactive, state | `process`, which reads `_request` and `_data` |
| `Audio` | Audio-thread calls: `process`, and `flush` while the plugin is active | `zane_clap_follow`, which reads `_shown`, and `zane_clap_hear`, which reads `_readings` |

CLAP calls one main-thread function at a time and one audio-thread function at a time, so no two calls borrow one object mutably at once. CLAP destroys an object only while the plugin's other calls on it have returned: it deactivates the plugin only while the audio thread is idle, and destroys the instance only after deactivating it.

## 6. Exports

clap's C code implements CLAP's `clap_entry`, plugin factory, plugin functions and extensions, and calls the exported lambdas below. A plugin package that names an instance of `clap` in an `export` line puts them all into its dynamic library ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §8.3). Each lambda's C name starts with `zane_clap_`.

### 6.1 The C names

| C name | Subject and parameters | Thread | CLAP call |
| --- | --- | --- | --- |
| `zane_clap_factory_create` | none; returns `^Factory` | main | `clap_entry.init` |
| `zane_clap_factory_info` | `this Factory mut`; returns the descriptor and the parameters, as C-compatible values whose strings cross as byte lists | main | `clap_entry.init` |
| `zane_clap_factory_destroy` | `^Factory` | main | `clap_entry.deinit` |
| `zane_clap_create` | the capability `desktop$Windows`; returns `^Instance` | main | `create_plugin` |
| `zane_clap_destroy` | `^Instance` | main | `plugin.destroy` |
| `zane_clap_activate` | `this Instance`, the sample rate, the largest block size; returns `^Audio` | main | `plugin.activate` |
| `zane_clap_deactivate` | `^Audio` | main | `plugin.deactivate` |
| `zane_clap_process` | `this Audio mut`, `instance Instance`, the block; returns the samples and the reports | audio | `plugin.process`, and `params.flush` while active, as a block of 0 frames |
| `zane_clap_reset` | `this Audio mut` | audio | `plugin.reset` |
| `zane_clap_flush_inactive` | `this Instance mut`, the parameter events; returns the reports | main | `params.flush` while inactive |
| `zane_clap_follow` | `this Instance mut`, `audio Audio` | main | `params.get_value`, `state.save`, `plugin.deactivate` and the timer, before the call's own export, while active |
| `zane_clap_hear` | `this Instance mut`, `audio Audio` | main | the timer, before `zane_clap_frame`, while active |
| `zane_clap_value` | `this Instance`, a parameter ID | main | `params.get_value` |
| `zane_clap_save` | `this Instance mut`; returns the bytes of the parameters and of the main widget's data | main | `state.save` |
| `zane_clap_load` | `this Instance mut`, the bytes of the parameters and of the main widget's data | main | `state.load` |
| `zane_clap_gui_open` | `this Instance mut`, the parent window, a width and a height; returns why the window did not open, or an empty text | main | `gui.set_parent` |
| `zane_clap_gui_close` | `this Instance mut` | main | `gui.destroy`, and `plugin.destroy` while the window is open |
| `zane_clap_gui_resize` | `this Instance mut`, a width and a height | main | `gui.create`, with the default size, and `gui.set_size` |
| `zane_clap_gui_hide` | `this Instance mut`, whether to hide the window or to show it | main | `gui.create`, `gui.hide`, `gui.show` |
| `zane_clap_gui_scale` | `this Instance mut`; returns the scale | main | `gui.get_size`, `gui.set_size` |
| `zane_clap_gui_set_scale` | `this Instance mut`, the scale | main | `gui.set_scale` |
| `zane_clap_let_go` | `this Instance mut`; returns whether the host has an edit to learn of, and whether the main widget's data changed | main | `gui.hide` and the end of the GUI, before the window closes (§7.2) |
| `zane_clap_frame` | `this Instance mut`, the frame's time in nanoseconds; returns whether the host has an edit to learn of, whether the main widget's data changed, and why the GPU failed, or an empty text | main | the timer (§8.2) |

A `Factory` is a C-held object that holds the descriptor and the parameter list that `clap` assembles (§4), and their C-compatible copies. An exported lambda returns a value with lists only when its subject is `this T mut` ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §8.2), so the factory is what lets clap hand C the plugin's strings: `zane_clap_factory_info` returns them as byte lists that stay valid while the factory lives, and C copies them into the `clap_plugin_descriptor` and the parameter infos it keeps. A host may call `clap_entry.init` several times, so C counts the calls and destroys the factory when the last `deinit` has matched them.

The parent window crosses as an `I64` holding the native handle (`HWND`, `NSView *` or an X11 window ID). The saved bytes, the block's samples and its events cross as lists of C-compatible elements, as `zane_span` views ([`ffi.md`](https://github.com/zane-lang/spec/blob/main/spec/ffi.md) §3.3, §3.4). clap's C code converts the host's event list into a list of C-compatible event structs before the call, and copies the returned samples and output events into the host's buffers after it.

### 6.2 Processing a block

`zane_clap_process` handles one host block in four steps:

1. It compares the revision of `instance._data` with the revision of the data that the DSP received last, and the revision of `instance._request` with the revision in `this._shown`. When either differs, it reads the request and the data as snapshots. The main thread may change both between the two reads, so `process` follows them only when the request names the revision of the data, and otherwise leaves them to the next block. For new data, it calls `this._dsp!receive(data)` (§9.2). For a new request, it calls `this._dsp!automate(id, value)` for each parameter the user edited since, or for every parameter after a state load, and reports each edited one to the host (§7.2). It also calls `noteOn` and `noteOff` for the notes that the user started and ended in the window since (§7.4). Reading the revision alone copies no list, so a block without a change reads two numbers.
2. It splits the block at the sample position of every parameter event and note event from the host. For each part, it calls `this._dsp!render(frames, input)` with the part's length and input samples, then hands the DSP the events at the part's end: `automate` for a parameter event, and `noteOn`, `noteOff` or `choke` for a note event.
3. It joins the parts' output samples into the output it returns.
4. For each parameter in `Plugin.Main.Params.list`, it stores `this._dsp:value(id)` in `this._shown`. It then stores `this._dsp:readings()` (§8.4).

`zane_clap_reset` makes a new DSP, hands it the main widget's data through `receive` and each parameter's value from the current DSP through `automate`, and puts the new DSP in its place. A new DSP holds no voice, filter state or delay line, so `DspKind` needs no requirement for a reset.

Splitting the block makes automation and notes sample-accurate without asking the DSP type to track event positions. A block with no events is one part, and `render` sees the whole block. A part without frames calls no `render`. A `render` that returns too few samples is silent after them, and samples past the last channel's reach no port.

`zane_clap_activate` constructs the DSP with `Plugin.Dsp(rate, maxFrames)`, calls `receive` with the main widget's data and `automate` once for each parameter with its value in `this._request`, and starts `_shown.revision` at `_request.reported`. The DSP therefore starts from the values the GUI shows, and the first block reports the edits made before it.

## 7. Parameters

### 7.1 Three copies of the values

Three `Plugin.Main.Params` values carry a plugin's parameters:

- `instance._request.values` holds the current values that main-thread calls read and write. The host reads and saves them.
- `audio._shown.values` holds the values the DSP uses. `process` writes it at the end of each block.
- The main widget holds the values its widgets show. `clap` writes them through `show` and reads them through `params`.

Each frame in which the user edits a parameter, takes hold of a widget, lets go of one or plays a note, and each state load, has the next number as its *revision*. The request keeps the revision of each parameter's last edit and of the last load. `process` hands the DSP each edit and load whose revision is later than the revision in `audio._shown`, and then stores the request's revision there.

`zane_clap_follow` brings the main thread's values up to date with the DSP's, and so with the host's automation. It copies the value of each parameter from `audio._shown.values`, except a parameter whose last edit, or a load, has a later revision than the DSP has followed. The main thread's value of such a parameter is newer. clap's C code calls it before every main-thread call that reads the values, so the host reads and saves an edit before the next block has rendered it, and an automated value after the block that applied it.

### 7.2 The user's edits reach the host

A host records automation from the GUI only when the plugin reports each edit as an output event, so clap has to separate the user's edits from values that only follow the host. In each frame, clap

1. calls `this._main!show(values)` with the current values,
2. reads `this._main:params()`,
3. calls `this._main!draw(size, input)`,
4. reads `this._main:params()` again, and counts each parameter whose value differs between the two readings as edited.

`show` can change what the main widget holds, and only `draw` receives the user's input, so a difference between the readings comes from `draw`. Comparing the second reading with the values passed to `show`, or with the reading of the frame before, would give wrong edits in two cases:

- **The main widget rounds the value it shows.** A knob with steps that is shown 0.52 may hold 0.5. The value passed to `show` differs from both readings in every frame, but the readings equal each other, so clap counts no edit and the host's 0.52 stays.
- **The user holds a knob still while the host automates it.** The main widget ignores the shown value during the drag, so its value differs from the host's in every frame. Both readings hold the knob's value, so clap counts no edit and the host's value wins until the user moves the knob again.

An edit writes the main widget's value into the request and gives the parameter a new revision. While the plugin is active, the next block hands the value to the DSP and reports it to the host (§6.2). clap also calls the host's `request_flush`, so a host that is not processing calls `flush` and receives the report.

The host's `try_push` may fail, and the DSP follows the edit nevertheless. clap's C code then keeps the value and reports it again in the next block or flush. For each parameter it keeps the last such edit alone. A value that the host sets afterwards, or a state that it loads, replaces the edit, so clap drops the report.

A main widget must therefore change a parameter in `draw` only when the user edits it. A widget that animates a knob towards its shown value keeps the animated position in a field of its own, which `params` does not return.

A host groups the edits of one drag into one automation pass, and one step of its undo history, when the plugin marks the drag with *gesture* events. After each frame, clap calls `this._main:held()` and compares the IDs with those of the frame before. A new ID starts a gesture, and an ID that is gone ends it. An edit of a parameter that the user does not hold, such as a click on a switch, becomes a gesture of its own: clap reports its start, the value and its end together. The host's `try_push` may fail for any of the three events, and the next block or flush then continues with that event. When the user takes hold of the widget again before the host accepts the end, clap sends that end first, and then starts the next gesture.

A window that closes or hides during a drag receives no release of the mouse button. clap therefore runs one more frame before the window goes, whose only event is a release far outside the window. The widgets end their drags in it, and clap ends the gestures.

### 7.3 While the plugin is inactive

A host may read and set parameters while no `Audio` exists. `zane_clap_value` reads `instance._request.values` in both states. `zane_clap_flush_inactive` first returns the edits not reported yet, then writes the host's values into `instance._request.values`, and the next frame shows them. The next activation hands the values to the new DSP (§6.2).

### 7.4 Notes from the window

A plugin with an on-screen keyboard, such as `widgets$Keyboard`, plays the notes that the user holds on it. The main widget returns them from `playing` as values of this type:

```zane
type Note = struct {
    key Int;         // the MIDI key, where 60 is the middle C
    channel Int;     // from 0 to 15
    velocity Float;  // from 0 to 1
}
```

After each frame, clap compares the list with the list of the frame before. For each note that is new, it records a call of `noteOn`, and for each note that is gone, a call of `noteOff`. The next block makes the calls at its start, so the DSP handles these notes as it handles the host's. clap does not report them to the host, and a host therefore records none of them.

While the plugin is inactive, no DSP plays the notes. clap keeps the calls for a DSP that has not followed them yet. When more than 256 calls wait, clap keeps the last call of each note alone, so no note goes on after its end. A DSP plays no note that the user started before the activation.

## 8. The window

clap draws the main widget the way tessera's desktop runner does: it collects the window's events into a `gui$Input`, calls `main!draw(size, input)`, and draws the returned `gui$Drawn` with tessera's renderer. Only the window differs, because the host owns the parent window and the event loop.

### 8.1 The embedded view

tessera gives host-format libraries `desktop$Embedded`, a child view inside a native parent window ([tessera design](https://github.com/zane-lang/tessera/blob/main/docs/design.md) §6.2). The view collects the events since the last call into a `gui$Input`, and draws a `gui$Drawn` on the GPU. The view's C code queues the events, and the Zane side reads the queue, so no C code of the view calls a Zane function.

`zane_clap_create` declares the window capability `desktop$Windows` as a foreign variable, which an exported lambda may do ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §8.4), and stores a closed view in the `Instance`. `zane_clap_gui_open` opens the view in the host's window. The view closes and opens as often as the host destroys and creates the GUI, and the main widget in the `Instance` keeps its widgets.

The GUI embeds itself through the window API of its platform: `win32`, `cocoa` or `x11`. It has no floating window. A host without CLAP's timer-support extension gets no GUI, because clap has no other way to run frames.

### 8.2 One frame call

clap registers one timer with the host's timer-support extension when the window opens, at 16 milliseconds, which is about 60 frames a second. Each time the timer fires, clap's C code reads the platform's monotonic clock, calls `zane_clap_follow` and `zane_clap_hear` (while the plugin is active), and then calls `zane_clap_frame` with the reading as an `I64` of nanoseconds. `zane_clap_frame` converts the reading to seconds, the unit of `gui$Input`, and `view!input(time)` builds the input from that time, the time since the previous frame and every event that arrived since then. clap passes the window's current size, calls the main widget's `draw` once and draws the result. A widget reads the frame's time through `input:time()` and `input:delta()`, as under tessera's desktop runner ([tessera's design](https://github.com/zane-lang/tessera/blob/main/docs/design.md) §5.4), so the plugin reads no clock in Zane.

clap calls `draw` on every tick, with or without events, so a value that the host automates shows on the next tick. The view compares each drawing with the picture that it shows and leaves the GPU alone while the two are the same ([tessera's design](https://github.com/zane-lang/tessera/blob/main/docs/design.md) §5.4). A main widget that wants to skip the work of drawing too caches its last `gui$Drawn` in a field and returns it when nothing has changed. An animated widget, such as a meter, draws again on the next tick and advances by `input:delta()`. tessera's desktop runner calls `draw` less often while the picture rests. `Meter` therefore calls `gui$wake` while a peak's mark falls, because the mark's edges lie on whole pixels and several frames may show the same picture. `Spectrum` needs no request, because each step of its fall changes the picture. While the host hides the window, clap stops the timer and the main widget runs no frames.

When the GPU fails, clap writes the reason to the host's log, closes the window, stops the timer and calls the host's `closed`. The host may then destroy the GUI and create it again. The audio goes on without the window. clap does the same, without an entry in the log, when the host has destroyed the parent window before it calls `gui.destroy`: the view closes, and the next frame finds that out through `view!isOpen()`.

### 8.3 Size and scale

The host sets the window's size through `gui.set_size` and its scale through `gui.set_scale`. A host counts a size in physical pixels on Windows and X11, and in logical pixels on macOS, where the host sets no scale. clap's C code keeps the size in logical pixels, divides the host's sizes by the scale, and passes logical pixels to `draw`. A new scale therefore changes the physical size that `gui.get_size` returns, and the main widget draws the same layout. The default size and whether the host may resize the window come from the plugin type's facts (§4.1). A resizable window takes every size from 1 to 8192 pixels a side, and another window takes only its own.

### 8.4 Readings for the displays

A meter, a scope or a spectrum shows what the DSP computed. At the end of each block, `process` calls `this._dsp:readings()` and stores the result in the `Audio`. Before each frame, `zane_clap_hear` reads the list as a snapshot, and clap passes it to `this._main!hear(readings)`. The list is empty while the plugin is inactive, so a meter can fall to silence.

The readings are one list of `F32` numbers, and the plugin decides what each place holds. The DSP and the main widget are the plugin's own types, so both know the order. [`templates/gain`](../templates/gain) returns the level of each channel in decibels:

```zane
List[F32] readings(this Dsp) {
    levels List[F32] = List(F32);
    in(this._peaks) {
        (peak);
        levels!push(F32.round(signal$decibels(peak.level)));
    }
    return levels;
}
```

The host may process several blocks between two frames, or none. The main widget hears only the readings of the last block, so the DSP keeps what a display must not miss: `signal$Peak` holds a peak while it falls, and `signal$Trail` holds the last samples. Each block copies the list, so a DSP should return as few numbers as its displays draw.

## 9. State

### 9.1 The saved bytes

A saved state holds the bytes of `Plugin.Main.Params.save` and the bytes of the main widget's `data`. clap's C code writes the 8 bytes `zaneclap`, the size of each part in 8 bytes with the lowest byte first, then the first part and then the second.

`zane_clap_save` returns `instance._request.values:save()` and `instance._data.bytes`. Before it, clap's C code calls `zane_clap_follow` while the plugin is active (§7.1), so the saved project holds the host's automation and the user's edits, also when the host keeps the window closed.

`zane_clap_load` calls `this._main!restore(data)`, decodes the parameters with `Plugin.Main.Params.load(bytes)`, stores the result in `instance._request.values` and gives the load a revision. The next frame shows the loaded values. The next block hands the DSP the data through `receive` and all of the values through `automate` (§6.2), and reports none of them as an edit. clap's C code then calls the host's `rescan` with `CLAP_PARAM_RESCAN_VALUES`, on which the host reads the values again. `load` and `restore` decide what bytes they cannot read become, such as the defaults of `Plugin.Main.Params()`; versioning the two formats is the plugin author's job. A load also discards the edits that clap has not reported yet. When the state does not begin with `zaneclap`, the sizes do not fit the state, or the stream fails to deliver it, `state.load` returns false and the current values stay.

### 9.2 Data besides the parameters

A parameter is one number that the host shows and automates. The points of a `widgets$Curve`, the steps of a `widgets$StepSequencer` and the amounts of a `widgets$ModMatrix` are settings too, but a user adds and removes points, while the list of parameters is fixed. The main widget returns such settings from `data`, as one list of bytes, and reads them back in `restore`. The DSP takes the same bytes in `receive`.

`clapinfo$bytesOf` writes a list of numbers as bytes, and `clapinfo$numbersOf` reads them. `widgets$curveNumbers` and `widgets$curvePoints` turn the points of a curve into numbers and back. A plugin whose main widget has a curve in its field `_curve` declares:

```zane
List[U8] data(this Shaper) => clapinfo$bytesOf(widgets$curveNumbers(this._curve.points));

Unit restore(this Shaper, data List[U8]) mut {
    points List[widgets$CurvePoint] = widgets$curvePoints(clapinfo$numbersOf(data));
    if(1 < points:size()) {
        this._curve.points = points;
    }
    return Unit();
}

Unit receive(this Dsp, data List[U8]) mut {
    this._points = widgets$curvePoints(clapinfo$numbersOf(data));
    return Unit();
}
```

The DSP reads the height of the curve with `widgets$curveAt(this._points, x)`. A plugin without such settings returns an empty list from `data`, and its `restore` and `receive` do nothing.

What `data` leaves out is lost when the project closes. The notes of a `widgets$PianoRoll` belong to the host's own clips, so a plugin leaves them out, and it leaves out what a user expects to start afresh, such as the open page or the scroll position.

After each frame, clap compares the bytes with those of the frame before. When they differ, it stores them with a new revision, and the next block hands them to the DSP. A drag of a point therefore changes the sound while the user drags. clap also calls the host's `mark_dirty`, which marks the project as changed. A host may add a step to its undo history for each call, so clap waits until the user releases the left mouse button, and a drag is one step.

`receive` runs on the audio thread, except after activation. It reads the bytes and must not read files or wait. `data` runs in each frame, so a main widget with much data keeps the bytes in a field and writes them again only after a change.

## 10. Testing

The `clap` repository's test package plays a host. It declares a fake plugin type whose aliases name a fake main widget and a fake DSP, names `clap[...]` over the fake plugin in an `export` line, and its C code calls the exported lambdas the way a host does ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §7.2):

- create an instance, activate it and process blocks of known input, then compare the output with the fake DSP's expected samples;
- send parameter and note events inside a block and check that the fake DSP's `automate` and note calls arrive at the right sample positions;
- edit the fake widget's values in a frame and check the output events and the `automate` calls;
- show the fake widget a value that it rounds, and hold its knob still while the host automates the parameter, and check that neither counts as an edit (§7.2);
- hold the fake widget's knob, let go of it and refuse events, and check the gesture events (§7.2);
- play a note in a frame, and check the calls that the fake DSP receives (§7.4);
- check that the main widget hears the fake DSP's readings (§8.4);
- change the fake widget's data in a frame, in a drag and by a load, and check the bytes that the fake DSP receives and the calls of the host's `mark_dirty` (§9.2);
- save and load state, check that the values and the data survive the round trip, and check that the plugin refuses a state that ends too early.

The checks of the parameters run frames without a window. The checks of the window run on Linux and Windows: the fake host opens an X11 or a Win32 window, embeds the GUI through CLAP's `gui` extension and fires the timer. It sends the view clicks, reads the pixels that its window shows, hides the GUI during a drag, resizes, scales, closes and reopens it, and opens the windows of two instances at once. On Linux they need an X11 display, which may be Xvfb, and a Vulkan driver, which may be Mesa's software driver. On Windows they need a desktop session and the graphics driver that Windows brings.

The test package `test/widgets` draws the widgets with tessera's CPU renderer, compares the images with golden images, and sends the widgets clicks and drags. The test package `test/signal` measures tones and noise whose results are known. Neither needs a window.

A gain plugin with a meter in `templates/gain` serves as an example and as the template of `zane new`, and CI runs it through [clap-validator](https://github.com/free-audio/clap-validator).

## 11. Implementation order

1. `clapinfo$Parameter`, then `PluginKind`, `MainKind`, `DspKind`, `ParamsKind` and the descriptor.
2. The factory and the instance, enough for a host to list the plugin.
3. Processing: activation, blocks, notes and sample-accurate automation, tested by the test package's fake host.
4. Parameters and state, with the GUI-change reports.
5. The embedded window and the frame timer.

clap relies on these language features:

| Feature | Needed for | Spec home |
| --- | --- | --- |
| Parameterized packages | `clap[Plugin PluginKind]` | [`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §2.6 |
| Associated members | The plugin's facts and the `Main`, `Dsp` and `Params` aliases | [`types.md`](https://github.com/zane-lang/spec/blob/main/spec/types.md) §3.4 |
| Kinds with requirements and veiled values | Calling the plugin's verbs inside `clap` | [`generics.md`](https://github.com/zane-lang/spec/blob/main/spec/generics.md) §3.8, §3.11 |
| Plugin packages, exported lambdas and C-held objects | Every export | [`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §8 |
| Several calls on C-held objects at once | The main thread and the audio thread calling one instance | [`concurrency.md`](https://github.com/zane-lang/spec/blob/main/spec/concurrency.md) §4.7 |
| Lists of C-compatible structs crossing as `zane_span` | Blocks, events, saved bytes and descriptor strings | [`ffi.md`](https://github.com/zane-lang/spec/blob/main/spec/ffi.md) §3.3, §3.4 |
| Test packages with `export` lines | The fake host | [`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §7.2 |

The compiler implements all of them. Since v0.68, a host on Linux can also load any number of clap plugins into one process.
