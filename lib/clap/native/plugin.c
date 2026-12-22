/* One plugin instance: the functions and extensions that the host calls. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "exports.h"
#include "plugin.h"

enum { CHANNELS = 16, KEYS = 128 };

typedef struct {
  clap_plugin_t plugin;
  const clap_host_t *host;
  void *instance; /* the `Instance` of design §5 */
  void *audio;    /* the `Audio`, or null while the plugin is inactive */
  uint32_t max_frames;
  float *input; /* max_frames samples for each input channel */
  zane_clap_event *events;
  uint32_t event_capacity;
  /* The ID that the host gave the last note of each channel and key, plus 1,
     or 0 for a note without one. */
  uint32_t note_ids[CHANNELS][KEYS];
} plugin_state;

static plugin_state *state_of(const clap_plugin_t *plugin) {
  return plugin->plugin_data;
}

/* The audio ports: at most one in each direction. */

static uint32_t port_channels(bool is_input) {
  return is_input ? zane_clap_plugin_info.inputs : zane_clap_plugin_info.outputs;
}

static uint32_t CLAP_ABI audio_ports_count(const clap_plugin_t *plugin, bool is_input) {
  (void)plugin;
  return port_channels(is_input) > 0 ? 1 : 0;
}

static bool CLAP_ABI audio_ports_get(const clap_plugin_t *plugin, uint32_t index,
                                     bool is_input, clap_audio_port_info_t *info) {
  uint32_t channels = port_channels(is_input);
  if (index >= audio_ports_count(plugin, is_input)) return false;
  *info = (clap_audio_port_info_t){
      .id = is_input ? 0 : 1,
      .flags = CLAP_AUDIO_PORT_IS_MAIN,
      .channel_count = channels,
      .port_type = channels == 1   ? CLAP_PORT_MONO
                   : channels == 2 ? CLAP_PORT_STEREO
                                   : NULL,
      .in_place_pair = CLAP_INVALID_ID,
  };
  snprintf(info->name, sizeof info->name, "%s", is_input ? "Input" : "Output");
  return true;
}

static const clap_plugin_audio_ports_t audio_ports = {
    .count = audio_ports_count,
    .get = audio_ports_get,
};

/* The note port: one input, when the plugin takes notes. */

static uint32_t CLAP_ABI note_ports_count(const clap_plugin_t *plugin, bool is_input) {
  (void)plugin;
  return is_input && zane_clap_plugin_info.notes ? 1 : 0;
}

static bool CLAP_ABI note_ports_get(const clap_plugin_t *plugin, uint32_t index,
                                    bool is_input, clap_note_port_info_t *info) {
  if (index >= note_ports_count(plugin, is_input)) return false;
  *info = (clap_note_port_info_t){
      .id = 0,
      .supported_dialects = CLAP_NOTE_DIALECT_CLAP,
      .preferred_dialect = CLAP_NOTE_DIALECT_CLAP,
  };
  snprintf(info->name, sizeof info->name, "%s", "Notes");
  return true;
}

static const clap_plugin_note_ports_t note_ports = {
    .count = note_ports_count,
    .get = note_ports_get,
};

/* The plugin's functions. */

static bool CLAP_ABI plugin_init(const clap_plugin_t *plugin) {
  (void)plugin;
  return true;
}

static void end_audio(plugin_state *state) {
  if (state->audio != NULL) zane_clap_deactivate(state->audio);
  free(state->input);
  state->audio = NULL;
  state->input = NULL;
}

static void CLAP_ABI plugin_destroy(const clap_plugin_t *plugin) {
  plugin_state *state = state_of(plugin);
  end_audio(state);
  zane_clap_destroy(state->instance);
  free(state->events);
  free(state);
}

static bool CLAP_ABI plugin_activate(const clap_plugin_t *plugin, double rate,
                                     uint32_t min_frames, uint32_t max_frames) {
  (void)min_frames;
  plugin_state *state = state_of(plugin);
  if (state->audio != NULL) return false;
  /* One sample more, so that a plugin without input still gets memory. */
  state->input = calloc((size_t)max_frames * zane_clap_plugin_info.inputs + 1, sizeof(float));
  if (state->input == NULL) return false;
  state->max_frames = max_frames;
  state->audio = zane_clap_activate(state->instance, rate, max_frames);
  return true;
}

static void CLAP_ABI plugin_deactivate(const clap_plugin_t *plugin) {
  end_audio(state_of(plugin));
}

static bool CLAP_ABI plugin_start(const clap_plugin_t *plugin) {
  return state_of(plugin)->audio != NULL;
}

static void CLAP_ABI plugin_stop(const clap_plugin_t *plugin) { (void)plugin; }

static void CLAP_ABI plugin_reset(const clap_plugin_t *plugin) {
  plugin_state *state = state_of(plugin);
  if (state->audio != NULL) zane_clap_reset(state->audio);
}

/* The parameter whose ID is `id`, or null. */
static const clap_param_info_t *parameter_of(clap_id id) {
  for (uint32_t i = 0; i < zane_clap_plugin_info.parameter_count; i++)
    if (zane_clap_plugin_info.parameters[i].id == id) return &zane_clap_plugin_info.parameters[i];
  return NULL;
}

/* `value` as the parameter takes it. A host may send any number for a stepped
   parameter, and CLAP has the plugin cut it to a whole one. */
static double accepted(const clap_param_info_t *parameter, double value) {
  return parameter->flags & CLAP_PARAM_IS_STEPPED ? trunc(value) : value;
}

/* Finds the channel and the key of the note that the host named `id`. */
static bool find_note(const plugin_state *state, int32_t id, int64_t *channel, int64_t *key) {
  for (int c = 0; c < CHANNELS; c++)
    for (int k = 0; k < KEYS; k++)
      if (state->note_ids[c][k] == (uint32_t)id + 1) {
        *channel = c;
        *key = k;
        return true;
      }
  return false;
}

/* Remembers the ID of a note that starts. Returns false when the host names no
   channel or no key for it. */
static bool start_note(plugin_state *state, const clap_event_note_t *note) {
  if (note->channel < 0 || note->channel >= CHANNELS || note->key < 0 || note->key >= KEYS) return false;
  int64_t channel, key;
  if (note->note_id >= 0 && find_note(state, note->note_id, &channel, &key)) state->note_ids[channel][key] = 0;
  state->note_ids[note->channel][note->key] = note->note_id < 0 ? 0 : (uint32_t)note->note_id + 1;
  return true;
}

/* Converts one host event. Returns false for an event the plugin leaves
   alone. */
static bool convert(plugin_state *state, const clap_event_header_t *header, zane_clap_event *event) {
  if (header->space_id != CLAP_CORE_EVENT_SPACE_ID) return false;
  event->time = header->time;
  switch (header->type) {
  case CLAP_EVENT_PARAM_VALUE: {
    const clap_event_param_value_t *change = (const void *)header;
    const clap_param_info_t *parameter = parameter_of(change->param_id);
    if (parameter == NULL) return false;
    event->action = ZANE_CLAP_AUTOMATION;
    event->id = change->param_id;
    event->channel = 0;
    event->value = accepted(parameter, change->value);
    return true;
  }
  case CLAP_EVENT_NOTE_ON:
  case CLAP_EVENT_NOTE_OFF:
  case CLAP_EVENT_NOTE_CHOKE: {
    if (!zane_clap_plugin_info.notes) return false;
    const clap_event_note_t *note = (const void *)header;
    event->action = header->type == CLAP_EVENT_NOTE_ON    ? ZANE_CLAP_NOTE_ON
                  : header->type == CLAP_EVENT_NOTE_OFF ? ZANE_CLAP_NOTE_OFF
                                                        : ZANE_CLAP_CHOKE;
    event->id = note->key;
    event->channel = note->channel;
    event->value = note->velocity;
    if (header->type == CLAP_EVENT_NOTE_ON) return start_note(state, note);
    /* The DSP knows notes by channel and key, and a host may give the ID
       alone. */
    if (note->note_id >= 0 && (note->key < 0 || note->channel < 0))
      return find_note(state, note->note_id, &event->channel, &event->id);
    return true;
  }
  default:
    return false;
  }
}

/* Converts the host's events into `state->events`. Returns their number, or
   -1 when no memory is left. The list grows only for a block with more events
   than each one before it. */
static int64_t convert_all(plugin_state *state, const clap_input_events_t *in) {
  uint32_t size = in == NULL ? 0 : in->size(in);
  if (size > state->event_capacity) {
    zane_clap_event *grown = realloc(state->events, size * sizeof *grown);
    if (grown == NULL) return -1;
    state->events = grown;
    state->event_capacity = size;
  }
  int64_t count = 0;
  for (uint32_t i = 0; i < size; i++)
    if (convert(state, in->get(in, i), &state->events[count])) count++;
  return count;
}

/* Copies the main input port's samples into `state->input`, one channel after
   another. A channel the host leaves out is silent. */
static size_t gather(plugin_state *state, const clap_process_t *process) {
  uint32_t channels = zane_clap_plugin_info.inputs, frames = process->frames_count;
  const clap_audio_buffer_t *port =
      process->audio_inputs_count > 0 ? &process->audio_inputs[0] : NULL;
  for (uint32_t c = 0; c < channels; c++) {
    float *to = state->input + (size_t)c * frames;
    if (port != NULL && port->data32 != NULL && c < port->channel_count)
      memcpy(to, port->data32[c], frames * sizeof *to);
    else
      memset(to, 0, frames * sizeof *to);
  }
  return (size_t)channels * frames;
}

/* Copies `output`, one channel after another, into the host's main output
   port. */
static void scatter(zane_clap_list output, const clap_process_t *process) {
  uint32_t channels = zane_clap_plugin_info.outputs, frames = process->frames_count;
  if (process->audio_outputs_count == 0) return;
  clap_audio_buffer_t *port = &process->audio_outputs[0];
  if (port->data32 == NULL) return;
  const float *from = output.items.data;
  for (uint32_t c = 0; c < port->channel_count; c++) {
    if (c < channels && frames > 0)
      memcpy(port->data32[c], from + (size_t)c * frames, frames * sizeof *from);
    else
      memset(port->data32[c], 0, frames * sizeof *from);
  }
  port->constant_mask = 0;
}

static clap_process_status CLAP_ABI plugin_process(const clap_plugin_t *plugin,
                                                   const clap_process_t *process) {
  plugin_state *state = state_of(plugin);
  if (state->audio == NULL || process->frames_count > state->max_frames)
    return CLAP_PROCESS_ERROR;
  int64_t events = convert_all(state, process->in_events);
  if (events < 0) return CLAP_PROCESS_ERROR;
  size_t samples = gather(state, process);
  zane_clap_list output = zane_clap_process(
      state->audio, process->frames_count, (zane_clap_list){{state->input, samples}},
      (zane_clap_list){{state->events, (size_t)events}});
  scatter(output, process);
  return CLAP_PROCESS_CONTINUE;
}

static const void *CLAP_ABI plugin_extension(const clap_plugin_t *plugin, const char *id) {
  (void)plugin;
  if (strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0) return &audio_ports;
  if (strcmp(id, CLAP_EXT_NOTE_PORTS) == 0) return &note_ports;
  return NULL;
}

static void CLAP_ABI plugin_main_thread(const clap_plugin_t *plugin) { (void)plugin; }

const clap_plugin_t *zane_clap_plugin_new(const clap_host_t *host) {
  plugin_state *state = calloc(1, sizeof *state);
  if (state == NULL) return NULL;
  state->host = host;
  state->instance = zane_clap_create();
  state->plugin = (clap_plugin_t){
      .desc = &zane_clap_plugin_info.descriptor,
      .plugin_data = state,
      .init = plugin_init,
      .destroy = plugin_destroy,
      .activate = plugin_activate,
      .deactivate = plugin_deactivate,
      .start_processing = plugin_start,
      .stop_processing = plugin_stop,
      .reset = plugin_reset,
      .process = plugin_process,
      .get_extension = plugin_extension,
      .on_main_thread = plugin_main_thread,
  };
  return &state->plugin;
}
