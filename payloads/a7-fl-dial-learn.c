#include "a7-fl-dial-source.h"

/* Learn an absolute position map without assuming a numbering scheme for
 * either switch. Only the in-memory observer calls this on the camera. */
enum { CENTER = A7_DIAL_STOPS / 2, PARKED = CENTER + 1,
       ROUND_TRIP = 2 * A7_DIAL_STOPS - 1, HOLDS = ROUND_TRIP + 2 };

static int same_position(const struct a7_dial_raw *s, struct a7_dial_pair pair) {
    return s->ev.first == pair.first && s->ev.second == pair.second;
}

static int same_view(const struct a7_dial_raw *s, const struct a7_dial_profile *p) {
    return s->mode == p->mode && s->lock == p->lock && s->capture == p->capture &&
           s->exposure == p->exposure && s->layer == p->layer && !s->blocked;
}

static int sweep(const struct a7_dial_row *rows, const uint8_t *held,
                 struct a7_dial_profile *p) {
    const struct a7_dial_raw *base = &rows[held[0]].raw;
    p->mode = base->mode; p->lock = base->lock; p->capture = base->capture;
    p->exposure = base->exposure; p->layer = base->layer;
    for (unsigned i = 0; i < HOLDS; ++i) {
        const struct a7_dial_raw *s = &rows[held[i]].raw;
        if (!same_view(s, p) || s->automatic || s->iso != 100 ||
            s->iso_code != base->iso_code || (s->iso_code != 11 && s->iso_code != 59)) return 0;
        if (i < A7_DIAL_STOPS) p->positions[i] = s->ev;
        else {
            /* -3 through +3, reverse to -3 without repeating +3, then 0, +1 click. */
            unsigned index = i < ROUND_TRIP ? ROUND_TRIP - 1 - i : CENTER + (i - ROUND_TRIP);
            if (!same_position(s, p->positions[index])) return 0;
        }
    }
    return a7_dial_profile_valid(p);
}

static int stable(const struct a7_dial_row *r) {
    return r->samples >= 5 && r->last_ms - r->first_ms >= 250;
}

int a7_dial_learn(const struct a7_dial_row *rows, unsigned count, struct a7_dial_profile *out) {
    if (!rows || !out || count > A7_DIAL_TRACE_ROWS) return 0;
    _Static_assert(A7_DIAL_TRACE_ROWS <= 256, "hold indices must fit");
    uint8_t held[A7_DIAL_TRACE_ROWS];
    unsigned n = 0, controls = 0;
    struct a7_dial_profile profile, candidate;
    for (unsigned i = 0; i < count; i++) {
        if (!stable(rows + i)) continue;
        held[n++] = (uint8_t)i;
        if (n < HOLDS || !sweep(rows, held + n - HOLDS, &candidate)) continue;
        if (controls) return 0;  /* two possible calibrations */
        profile = candidate;
        controls = i + 1;
    }
    if (!controls) return 0;

    /* Require the controls after the sweep. The dial stays at +1 click.
     * Changing modes, metering and pressing the shutter must not move it. */
    unsigned views = 0;
    int half = 0, full = 0, automatic = 0, other = 0;
    for (unsigned i = controls; i < count; i++) {
        const struct a7_dial_raw *s = &rows[i].raw;
        views |= s->blocked;
        if (!same_position(s, profile.positions[PARKED])) {
            if (!s->blocked && stable(rows + i)) return 0;
            continue;
        }
        if (s->mode == profile.mode && s->lock != profile.lock && s->lock != A7_KEY_UNKNOWN &&
            s->capture == profile.capture && !s->blocked) half = 1;
        if (s->mode == profile.mode && s->capture != profile.capture &&
            s->capture != A7_KEY_UNKNOWN && (s->blocked & A7_SHOOTING)) full = 1;
        if (s->blocked || !stable(rows + i)) continue;
        if (same_view(s, &profile) && s->automatic == 1 &&
            (s->iso_code == 0 || s->iso_code == 58)) automatic = 1;
        if (s->mode != A7_KEY_UNKNOWN && s->mode != profile.mode &&
            s->exposure != A7_KEY_UNKNOWN && s->exposure != profile.exposure &&
            s->capture == profile.capture && s->lock == profile.lock && s->layer >= 0 &&
            s->layer != A7_KEY_UNKNOWN) other = 1;
    }
    const unsigned required = A7_MENU | A7_FN | A7_PLAYBACK | A7_MOVIE;
    if (!half || !full || !automatic || !other || (views & required) != required) return 0;
    *out = profile;
    return 1;
}
