#include "host.h"

#include <string.h>

#if defined(__linux__)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <time.h>
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* One copy of the CLAP headers serves the host and the plugin. */
#include "../../lib/clap/vendor/clap/include/clap/clap.h"

enum { MAX_EVENTS = 16, CHANNELS = 2, MAX_FRAMES = 64 };

struct fake_host {
  clap_host_t clap;
  const clap_plugin_factory_t *factory;
  const clap_plugin_t *plugin;
  /* The next block's events, in the order of their times. */
  union {
    clap_event_header_t header;
    clap_event_note_t note;
    clap_event_param_value_t change;
  } events[MAX_EVENTS];
  uint32_t event_count;
  /* The events the plugin sent during the last call. */
  clap_event_param_value_t reports[MAX_EVENTS];
  uint32_t report_count;
  /* The events of the last block or flush, one letter each: `b` and `e` for the
     start and the end of a gesture, and `v` for a value. */
  char told[MAX_EVENTS + 1];
  uint32_t told_count;
  bool refuses; /* the plugin's events and timers */
  int64_t rescans, flush_requests;
  /* The plugin's timer, or CLAP_INVALID_ID, and how often the GUI closed and
     the plugin logged a message. */
  clap_id timer;
  int64_t closed, logged;
  /* How often the plugin marked its state as changed. */
  int64_t changes;
  /* The window, an X11 window's number or an `HWND`, and the connection to X11
     that all windows share. */
  void *display;
  uintptr_t window;
  uint8_t state[256];
  size_t state_size, state_read;
  float input[CHANNELS][MAX_FRAMES], output[CHANNELS][MAX_FRAMES];
};

static void CLAP_ABI host_rescan(const clap_host_t *host, clap_param_rescan_flags flags) {
  if (flags == CLAP_PARAM_RESCAN_VALUES) ((fake_host *)host->host_data)->rescans++;
}

static void CLAP_ABI host_clear(const clap_host_t *host, clap_id id,
                                clap_param_clear_flags flags) {
  (void)host, (void)id, (void)flags;
}

static void CLAP_ABI host_request_flush(const clap_host_t *host) {
  ((fake_host *)host->host_data)->flush_requests++;
}

static const clap_host_params_t host_params = {
    .rescan = host_rescan,
    .clear = host_clear,
    .request_flush = host_request_flush,
};

/* The host has one timer. */
static bool CLAP_ABI host_register(const clap_host_t *clap, uint32_t period, clap_id *timer) {
  fake_host *host = clap->host_data;
  if (host->refuses || host->timer != CLAP_INVALID_ID || period == 0) return false;
  *timer = host->timer = 7;
  return true;
}

static bool CLAP_ABI host_unregister(const clap_host_t *clap, clap_id timer) {
  fake_host *host = clap->host_data;
  if (host->timer != timer) return false;
  host->timer = CLAP_INVALID_ID;
  return true;
}

static const clap_host_timer_support_t host_timer = {
    .register_timer = host_register,
    .unregister_timer = host_unregister,
};

static void CLAP_ABI host_ignore(const clap_host_t *host) { (void)host; }

static bool CLAP_ABI host_refuse(const clap_host_t *host) {
  (void)host;
  return false;
}

static bool CLAP_ABI host_refuse_size(const clap_host_t *host, uint32_t width, uint32_t height) {
  (void)host, (void)width, (void)height;
  return false;
}

static void CLAP_ABI host_gui_closed(const clap_host_t *clap, bool destroyed) {
  fake_host *host = clap->host_data;
  if (destroyed) host->closed++;
}

static const clap_host_gui_t host_gui = {
    .resize_hints_changed = host_ignore,
    .request_resize = host_refuse_size,
    .request_show = host_refuse,
    .request_hide = host_refuse,
    .closed = host_gui_closed,
};

static void CLAP_ABI host_write_log(const clap_host_t *clap, clap_log_severity severity,
                                    const char *message) {
  fake_host *host = clap->host_data;
  if (severity == CLAP_LOG_ERROR && message[0] != '\0') host->logged++;
}

static void CLAP_ABI host_mark_dirty(const clap_host_t *clap) {
  ((fake_host *)clap->host_data)->changes++;
}

static const clap_host_state_t host_state = {.mark_dirty = host_mark_dirty};

static const clap_host_log_t host_log = {.log = host_write_log};

static const void *CLAP_ABI host_extension(const clap_host_t *host, const char *id) {
  (void)host;
  if (strcmp(id, CLAP_EXT_PARAMS) == 0) return &host_params;
  if (strcmp(id, CLAP_EXT_TIMER_SUPPORT) == 0) return &host_timer;
  if (strcmp(id, CLAP_EXT_GUI) == 0) return &host_gui;
  if (strcmp(id, CLAP_EXT_LOG) == 0) return &host_log;
  if (strcmp(id, CLAP_EXT_STATE) == 0) return &host_state;
  return NULL;
}

static void CLAP_ABI host_request(const clap_host_t *host) { (void)host; }

fake_host fake_host_state = {
    .timer = CLAP_INVALID_ID,
    .clap = {
        .clap_version = CLAP_VERSION_INIT,
        .host_data = &fake_host_state,
        .name = "Fake host",
        .vendor = "clap's tests",
        .url = "",
        .version = "1",
        .get_extension = host_extension,
        .request_restart = host_request,
        .request_process = host_request,
        .request_callback = host_request,
    },
};

static zane_bytes text(const char *s) {
  if (s == NULL) s = "";
  return (zane_bytes){(const uint8_t *)s, strlen(s)};
}

bool host_open(fake_host *host) {
  if (!clap_entry.init("fake.clap")) return false;
  host->factory = clap_entry.get_factory(CLAP_PLUGIN_FACTORY_ID);
  return host->factory != NULL && clap_entry.get_factory("no.such.factory") == NULL;
}

void host_close(fake_host *host) {
  (void)host;
  clap_entry.deinit();
}

int64_t host_plugin_count(fake_host *host) {
  return host->factory->get_plugin_count(host->factory);
}

static const clap_plugin_descriptor_t *descriptor(fake_host *host) {
  return host->factory->get_plugin_descriptor(host->factory, 0);
}

zane_bytes host_fact(fake_host *host, int64_t field) {
  const clap_plugin_descriptor_t *d = descriptor(host);
  const char *facts[] = {d->id, d->name, d->vendor, d->url, d->version, d->description};
  return text(facts[field]);
}

int64_t host_feature_count(fake_host *host) {
  int64_t count = 0;
  while (descriptor(host)->features[count] != NULL) count++;
  return count;
}

zane_bytes host_feature(fake_host *host, int64_t index) {
  return text(descriptor(host)->features[index]);
}

bool host_create(fake_host *host, const char *id) {
  host->plugin = host->factory->create_plugin(host->factory, &host->clap, id);
  return host->plugin != NULL && host->plugin->init(host->plugin);
}

void host_destroy(fake_host *host) {
  host->plugin->destroy(host->plugin);
  host->plugin = NULL;
}

static bool audio_port(fake_host *host, bool is_input, clap_audio_port_info_t *info) {
  const clap_plugin_audio_ports_t *ports =
      host->plugin->get_extension(host->plugin, CLAP_EXT_AUDIO_PORTS);
  return ports->count(host->plugin, is_input) == 1 &&
         ports->get(host->plugin, 0, is_input, info) &&
         !ports->get(host->plugin, 1, is_input, info);
}

int64_t host_port_channels(fake_host *host, bool is_input) {
  clap_audio_port_info_t info;
  return audio_port(host, is_input, &info) ? info.channel_count : 0;
}

zane_bytes host_port_type(fake_host *host, bool is_input) {
  clap_audio_port_info_t info;
  return text(audio_port(host, is_input, &info) ? info.port_type : NULL);
}

bool host_activate(fake_host *host) {
  return host->plugin->activate(host->plugin, 48000, 1, MAX_FRAMES) &&
         host->plugin->start_processing(host->plugin);
}

void host_deactivate(fake_host *host) {
  host->plugin->stop_processing(host->plugin);
  host->plugin->deactivate(host->plugin);
}

void host_reset(fake_host *host) { host->plugin->reset(host->plugin); }

void host_automate(fake_host *host, int64_t time, int64_t id, double value) {
  host->events[host->event_count++].change = (clap_event_param_value_t){
      .header = {sizeof(clap_event_param_value_t), (uint32_t)time,
                 CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0},
      .param_id = (clap_id)id,
      .note_id = -1,
      .port_index = -1,
      .channel = -1,
      .key = -1,
      .value = value,
  };
}

void host_note(fake_host *host, int64_t action, int64_t time, int64_t id, int64_t key,
               int64_t channel, double velocity) {
  host->events[host->event_count++].note = (clap_event_note_t){
      .header = {sizeof(clap_event_note_t), (uint32_t)time, CLAP_CORE_EVENT_SPACE_ID,
                 (uint16_t)action, 0},
      .note_id = (int32_t)id,
      .port_index = 0,
      .channel = (int16_t)channel,
      .key = (int16_t)key,
      .velocity = velocity,
  };
}

static uint32_t CLAP_ABI events_size(const clap_input_events_t *list) {
  return ((fake_host *)list->ctx)->event_count;
}

static const clap_event_header_t *CLAP_ABI events_get(const clap_input_events_t *list,
                                                      uint32_t index) {
  return &((fake_host *)list->ctx)->events[index].header;
}

static bool CLAP_ABI events_push(const clap_output_events_t *list,
                                 const clap_event_header_t *event) {
  fake_host *host = list->ctx;
  if (host->refuses || host->told_count == MAX_EVENTS) return false;
  host->told[host->told_count++] = event->type == CLAP_EVENT_PARAM_GESTURE_BEGIN ? 'b'
                                   : event->type == CLAP_EVENT_PARAM_GESTURE_END ? 'e'
                                                                                : 'v';
  host->told[host->told_count] = '\0';
  if (event->type != CLAP_EVENT_PARAM_VALUE) return true;
  host->reports[host->report_count++] = *(const clap_event_param_value_t *)event;
  return true;
}

bool host_process(fake_host *host, int64_t frames) {
  float *in[CHANNELS], *out[CHANNELS];
  for (int c = 0; c < CHANNELS; c++) {
    in[c] = host->input[c];
    out[c] = host->output[c];
    for (int i = 0; i < MAX_FRAMES; i++) {
      in[c][i] = (float)(100 * (c + 1) + i);
      out[c][i] = -1;
    }
  }
  clap_audio_buffer_t input = {.data32 = in, .channel_count = CHANNELS};
  clap_audio_buffer_t output = {.data32 = out, .channel_count = CHANNELS};
  clap_input_events_t in_events = {host, events_size, events_get};
  clap_output_events_t out_events = {host, events_push};
  clap_process_t process = {
      .steady_time = -1,
      .frames_count = (uint32_t)frames,
      .audio_inputs = &input,
      .audio_outputs = &output,
      .audio_inputs_count = 1,
      .audio_outputs_count = 1,
      .in_events = &in_events,
      .out_events = &out_events,
  };
  host->report_count = host->told_count = 0;
  host->told[0] = '\0';
  clap_process_status status = host->plugin->process(host->plugin, &process);
  host->event_count = 0;
  return status != CLAP_PROCESS_ERROR;
}

double host_sample(fake_host *host, int64_t channel, int64_t frame) {
  return host->output[channel][frame];
}

void host_refuses(fake_host *host, bool refuses) { host->refuses = refuses; }

int64_t host_reports(fake_host *host) { return host->report_count; }

zane_bytes host_told(fake_host *host) { return text(host->told); }

bool host_reported(fake_host *host, int64_t index, int64_t id, double value) {
  return index < host->report_count && host->reports[index].param_id == (clap_id)id &&
         host->reports[index].value == value;
}

static const clap_plugin_params_t *params(fake_host *host) {
  return host->plugin->get_extension(host->plugin, CLAP_EXT_PARAMS);
}

void host_flush(fake_host *host) {
  clap_input_events_t in_events = {host, events_size, events_get};
  clap_output_events_t out_events = {host, events_push};
  host->report_count = host->told_count = 0;
  host->told[0] = '\0';
  params(host)->flush(host->plugin, &in_events, &out_events);
  host->event_count = 0;
}

int64_t host_parameter_count(fake_host *host) { return params(host)->count(host->plugin); }

static clap_param_info_t info(fake_host *host, int64_t index) {
  clap_param_info_t info = {0};
  params(host)->get_info(host->plugin, (uint32_t)index, &info);
  return info;
}

int64_t host_parameter_id(fake_host *host, int64_t index) { return info(host, index).id; }

int64_t host_parameter_flags(fake_host *host, int64_t index) {
  return info(host, index).flags;
}

double host_parameter_max(fake_host *host, int64_t index) {
  return info(host, index).max_value;
}

/* The host copies the texts, which `info` returns in its own frame. */
static zane_bytes copied(const char *s) {
  uint8_t *copy = zane_bytes_alloc(strlen(s));
  memcpy(copy, s, strlen(s));
  return (zane_bytes){copy, strlen(s)};
}

zane_bytes host_parameter_name(fake_host *host, int64_t index) {
  clap_param_info_t parameter = info(host, index);
  return copied(parameter.name);
}

zane_bytes host_parameter_module(fake_host *host, int64_t index) {
  clap_param_info_t parameter = info(host, index);
  return copied(parameter.module);
}

double host_value(fake_host *host, int64_t id) {
  double value = -1;
  return params(host)->get_value(host->plugin, (clap_id)id, &value) ? value : -1;
}

zane_bytes host_to_text(fake_host *host, int64_t id, double value) {
  char text[32];
  return copied(params(host)->value_to_text(host->plugin, (clap_id)id, value, text, sizeof text)
                    ? text
                    : "none");
}

double host_from_text(fake_host *host, int64_t id, const char *text) {
  double value;
  return params(host)->text_to_value(host->plugin, (clap_id)id, text, &value) ? value : -1;
}

/* The streams move at most three bytes a call, as CLAP lets a host do. */
static int64_t CLAP_ABI stream_write(const clap_ostream_t *stream, const void *bytes,
                                     uint64_t size) {
  fake_host *host = stream->ctx;
  if (size > 3) size = 3;
  if (host->state_size + size > sizeof host->state) return -1;
  memcpy(host->state + host->state_size, bytes, size);
  host->state_size += size;
  return (int64_t)size;
}

static int64_t CLAP_ABI stream_read(const clap_istream_t *stream, void *bytes, uint64_t size) {
  fake_host *host = stream->ctx;
  if (size > 3) size = 3;
  if (size > host->state_size - host->state_read) size = host->state_size - host->state_read;
  memcpy(bytes, host->state + host->state_read, size);
  host->state_read += size;
  return (int64_t)size;
}

static const clap_plugin_state_t *state(fake_host *host) {
  return host->plugin->get_extension(host->plugin, CLAP_EXT_STATE);
}

bool host_save(fake_host *host) {
  clap_ostream_t stream = {host, stream_write};
  host->state_size = 0;
  return state(host)->save(host->plugin, &stream);
}

bool host_load(fake_host *host) {
  clap_istream_t stream = {host, stream_read};
  host->state_read = 0;
  return state(host)->load(host->plugin, &stream);
}

void host_forget(fake_host *host) { host->state_size = 0; }

/* Makes the saved state `bytes` zero bytes. */
void host_blank(fake_host *host, int64_t bytes) {
  host->state_size = (size_t)bytes;
  memset(host->state, 0, host->state_size);
}

void host_cut(fake_host *host, int64_t bytes) { host->state_size -= (size_t)bytes; }

int64_t host_changes(fake_host *host) { return host->changes; }

int64_t host_rescans(fake_host *host) { return host->rescans; }

int64_t host_flush_requests(fake_host *host) { return host->flush_requests; }


void host_switch(fake_host *host) {
  static fake_host other;
  if (other.factory == NULL) {
    other = *host;
    other.plugin = NULL;
    other.timer = CLAP_INVALID_ID;
    other.display = NULL;
    other.closed = other.logged = 0;
  }
  fake_host current = *host;
  *host = other;
  other = current;
}

static const clap_plugin_gui_t *gui(fake_host *host) {
  return host->plugin->get_extension(host->plugin, CLAP_EXT_GUI);
}

/* The function that clap's timer calls for each frame. `host_frame` calls it
   without a window, and so without the timer, which no real host can do. */
void zane_clap_plugin_frame(const clap_plugin_t *plugin);

void host_frame(fake_host *host, int64_t width, int64_t height) {
  /* The GUI stays until the host destroys the plugin. */
  host_gui_create(host);
  gui(host)->set_scale(host->plugin, 1.0);
  gui(host)->set_size(host->plugin, (uint32_t)width, (uint32_t)height);
  zane_clap_plugin_frame(host->plugin);
}

zane_bytes host_gui_preferred(fake_host *host) {
  const char *api = NULL;
  bool floating;
  gui(host)->get_preferred_api(host->plugin, &api, &floating);
  return text(api);
}

bool host_gui_supports(fake_host *host, const char *api, bool floating) {
  return gui(host)->is_api_supported(host->plugin, api, floating);
}

bool host_gui_create(fake_host *host) {
  const char *api;
  bool floating;
  return gui(host)->get_preferred_api(host->plugin, &api, &floating) && !floating &&
         gui(host)->create(host->plugin, api, floating);
}

void host_gui_destroy(fake_host *host) { gui(host)->destroy(host->plugin); }

bool host_gui_set_scale(fake_host *host, double scale) {
  return gui(host)->set_scale(host->plugin, scale);
}

bool host_gui_measures(fake_host *host, int64_t width, int64_t height) {
  uint32_t w, h;
  return gui(host)->get_size(host->plugin, &w, &h) && w == width && h == height;
}

bool host_gui_set_size(fake_host *host, int64_t width, int64_t height) {
  return gui(host)->set_size(host->plugin, (uint32_t)width, (uint32_t)height);
}

bool host_gui_resizable(fake_host *host) {
  clap_gui_resize_hints_t hints;
  return gui(host)->can_resize(host->plugin) &&
         gui(host)->get_resize_hints(host->plugin, &hints) && hints.can_resize_horizontally &&
         hints.can_resize_vertically && !hints.preserve_aspect_ratio;
}

bool host_gui_adjusts(fake_host *host, int64_t width, int64_t height, int64_t to_width,
                      int64_t to_height) {
  uint32_t w = (uint32_t)width, h = (uint32_t)height;
  return gui(host)->adjust_size(host->plugin, &w, &h) && w == to_width && h == to_height;
}

bool host_gui_show(fake_host *host) { return gui(host)->show(host->plugin); }
bool host_gui_hide(fake_host *host) { return gui(host)->hide(host->plugin); }
bool host_ticking(fake_host *host) { return host->timer != CLAP_INVALID_ID; }
int64_t host_closed(fake_host *host) { return host->closed; }
int64_t host_logged(fake_host *host) { return host->logged; }

#if defined(__linux__)

static void wait_moment(void) { nanosleep(&(struct timespec){.tv_nsec = 10000000}, NULL); }

/* The host's connection to the X server, which stays open until the test program
   ends. Xvfb resets itself when its last client disconnects, and refuses a client
   that connects during the reset. The first connection may meet the reset that
   an earlier program caused, so the function repeats a refused call of
   `XOpenDisplay` for up to a second. */
static Display *connection(void) {
  static Display *display;
  for (int i = 0; i < 100 && display == NULL; i++) {
    display = XOpenDisplay(NULL);
    if (display == NULL) wait_moment();
  }
  return display;
}

bool host_window_open(fake_host *host, int64_t width, int64_t height) {
  Display *d = host->display = connection();
  if (d == NULL) return false;
  /* A window manager would place the window; the test needs it at once. */
  XSetWindowAttributes a = {.override_redirect = True, .background_pixel = 0xff00ff};
  host->window = XCreateWindow(d, DefaultRootWindow(d), 0, 0, (unsigned)width, (unsigned)height,
                               0, CopyFromParent, InputOutput, CopyFromParent,
                               CWOverrideRedirect | CWBackPixel, &a);
  XMapRaised(d, host->window);
  XSync(d, False);
  return true;
}

void host_window_close(fake_host *host) {
  XDestroyWindow(host->display, host->window);
  XSync(host->display, False);
  host->display = NULL;
}

static clap_window_t clap_window(uintptr_t window) {
  return (clap_window_t){.api = CLAP_WINDOW_API_X11, .x11 = window};
}

static Window child(fake_host *host) {
  Window root, parent, *children = NULL, found = 0;
  unsigned count = 0;
  if (XQueryTree(host->display, host->window, &root, &parent, &children, &count) && count > 0)
    found = children[count - 1];
  if (children != NULL) XFree(children);
  return found;
}

void host_pointer(fake_host *host, int64_t x, int64_t y, bool down) {
  Window view = child(host);
  XEvent move = {.xmotion = {.type = MotionNotify, .window = view, .x = (int)x, .y = (int)y,
                             .same_screen = True}};
  XEvent press = {.xbutton = {.type = down ? ButtonPress : ButtonRelease, .window = view,
                              .x = (int)x, .y = (int)y, .button = 1, .same_screen = True}};
  XSendEvent(host->display, view, False, 0, &move);
  XSendEvent(host->display, view, False, 0, &press);
  XSync(host->display, False);
}

bool host_view_measures(fake_host *host, int64_t width, int64_t height) {
  XWindowAttributes a;
  Window view = child(host);
  return view != 0 && XGetWindowAttributes(host->display, view, &a) && a.width == width &&
         a.height == height && a.map_state == IsViewable;
}

static bool is_hidden(fake_host *host) {
  XWindowAttributes a;
  Window view = child(host);
  return view != 0 && XGetWindowAttributes(host->display, view, &a) && a.map_state != IsViewable;
}

int64_t host_pixel(fake_host *host, int64_t x, int64_t y) {
  XImage *image =
      XGetImage(host->display, host->window, (int)x, (int)y, 1, 1, AllPlanes, ZPixmap);
  if (image == NULL) return -1;
  int64_t color = (int64_t)(XGetPixel(image, 0, 0) & 0xffffff);
  XDestroyImage(image);
  return color;
}

#elif defined(_WIN32)

/* Hands the windows their messages, as the loop of a real host does. */
static void wait_moment(void) {
  MSG message;
  while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  Sleep(10);
}

bool host_window_open(fake_host *host, int64_t width, int64_t height) {
  static ATOM class;
  if (class == 0)
    class = RegisterClassW(&(WNDCLASSW){.lpfnWndProc = DefWindowProcW,
                                        .hInstance = GetModuleHandleW(NULL),
                                        .hbrBackground = CreateSolidBrush(RGB(255, 0, 255)),
                                        .lpszClassName = L"clap test host"});
  /* Each window opens above the others, as on X11. */
  HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"clap test host", L"",
                                WS_POPUP | WS_CLIPCHILDREN, 0, 0, (int)width, (int)height, NULL,
                                NULL, GetModuleHandleW(NULL), NULL);
  host->window = (uintptr_t)window;
  if (window == NULL) return false;
  ShowWindow(window, SW_SHOWNOACTIVATE);
  UpdateWindow(window);
  return true;
}

void host_window_close(fake_host *host) { DestroyWindow((HWND)host->window); }

static clap_window_t clap_window(uintptr_t window) {
  return (clap_window_t){.api = CLAP_WINDOW_API_WIN32, .win32 = (void *)window};
}

static HWND child(fake_host *host) { return GetWindow((HWND)host->window, GW_CHILD); }

void host_pointer(fake_host *host, int64_t x, int64_t y, bool down) {
  LPARAM at = MAKELPARAM(x, y);
  SendMessageW(child(host), WM_MOUSEMOVE, 0, at);
  SendMessageW(child(host), down ? WM_LBUTTONDOWN : WM_LBUTTONUP, down ? MK_LBUTTON : 0, at);
}

bool host_view_measures(fake_host *host, int64_t width, int64_t height) {
  RECT size;
  HWND view = child(host);
  return view != NULL && GetClientRect(view, &size) && size.right == width &&
         size.bottom == height && IsWindowVisible(view);
}

static bool is_hidden(fake_host *host) {
  HWND view = child(host);
  return view != NULL && !IsWindowVisible(view);
}

int64_t host_pixel(fake_host *host, int64_t x, int64_t y) {
  POINT at = {(LONG)x, (LONG)y};
  ClientToScreen((HWND)host->window, &at);
  HDC screen = GetDC(NULL);
  COLORREF color = GetPixel(screen, at.x, at.y);
  ReleaseDC(NULL, screen);
  return color == CLR_INVALID ? -1 : GetRValue(color) << 16 | GetGValue(color) << 8 | GetBValue(color);
}

#endif

bool host_view_hides(fake_host *host) {
  for (int i = 0; i < 100; i++) {
    if (is_hidden(host)) return true;
    wait_moment();
  }
  return false;
}

zane_bytes host_gui_api(fake_host *host) { return text(clap_window(host->window).api); }

bool host_gui_embed(fake_host *host) {
  clap_window_t window = clap_window(host->window);
  return gui(host)->set_parent(host->plugin, &window);
}

bool host_gui_embed_nowhere(fake_host *host) {
  clap_window_t window = clap_window(0);
  return gui(host)->set_parent(host->plugin, &window);
}

void host_tick(fake_host *host, int64_t frames) {
  const clap_plugin_timer_support_t *timer =
      host->plugin->get_extension(host->plugin, CLAP_EXT_TIMER_SUPPORT);
  for (int64_t i = 0; i < frames && host->timer != CLAP_INVALID_ID; i++) {
    timer->on_timer(host->plugin, host->timer);
    wait_moment();
  }
}

int64_t host_note_ports(fake_host *host, bool is_input) {
  const clap_plugin_note_ports_t *ports =
      host->plugin->get_extension(host->plugin, CLAP_EXT_NOTE_PORTS);
  return ports->count(host->plugin, is_input);
}
