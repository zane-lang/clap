/* The events that cross between the host and clap's Zane code. */

#include <math.h>
#include <stdlib.h>

#include "exports.h"
#include "plugin.h"

const clap_param_info_t *zane_clap_parameter(clap_id id) {
  for (uint32_t i = 0; i < zane_clap_plugin_info.parameter_count; i++)
    if (zane_clap_plugin_info.parameters[i].id == id) return &zane_clap_plugin_info.parameters[i];
  return NULL;
}

double zane_clap_accepted(const clap_param_info_t *parameter, double value) {
  return parameter->flags & CLAP_PARAM_IS_STEPPED ? trunc(value) : value;
}

/* Converts one host event. Returns false for an event the plugin leaves
   alone. */
static bool convert(const clap_event_header_t *header, zane_clap_event *event) {
  if (header->space_id != CLAP_CORE_EVENT_SPACE_ID) return false;
  event->time = header->time;
  switch (header->type) {
  case CLAP_EVENT_PARAM_VALUE: {
    const clap_event_param_value_t *change = (const void *)header;
    const clap_param_info_t *parameter = zane_clap_parameter(change->param_id);
    if (parameter == NULL) return false;
    event->action = ZANE_CLAP_AUTOMATION;
    event->id = change->param_id;
    event->channel = 0;
    event->value = zane_clap_accepted(parameter, change->value);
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
    return true;
  }
  default:
    return false;
  }
}

int64_t zane_clap_convert(zane_clap_plugin *state, const clap_input_events_t *in) {
  uint32_t size = in == NULL ? 0 : in->size(in);
  if (size > state->event_capacity) {
    zane_clap_event *grown = realloc(state->events, size * sizeof *grown);
    if (grown == NULL) return -1;
    state->events = grown;
    state->event_capacity = size;
  }
  int64_t count = 0;
  for (uint32_t i = 0; i < size; i++)
    if (convert(in->get(in, i), &state->events[count])) count++;
  return count;
}

void zane_clap_report_all(zane_clap_list reports, const clap_output_events_t *out) {
  const zane_clap_report *report = reports.items.data;
  if (out == NULL) return;
  for (size_t i = 0; i < reports.items.count; i++) {
    clap_event_param_value_t event = {
        .header = {.size = sizeof event,
                   .time = 0,
                   .space_id = CLAP_CORE_EVENT_SPACE_ID,
                   .type = CLAP_EVENT_PARAM_VALUE},
        .param_id = (clap_id)report[i].id,
        .note_id = -1,
        .port_index = -1,
        .channel = -1,
        .key = -1,
        .value = report[i].value,
    };
    out->try_push(out, &event.header);
  }
}
