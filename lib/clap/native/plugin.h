/* What the C files of clap share. */
#ifndef ZANE_CLAP_PLUGIN_H
#define ZANE_CLAP_PLUGIN_H

#include <stdatomic.h>

#include <clap/clap.h>

#include "exports.h"

/* The plugin's facts, copied into the forms the host reads. entry.c fills
   them in clap_entry.init and frees them in clap_entry.deinit. */
typedef struct {
  clap_plugin_descriptor_t descriptor;
  uint32_t inputs, outputs;
  bool notes;
  double width, height; /* the window's default size in logical pixels */
  bool resizable;
  clap_param_info_t *parameters;
  uint32_t parameter_count;
} zane_clap_plugin_facts;

extern zane_clap_plugin_facts zane_clap_plugin_info;

/* A new instance of the plugin for `host`, or null when no memory is left. */
const clap_plugin_t *zane_clap_plugin_new(const clap_host_t *host);

enum { ZANE_CLAP_CHANNELS = 16, ZANE_CLAP_KEYS = 128 };

/* The state of a parameter that clap still has to send to the host: whether the
   user's last edit waits, its value, and whether the user holds the parameter's
   widget. `gesture` is whether clap has sent the start of a gesture without its
   end, and `ending` whether that gesture has to end before the next event. */
typedef struct {
  bool waiting;
  double value;
  bool held, gesture, ending;
} zane_clap_unreported;

/* One plugin instance. */
typedef struct {
  clap_plugin_t plugin;
  const clap_host_t *host;
  /* The host's extensions, each null when the host lacks it. */
  const clap_host_params_t *host_params;
  const clap_host_gui_t *host_gui;
  const clap_host_timer_support_t *host_timer;
  const clap_host_log_t *host_log;
  const clap_host_state_t *host_state;
  void *instance;                        /* the `Instance` of design §5 */
  void *audio; /* the `Audio`, or null while the plugin is inactive */
  uint32_t max_frames;
  float *input; /* max_frames samples for each input channel */
  zane_clap_event *events;
  uint32_t event_capacity;
  /* One for each parameter, and how many of them clap still has to send. The
     calls that convert events use both. */
  zane_clap_unreported *unreported;
  uint32_t unreported_count;
  /* Whether the host loaded a state since the last report. */
  atomic_bool loaded;
  /* Whether the host made the GUI, whether its window is open, and its size in
     logical pixels. */
  bool gui, window;
  double width, height;
  /* The host's timer, which calls clap for each frame while `ticking`. */
  clap_id timer;
  bool ticking;
  /* The ID that the host gave the last note of each channel and key, plus 1,
     or 0 for a note without one. */
  uint32_t note_ids[ZANE_CLAP_CHANNELS][ZANE_CLAP_KEYS];
} zane_clap_plugin;

zane_clap_plugin *zane_clap_state_of(const clap_plugin_t *plugin);

/* While the plugin is active, hands the instance the values the DSP uses.
   Called on the main thread before clap reads the instance's values. */
void zane_clap_sync(zane_clap_plugin *state);

/* Writes `text` into the `capacity` bytes at `out`, with a NUL byte at the
   end. A text that does not fit loses its last characters, each one whole. */
void zane_clap_fill(char *out, size_t capacity, zane_clap_text text);

/* Hands the host an error message for its log. */
void zane_clap_log(zane_clap_plugin *state, zane_clap_text message);

/* Runs one frame of the main widget and draws it into the window, if one is
   open. */
void zane_clap_plugin_frame(const clap_plugin_t *plugin);

/* Closes the GUI, if the host made one. */
void zane_clap_gui_end(zane_clap_plugin *state);

/* The parameter whose ID is `id`, or null. */
const clap_param_info_t *zane_clap_parameter(clap_id id);

/* `value` as the parameter takes it. A host may send any number for a stepped
   parameter, and CLAP has the plugin cut it to a whole one. */
double zane_clap_accepted(const clap_param_info_t *parameter, double value);

/* Converts the host's events into `state->events`. Returns their number, or
   -1 when no memory is left. The list grows only for a call with more events
   than each one before it. */
int64_t zane_clap_convert(zane_clap_plugin *state, const clap_input_events_t *in);

/* Sends the host an event for each zane_clap_report in `reports` and for each
   earlier one still waiting. `count` is the number of the call's
   events in `state->events`. */
void zane_clap_report_all(zane_clap_plugin *state, int64_t count, zane_clap_list reports,
                          const clap_output_events_t *out);

extern const clap_plugin_params_t zane_clap_params;
extern const clap_plugin_state_t zane_clap_saved_state;
extern const clap_plugin_gui_t zane_clap_gui;
extern const clap_plugin_timer_support_t zane_clap_timer;

#endif
