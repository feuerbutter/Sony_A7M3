#ifndef A7_FL_DIAL_H
#define A7_FL_DIAL_H

#include <stdint.h>

/* One coherent reading on the UI thread. Set a bit only when confirmed.
 * Position is the physical dial, never metered EV or an exposure setting. */
enum a7_fl_dial_condition {
    A7_DIAL_POSITION_VALID = 1u << 0,
    A7_DIAL_STILL_M        = 1u << 1,
    A7_DIAL_FIXED_ISO      = 1u << 2,
    A7_DIAL_EV_INACTIVE    = 1u << 3,
    A7_DIAL_IDLE_LIVE_VIEW = 1u << 4,
};

struct a7_fl_dial_sample {
    uint32_t time_ms;  /* monotonic */
    int third_ev;      /* -9 .. +9 */
    unsigned conditions;
};

struct a7_fl_dial_state {
    uint32_t last_ms, since_ms;
    int armed, accepted, candidate;
};

/* Returns -1 for no request, 0 for Standard, 1..9 for the Fn GFX slots. */
int a7_fl_dial_step(struct a7_fl_dial_state *state, const struct a7_fl_dial_sample *sample);

enum a7_fl_dial_result {
    A7_DIAL_REJECTED = -1,
    A7_DIAL_UNCHANGED = 0,
    A7_DIAL_APPLIED = 1,
};

#ifdef A7_FL_GFX_DIAL
/* Call every 50 ms while monitoring, and pass NULL on suspend or lost input. */
int a7_fl_dial_input(const struct a7_fl_dial_sample *sample);
#endif

#endif
