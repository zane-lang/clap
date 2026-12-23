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

/* Whether clap has to send the host an event about a parameter. */
static bool differs(const zane_clap_unreported *edit) {
  return edit->waiting || edit->ending || edit->held != edit->gesture;
}

/* Starts or ends a gesture, which marks the edits of one drag. */
static bool mark(const clap_output_events_t *out, clap_id id, bool begins) {
  clap_event_param_gesture_t event = {
      .header = {.size = sizeof event,
                 .time = 0,
                 .space_id = CLAP_CORE_EVENT_SPACE_ID,
                 .type = begins ? CLAP_EVENT_PARAM_GESTURE_BEGIN : CLAP_EVENT_PARAM_GESTURE_END},
      .param_id = id,
  };
  return out->try_push(out, &event.header);
}

static bool change(const clap_output_events_t *out, clap_id id, double value) {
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

/* Sends the host the events that it lacks about a parameter. An edit without a
   drag, such as a click on a switch, becomes a gesture of its own. The host's
   `try_push` may fail for any of the events, and the next call then goes on from
   there. */
static void report(zane_clap_unreported *edit, clap_id id, const clap_output_events_t *out) {
  if (edit->ending) {
    if (!mark(out, id, false)) return;
    edit->ending = edit->gesture = false;
  }
  if ((edit->held || edit->waiting) && !edit->gesture) {
    if (!mark(out, id, true)) return;
    edit->gesture = true;
  }
  if (edit->waiting) {
    if (!change(out, id, edit->value)) return;
    edit->waiting = false;
  }
  if (!edit->held && edit->gesture && mark(out, id, false)) edit->gesture = false;
}

/* The index of the parameter whose ID is `id`, which exists. */
static uint32_t index_of(int64_t id) {
  return (uint32_t)(zane_clap_parameter((clap_id)id) - zane_clap_plugin_info.parameters);
}

static void count_unreported(zane_clap_plugin *state) {
  state->unreported_count = 0;
  for (uint32_t i = 0; i < zane_clap_plugin_info.parameter_count; i++)
    if (differs(&state->unreported[i])) state->unreported_count++;
}

void zane_clap_report_all(zane_clap_plugin *state, int64_t count, zane_clap_list reports,
                          const clap_output_events_t *out) {
  bool loaded = atomic_exchange(&state->loaded, false);
  if (!loaded && reports.items.count == 0 && state->unreported_count == 0) return;

  /* The loaded values replace every edit before them. */
  uint32_t parameters = zane_clap_plugin_info.parameter_count;
  for (uint32_t i = 0; loaded && i < parameters; i++) state->unreported[i].waiting = false;

  const zane_clap_report *edits = reports.items.data;
  for (size_t i = 0; i < reports.items.count; i++) {
    zane_clap_unreported *edit = &state->unreported[index_of(edits[i].id)];
    /* `try_push` failed for the end of the last drag, and the user acts again. */
    if (edit->gesture && !edit->held && (edits[i].held || edits[i].edited)) edit->ending = true;
    edit->held = edits[i].held;
    if (!edits[i].edited) continue;
    edit->waiting = true;
    edit->value = edits[i].value;
  }

  for (uint32_t i = 0; out != NULL && i < parameters; i++)
    report(&state->unreported[i], zane_clap_plugin_info.parameters[i].id, out);

  /* The host's values of this call are later than the edits still waiting. */
  for (int64_t i = 0; i < count; i++)
    if (state->events[i].action == ZANE_CLAP_AUTOMATION) state->unreported[index_of(state->events[i].id)].waiting = false;
  count_unreported(state);
}
