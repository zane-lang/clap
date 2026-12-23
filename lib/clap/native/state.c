/* The state extension: the host saves and loads the parameter values and the app's
   data. A saved state holds the size of the parameters in 8 bytes, with the
   lowest byte first, then the parameters and then the data. */

#include <stdlib.h>

#include "exports.h"
#include "plugin.h"

enum { SIZE_BYTES = 8 };

/* A stream may take fewer bytes than it is given. */
static bool write_all(const clap_ostream_t *stream, const uint8_t *from, size_t count) {
  for (size_t done = 0; done < count;) {
    int64_t taken = stream->write(stream, from + done, count - done);
    if (taken <= 0) return false;
    done += (size_t)taken;
  }
  return true;
}

static bool CLAP_ABI state_save(const clap_plugin_t *plugin, const clap_ostream_t *stream) {
  zane_clap_plugin *state = zane_clap_state_of(plugin);
  zane_clap_sync(state);
  zane_clap_saved saved = zane_clap_save(state->instance);
  zane_span params = saved.params.items, data = saved.data.items;
  uint8_t size[SIZE_BYTES];
  for (int i = 0; i < SIZE_BYTES; i++) size[i] = (uint8_t)((uint64_t)params.count >> (8 * i));
  return write_all(stream, size, sizeof size) && write_all(stream, params.data, params.count) &&
         write_all(stream, data.data, data.count);
}

/* Hands the instance the two parts of the state in `bytes`. Returns false for
   bytes that `state_save` did not write. */
static bool take(zane_clap_plugin *state, uint8_t *bytes, size_t size) {
  if (size < SIZE_BYTES) return false;
  uint64_t params = 0;
  for (int i = 0; i < SIZE_BYTES; i++) params |= (uint64_t)bytes[i] << (8 * i);
  size -= SIZE_BYTES;
  if (params > size) return false;
  bytes += SIZE_BYTES;
  atomic_store(&state->loaded, true);
  zane_clap_load(state->instance, (zane_clap_list){{bytes, (size_t)params}},
                 (zane_clap_list){{bytes + params, size - (size_t)params}});
  if (state->host_params != NULL)
    state->host_params->rescan(state->host, CLAP_PARAM_RESCAN_VALUES);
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
      bool taken = take(state, bytes, size);
      free(bytes);
      return taken;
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
