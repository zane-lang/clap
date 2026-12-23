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
/* The events of the last block or flush, one letter each: `b` and `e` for the
   start and the end of a gesture, and `v` for a value. */
zane_bytes host_told(fake_host *host);
/* Refuses the plugin's events and timers from now on, or takes them again. */
void host_refuses(fake_host *host, bool refuses);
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
/* Takes the last `bytes` bytes from the saved state. */
void host_blank(fake_host *host, int64_t bytes);
void host_cut(fake_host *host, int64_t bytes);
/* How often the plugin told the host that its state changed. */
int64_t host_changes(fake_host *host);
/* How often the plugin asked the host to read the values again, and to
   flush. */
int64_t host_rescans(fake_host *host);
int64_t host_flush_requests(fake_host *host);

/* Runs one frame of the main widget at this size, without a window. */
void host_frame(fake_host *host, int64_t width, int64_t height);

/* The GUI. Sizes are the host's pixels, which are physical. */
/* The API of the host's own windows, and the API that the plugin prefers. */
zane_bytes host_gui_api(fake_host *host);
zane_bytes host_gui_preferred(fake_host *host);
bool host_gui_supports(fake_host *host, const char *api, bool floating);
/* Makes the GUI with the API that the plugin prefers. */
bool host_gui_create(fake_host *host);
void host_gui_destroy(fake_host *host);
bool host_gui_set_scale(fake_host *host, double scale);
/* Whether the plugin's window has this size. */
bool host_gui_measures(fake_host *host, int64_t width, int64_t height);
bool host_gui_set_size(fake_host *host, int64_t width, int64_t height);
/* Whether the host may give the window any size. */
bool host_gui_resizable(fake_host *host);
/* Whether the plugin adjusts the first size to the second size. */
bool host_gui_adjusts(fake_host *host, int64_t width, int64_t height, int64_t to_width,
                      int64_t to_height);
bool host_gui_show(fake_host *host);
bool host_gui_hide(fake_host *host);
/* Whether the plugin's timer runs. */
bool host_ticking(fake_host *host);
/* How often the plugin closed its GUI itself, and logged an error. */
int64_t host_closed(fake_host *host);
int64_t host_logged(fake_host *host);

/* Exchanges the host's plugin and window for those of the other of two slots,
   which starts empty. */
void host_switch(fake_host *host);

/* Opens the host's own window, which is false without a display. */
bool host_window_open(fake_host *host, int64_t width, int64_t height);
void host_window_close(fake_host *host);
/* Hands the plugin the host's window, or no window. */
bool host_gui_embed(fake_host *host);
bool host_gui_embed_nowhere(fake_host *host);
/* Calls the plugin's timer up to `frames` times, while it runs. */
void host_tick(fake_host *host, int64_t frames);
/* Moves the pointer in the plugin's window to (x, y) and presses the left
   button there, or releases it. */
void host_pointer(fake_host *host, int64_t x, int64_t y, bool down);
/* Whether the window system shows the plugin's window at this size. */
bool host_view_measures(fake_host *host, int64_t width, int64_t height);
/* Waits up to a second until the window system hides the plugin's window, and
   returns whether it did. X11 may still show the window when the plugin's request
   to hide it returns. */
bool host_view_hides(fake_host *host);
/* The color 0xRRGGBB that the host's window shows at (x, y). */
int64_t host_pixel(fake_host *host, int64_t x, int64_t y);

#endif
