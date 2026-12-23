/* What the C files of clap share. */
#ifndef ZANE_CLAP_PLUGIN_H
#define ZANE_CLAP_PLUGIN_H

#include <clap/clap.h>

#include "exports.h"

/* The plugin's facts, copied into the forms the host reads. entry.c fills
   them in clap_entry.init and frees them in clap_entry.deinit. */
typedef struct {
  clap_plugin_descriptor_t descriptor;
  uint32_t inputs, outputs;
  bool notes;
  clap_param_info_t *parameters;
  uint32_t parameter_count;
} zane_clap_plugin_facts;

extern zane_clap_plugin_facts zane_clap_plugin_info;

/* A new instance of the plugin for `host`, or null when no memory is left. */
const clap_plugin_t *zane_clap_plugin_new(const clap_host_t *host);

enum { ZANE_CLAP_CHANNELS = 16, ZANE_CLAP_KEYS = 128 };

/* One plugin instance. */
typedef struct {
  clap_plugin_t plugin;
  const clap_host_t *host;
  const clap_host_params_t *host_params; /* null when the host has none */
  void *instance;                        /* the `Instance` of design §5 */
  void *audio; /* the `Audio`, or null while the plugin is inactive */
  uint32_t max_frames;
  float *input; /* max_frames samples for each input channel */
  zane_clap_event *events;
  uint32_t event_capacity;
  /* The ID that the host gave the last note of each channel and key, plus 1,
     or 0 for a note without one. */
  uint32_t note_ids[ZANE_CLAP_CHANNELS][ZANE_CLAP_KEYS];
} zane_clap_plugin;

zane_clap_plugin *zane_clap_state_of(const clap_plugin_t *plugin);

/* While the plugin is active, hands the instance the values the DSP uses.
   Called on the main thread before clap reads the instance's values. */
void zane_clap_sync(zane_clap_plugin *state);

/* Runs one frame of the app at `time` nanoseconds. */
void zane_clap_plugin_frame(const clap_plugin_t *plugin, double width, double height,
                            int64_t time);

/* The parameter whose ID is `id`, or null. */
const clap_param_info_t *zane_clap_parameter(clap_id id);

/* `value` as the parameter takes it. A host may send any number for a stepped
   parameter, and CLAP has the plugin cut it to a whole one. */
double zane_clap_accepted(const clap_param_info_t *parameter, double value);

/* Converts the host's events into `state->events`. Returns their number, or
   -1 when no memory is left. The list grows only for a call with more events
   than each one before it. */
int64_t zane_clap_convert(zane_clap_plugin *state, const clap_input_events_t *in);

/* Sends the host an event for each zane_clap_report in `reports`. */
void zane_clap_report_all(zane_clap_list reports, const clap_output_events_t *out);

extern const clap_plugin_params_t zane_clap_params;
extern const clap_plugin_state_t zane_clap_saved_state;

#endif
