/* The state extension: the host saves and loads the parameter values. */

#include <stdlib.h>

#include "exports.h"
#include "plugin.h"

static bool CLAP_ABI state_save(const clap_plugin_t *plugin, const clap_ostream_t *stream) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  zane_clap_sync(state);
  zane_span bytes = zane_clap_save(state->instance).items;
  const uint8_t *from = bytes.data;
  /* A stream may take fewer bytes than it is given. */
  for (size_t done = 0; done < bytes.count;) {
    int64_t taken = stream->write(stream, from + done, bytes.count - done);
    if (taken <= 0) return false;
    done += (size_t)taken;
  }
  return true;
}

static bool CLAP_ABI state_load(const clap_plugin_t *plugin, const clap_istream_t *stream) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  size_t size = 0, capacity = 0;
  uint8_t *bytes = NULL;
  for (;;) {
    if (size == capacity) {
      capacity = capacity == 0 ? 1024 : 2 * capacity;
      uint8_t *grown = realloc(bytes, capacity);
      if (grown == NULL) break;
      bytes = grown;
    }
    int64_t read = stream->read(stream, bytes + size, capacity - size);
    if (read < 0) break;
    if (read == 0) {
      /* An empty state holds nothing that `save` wrote. */
      if (size == 0) break;
      atomic_store(&state->loaded, true);
      zane_clap_load(state->instance, (zane_clap_list){{bytes, size}});
      free(bytes);
      if (state->host_params != NULL)
        state->host_params->rescan(state->host, CLAP_PARAM_RESCAN_VALUES);
      return true;
    }
    size += (size_t)read;
  }
  free(bytes);
  return false;
}

const clap_plugin_state_t zane_clap_saved_state = {
    .save = state_save,
    .load = state_load,
};
