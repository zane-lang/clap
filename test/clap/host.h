/* A CLAP host for the tests. It reaches the plugin through the symbol
   `clap_entry` alone, as a host does that opens the plugin's file. */
#ifndef FAKE_HOST_H
#define FAKE_HOST_H

#include <stdbool.h>
#include <zane_ffi.h>

typedef struct fake_host fake_host;
extern fake_host fake_host_state;

/* clap_entry.init and deinit. */
bool host_open(fake_host *host);
void host_close(fake_host *host);

int64_t host_plugin_count(fake_host *host);
/* The descriptor's text number `field`: 0 the id, 1 the name, 2 the vendor,
   3 the URL, 4 the version and 5 the description. */
zane_bytes host_fact(fake_host *host, int64_t field);
int64_t host_feature_count(fake_host *host);
zane_bytes host_feature(fake_host *host, int64_t index);

/* Creates and initializes the plugin named `id`. Returns false when the
   factory gives none. */
bool host_create(fake_host *host, const char *id);
void host_destroy(fake_host *host);

/* The channels and the type of the audio port, or 0 and "" for none. */
int64_t host_port_channels(fake_host *host, bool is_input);
zane_bytes host_port_type(fake_host *host, bool is_input);
/* The number of note ports. */
int64_t host_note_ports(fake_host *host, bool is_input);

/* Activates the plugin for blocks of at most 64 frames at 48 kHz. */
bool host_activate(fake_host *host);
void host_deactivate(fake_host *host);
void host_reset(fake_host *host);

/* Adds an event to the next block. `action` is 0 for a note on, 1 for a note
   off and 2 for a choke. `id` names the note, or is -1. */
void host_automate(fake_host *host, int64_t time, int64_t id, double value);
void host_note(fake_host *host, int64_t action, int64_t time, int64_t id, int64_t key,
               int64_t channel, double velocity);

/* Processes a block in which frame i of channel c, both counted from 0, holds
   the sample 100 * (c + 1) + i. */
bool host_process(fake_host *host, int64_t frames);
/* A sample of the last block's output, both counted from 0. */
double host_sample(fake_host *host, int64_t channel, int64_t frame);

/* The number of parameter values the plugin sent during the last block or
   flush, and whether number `index` sets the parameter `id` to `value`. */
int64_t host_reports(fake_host *host);
bool host_reported(fake_host *host, int64_t index, int64_t id, double value);
/* Hands the plugin the added events without a block. */
void host_flush(fake_host *host);

/* The facts of the parameter at `index`, counted from 0. */
int64_t host_parameter_count(fake_host *host);
int64_t host_parameter_id(fake_host *host, int64_t index);
int64_t host_parameter_flags(fake_host *host, int64_t index);
double host_parameter_max(fake_host *host, int64_t index);
zane_bytes host_parameter_name(fake_host *host, int64_t index);
zane_bytes host_parameter_module(fake_host *host, int64_t index);
/* A parameter's value and its text, or -1 and "none" for an unknown ID. */
double host_value(fake_host *host, int64_t id);
zane_bytes host_to_text(fake_host *host, int64_t id, double value);
/* The value of `text`, or -1 when it holds none. */
double host_from_text(fake_host *host, int64_t id, const char *text);

/* Saves the plugin's state, loads the saved state, and empties it. */
bool host_save(fake_host *host);
bool host_load(fake_host *host);
void host_forget(fake_host *host);
/* How often the plugin asked the host to read the values again, and to
   flush. */
int64_t host_rescans(fake_host *host);
int64_t host_flush_requests(fake_host *host);

/* Runs one frame of the plugin's app in a window of this size. */
void host_frame(fake_host *host, double width, double height);

#endif
