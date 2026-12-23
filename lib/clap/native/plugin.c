/* One plugin instance: the functions and extensions that the host calls. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "exports.h"
#include "plugin.h"

zane_clap_plugin *zane_clap_state_of(const clap_plugin_t *plugin) {
  return plugin->plugin_data;
}

void zane_clap_sync(zane_clap_plugin *state) {
  if (state->audio != NULL) zane_clap_follow(state->instance, state->audio);
}

void zane_clap_log(zane_clap_plugin *state, zane_clap_text message) {
  char text[512];
  zane_clap_fill(text, sizeof text, message);
  if (state->host_log != NULL) state->host_log->log(state->host, CLAP_LOG_ERROR, text);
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
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  const clap_host_t *host = state->host;
  state->host_params = host->get_extension(host, CLAP_EXT_PARAMS);
  state->host_gui = host->get_extension(host, CLAP_EXT_GUI);
  state->host_timer = host->get_extension(host, CLAP_EXT_TIMER_SUPPORT);
  state->host_log = host->get_extension(host, CLAP_EXT_LOG);
  state->host_state = host->get_extension(host, CLAP_EXT_STATE);
  return true;
}

static void end_audio(zane_clap_plugin *state) {
  if (state->audio != NULL) zane_clap_deactivate(state->audio);
  free(state->input);
  state->audio = NULL;
  state->input = NULL;
}

static void CLAP_ABI plugin_destroy(const clap_plugin_t *plugin) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  /* The host takes no request from here on. */
  state->host_params = NULL;
  state->host_state = NULL;
  zane_clap_gui_end(state);
  end_audio(state);
  zane_clap_destroy(state->instance);
  free(state->events);
  free(state->unreported);
  free(state);
}

static bool CLAP_ABI plugin_activate(const clap_plugin_t *plugin, double rate,
                                     uint32_t min_frames, uint32_t max_frames) {
  (void)min_frames;
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  if (state->audio != NULL) return false;
  /* One sample more, so that a plugin without input still gets memory. */
  state->input = calloc((size_t)max_frames * zane_clap_plugin_info.inputs + 1, sizeof(float));
  if (state->input == NULL) return false;
  state->max_frames = max_frames;
  state->audio = zane_clap_activate(state->instance, rate, max_frames);
  return true;
}

static void CLAP_ABI plugin_deactivate(const clap_plugin_t *plugin) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  zane_clap_sync(state);
  end_audio(state);
}

static bool CLAP_ABI plugin_start(const clap_plugin_t *plugin) {
  return zane_clap_state_of(plugin)->audio != NULL;
}

static void CLAP_ABI plugin_stop(const clap_plugin_t *plugin) { (void)plugin; }

static void CLAP_ABI plugin_reset(const clap_plugin_t *plugin) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  if (state->audio != NULL) zane_clap_reset(state->audio);
}

/* Copies the main input port's samples into `state->input`, one channel after
   another. A channel the host leaves out is silent. */
static size_t gather(zane_clap_plugin *state, const clap_process_t *process) {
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
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  if (state->audio == NULL || process->frames_count > state->max_frames)
    return CLAP_PROCESS_ERROR;
  int64_t events = zane_clap_convert(state, process->in_events);
  if (events < 0) return CLAP_PROCESS_ERROR;
  size_t samples = gather(state, process);
  zane_clap_block block = zane_clap_process(
      state->audio, state->instance, process->frames_count,
      (zane_clap_list){{state->input, samples}},
      (zane_clap_list){{state->events, (size_t)events}});
  scatter(block.samples, process);
  zane_clap_report_all(state, events, block.reports, process->out_events);
  return CLAP_PROCESS_CONTINUE;
}

static const void *CLAP_ABI plugin_extension(const clap_plugin_t *plugin, const char *id) {
  (void)plugin;
  if (strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0) return &audio_ports;
  if (strcmp(id, CLAP_EXT_NOTE_PORTS) == 0) return &note_ports;
  if (strcmp(id, CLAP_EXT_PARAMS) == 0) return &zane_clap_params;
  if (strcmp(id, CLAP_EXT_STATE) == 0) return &zane_clap_saved_state;
  if (strcmp(id, CLAP_EXT_GUI) == 0) return &zane_clap_gui;
  if (strcmp(id, CLAP_EXT_TIMER_SUPPORT) == 0) return &zane_clap_timer;
  return NULL;
}

static void CLAP_ABI plugin_main_thread(const clap_plugin_t *plugin) { (void)plugin; }

const clap_plugin_t *zane_clap_plugin_new(const clap_host_t *host) {
  zane_clap_plugin *state = calloc(1, sizeof *state);
  if (state == NULL) return NULL;
  /* One more, so that a plugin without parameters still gets memory. */
  state->unreported = calloc((size_t)zane_clap_plugin_info.parameter_count + 1, sizeof *state->unreported);
  if (state->unreported == NULL) {
    free(state);
    return NULL;
  }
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
