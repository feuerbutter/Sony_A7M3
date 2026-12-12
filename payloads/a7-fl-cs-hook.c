/* Checked vtable hook for CmnViewProcessDataElementCustomCreativeStyle (ILCE-7M3 4.04).
 * Routes Creative Style slots 1..9 (Fn Menu, Custom Key, My Menu, Main Menu) to
 * Fujifilm GFX ETERNA 55 models 1..9 while locking Sony's real ISP Creative Style
 * to pure neutral Standard (0, 0, 0, 0, 0) and triggering immediate Live View reload
 * via the verified Standard -> Neutral -> Standard preview cycle whenever Sony's ISP
 * is already on Standard (preventing @M00B #38 same-value no-op suppression).
 * Slot 0 (Standard) turns GFX Off; slots 10..13 (Autumn/B&W/Sepia) and Style Boxes 1..6
 * turn GFX Off and pass through untouched to Sony's native ISP. */
#include "a7-fl-cs-hook.h"

enum {
    A7_CS_OFF_GETTER   = 0x3f9798u,
    A7_CS_OFF_SET5     = 0x420d18u,
    A7_CS_OFF_SET1     = 0x420fb0u,
    A7_CS_OFF_GET7     = 0x4231f4u,
    A7_CS_OFF_GET4     = 0x4235f4u,
    A7_CS_OFF_GET1     = 0x4238ecu,
    A7_CS_OFF_VTABLE   = 0x8a0b48u,
    A7_CS_OFF_OBJ      = 0xa87ce0u,
    A7_CS_VTABLE_WORDS = 30u, /* [-2..27]: 2 RTTI header words + 28 virtual methods */
    A7_CS_SLOT_GET1    = 5u,
    A7_CS_SLOT_GET4    = 7u,
    A7_CS_SLOT_GET7    = 10u,
    A7_CS_SLOT_SET1    = 22u,
    A7_CS_SLOT_SET5    = 23u,
    A7_CS_INHIBITED    = 100,
    A7_CS_QUERY_ACTIVE = 98,
};

/* Pinned 16-byte ARM Thumb prologues from ILCE-7M3 4.04 viewUnified2.so. */
static const uint8_t pin_cs_getter[16] = {0xf8,0xb5,0x00,0xaf,0x10,0x4c,0x11,0x4b,0x7c,0x44,0xe6,0x58,0x33,0x68,0x13,0xf0};
static const uint8_t pin_cs_set5[16]   = {0x2d,0xe9,0xf0,0x47,0xc8,0xb0,0x9f,0x4d,0x00,0xaf,0x8a,0x46,0x7d,0x44,0x91,0x46};
static const uint8_t pin_cs_set1[16]   = {0x2d,0xe9,0xf0,0x47,0xce,0xb0,0xdf,0xf8,0xc0,0x6c,0x89,0x46,0x04,0x46,0x7e,0x44};
static const uint8_t pin_cs_get7[16]   = {0x2d,0xe9,0xf0,0x4f,0xcf,0xb0,0x00,0xaf,0x0c,0x46,0x07,0xf5,0x9c,0x71,0x4f,0xf0};
static const uint8_t pin_cs_get4[16]   = {0x2d,0xe9,0xf0,0x4f,0xcd,0xb0,0x00,0xaf,0x0c,0x46,0x07,0xf5,0x98,0x71,0x00,0x25};
static const uint8_t pin_cs_get1[16]   = {0x2d,0xe9,0xf0,0x41,0x92,0xb0,0x00,0xaf,0x0c,0x46,0x07,0xf1,0x48,0x01,0x00,0x25};

typedef int (*cs_get1_fn)(void *self, int *out_val);
typedef int (*cs_get4_fn)(void *self, int *out_style, int *out_c, int *out_s, int *out_sh);
typedef int (*cs_get7_fn)(void *self, int *out_style, int *out_box, int *out_c, int *out_s, int *out_sh, int qs, int qb);
typedef int (*cs_set1_fn)(void *self, int val);
typedef int (*cs_set5_fn)(void *self, int style, int box, int c, int s, int sh);

static struct a7_fl_cs_hook_status cs_status;
static uint32_t cs_busy;
static void *cs_obj;
static uintptr_t *cs_orig_vtable;
static uintptr_t cs_hook_vtable[A7_CS_VTABLE_WORDS];
static cs_get1_fn orig_get1;
static cs_get4_fn orig_get4;
static cs_get7_fn orig_get7;
static cs_set1_fn orig_set1;
static cs_set5_fn orig_set5;
static a7_cs_get_slot_fn cs_get_slot;
static a7_cs_set_slot_fn cs_set_slot;
static a7_cs_isp_state_fn cs_isp_state;
static a7_cs_refresh_fn cs_refresh_lv;

#ifdef A7_FL_CS_HOOK_TEST
static void *(*cs_test_getter)(void);
void a7_fl_cs_hook_test_getter(void *(*getter)(void)) { cs_test_getter = getter; }
#endif

static int pin_ok(uintptr_t base, unsigned offset, const uint8_t expected[16],
                  a7_cs_readable_fn readable, void *opaque) {
    if (!readable(opaque, base + offset, 16)) return 0;
    const uint8_t *p = (const uint8_t *)(base + offset);
    for (unsigned i = 0; i < 16; i++) {
        if (p[i] != expected[i]) return 0;
    }
    return 1;
}

static unsigned read_isp_state(void) {
    return cs_isp_state ? cs_isp_state() : 0u;
}

static int hook_get1(void *self, int *out_val) {
    int ok = orig_get1(self, out_val);
    if (ok && out_val && *out_val != A7_CS_INHIBITED) {
        int slot = cs_get_slot ? cs_get_slot() : 0;
        if (slot >= 1 && slot <= 9) {
            *out_val = slot;
        } else if (slot == 0 && (read_isp_state() & A7_CS_ISP_PENDING)) {
            *out_val = 0;
        }
    }
    return ok;
}

static int hook_get4(void *self, int *out_style, int *out_c, int *out_s, int *out_sh) {
    int ok = orig_get4(self, out_style, out_c, out_s, out_sh);
    if (ok && out_style && *out_style != A7_CS_INHIBITED) {
        int slot = cs_get_slot ? cs_get_slot() : 0;
        if (slot >= 1 && slot <= 9) {
            *out_style = slot;
            if (out_c) *out_c = 0;
            if (out_s) *out_s = 0;
            if (out_sh) *out_sh = 0;
        } else if (slot == 0 && (read_isp_state() & A7_CS_ISP_PENDING)) {
            *out_style = 0;
            if (out_c) *out_c = 0;
            if (out_s) *out_s = 0;
            if (out_sh) *out_sh = 0;
        }
    }
    return ok;
}

static int hook_get7(void *self, int *out_style, int *out_box, int *out_c, int *out_s, int *out_sh,
                     int query_style, int query_box) {
    int ok = orig_get7(self, out_style, out_box, out_c, out_s, out_sh, query_style, query_box);
    if (!ok) return 0;
    if (query_style == A7_CS_QUERY_ACTIVE && query_box == 0) {
        if (out_style && *out_style != A7_CS_INHIBITED) {
            int slot = cs_get_slot ? cs_get_slot() : 0;
            if (slot >= 1 && slot <= 9) {
                *out_style = slot;
                if (out_box) *out_box = 0;
                if (out_c) *out_c = 0;
                if (out_s) *out_s = 0;
                if (out_sh) *out_sh = 0;
            } else if (slot == 0 && (read_isp_state() & A7_CS_ISP_PENDING)) {
                *out_style = 0;
                if (out_box) *out_box = 0;
                if (out_c) *out_c = 0;
                if (out_s) *out_s = 0;
                if (out_sh) *out_sh = 0;
            }
        }
    } else if (query_box == 0 && query_style >= 1 && query_style <= 9) {
        if (out_style) *out_style = query_style;
        if (out_box) *out_box = 0;
        if (out_c) *out_c = 0;
        if (out_s) *out_s = 0;
        if (out_sh) *out_sh = 0;
    }
    return ok;
}

#ifdef A7_FL_GFX_DIAL
static int apply_selection(void *self, int target_slot, int c, int s, int sh,
                           a7_cs_set_slot_fn select) {
#else
static int apply_gfx_or_standard(void *self, int target_slot, int c, int s, int sh) {
#endif
    unsigned st = read_isp_state();
    int prev_slot = cs_get_slot ? cs_get_slot() : 0;
#ifndef A7_FL_GFX_DIAL
    a7_cs_set_slot_fn select = cs_set_slot;
#endif
    int rc = select ? select(target_slot) : -1;
    if (rc != 0) return 0;

    int want_neutral = (target_slot >= 1 && target_slot <= 9) || (c == 0 && s == 0 && sh == 0);
    int isp_already_neutral_std = ((st & A7_CS_ISP_STYLE_STD) && (st & A7_CS_ISP_NEUTRAL));
    int pending = (st & A7_CS_ISP_PENDING) != 0u;

    if (want_neutral && (pending || isp_already_neutral_std)) {
        /* Sony's ISP is already neutral Standard (or a preview cycle is already in flight).
         * Skipping orig_set5 avoids a same-value no-op AND avoids colliding with an active
         * Standard -> Neutral -> Standard preview cycle; trigger/coalesce refresh_lv when the
         * active GFX look changed (or a cycle is in flight). */
#ifdef A7_FL_GFX_DIAL
        /* An SD recipe can share the target's Fn number but have other curves. */
        if (st & A7_CS_IMPORTED_LOOK) prev_slot = -1;
#endif
        if (target_slot != prev_slot || pending) {
            int r = cs_refresh_lv ? cs_refresh_lv() : -1;
            return (r == 0) ? 1 : orig_set5(self, 0, 0, 0, 0, 0);
        }
        return 1;
    }

    /* Switching from Autumn/B&W/Sepia/StyleBox -> Standard (or adjusting Standard sliders):
     * orig_set5 transitions the ISP directly and reloads 0x30004 immediately. */
    return orig_set5(self, 0, 0,
                     target_slot ? 0 : c,
                     target_slot ? 0 : s,
                     target_slot ? 0 : sh);
}

#ifdef A7_FL_GFX_DIAL
static int apply_gfx_or_standard(void *self, int slot, int c, int s, int sh) {
    return apply_selection(self, slot, c, s, sh, cs_set_slot);
}

static struct a7_fl_dial_state dial;
static unsigned dial_cancelled;

/* A manual menu choice cancels any change still settling on the dial. */
static void cancel_dial(void) {
    __atomic_store_n(&dial_cancelled, 1u, __ATOMIC_RELEASE);
}

int a7_fl_cs_dial_dispatch(const struct a7_fl_dial_sample *sample, a7_cs_set_slot_fn select_dial) {
    if (__atomic_exchange_n(&cs_busy, 1u, __ATOMIC_ACQUIRE)) {
        cancel_dial();
        return A7_DIAL_REJECTED;
    }
    int result = A7_DIAL_UNCHANGED;
    if (__atomic_exchange_n(&dial_cancelled, 0u, __ATOMIC_ACQUIRE)) dial.armed = 0;
    if (!cs_status.active || !cs_obj || !orig_get1 || !orig_set5 || !select_dial) {
        dial.armed = 0;
        result = A7_DIAL_REJECTED;
    } else {
        int slot = a7_fl_dial_step(&dial, sample);
        if (slot >= 0) {
            /* Never forward a dial reading to a native style or a Style Box.
             * Respect Sony's Creative Style inhibition, e.g. Picture Profile. */
            int style = -1;
            result = A7_DIAL_REJECTED;
            if (slot <= 9 && orig_get1(cs_obj, &style) && style >= 0 && style <= 13 &&
                apply_selection(cs_obj, slot, 0, 0, 0, select_dial))
                result = A7_DIAL_APPLIED;
        }
    }
    __atomic_store_n(&cs_busy, 0u, __ATOMIC_RELEASE);
    return result;
}
#else
static void cancel_dial(void) {}
#endif

static int hook_set5(void *self, int style, int box, int c, int s, int sh) {
    cancel_dial();
    if (__atomic_exchange_n(&cs_busy, 1u, __ATOMIC_ACQUIRE) != 0u) {
        return orig_set5(self, style, box, c, s, sh);
    }
    int ok = 0;
    if (box == 0 && style >= 0 && style <= 9) {
        ok = apply_gfx_or_standard(self, style, c, s, sh);
    } else {
        int rc = cs_set_slot ? cs_set_slot(0) : -1;
        ok = (rc == 0) ? orig_set5(self, style, box, c, s, sh) : 0;
    }
    __atomic_store_n(&cs_busy, 0u, __ATOMIC_RELEASE);
    return ok;
}

static int hook_set1(void *self, int val) {
    cancel_dial();
    if (__atomic_exchange_n(&cs_busy, 1u, __ATOMIC_ACQUIRE) != 0u) {
        return orig_set1(self, val);
    }
    int ok = 0;
    if (val >= 0 && val <= 9) {
        ok = apply_gfx_or_standard(self, val, 0, 0, 0);
    } else {
        int rc = cs_set_slot ? cs_set_slot(0) : -1;
        ok = (rc == 0) ? orig_set1(self, val) : 0;
    }
    __atomic_store_n(&cs_busy, 0u, __ATOMIC_RELEASE);
    return ok;
}

int a7_fl_cs_hook_install(uintptr_t view_base, a7_cs_readable_fn readable, void *opaque,
                          a7_cs_get_slot_fn get_slot, a7_cs_set_slot_fn set_slot,
                          a7_cs_isp_state_fn isp_state, a7_cs_refresh_fn refresh_lv) {
    if (!view_base || !readable || !get_slot || !set_slot) {
        cs_status.last_error = -1;
        return -1;
    }
    if (cs_status.active && cs_obj && *(uintptr_t **)cs_obj == cs_hook_vtable + 2) {
        cs_get_slot = get_slot;
        cs_set_slot = set_slot;
        cs_isp_state = isp_state;
        cs_refresh_lv = refresh_lv;
        cs_status.last_error = 0;
        return 0;
    }
    if (!pin_ok(view_base, A7_CS_OFF_GETTER, pin_cs_getter, readable, opaque) ||
        !pin_ok(view_base, A7_CS_OFF_SET5,   pin_cs_set5,   readable, opaque) ||
        !pin_ok(view_base, A7_CS_OFF_SET1,   pin_cs_set1,   readable, opaque) ||
        !pin_ok(view_base, A7_CS_OFF_GET7,   pin_cs_get7,   readable, opaque) ||
        !pin_ok(view_base, A7_CS_OFF_GET4,   pin_cs_get4,   readable, opaque) ||
        !pin_ok(view_base, A7_CS_OFF_GET1,   pin_cs_get1,   readable, opaque)) {
        cs_status.last_error = -2;
        return -2;
    }

    void *(*getter)(void) = (void *(*)(void))(view_base + A7_CS_OFF_GETTER + 1u);
#ifdef A7_FL_CS_HOOK_TEST
    if (cs_test_getter) getter = cs_test_getter;
#endif
    void *obj = getter();
    if (!obj || ((uintptr_t)obj & 3u) || !readable(opaque, (uintptr_t)obj, 24u)) {
        cs_status.last_error = -3;
        return -3;
    }
#ifndef A7_FL_CS_HOOK_TEST
    if ((uintptr_t)obj != view_base + A7_CS_OFF_OBJ) {
        cs_status.last_error = -4;
        return -4;
    }
#endif
    uintptr_t *vt = *(uintptr_t **)obj;
    if (!vt || ((uintptr_t)vt & 3u) || !readable(opaque, (uintptr_t)(vt - 2), A7_CS_VTABLE_WORDS * sizeof(uintptr_t))) {
        cs_status.last_error = -5;
        return -5;
    }
#ifndef A7_FL_CS_HOOK_TEST
    if ((uintptr_t)vt != view_base + A7_CS_OFF_VTABLE ||
        vt[A7_CS_SLOT_GET1] != view_base + A7_CS_OFF_GET1 + 1u ||
        vt[A7_CS_SLOT_GET4] != view_base + A7_CS_OFF_GET4 + 1u ||
        vt[A7_CS_SLOT_GET7] != view_base + A7_CS_OFF_GET7 + 1u ||
        vt[A7_CS_SLOT_SET1] != view_base + A7_CS_OFF_SET1 + 1u ||
        vt[A7_CS_SLOT_SET5] != view_base + A7_CS_OFF_SET5 + 1u) {
        cs_status.last_error = -6;
        return -6;
    }
#else
    if (!vt[A7_CS_SLOT_GET1] || !vt[A7_CS_SLOT_GET4] || !vt[A7_CS_SLOT_GET7] ||
        !vt[A7_CS_SLOT_SET1] || !vt[A7_CS_SLOT_SET5]) {
        cs_status.last_error = -6;
        return -6;
    }
#endif

    for (unsigned i = 0; i < A7_CS_VTABLE_WORDS; i++) {
        cs_hook_vtable[i] = vt[(int)i - 2];
    }
    orig_get1 = (cs_get1_fn)vt[A7_CS_SLOT_GET1];
    orig_get4 = (cs_get4_fn)vt[A7_CS_SLOT_GET4];
    orig_get7 = (cs_get7_fn)vt[A7_CS_SLOT_GET7];
    orig_set1 = (cs_set1_fn)vt[A7_CS_SLOT_SET1];
    orig_set5 = (cs_set5_fn)vt[A7_CS_SLOT_SET5];

    cs_hook_vtable[2u + A7_CS_SLOT_GET1] = (uintptr_t)hook_get1;
    cs_hook_vtable[2u + A7_CS_SLOT_GET4] = (uintptr_t)hook_get4;
    cs_hook_vtable[2u + A7_CS_SLOT_GET7] = (uintptr_t)hook_get7;
    cs_hook_vtable[2u + A7_CS_SLOT_SET1] = (uintptr_t)hook_set1;
    cs_hook_vtable[2u + A7_CS_SLOT_SET5] = (uintptr_t)hook_set5;

    cs_get_slot = get_slot;
    cs_set_slot = set_slot;
    cs_isp_state = isp_state;
    cs_refresh_lv = refresh_lv;
    cs_obj = obj;
    cs_orig_vtable = vt;
    __atomic_store_n((uintptr_t **)obj, cs_hook_vtable + 2, __ATOMIC_RELEASE);

    cs_status.active = 1;
    cs_status.last_error = 0;
    cs_status.singleton = (uintptr_t)obj;
    cs_status.orig_vtable = (uintptr_t)vt;
    return 0;
}

int a7_fl_cs_hook_detach(void) {
    cancel_dial();
    if (!cs_status.active) return 0;
    if (cs_obj && cs_orig_vtable && *(uintptr_t **)cs_obj == cs_hook_vtable + 2) {
        __atomic_store_n((uintptr_t **)cs_obj, cs_orig_vtable, __ATOMIC_RELEASE);
    }
    cs_status.active = 0;
    cs_obj = 0;
    cs_orig_vtable = 0;
    cs_get_slot = 0;
    cs_set_slot = 0;
    cs_isp_state = 0;
    cs_refresh_lv = 0;
    return 0;
}

const struct a7_fl_cs_hook_status *a7_fl_cs_hook_status(void) {
    return &cs_status;
}
