/* The parameters extension: the host lists, reads and sets the parameters. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "exports.h"
#include "plugin.h"

static uint32_t CLAP_ABI params_count(const clap_plugin_t *plugin) {
  (void)plugin;
  return zane_clap_plugin_info.parameter_count;
}

static bool CLAP_ABI params_info(const clap_plugin_t *plugin, uint32_t index,
                                 clap_param_info_t *info) {
  (void)plugin;
  if (index >= zane_clap_plugin_info.parameter_count) return false;
  *info = zane_clap_plugin_info.parameters[index];
  return true;
}

static bool CLAP_ABI params_value(const clap_plugin_t *plugin, clap_id id, double *value) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  if (zane_clap_parameter(id) == NULL) return false;
  zane_clap_sync(state);
  *value = zane_clap_value(state->instance, id);
  return true;
}

/* A stepped parameter's value is a whole number, and any other value has up
   to six significant digits. */
static bool CLAP_ABI params_to_text(const clap_plugin_t *plugin, clap_id id, double value,
                                    char *text, uint32_t capacity) {
  (void)plugin;
  const clap_param_info_t *parameter = zane_clap_parameter(id);
  if (parameter == NULL) return false;
  bool stepped = parameter->flags & CLAP_PARAM_IS_STEPPED;
  int size = snprintf(text, capacity, stepped ? "%.0f" : "%g",
                      zane_clap_accepted(parameter, value));
  return size >= 0 && (uint32_t)size < capacity;
}

static bool CLAP_ABI params_from_text(const clap_plugin_t *plugin, clap_id id,
                                      const char *text, double *value) {
  (void)plugin;
  const clap_param_info_t *parameter = zane_clap_parameter(id);
  if (parameter == NULL) return false;
  char *end;
  double number = strtod(text, &end);
  while (*end == ' ') end++;
  if (end == text || *end != '\0' || !isfinite(number)) return false;
  *value = zane_clap_accepted(parameter, number);
  return true;
}

/* CLAP calls it on the audio thread while the plugin is active, where it is a
   block without frames, and on the main thread otherwise. */
static void CLAP_ABI params_flush(const clap_plugin_t *plugin, const clap_input_events_t *in,
                                  const clap_output_events_t *out) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  int64_t count = zane_clap_convert(state, in);
  if (count < 0) return;
  zane_clap_list events = {{state->events, (size_t)count}}, none = {{NULL, 0}};
  zane_clap_list reports =
      state->audio != NULL
          ? zane_clap_process(state->audio, state->instance, 0, none, events).reports
          : zane_clap_flush_inactive(state->instance, events);
  zane_clap_report_all(state, count, reports, out);
}

const clap_plugin_params_t zane_clap_params = {
    .count = params_count,
    .get_info = params_info,
    .get_value = params_value,
    .value_to_text = params_to_text,
    .text_to_value = params_from_text,
    .flush = params_flush,
};
