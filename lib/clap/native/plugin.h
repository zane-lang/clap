/* What entry.c and plugin.c share. */
#ifndef ZANE_CLAP_PLUGIN_H
#define ZANE_CLAP_PLUGIN_H

#include <clap/clap.h>

/* The plugin's facts, copied into the forms the host reads. entry.c fills
   them in clap_entry.init and frees them in clap_entry.deinit. */
typedef struct {
  clap_plugin_descriptor_t descriptor;
  uint32_t inputs, outputs;
  bool notes;
  clap_param_info_t *parameters;
  uint32_t parameter_count;
} zane_clap_plugin_facts;

extern zane_clap_plugin_facts zane_clap_plugin_info;

/* A new instance of the plugin for `host`, or null when no memory is left. */
const clap_plugin_t *zane_clap_plugin_new(const clap_host_t *host);

#endif
