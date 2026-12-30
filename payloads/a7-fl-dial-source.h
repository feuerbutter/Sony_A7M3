#ifndef A7_FL_DIAL_SOURCE_H
#define A7_FL_DIAL_SOURCE_H

#include "a7-fl-dial.h"

/* ILCE-7M3 4.04. These are input identifiers, not dial positions. */
enum {
    A7_KEY_EV1 = 0x70d2, A7_KEY_EV2 = 0x70d3, A7_KEY_MODE = 0x7025,
    A7_KEY_LOCK = 0x1f1, A7_KEY_CAPTURE = 0xa7, A7_KEY_UNKNOWN = INT32_MAX,
    A7_DIAL_STOPS = 19, A7_DIAL_TRACE_ROWS = 256
};
enum a7_dial_block {
    A7_MENU = 1, A7_FN = 2, A7_QUICK = 4, A7_PLAYBACK = 8,
    A7_MOVIE = 16, A7_CAUTION = 32, A7_SHOOTING = 64
};
struct a7_dial_pair { int32_t first, second; };
struct a7_dial_raw {
    struct a7_dial_pair ev;
    int32_t mode, lock, capture, exposure, iso_code, iso, automatic, layer;
    uint32_t blocked;
};
struct a7_dial_profile {
    struct a7_dial_pair positions[A7_DIAL_STOPS]; /* -3 to +3, in physical order */
    int32_t mode, lock, capture, exposure, layer;
};

/* Native functions already provided by the camera's input and view libraries. */
struct a7_dial_reader {
    void *(*input_instance)(void);
    void (*input_release)(void);
    int (*cached)(void *, int, int32_t *);
    void *(*view_instance)(void);
    int (*top_layer)(void *);
    int (*status[7])(void);
    void (*init)(void *, unsigned);
    void (*destroy)(void *);
    const int32_t *(*get)(const void *, unsigned long, unsigned long);
    int (*query)(const char *, int, void *, const void *);
    int (*iso_value)(int);
    int (*auto_iso)(int);
};
typedef void *(*a7_dial_lookup)(void *, const char *);
int a7_dial_bind(struct a7_dial_reader *, void *obj, void *view, a7_dial_lookup);
int a7_dial_read(const struct a7_dial_reader *, void *input, struct a7_dial_raw *);
int a7_dial_profile_valid(const struct a7_dial_profile *);
int a7_dial_decode(const struct a7_dial_profile *, const struct a7_dial_raw *,
                   uint32_t ms, struct a7_fl_dial_sample *);

/* An observation run keeps only control values and relative times in RAM.
 * The reader can copy a complete, frozen trace once observation stops. */
struct a7_dial_row {
    uint32_t first_ms, last_ms, samples;
    struct a7_dial_raw raw;
};
struct stamp { int32_t sec, nsec; };
typedef void (*a7_dial_alarm)(void *, struct stamp *, void *);
struct a7_dial_clock {
    void *timer;
    void *(*add)(void *, struct stamp *, a7_dial_alarm, void *);
    int (*remove)(void *, void *);
    int (*now)(int, struct stamp *);
    uintptr_t (*thread)(void);
};
enum a7_dial_run_state {
    A7_DIAL_STOPPED, A7_DIAL_OBSERVING, A7_DIAL_RUNNING, A7_DIAL_COMPLETE,
    A7_DIAL_NO_SOURCE = -1, A7_DIAL_TIMER_ERROR = -2, A7_DIAL_THREAD_ERROR = -3,
    A7_DIAL_TRACE_FULL = -4
};
int a7_dial_start(const struct a7_dial_reader *, const struct a7_dial_clock *,
                  const struct a7_dial_profile *);
void a7_dial_stop(void);
int a7_dial_status(void);
void a7_dial_diag_mark(uint32_t bits);
int a7_dial_trace_copy(struct a7_dial_row *out, unsigned capacity);
#ifdef A7_FL_GFX_DIAL_TRIAL
/* Only observations made by the current session may supply the trial map. */
int a7_dial_learn(const struct a7_dial_row *, unsigned, struct a7_dial_profile *);
#endif
#ifdef A7_FL_GFX_DIAL_OBSERVE
struct a7_sd_api;
int a7_dial_export(const struct a7_sd_api *, int (*seek)(void *,int64_t,int),
                   unsigned (*write)(const void *,unsigned,unsigned,void *));
#endif
#ifdef A7_FL_GFX_DIAL_NATIVE
void a7_dial_native_begin(uintptr_t, int (*)(void *,uintptr_t,unsigned), void *);
#endif
#endif
