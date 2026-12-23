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

/* `trunc` makes -0 of a number between -1 and 0, and adding 0 makes 0 of
   that. */
double zane_clap_accepted(const clap_param_info_t *parameter, double value) {
  return parameter->flags & CLAP_PARAM_IS_STEPPED ? trunc(value) + 0.0 : value;
}

/* Finds the channel and the key of the note that the host named `id`. */
static bool find_note(const zane_clap_plugin *state, int32_t id, int64_t *channel, int64_t *key) {
  for (int c = 0; c < ZANE_CLAP_CHANNELS; c++)
    for (int k = 0; k < ZANE_CLAP_KEYS; k++)
      if (state->note_ids[c][k] == (uint32_t)id + 1) {
        *channel = c;
        *key = k;
        return true;
      }
  return false;
}

/* Remembers the ID of a note that starts. Returns false when the host names no
   channel or no key for it. */
static bool start_note(zane_clap_plugin *state, const clap_event_note_t *note) {
  if (note->channel < 0 || note->channel >= ZANE_CLAP_CHANNELS || note->key < 0 || note->key >= ZANE_CLAP_KEYS) return false;
  int64_t channel, key;
  if (note->note_id >= 0 && find_note(state, note->note_id, &channel, &key)) state->note_ids[channel][key] = 0;
  state->note_ids[note->channel][note->key] = note->note_id < 0 ? 0 : (uint32_t)note->note_id + 1;
  return true;
}

/* Converts one host event. Returns false for an event the plugin leaves
   alone. */
static bool convert(zane_clap_plugin *state, const clap_event_header_t *header, zane_clap_event *event) {
  if (header->space_id != CLAP_CORE_EVENT_SPACE_ID) return false;
  event->time = header->time;
  switch (header->type) {
  case CLAP_EVENT_PARAM_VALUE: {
    const clap_event_param_value_t *change = (const void *)header;
    const clap_param_info_t *parameter = zane_clap_parameter(change->param_id);
    if (parameter == NULL || !isfinite(change->value)) return false;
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
    if (convert(state, in->get(in, i), &state->events[count])) count++;
  return count;
}

static void forget(zane_clap_plugin *state, uint32_t index) {
  if (state->unreported[index].waiting) state->unreported_count--;
  state->unreported[index].waiting = false;
}

static bool report(const clap_output_events_t *out, clap_id id, double value) {
  clap_event_param_value_t event = {
      .header = {.size = sizeof event,
                 .time = 0,
                 .space_id = CLAP_CORE_EVENT_SPACE_ID,
                 .type = CLAP_EVENT_PARAM_VALUE},
      .param_id = id,
      .note_id = -1,
      .port_index = -1,
      .channel = -1,
      .key = -1,
      .value = value,
  };
  return out->try_push(out, &event.header);
}

/* The index of the parameter whose ID is `id`, which exists. */
static uint32_t index_of(int64_t id) {
  return (uint32_t)(zane_clap_parameter((clap_id)id) - zane_clap_plugin_info.parameters);
}

void zane_clap_report_all(zane_clap_plugin *state, int64_t count, zane_clap_list reports,
                          const clap_output_events_t *out) {
  /* The loaded values replace every edit before them. */
  bool loaded = atomic_exchange(&state->loaded, false);
  for (uint32_t i = 0; loaded && i < zane_clap_plugin_info.parameter_count; i++) forget(state, i);

  const zane_clap_report *edits = reports.items.data;
  for (size_t i = 0; i < reports.items.count; i++) {
    zane_clap_unreported *edit = &state->unreported[index_of(edits[i].id)];
    if (!edit->waiting) state->unreported_count++;
    *edit = (zane_clap_unreported){.waiting = true, .value = edits[i].value};
  }
  if (state->unreported_count == 0) return;

  for (uint32_t i = 0; out != NULL && i < zane_clap_plugin_info.parameter_count; i++)
    if (state->unreported[i].waiting &&
        report(out, zane_clap_plugin_info.parameters[i].id, state->unreported[i].value))
      forget(state, i);

  /* The host's values of this call are later than the edits still waiting. */
  for (int64_t i = 0; state->unreported_count > 0 && i < count; i++)
    if (state->events[i].action == ZANE_CLAP_AUTOMATION) forget(state, index_of(state->events[i].id));
}
