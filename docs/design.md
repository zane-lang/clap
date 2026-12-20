# clap design

This document records the design of the `clap` and `clapinfo` packages, the decisions behind it and the order of implementation. Nothing here is implemented yet.

## 1. Goals and scope

- A plugin author writes four types and one `export` line, and the build produces a CLAP plugin.
- The plugin's GUI is a [tessera](https://github.com/zane-lang/tessera) app. The same app type runs in tessera's desktop runner, so the plugin and the desktop program share one architecture: a passive app whose `frame` method returns draw commands, and a runner that draws them.
- The author writes no C. clap's own C code implements the CLAP interface and calls clap's exported lambdas.
- The plugin keeps CLAP's threading: the host's main thread makes the GUI calls and its audio thread processes audio, at the same time, on one plugin instance.

The first version supports one main audio input port and one main audio output port, note input, parameters, saved state and an embedded GUI. Other CLAP extensions, such as note output, latency reporting and voice info, come later.

## 2. Decisions

| Question | Decision |
| --- | --- |
| How does a plugin name its types? | `clap` is a parameterized package, `clap[App, Dsp, Info, Params]` ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §2.6) |
| Where do the types that a plugin's own code names live? | In `clapinfo`, a plain package, because the plugin's library cannot import an instance of `clap` that takes its own types (§4) |
| How does the host get the parameter list? | `Info():parameters()` returns a `List[clapinfo$Parameter]`; a `Params` value reads and writes a value by parameter ID (§3.4) |
| What does a saved project hold? | The `Params` value alone, through `params:save()` and `Params.load(bytes)` (§9) |
| How does the GUI draw? | The app's `frame` method returns a `gui$Drawn`, and clap draws it into the host's window with tessera's renderer (§8) |
| How many frame exports? | One. The host's timer calls it with every event since the last call, and the app caches any state it needs between calls (§8.2) |
| Who reports GUI changes to the host? | clap, by comparing the GUI's parameter requests across blocks (§7.2) |
| How does automation stay sample-accurate? | clap splits each block at every parameter event (§6.2) |

## 3. The four type parameters

`clap` calls a fixed set of verbs on each of its four type arguments. A type argument that lacks one of them is a compile-time error, reported where the type enters `clap`, in the plugin package's `export` line ([`generics.md`](https://github.com/zane-lang/spec/blob/main/spec/generics.md) §3.8).

### 3.1 `App`

The app is the GUI. It holds the widgets, and its state lives as long as the plugin instance, also while the host keeps the window closed.

| Verb | Called when |
| --- | --- |
| `App()` | The host creates the plugin instance |
| `gui$Drawn frame(this App, input gui$Input, size gui$Size) mut` | The host's timer fires while the window is open (§8.2) |
| `Params params(this App)` | After each frame, to read the values the GUI requests (§7.1) |
| `Unit show(this App, shown Params) mut` | Before each frame, with the values the audio side uses (§7.1), and after a state load (§9) |

`frame` is the method that tessera's desktop runner calls, with the same signature, so one app type serves both.

### 3.2 `Dsp`

The DSP type renders audio on the host's audio thread.

| Verb | Called when |
| --- | --- |
| `Dsp(rate Float, maxFrames Int, request Params)` | The host activates the plugin, with the sample rate, the largest block size, and the GUI's current request |
| `Unit follow(this Dsp, request Params) mut` | At the start of a block, when the GUI's request has changed since the last block (§7.2) |
| `Unit automate(this Dsp, id Int, value Float) mut` | At a parameter event from the host, at its sample position in the block (§6.2) |
| `List[F32] render(this Dsp, block clapinfo$Block) mut` | For each part of a block between parameter events (§6.2) |
| `Params params(this Dsp)` | At the end of each block, to read the values the DSP uses (§7.1) |

### 3.3 `Info`

The info type describes the plugin. clap constructs it on the host's main thread when the host loads the plugin's file, before any instance exists.

| Verb | Returns |
| --- | --- |
| `Info()` | The info value |
| `clapinfo$Descriptor descriptor(this Info)` | The plugin's ID, name, vendor, version, features, ports and window size (§4.1) |
| `List[clapinfo$Parameter] parameters(this Info)` | The plugin's parameters, in the order the host lists them (§4.2) |

### 3.4 `Params`

The parameter type is a flat value with one field for each parameter. The GUI and the audio side each read the other's copy as a snapshot ([`concurrency.md`](https://github.com/zane-lang/spec/blob/main/spec/concurrency.md) §4.7), and a snapshot of a flat value is one fixed-size copy, so `Params` holds no list.

| Verb | Does |
| --- | --- |
| `Params()` | Makes the default values |
| `Float value(this Params, id Int)` | Reads the value of the parameter with the ID `id` |
| `Unit set(this Params, id Int, value Float) mut` | Writes the value of the parameter with the ID `id` |
| `List[U8] save(this Params)` | Encodes the values for a saved project (§9) |
| `Params.load(bytes List[U8])` | Decodes saved values (§9) |

## 4. The `clapinfo` package

A plugin's library, `synth` in the examples, names the types its verbs take and return. It cannot import `clap`: every import of a parameterized package writes the package's full argument list ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §3.10), and the only list that makes sense, `clap[synth$Synth, ...]`, names `synth`'s own types, so `synth` and `clap` would import each other. Every type that both sides name therefore lives in `clapinfo`, which takes no parameters and which both `synth` and `clap` import.

### 4.1 `clapinfo$Descriptor`

A value struct with the plugin's fixed facts:

- `id`, `name`, `vendor`, `url`, `version` and `description`, each a `String`;
- `features`, a `List[String]` of CLAP feature names such as `"instrument"` and `"synthesizer"`;
- `inputs` and `outputs`, the channel counts of the main audio ports, where `0` means that the plugin has no such port;
- `width`, `height` and `resizable`, the window's default size in logical pixels (`gui$Px`) and whether the host may resize it.

### 4.2 `clapinfo$Parameter`

A value struct with one parameter's facts: its `id`, its `name`, its `module` (the group path a host shows it under, such as `"Filter"`), its `min`, `max` and `default` values, and two flags, `stepped` and `automatable`. The IDs are stable across plugin versions, because hosts save automation by ID.

### 4.3 `clapinfo$Block` and `clapinfo$Note`

A `clapinfo$Block` is one part of a host's audio block:

- `frames`, the number of sample frames in the part;
- `channels`, the main input port's channel count;
- `input`, the main input port's samples as one `List[F32]`, the channels one after another;
- `notes`, the note events of the part, each a `clapinfo$Note` with its sample position inside the part.

A `clapinfo$Note` holds the note event type (`on`, `off` or `choke`), its sample position, its key, its channel and its velocity.

`render` returns the output port's samples in the same layout: one `List[F32]`, the channels one after another. The samples stay 32-bit floats, as the host passes them, so clap copies them without converting.

## 5. Objects and threads

clap keeps a plugin instance in two C-held objects ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §8.5), one for each of the host's threads:

```zane
package clap[App Type, Dsp Type, Info Type, Params Type];

type Instance = #struct {
    app App;
    request Params;    // written by main-thread calls, read by process
    ...                // the open window, its size and its scale (§8)
}

type Audio = #struct {
    dsp Dsp;
    shown Params;      // written by process, read by main-thread calls
    followed Params;   // the request that the last block followed (§7.2)
}
```

The host creates the `Instance` when it creates the plugin instance, and an `Audio` each time it activates the plugin. It destroys the `Audio` when it deactivates the plugin. CLAP's threading rules match the host rule ([`concurrency.md`](https://github.com/zane-lang/spec/blob/main/spec/concurrency.md) §4.7):

| Object | Borrowed mutably by | Read as a snapshot by |
| --- | --- | --- |
| `Instance` | Main-thread calls: GUI, parameters while the plugin is inactive, state | `process`, which reads `request` |
| `Audio` | Audio-thread calls: `process`, and `flush` while the plugin is active | Main-thread calls, which read `shown` |

CLAP calls one main-thread function at a time and one audio-thread function at a time, so no two calls borrow one object mutably at once. CLAP destroys an object only while the plugin's other calls on it have returned: it deactivates the plugin only while the audio thread is idle, and destroys the instance only after deactivating it.

## 6. Exports

clap's C code implements CLAP's `clap_entry`, plugin factory, plugin functions and extensions, and calls the exported lambdas below. A plugin package that names an instance of `clap` in an `export` line puts them all into its dynamic library ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §8.3). Each lambda's C name starts with `zane_clap_`.

### 6.1 The C names

| C name | Subject and parameters | Thread | CLAP call |
| --- | --- | --- | --- |
| `zane_clap_factory_create` | none; returns `^Factory` | main | `clap_entry.init` |
| `zane_clap_factory_info` | `this Factory mut`; returns the descriptor and the parameters, as C-compatible values whose strings cross as byte lists | main | `clap_entry.init` |
| `zane_clap_factory_destroy` | `^Factory` | main | `clap_entry.deinit` |
| `zane_clap_create` | none; returns `^Instance` | main | `create_plugin` |
| `zane_clap_destroy` | `^Instance` | main | `plugin.destroy` |
| `zane_clap_activate` | `this Instance`, the sample rate, the largest block size; returns `^Audio` | main | `plugin.activate` |
| `zane_clap_deactivate` | `^Audio` | main | `plugin.deactivate` |
| `zane_clap_process` | `this Audio mut`, `instance Instance`, the block | audio | `plugin.process` |
| `zane_clap_flush` | `this Audio mut`, `instance Instance`, the parameter events | audio | `params.flush` while active |
| `zane_clap_flush_inactive` | `this Instance mut`, the parameter events | main | `params.flush` while inactive |
| `zane_clap_value` | `this Instance`, a parameter ID | main | `params.get_value` while inactive |
| `zane_clap_audio_value` | `this Audio`, a parameter ID | main | `params.get_value` while active |
| `zane_clap_save` | `this Instance mut`; returns the saved bytes | main | `state.save` |
| `zane_clap_load` | `this Instance mut`, the saved bytes | main | `state.load` |
| `zane_clap_gui_open` | `this Instance mut`, the parent window | main | `gui.create` and `gui.set_parent` |
| `zane_clap_gui_close` | `this Instance mut` | main | `gui.destroy` |
| `zane_clap_gui_resize` | `this Instance mut`, a width and a height | main | `gui.set_size`, `gui.adjust_size` |
| `zane_clap_gui_scale` | `this Instance mut`, the scale | main | `gui.set_scale` |
| `zane_clap_show` | `this Instance mut`, `audio Audio` | main | the timer, before a frame while active |
| `zane_clap_frame` | `this Instance mut`, the frame's time in nanoseconds | main | the timer (§8.2) |

A `Factory` is a C-held object that holds the `Info` value and the C-compatible copies of its descriptor and parameters. An exported lambda returns a value with lists only when its subject is `this T mut` ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §8.2), so the factory is what lets clap hand C the plugin's strings: `zane_clap_factory_info` returns them as byte lists that stay valid while the factory lives, and C copies them into the `clap_plugin_descriptor` and the parameter infos it keeps.

The parent window crosses as an `I64` holding the native handle (`HWND`, `NSView *` or an X11 window ID). The saved bytes, the block's samples and its events cross as lists of C-compatible elements, as `zane_span` views ([`ffi.md`](https://github.com/zane-lang/spec/blob/main/spec/ffi.md) §3.3, §3.4). clap's C code converts the host's event list into a list of C-compatible event structs before the call, and copies the returned samples and output events into the host's buffers after it.

### 6.2 Processing a block

`zane_clap_process` handles one host block in four steps:

1. It reads `instance.request` once, as a snapshot. When the request differs from `this.followed`, it reports each changed parameter to the host as an output event (§7.2), calls `this.dsp!follow(request)`, and stores the request in `this.followed`.
2. It splits the block at the sample position of every parameter event from the host. For each part, it calls `this.dsp!render(part)` with the part's input samples and notes, then calls `this.dsp!automate(id, value)` for the events at the part's end.
3. It joins the parts' output samples into the output it returns.
4. It stores `this.dsp:params()` in `this.shown`.

Splitting the block makes automation sample-accurate without asking the DSP type to track event positions. A block with no parameter events is one part, and `render` sees the whole block.

## 7. Parameters

### 7.1 Three copies of the values

Three `Params` values carry a plugin's parameter values between the threads:

- `instance.request` holds the values the GUI asks for. clap writes `this.app:params()` into it after each frame.
- `audio.shown` holds the values the DSP uses, after the GUI's requests and the host's automation. `process` writes it at the end of each block.
- `audio.followed` holds the request that the DSP last followed.

Before each frame, `zane_clap_show` reads `audio.shown` as a snapshot and calls `this.app!show(shown)`, so a knob follows the host's automation. The app decides how: a knob that the user is dragging may ignore the shown value until the drag ends.

### 7.2 GUI changes reach the host

A host records automation from the GUI only when the plugin reports each change as an output event. clap compares the GUI's request with `audio.followed`, the request of the previous block, and reports every parameter whose value differs, by ID, through the parameter list that `Info():parameters()` returns. Comparing with `audio.shown` instead would report a value the host had just automated as a GUI change, because the GUI's request still holds the old value until its next frame.

The first version reports a value change without gesture events. Gestures, which let a host group one drag into one automation pass, need the app to mark a drag's start and end, and come with a later version of the `App` verbs.

### 7.3 While the plugin is inactive

A host may read and set parameters while no `Audio` exists. `zane_clap_value` then reads `instance.request`, and `zane_clap_flush_inactive` writes the host's values into `instance.request` with `request!set(id, value)` and calls `this.app!show(request)`. The next activation passes the request to `Dsp(...)`.

## 8. The window

clap draws the app the way tessera's desktop runner does: it collects the window's events into a `gui$Input`, calls `app!frame(input, size)`, and draws the returned `gui$Drawn` with tessera's renderer. Only the window differs, because the host owns the parent window and the event loop.

### 8.1 What clap needs from `gui`

`gui` gives host-format libraries an embedded window: a `gui` handle type that opens a child view inside a native parent window, collects the view's events since the last call into a `gui$Input`, and draws a `gui$Drawn` into the view's WebGPU surface. tessera's pugl layer already embeds a view in a parent window ([tessera design](https://github.com/zane-lang/tessera/blob/main/docs/design.md) §8). Its C code queues pugl's events in C, and the Zane side reads the queue, so the embedded window calls no Zane function from C and needs no callback context.

`zane_clap_gui_open` declares the window capability as a foreign variable, which an exported lambda may do ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §8.4), opens the embedded window with it, and stores the window in the `Instance`.

### 8.2 One frame call

clap registers one timer with the host's timer-support extension when the window opens, at the display's refresh rate or 60 Hz. Each time the timer fires, clap's C code reads the platform's monotonic clock, calls `zane_clap_show` (while the plugin is active), and then calls `zane_clap_frame` with the reading as an `I64` of nanoseconds. `zane_clap_frame` puts the reading into the `gui$Input` with every event that arrived since the last frame, passes the window's current size, and calls `frame` once. A widget reads the frame's time through `input:time()` and `input:delta()`, as under tessera's desktop runner ([tessera's design](https://github.com/zane-lang/tessera/blob/main/docs/design.md) §5.4), so the plugin reads no clock in Zane.

clap calls `frame` on every tick, with or without events. An app that wants to skip work caches its last `gui$Drawn` in a field and returns it when nothing has changed. The `gui` package stays free of a damage model, and an animated widget, such as a meter, simply draws again on the next tick and advances by `input:delta()`.

### 8.3 Size and scale

The host sets the window's size through `gui.set_size` and its scale through `gui.set_scale`. clap stores both in the `Instance` and passes the size to `frame` in logical pixels. The default size and whether the host may resize the window come from the descriptor (§4.1).

## 9. State

`zane_clap_save` returns `instance.request:save()`. The request holds the GUI's values, which follow the host's automation through `show` (§7.1), so the saved project holds the values the user last saw.

`zane_clap_load` decodes the bytes with `Params.load(bytes)`, stores the result in `instance.request`, and calls `this.app!show(loaded)`, so the knobs show the loaded values. The next block's `follow` hands the loaded values to the DSP. `Params.load` decides what bytes it cannot read become, such as the defaults of `Params()`; versioning the saved format is the plugin author's job.

## 10. Testing

The `clap` repository's test package plays a host. It names an instance of `clap` over a fake app, DSP, info and parameter type in an `export` line, and its C code calls the exported lambdas the way a host does ([`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §7.2):

- create an instance, activate it and process blocks of known input, then compare the output with the fake DSP's expected samples;
- send parameter events inside a block and check that the fake DSP's `automate` calls arrive at the right sample positions;
- change the fake app's request and check the output events and the `follow` call;
- save and load state, and check that the values survive the round trip.

The GUI exports are tested headless through tessera's CPU rasterizer, which draws the fake app's `gui$Drawn` into an image that a golden-image test compares. A gain plugin in the repository's `bin/` serves as an example, and the test suite runs it through [clap-validator](https://github.com/free-audio/clap-validator).

## 11. Implementation order

1. `clapinfo`'s types.
2. The factory, the instance and the descriptor, enough for a host to list the plugin.
3. Processing: activation, blocks, notes and sample-accurate automation, tested by the test package's fake host.
4. Parameters and state, with the GUI-change reports.
5. The embedded window and the frame timer, once tessera's embedded window exists.

Every step waits on language features that the specification defines and the compiler does not yet implement:

| Feature | Needed for | Spec home |
| --- | --- | --- |
| Parameterized packages | `clap[App, Dsp, Info, Params]` | [`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §2.6 |
| Veiled values | Calling the four types' verbs inside `clap` | [`generics.md`](https://github.com/zane-lang/spec/blob/main/spec/generics.md) §3.8 |
| Plugin packages, exported lambdas and C-held objects | Every export | [`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §8 |
| Several calls on C-held objects at once | The main thread and the audio thread calling one instance | [`concurrency.md`](https://github.com/zane-lang/spec/blob/main/spec/concurrency.md) §4.7 |
| Lists of C-compatible structs crossing as `zane_span` | Blocks, events, saved bytes and descriptor strings | [`ffi.md`](https://github.com/zane-lang/spec/blob/main/spec/ffi.md) §3.3, §3.4 |
| Test packages with `export` lines | The fake host | [`packages.md`](https://github.com/zane-lang/spec/blob/main/spec/packages.md) §7.2 |
