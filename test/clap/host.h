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

#endif
