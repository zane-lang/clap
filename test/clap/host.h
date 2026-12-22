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

#endif
