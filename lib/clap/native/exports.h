/* The C functions that clap's exported lambdas become (design §6.1), with
   the `struct`s that cross. Each `struct` has the fields of the Zane type
   its comment names, in the same order. */
#ifndef ZANE_CLAP_EXPORTS_H
#define ZANE_CLAP_EXPORTS_H

#include <zane_ffi.h>

/* `List[T]`: a `zane_span` of elements. */
typedef struct { zane_span items; } zane_clap_list;

/* `_Text`: a list of `uint8_t`, without a NUL byte at the end. */
typedef struct { zane_clap_list bytes; } zane_clap_text;

/* `_ParameterFacts`, whose `default` is a keyword in C. */
typedef struct {
  int64_t id;
  zane_clap_text name, module;
  double min, max, initial;
  int64_t stepped, automatable;
} zane_clap_parameter_facts;

/* `_Facts` */
typedef struct {
  zane_clap_text id, name, vendor, url, version, description;
  zane_clap_list features; /* of zane_clap_text */
  int64_t inputs, outputs, notes;
  zane_clap_list parameters; /* of zane_clap_parameter_facts */
} zane_clap_facts;

/* The lists in the facts stay valid until zane_clap_factory_destroy. */
void *zane_clap_factory_create(void);
zane_clap_facts zane_clap_factory_info(void *factory);
void zane_clap_factory_destroy(void *factory);

void *zane_clap_create(void);
void zane_clap_destroy(void *instance);

/* The numbers of `_Event`'s actions. */
enum { ZANE_CLAP_AUTOMATION, ZANE_CLAP_NOTE_ON, ZANE_CLAP_NOTE_OFF, ZANE_CLAP_CHOKE };

/* `_Event` */
typedef struct {
  int64_t action, time, id, channel;
  double value;
} zane_clap_event;

void *zane_clap_activate(const void *instance, double rate, int64_t max_frames);
void zane_clap_deactivate(void *audio);
/* `input` and the result hold `float` samples, one channel after another,
   and `events` holds zane_clap_event in the order of their times. The result
   stays valid until the next call with `audio`. */
zane_clap_list zane_clap_process(void *audio, int64_t frames, zane_clap_list input,
                                 zane_clap_list events);
void zane_clap_reset(void *audio);

#endif
