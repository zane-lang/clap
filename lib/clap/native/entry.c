/* The symbol `clap_entry`, which a CLAP host looks up in the plugin's file,
   and the factory it leads to. */

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "exports.h"
#include "plugin.h"

zane_clap_plugin_facts zane_clap_plugin_info;

/* How many calls of `init` no `deinit` has matched. CLAP asks the plugin to
   count them under a lock, because a host and another plugin inside it may
   both open the file. */
static int opened;
static atomic_flag opening = ATOMIC_FLAG_INIT;
static void *factory;
static char **features;
static uint32_t feature_count;

static void lock(void) {
  while (atomic_flag_test_and_set_explicit(&opening, memory_order_acquire)) {
  }
}

static void unlock(void) {
  atomic_flag_clear_explicit(&opening, memory_order_release);
}

/* A copy of `text` that ends with a NUL byte, or null when no memory is
   left. */
static char *copied(zane_clap_text text) {
  size_t size = text.bytes.items.count;
  char *copy = malloc(size + 1);
  if (copy == NULL) return NULL;
  if (size > 0) memcpy(copy, text.bytes.items.data, size);
  copy[size] = '\0';
  return copy;
}

/* Writes `text` into the `capacity` bytes at `out`, with a NUL byte at the
   end. A text that does not fit loses its last characters, each one whole. */
static void fill(char *out, size_t capacity, zane_clap_text text) {
  const uint8_t *bytes = text.bytes.items.data;
  size_t size = text.bytes.items.count;
  if (size > capacity - 1) {
    size = capacity - 1;
    /* A UTF-8 byte 10xxxxxx continues the character before it. */
    while (size > 0 && (bytes[size] & 0xC0) == 0x80) size--;
  }
  if (size > 0) memcpy(out, bytes, size);
  out[size] = '\0';
}

static void release(void) {
  clap_plugin_descriptor_t *d = &zane_clap_plugin_info.descriptor;
  free((void *)d->id);
  free((void *)d->name);
  free((void *)d->vendor);
  free((void *)d->url);
  free((void *)d->version);
  free((void *)d->description);
  for (uint32_t i = 0; i < feature_count; i++) free(features[i]);
  free(features);
  free(zane_clap_plugin_info.parameters);
  features = NULL;
  feature_count = 0;
  memset(&zane_clap_plugin_info, 0, sizeof zane_clap_plugin_info);
  zane_clap_factory_destroy(factory);
  factory = NULL;
}

static clap_param_info_t parameter(const zane_clap_parameter_facts *facts) {
  clap_param_info_t info = {
      .id = (clap_id)facts->id,
      .flags = (facts->stepped ? CLAP_PARAM_IS_STEPPED : 0) |
               (facts->automatable ? CLAP_PARAM_IS_AUTOMATABLE : 0),
      .min_value = facts->min,
      .max_value = facts->max,
      .default_value = facts->initial,
  };
  fill(info.name, sizeof info.name, facts->name);
  fill(info.module, sizeof info.module, facts->module);
  return info;
}

/* Reads the facts from the app type. Returns false when no memory is left. */
static bool acquire(void) {
  factory = zane_clap_factory_create();
  zane_clap_facts facts = zane_clap_factory_info(factory);
  zane_clap_plugin_facts *info = &zane_clap_plugin_info;
  clap_plugin_descriptor_t *d = &info->descriptor;
  size_t names = facts.features.items.count;
  size_t parameters = facts.parameters.items.count;
  const zane_clap_text *name = facts.features.items.data;
  const zane_clap_parameter_facts *p = facts.parameters.items.data;

  d->clap_version = (clap_version_t)CLAP_VERSION_INIT;
  d->id = copied(facts.id);
  d->name = copied(facts.name);
  d->vendor = copied(facts.vendor);
  d->url = copied(facts.url);
  d->manual_url = "";
  d->support_url = "";
  d->version = copied(facts.version);
  d->description = copied(facts.description);
  features = calloc(names + 1, sizeof *features);
  info->parameters = calloc(parameters + 1, sizeof *info->parameters);
  if (!d->id || !d->name || !d->vendor || !d->url || !d->version ||
      !d->description || !features || !info->parameters)
    return false;
  d->features = (const char *const *)features;
  for (size_t i = 0; i < names; i++) {
    features[i] = copied(name[i]);
    if (features[i] == NULL) return false;
    feature_count++;
  }
  for (size_t i = 0; i < parameters; i++) info->parameters[i] = parameter(&p[i]);
  info->parameter_count = (uint32_t)parameters;
  info->inputs = (uint32_t)facts.inputs;
  info->outputs = (uint32_t)facts.outputs;
  info->notes = facts.notes != 0;
  return true;
}

static bool CLAP_ABI entry_init(const char *path) {
  (void)path;
  lock();
  bool ready = opened > 0 || acquire();
  if (ready)
    opened++;
  else
    release();
  unlock();
  return ready;
}

static void CLAP_ABI entry_deinit(void) {
  lock();
  if (opened > 0 && --opened == 0) release();
  unlock();
}

static uint32_t CLAP_ABI plugin_count(const clap_plugin_factory_t *self) {
  (void)self;
  return 1;
}

static const clap_plugin_descriptor_t *CLAP_ABI plugin_descriptor(
    const clap_plugin_factory_t *self, uint32_t index) {
  (void)self;
  return index == 0 ? &zane_clap_plugin_info.descriptor : NULL;
}

static const clap_plugin_t *CLAP_ABI create_plugin(
    const clap_plugin_factory_t *self, const clap_host_t *host, const char *id) {
  (void)self;
  if (host == NULL || !clap_version_is_compatible(host->clap_version)) return NULL;
  if (id == NULL || strcmp(id, zane_clap_plugin_info.descriptor.id) != 0) return NULL;
  return zane_clap_plugin_new(host);
}

static const clap_plugin_factory_t plugin_factory = {
    .get_plugin_count = plugin_count,
    .get_plugin_descriptor = plugin_descriptor,
    .create_plugin = create_plugin,
};

static const void *CLAP_ABI entry_factory(const char *id) {
  return strcmp(id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &plugin_factory : NULL;
}

CLAP_EXPORT const clap_plugin_entry_t clap_entry = {
    .clap_version = CLAP_VERSION_INIT,
    .init = entry_init,
    .deinit = entry_deinit,
    .get_factory = entry_factory,
};
