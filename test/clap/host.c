#include "host.h"

#include <string.h>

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
  float input[CHANNELS][MAX_FRAMES], output[CHANNELS][MAX_FRAMES];
};

static const void *CLAP_ABI host_extension(const clap_host_t *host, const char *id) {
  (void)host, (void)id;
  return NULL;
}

static void CLAP_ABI host_request(const clap_host_t *host) { (void)host; }

fake_host fake_host_state = {
    .clap = {
        .clap_version = CLAP_VERSION_INIT,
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
  (void)list, (void)event;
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
  clap_process_status status = host->plugin->process(host->plugin, &process);
  host->event_count = 0;
  return status != CLAP_PROCESS_ERROR;
}

double host_sample(fake_host *host, int64_t channel, int64_t frame) {
  return host->output[channel][frame];
}

int64_t host_note_ports(fake_host *host, bool is_input) {
  const clap_plugin_note_ports_t *ports =
      host->plugin->get_extension(host->plugin, CLAP_EXT_NOTE_PORTS);
  return ports->count(host->plugin, is_input);
}
