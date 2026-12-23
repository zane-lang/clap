/* One plugin instance: the functions and extensions that the host calls. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "exports.h"
#include "plugin.h"

typedef struct {
  clap_plugin_t plugin;
  const clap_host_t *host;
  void *instance; /* the `Instance` of design §5 */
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

static void CLAP_ABI plugin_destroy(const clap_plugin_t *plugin) {
  plugin_state *state = state_of(plugin);
  zane_clap_destroy(state->instance);
  free(state);
}

/* clap processes no audio yet (design §11, step 3), so no host can activate
   the plugin. */
static bool CLAP_ABI plugin_activate(const clap_plugin_t *plugin, double rate,
                                     uint32_t min_frames, uint32_t max_frames) {
  (void)plugin, (void)rate, (void)min_frames, (void)max_frames;
  return false;
}

static void CLAP_ABI plugin_deactivate(const clap_plugin_t *plugin) { (void)plugin; }

static bool CLAP_ABI plugin_start(const clap_plugin_t *plugin) {
  (void)plugin;
  return false;
}

static void CLAP_ABI plugin_stop(const clap_plugin_t *plugin) { (void)plugin; }

static void CLAP_ABI plugin_reset(const clap_plugin_t *plugin) { (void)plugin; }

static clap_process_status CLAP_ABI plugin_process(const clap_plugin_t *plugin,
                                                   const clap_process_t *process) {
  (void)plugin, (void)process;
  return CLAP_PROCESS_ERROR;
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
