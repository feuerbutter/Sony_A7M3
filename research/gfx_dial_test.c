/* Standalone test for the same selector used by the ARM module. No camera data. */
#include "a7-fl-dial.h"
#include <assert.h>
#include <stdio.h>

static const unsigned ready = A7_DIAL_POSITION_VALID | A7_DIAL_STILL_M |
    A7_DIAL_FIXED_ISO | A7_DIAL_EV_INACTIVE | A7_DIAL_IDLE_LIVE_VIEW;

static int read_at(struct a7_fl_dial_state *s, uint32_t ms, int pos, unsigned flags) {
    const struct a7_fl_dial_sample p = {ms, pos, flags};
    return a7_fl_dial_step(s, &p);
}

int main(void) {
    struct a7_fl_dial_state s = {0};
    /* Sweep down from +3 EV, then up from -3 EV. The centre is always Standard. */
    const int expected[] = {1,2,3,4,5,6,7,8,9,0,1,2,3,4,5,6,7,8,9};
    uint32_t now = 0;
    assert(read_at(&s, now, 0, ready) == -1);
    for (int dir = -1; dir <= 1; dir += 2) {
        for (int i = 0; i <= 18; ++i) {
            int pos = (i - 9) * dir;
            if (dir == 1 && i == 0) continue;  /* already at the end stop */
            now += 50;
            assert(read_at(&s, now, pos, ready) == -1);
            assert(read_at(&s, now + 99, pos, ready) == -1);
            assert(read_at(&s, now + 100, pos, ready) == expected[pos + 9]);
            assert(read_at(&s, now + 150, pos, ready) == -1);
            now += 150;
        }
    }

    /* Auto ISO or any missing condition cancels a pending turn. */
    for (unsigned bit = 1; bit <= A7_DIAL_IDLE_LIVE_VIEW; bit <<= 1) {
        assert(read_at(&s, now += 50, 4, ready) == -1);
        assert(read_at(&s, now += 100, 4, ready & ~bit) == -1);
        assert(read_at(&s, now += 50, 8, ready) == -1);
        assert(read_at(&s, now += 100, 8, ready) == -1);
    }
    assert(read_at(&s, now += 50, 10, ready) == -1);
    assert(read_at(&s, now += 50, -10, ready) == -1);
    assert(read_at(&s, now += 50, -1, ready) == -1);
    assert(read_at(&s, now += 50, 0, ready) == -1);
    assert(read_at(&s, now += 500, 0, ready) == -1);
    assert(read_at(&s, now += 100, 0, ready) == -1);

    /* Real clock wrap keeps elapsed time. A clock reset cancels the request. */
    assert(a7_fl_dial_step(&s, NULL) == -1);
    assert(read_at(&s, UINT32_MAX - 99, 0, ready) == -1);
    assert(read_at(&s, UINT32_MAX - 49, -1, ready) == -1);
    assert(read_at(&s, 50, -1, ready) == 9);
    assert(read_at(&s, 100, 1, ready) == -1);
    assert(read_at(&s, 0, 1, ready) == -1);
    assert(read_at(&s, 100, 1, ready) == -1);
    puts("GFX dial passed both directions, eligibility, timing and re-entry.");
    return 0;
}
