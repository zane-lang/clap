/* The C functions that clap's exported lambdas become (design §6.1), with
   the `struct`s that cross. Each `struct` has the fields of the Zane type
   its comment names, in the same order. */
#ifndef ZANE_CLAP_EXPORTS_H
#define ZANE_CLAP_EXPORTS_H

#include <stdbool.h>
#include <zane_ffi.h>

/* `List[T]`: a `zane_span` of elements. */
typedef struct { zane_span items; } zane_clap_list;

/* `_Text`: a list of `uint8_t`, without a NUL byte at the end. */
typedef struct { zane_clap_list bytes; } zane_clap_text;

/* `_ParameterFacts`, whose `default` is a keyword in C. */
typedef struct {
  int64_t id;
  zane_clap_text name, module;
  double min, max, initial;
  int64_t stepped, automatable;
} zane_clap_parameter_facts;

/* `_Facts` */
typedef struct {
  zane_clap_text id, name, vendor, url, version, description;
  zane_clap_list features; /* of zane_clap_text */
  int64_t inputs, outputs, notes;
  double width, height;
  int64_t resizable;
  zane_clap_list parameters; /* of zane_clap_parameter_facts */
} zane_clap_facts;

/* The lists in the facts stay valid until zane_clap_factory_destroy. */
void *zane_clap_factory_create(void);
zane_clap_facts zane_clap_factory_info(void *factory);
void zane_clap_factory_destroy(void *factory);

void *zane_clap_create(void);
void zane_clap_destroy(void *instance);

/* The numbers of `_Event`'s actions. */
enum { ZANE_CLAP_AUTOMATION, ZANE_CLAP_NOTE_ON, ZANE_CLAP_NOTE_OFF, ZANE_CLAP_CHOKE };

/* `_Event` */
typedef struct {
  int64_t action, time, id, channel;
  double value;
} zane_clap_event;

/* `_Report`: whether the user edited the parameter, its value, and whether the
   user holds its widget. */
typedef struct {
  int64_t id;
  double value;
  int64_t edited, held;
} zane_clap_report;

/* `_Block` */
typedef struct {
  zane_clap_list samples; /* of float, one channel after another */
  zane_clap_list reports; /* of zane_clap_report */
} zane_clap_block;

void *zane_clap_activate(const void *instance, double rate, int64_t max_frames);
void zane_clap_deactivate(void *audio);
/* `input` holds `float` samples, one channel after another, and `events` holds zane_clap_event in the order of their times. The result
   stays valid until the next call with `audio`. */
zane_clap_block zane_clap_process(void *audio, const void *instance, int64_t frames,
                                  zane_clap_list input, zane_clap_list events);
void zane_clap_reset(void *audio);

/* Hands `instance` the parameter values that the DSP of `audio` uses. */
void zane_clap_follow(void *instance, const void *audio);
/* Hands `instance` the DSP's readings after the last block of `audio`. */
void zane_clap_hear(void *instance, const void *audio);
double zane_clap_value(const void *instance, int64_t id);
/* Sets the parameters while the plugin is inactive, and returns the
   zane_clap_report of each parameter that the user edited, took hold of or
   let go of and that no call reported before. */
zane_clap_list zane_clap_flush_inactive(void *instance, zane_clap_list events);
/* `_Saved`: the parameter values and the main widget's data, both lists of
   `uint8_t`. */
typedef struct {
  zane_clap_list params, data;
} zane_clap_saved;

/* The saved bytes stay valid until the next call that changes `instance`. */
zane_clap_saved zane_clap_save(void *instance);
void zane_clap_load(void *instance, zane_clap_list params, zane_clap_list data);

/* `_Change`: whether the host has an edit to learn of, and whether the main
   widget's data changed. */
typedef struct {
  int64_t edited, unsaved;
} zane_clap_change;

/* The main widget's window. Sizes are logical pixels. `zane_clap_gui_open`
   embeds it in the host's native window `parent` and returns an empty text, or
   why it could not. */
zane_clap_text zane_clap_gui_open(void *instance, int64_t parent, double width, double height);
/* Ends the user's drag, and returns the changes for the host. */
zane_clap_change zane_clap_let_go(void *instance);
void zane_clap_gui_close(void *instance);
void zane_clap_gui_resize(void *instance, double width, double height);
void zane_clap_gui_hide(void *instance, bool hidden);
/* The physical pixels per logical pixel. */
double zane_clap_gui_scale(void *instance);
void zane_clap_gui_set_scale(void *instance, double scale);

/* `_Frame`: the changes for the host, whether the window is open, and why the GPU
   could not draw it, or an empty text. */
typedef struct {
  zane_clap_change change;
  int64_t open;
  zane_clap_text failure;
} zane_clap_frame_result;

/* Runs one frame of the main widget at `time` nanoseconds. */
zane_clap_frame_result zane_clap_frame(void *instance, int64_t time);

#endif
