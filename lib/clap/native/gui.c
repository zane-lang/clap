/* The GUI and timer extensions: the host embeds the main widget in a window of
   its own and calls clap on a timer, and each call draws one frame. */

#if !defined(_WIN32)
#  define _POSIX_C_SOURCE 200809L
#endif

#include <math.h>
#include <string.h>

#include "exports.h"
#include "plugin.h"

#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#else
#  include <time.h>
#endif

/* The window system's API. On macOS a host counts sizes in logical pixels,
   and elsewhere in physical ones. */
#if defined(_WIN32)
#  define WINDOW_API CLAP_WINDOW_API_WIN32
#  define LOGICAL_SIZES false
#elif defined(__APPLE__)
#  define WINDOW_API CLAP_WINDOW_API_COCOA
#  define LOGICAL_SIZES true
#else
#  define WINDOW_API CLAP_WINDOW_API_X11
#  define LOGICAL_SIZES false
#endif

/* The time between two frames: 60 a second. */
#define FRAME_MS 16

/* The largest side of a window, in the host's pixels. */
#define LARGEST_SIDE 8192

/* The clock's reading in nanoseconds. It never runs backwards. */
static int64_t now(void) {
#if defined(_WIN32)
  LARGE_INTEGER count, frequency;
  QueryPerformanceCounter(&count);
  QueryPerformanceFrequency(&frequency);
  int64_t whole = count.QuadPart / frequency.QuadPart, rest = count.QuadPart % frequency.QuadPart;
  return whole * 1000000000 + rest * 1000000000 / frequency.QuadPart;
#else
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
#endif
}

/* The host's pixels for one logical pixel. */
static double host_scale(zane_clap_plugin *state) {
  return LOGICAL_SIZES ? 1.0 : zane_clap_gui_scale(state->instance);
}

static uint32_t host_side(double logical, double scale) {
  double pixels = round(logical * scale);
  return pixels < 1.0 ? 1 : pixels > LARGEST_SIDE ? LARGEST_SIDE : (uint32_t)pixels;
}

static void stop_timer(zane_clap_plugin *state) {
  if (state->ticking) state->host_timer->unregister_timer(state->host, state->timer);
  state->ticking = false;
}

static bool start_timer(zane_clap_plugin *state) {
  if (!state->ticking)
    state->ticking = state->host_timer->register_timer(state->host, FRAME_MS, &state->timer);
  return state->ticking;
}

/* A host that processes no audio receives the user's edits through a flush. An
   edit marks the project as changed by itself, and the main widget's data does
   not. */
static void tell(zane_clap_plugin *state, zane_clap_change change) {
  if (change.edited && state->host_params != NULL) state->host_params->request_flush(state->host);
  if (change.unsaved && state->host_state != NULL) state->host_state->mark_dirty(state->host);
}

/* Ends the user's drag before the window stops receiving events. */
static void let_go(zane_clap_plugin *state) {
  tell(state, zane_clap_let_go(state->instance));
}

void zane_clap_gui_end(zane_clap_plugin *state) {
  stop_timer(state);
  if (state->window) {
    let_go(state);
    zane_clap_gui_close(state->instance);
  }
  state->window = state->gui = false;
}

/* A failure of the GPU closes the window, and so does a host that destroys
   the parent window before the GUI. */
void zane_clap_plugin_frame(const clap_plugin_t *plugin) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  zane_clap_sync(state);
  if (state->audio != NULL) zane_clap_hear(state->instance, state->audio);
  zane_clap_frame_result result = zane_clap_frame(state->instance, now());
  /* The next call into Zane may free the text, and the host may flush during
     `tell`. */
  bool failed = result.failure.bytes.items.count > 0;
  if (failed) zane_clap_log(state, result.failure);
  tell(state, result.change);
  if (!failed && (result.open || !state->window)) return;
  stop_timer(state);
  let_go(state);
  zane_clap_gui_close(state->instance);
  state->window = false;
  /* The host may destroy the GUI during the call. */
  if (state->host_gui != NULL) state->host_gui->closed(state->host, true);
}

static bool CLAP_ABI gui_supports(const clap_plugin_t *plugin, const char *api, bool floating) {
  return zane_clap_state_of(plugin)->host_timer != NULL && !floating && api != NULL &&
         strcmp(api, WINDOW_API) == 0;
}

static bool CLAP_ABI gui_preferred(const clap_plugin_t *plugin, const char **api, bool *floating) {
  (void)plugin;
  *api = WINDOW_API;
  *floating = false;
  return true;
}

static void resize(zane_clap_plugin *state, double width, double height) {
  state->width = width;
  state->height = height;
  zane_clap_gui_resize(state->instance, width, height);
}

static bool CLAP_ABI gui_create(const clap_plugin_t *plugin, const char *api, bool floating) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  if (state->gui || !gui_supports(plugin, api, floating)) return false;
  state->gui = true;
  resize(state, zane_clap_plugin_info.width, zane_clap_plugin_info.height);
  return true;
}

static void CLAP_ABI gui_destroy(const clap_plugin_t *plugin) {
  zane_clap_gui_end(zane_clap_state_of(plugin));
}

static bool CLAP_ABI gui_set_scale(const clap_plugin_t *plugin, double scale) {
  if (LOGICAL_SIZES || !(scale > 0.0) || !isfinite(scale)) return false;
  zane_clap_gui_set_scale(zane_clap_state_of(plugin)->instance, scale);
  return true;
}

static bool CLAP_ABI gui_size(const clap_plugin_t *plugin, uint32_t *width, uint32_t *height) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  if (!state->gui) return false;
  double scale = host_scale(state);
  *width = host_side(state->width, scale);
  *height = host_side(state->height, scale);
  return true;
}

static bool CLAP_ABI gui_can_resize(const clap_plugin_t *plugin) {
  (void)plugin;
  return zane_clap_plugin_info.resizable;
}

static bool CLAP_ABI gui_hints(const clap_plugin_t *plugin, clap_gui_resize_hints_t *hints) {
  (void)plugin;
  *hints = (clap_gui_resize_hints_t){
      .can_resize_horizontally = zane_clap_plugin_info.resizable,
      .can_resize_vertically = zane_clap_plugin_info.resizable,
  };
  return true;
}

/* A resizable window takes any size up to LARGEST_SIDE pixels a side, and another one keeps its size. */
static bool CLAP_ABI gui_adjust(const clap_plugin_t *plugin, uint32_t *width, uint32_t *height) {
  if (!zane_clap_plugin_info.resizable) return gui_size(plugin, width, height);
  *width = host_side(*width, 1.0);
  *height = host_side(*height, 1.0);
  return true;
}

static bool CLAP_ABI gui_set_size(const clap_plugin_t *plugin, uint32_t width, uint32_t height) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  uint32_t fitting_width = width, fitting_height = height;
  if (!state->gui || !gui_adjust(plugin, &fitting_width, &fitting_height)) return false;
  if (fitting_width != width || fitting_height != height) return false;
  double scale = host_scale(state);
  if (zane_clap_plugin_info.resizable) resize(state, width / scale, height / scale);
  return true;
}

static bool CLAP_ABI gui_set_parent(const clap_plugin_t *plugin, const clap_window_t *window) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  if (!state->gui || state->window || strcmp(window->api, WINDOW_API) != 0) return false;
#if defined(_WIN32) || defined(__APPLE__)
  int64_t parent = (int64_t)(intptr_t)window->ptr;
#else
  int64_t parent = (int64_t)window->x11;
#endif
  zane_clap_text failure = zane_clap_gui_open(state->instance, parent, state->width, state->height);
  if (failure.bytes.items.count > 0) {
    zane_clap_log(state, failure);
    return false;
  }
  state->window = true;
  if (start_timer(state)) return true;
  zane_clap_gui_close(state->instance);
  state->window = false;
  return false;
}

static bool CLAP_ABI gui_set_transient(const clap_plugin_t *plugin, const clap_window_t *window) {
  (void)plugin, (void)window;
  return false;
}

static void CLAP_ABI gui_suggest_title(const clap_plugin_t *plugin, const char *title) {
  (void)plugin, (void)title;
}

static bool CLAP_ABI gui_show(const clap_plugin_t *plugin) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  if (!state->window) return false;
  if (!start_timer(state)) return false;
  zane_clap_gui_hide(state->instance, false);
  return true;
}

/* The main widget runs no frames while the window is hidden. */
static bool CLAP_ABI gui_hide(const clap_plugin_t *plugin) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  if (!state->window) return false;
  let_go(state);
  zane_clap_gui_hide(state->instance, true);
  stop_timer(state);
  return true;
}

const clap_plugin_gui_t zane_clap_gui = {
    .is_api_supported = gui_supports,
    .get_preferred_api = gui_preferred,
    .create = gui_create,
    .destroy = gui_destroy,
    .set_scale = gui_set_scale,
    .get_size = gui_size,
    .can_resize = gui_can_resize,
    .get_resize_hints = gui_hints,
    .adjust_size = gui_adjust,
    .set_size = gui_set_size,
    .set_parent = gui_set_parent,
    .set_transient = gui_set_transient,
    .suggest_title = gui_suggest_title,
    .show = gui_show,
    .hide = gui_hide,
};

static void CLAP_ABI on_timer(const clap_plugin_t *plugin, clap_id id) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  if (state->ticking && id == state->timer) zane_clap_plugin_frame(plugin);
}

const clap_plugin_timer_support_t zane_clap_timer = {.on_timer = on_timer};
