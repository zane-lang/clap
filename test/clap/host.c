#include "host.h"

#include <string.h>

/* One copy of the CLAP headers serves the host and the plugin. */
#include "../../lib/clap/vendor/clap/include/clap/clap.h"

struct fake_host {
  clap_host_t clap;
  const clap_plugin_factory_t *factory;
  const clap_plugin_t *plugin;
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

int64_t host_note_ports(fake_host *host, bool is_input) {
  const clap_plugin_note_ports_t *ports =
      host->plugin->get_extension(host->plugin, CLAP_EXT_NOTE_PORTS);
  return ports->count(host->plugin, is_input);
}
