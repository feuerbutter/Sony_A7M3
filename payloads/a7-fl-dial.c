#include "a7-fl-dial.h"

enum { SETTLE_MS = 100, MAX_GAP_MS = 125 };

int a7_fl_dial_step(struct a7_fl_dial_state *s, const struct a7_fl_dial_sample *p) {
    const unsigned required = A7_DIAL_POSITION_VALID | A7_DIAL_STILL_M |
        A7_DIAL_FIXED_ISO | A7_DIAL_EV_INACTIVE | A7_DIAL_IDLE_LIVE_VIEW;
    if (!p || p->conditions != required || p->third_ev < -9 || p->third_ev > 9) {
        s->armed = 0;
        return -1;
    }

    /* Never apply a parked dial on startup, wake, mode change or loss of input.
     * Unsigned elapsed time also works across a 32-bit clock rollover. */
    uint32_t gap = p->time_ms - s->last_ms;
    s->last_ms = p->time_ms;
    if (!s->armed || gap > MAX_GAP_MS) {
        s->armed = 1;
        s->accepted = s->candidate = p->third_ev;
        s->since_ms = p->time_ms;
        return -1;
    }
    if (s->candidate != p->third_ev) {
        s->candidate = p->third_ev;
        s->since_ms = p->time_ms;
        return -1;
    }
    if (s->accepted == s->candidate || p->time_ms - s->since_ms < SETTLE_MS)
        return -1;

    /* A failed request must not keep retrying on every timer tick. */
    s->accepted = s->candidate;
    return s->accepted < 0 ? 10 + s->accepted : s->accepted;
}
