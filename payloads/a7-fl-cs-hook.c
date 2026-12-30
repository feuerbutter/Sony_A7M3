/* Checked vtable hook for CmnViewProcessDataElementCustomCreativeStyle (ILCE-7M3 4.04).
 * Routes Creative Style slots 1..9 (Fn Menu, Custom Key, My Menu, Main Menu) to
 * Fujifilm GFX ETERNA 55 models 1..9 while locking Sony's real ISP Creative Style
 * to pure neutral Standard (0, 0, 0, 0, 0) and triggering immediate Live View 3DLUT
 * reload via a single-frame SetColorDepth (+1 -> 0) pulse (no ColorMode change).
 * Hooks ACT_IconColorMode's writable vtable (slots 0, 1, 31, 61, 80) directly so
 * Live View / EVF / Info OSD badges update cleanly on every GFX / Standard switch
 * even with zero @M00B #40 event; keeps a fast GOT[0x8e4ce0] hook for direct layout
 * updates via ACT_IconColorModeConverter.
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
    A7_CS_INHIBITED     = 100,
    A7_CS_QUERY_ACTIVE  = 98,
    A7_CS_GEN_PLT0      = 0x157824u, /* viewUnified2.so lazy PLT[0] resolver */
    A7_CS_GEN_PLT_STUB  = 0x15be5cu, /* _ZN8GEN_Icon8setImageEjb@plt */
    A7_CS_GEN_GOT_SLOT  = 0x8e4ce0u, /* R_ARM_JUMP_SLOT for _ZN8GEN_Icon8setImageEjb */
    A7_CS_ACM_VTABLE    = 0x8c77a8u, /* ACT_IconColorMode vtable pointer (+8, rw-p) */
    A7_CS_PAS_VTABLE    = 0x8cded0u, /* PAS_Icon vtable pointer (+8) */
    A7_CS_ACM_D1_OFF    = 0x52eb90u, /* slot 0: ~ACT_IconColorMode (D1) */
    A7_CS_ACM_D0_OFF    = 0x52ec14u, /* slot 1: ~ACT_IconColorMode (D0) */
    A7_CS_ACM_S31_OFF   = 0x4f53e8u, /* slot 31: timer expiry */
    A7_CS_ACM_S61_OFF   = 0x4f410au, /* slot 61: pushOwnListItem */
    A7_CS_ACM_S80_OFF   = 0x4f5108u, /* slot 80: @M00B #40/#75 event */
    A7_CS_ACM_SLOT_D1   = 0u,
    A7_CS_ACM_SLOT_D0   = 1u,
    A7_CS_ACM_SLOT_S31  = 31u,
    A7_CS_ACM_SLOT_S61  = 61u,
    A7_CS_ACM_SLOT_S80  = 80u,
    A7_CS_PAS_SET_ICON  = 0x552354u, /* PAS_Icon::setIconId(uint32_t) */
    A7_CS_ACM_PAS_OFF   = 0x1c0u,
    A7_CS_ACM_GEN_OFF   = 0x380u,
    A7_CS_ACM_ICON_OFF  = 0x1160u,
    A7_CS_ACM_LAYOUT_OFF= 0x1174u,
    A7_CS_ACM_MODE_OFF  = 0x1178u,
    A7_CS_ACM_MAX       = 8u,
    A7_CS_DLCLOSE_PLT   = 0x15bf38u,
    A7_CS_DLSYM_PLT     = 0x15c8dcu,
    A7_CS_DLOPEN_PLT    = 0x15d958u,
};

/* Pinned 16-byte ARM/Thumb prologues from ILCE-7M3 4.04 viewUnified2.so & libObj.so. */
static const uint8_t pin_cs_getter[16]  = {0xf8,0xb5,0x00,0xaf,0x10,0x4c,0x11,0x4b,0x7c,0x44,0xe6,0x58,0x33,0x68,0x13,0xf0};
static const uint8_t pin_cs_set5[16]    = {0x2d,0xe9,0xf0,0x47,0xc8,0xb0,0x9f,0x4d,0x00,0xaf,0x8a,0x46,0x7d,0x44,0x91,0x46};
static const uint8_t pin_cs_set1[16]    = {0x2d,0xe9,0xf0,0x47,0xce,0xb0,0xdf,0xf8,0xc0,0x6c,0x89,0x46,0x04,0x46,0x7e,0x44};
static const uint8_t pin_cs_get7[16]    = {0x2d,0xe9,0xf0,0x4f,0xcf,0xb0,0x00,0xaf,0x0c,0x46,0x07,0xf5,0x9c,0x71,0x4f,0xf0};
static const uint8_t pin_cs_get4[16]    = {0x2d,0xe9,0xf0,0x4f,0xcd,0xb0,0x00,0xaf,0x0c,0x46,0x07,0xf5,0x98,0x71,0x00,0x25};
static const uint8_t pin_cs_get1[16]    = {0x2d,0xe9,0xf0,0x41,0x92,0xb0,0x00,0xaf,0x0c,0x46,0x07,0xf1,0x48,0x01,0x00,0x25};
static const uint8_t pin_gen_plt[16]    = {0x78,0x47,0xc0,0x46,0x07,0xc6,0x8f,0xe2,0x88,0xca,0x8c,0xe2,0x78,0xfe,0xbc,0xe5};
static const uint8_t pin_gen_set[16]    = {0xd0,0xf8,0x10,0x32,0xb0,0xb5,0x8b,0x42,0x00,0xaf,0x04,0x46,0x0d,0x46,0x02,0xd0};
static const uint8_t pin_get_parent[16] = {0x80,0xb5,0x00,0xaf,0x19,0xf0,0x1c,0xf8,0x80,0xbd,0x0b,0x68,0xb0,0xb5,0x05,0x46};
static const uint8_t pin_acm_d1[16]     = {0x1e,0x4b,0x1f,0x4a,0x7b,0x44,0xb0,0xb5,0x00,0xf5,0x56,0x64,0x9b,0x58,0x00,0xaf};
static const uint8_t pin_acm_d0[16]     = {0x98,0xb5,0x04,0x46,0x00,0xaf,0xff,0xf7,0xb9,0xff,0x20,0x46,0x98,0xbd,0x00,0x00};
static const uint8_t pin_acm_s31[16]    = {0x2d,0xe9,0xf0,0x41,0x00,0xf5,0x8c,0x54,0x0b,0x4d,0x06,0x46,0x00,0xaf,0x08,0x46};
static const uint8_t pin_acm_s61[16]    = {0xb0,0xb5,0x00,0xf5,0xe0,0x71,0x04,0x46,0x00,0xaf,0x6b,0xf4,0x18,0xe9,0x20,0x46};
static const uint8_t pin_acm_s80[16]    = {0xb0,0xb5,0x00,0xaf,0x04,0x46,0x63,0xf4,0x5e,0xee,0x20,0xb9,0x20,0x46,0xbd,0xe8};
static const uint8_t pin_pas_set_icon[16] = {0xb0,0xb5,0x2d,0xed,0x02,0x8b,0x82,0xb0,0x00,0xaf,0x00,0x23,0x04,0x46,0xfb,0x80};

typedef int (*cs_get1_fn)(void *self, int *out_val);
typedef int (*cs_get4_fn)(void *self, int *out_style, int *out_c, int *out_s, int *out_sh);
typedef int (*cs_get7_fn)(void *self, int *out_style, int *out_box, int *out_c, int *out_s, int *out_sh, int qs, int qb);
typedef int (*cs_set1_fn)(void *self, int val);
typedef int (*cs_set5_fn)(void *self, int style, int box, int c, int s, int sh);
typedef void (*gen_set_image_fn)(void *gen_icon, uint32_t icon_id, uint32_t flag);
typedef void *(*widget_get_parent_fn)(const void *widget);
typedef void *(*acm_d1_fn)(void *self);
typedef void (*acm_d0_fn)(void *self);
typedef uintptr_t (*acm_cb_fn)(void *self, uintptr_t a1, uintptr_t a2, uintptr_t a3);
typedef void (*pas_set_icon_fn)(void *pas_icon, uint32_t icon_id);

enum {
    ACM_FAM_NONE   = 0u,
    ACM_FAM_LCD    = 1u,
    ACM_FAM_LCD_M1 = 2u,
    ACM_FAM_EVF    = 3u,
    ACM_FAM_INFO   = 4u,
};

struct acm_entry {
    void *acm;
    uint8_t family;
};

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
static int icon_hook_active;
static uintptr_t *icon_got_slot;
static uintptr_t icon_got_orig;
static void *icon_obj_handle;
static int (*icon_dlclose)(void *);
static gen_set_image_fn orig_gen_set_image;
static widget_get_parent_fn widget_get_parent;
static uintptr_t pas_icon_vtable;
static uintptr_t acm_vtable;
static int acm_hook_active;
static uintptr_t *acm_vt_ptr;
static uintptr_t acm_orig_d1_val;
static uintptr_t acm_orig_d0_val;
static uintptr_t acm_orig_s31_val;
static uintptr_t acm_orig_s61_val;
static uintptr_t acm_orig_s80_val;
static acm_d1_fn orig_acm_d1;
static acm_d0_fn orig_acm_d0;
static acm_cb_fn orig_acm_s31;
static acm_cb_fn orig_acm_s61;
static acm_cb_fn orig_acm_s80;
static pas_set_icon_fn pas_set_icon;
static uint32_t acm_lock;
static uint32_t acm_in_sync;
static struct acm_entry acm_slots[A7_CS_ACM_MAX];
static a7_cs_get_slot_fn cs_get_slot;
static a7_cs_set_slot_fn cs_set_slot;
static a7_cs_isp_state_fn cs_isp_state;
static a7_cs_refresh_fn cs_refresh_lv;

/* ACT_IconColorMode exclusive Live View / EVF / Info Display icon mappings for slots 0..9.
 * These Std/Portrait IDs exist ONLY in ACT_IconColorMode (never in Fn picker or Playback). */
static const uint32_t icon_lcd[10] = {
    0x0205c092u, /* 0 Std */
    0x0205c093u, /* 1 ET (Vivid) */
    0x0205c7afu, /* 2 EB (Neutral) */
    0x0205c7b0u, /* 3 CC (Clear) */
    0x0205c7b1u, /* 4 CN (Deep) */
    0x0205c7b2u, /* 5 RA (Light) */
    0x0205c094u, /* 6 VV (Portrait) */
    0x0205c095u, /* 7 AS (Landscape) */
    0x0205c096u, /* 8 PN (Sunset) */
    0x0205c7b6u, /* 9 AC (Night) */
};
static const uint32_t icon_evf[10] = {
    0x020e828bu, /* 0 Std */
    0x020e828cu, /* 1 ET */
    0x020e828du, /* 2 EB */
    0x020e828eu, /* 3 CC */
    0x020e828fu, /* 4 CN */
    0x020e8290u, /* 5 RA */
    0x020e8291u, /* 6 VV */
    0x020e8292u, /* 7 AS */
    0x020e8293u, /* 8 PN */
    0x020e8294u, /* 9 AC */
};
static const uint32_t icon_lcd_m1[10] = {
    0x0205c7adu, /* 0 Std */
    0x0205c7aeu, /* 1 ET (Vivid) */
    0x0205c7afu, /* 2 EB (Neutral) */
    0x0205c7b0u, /* 3 CC (Clear) */
    0x0205c7b1u, /* 4 CN (Deep) */
    0x0205c7b2u, /* 5 RA (Light) */
    0x0205c7b3u, /* 6 VV (Portrait) */
    0x0205c7b4u, /* 7 AS (Landscape) */
    0x0205c7b5u, /* 8 PN (Sunset) */
    0x0205c7b6u, /* 9 AC (Night) */
};
static const uint32_t icon_info[10] = {
    0x020ce09cu, /* 0 Std (88x48) */
    0x020ce09du, /* 1 ET (88x48) */
    0x0205c7afu, /* 2 EB (70x35) */
    0x0205c7b0u, /* 3 CC (70x35; avoids 2x2 blank 0x0205c6bd) */
    0x0205c7b1u, /* 4 CN (70x35) */
    0x0205c7b2u, /* 5 RA (70x35) */
    0x020ce09eu, /* 6 VV (88x48) */
    0x020ce09fu, /* 7 AS (88x48) */
    0x020ce0a0u, /* 8 PN (88x48) */
    0x0205c7b6u, /* 9 AC (70x35) */
};

#ifdef A7_FL_CS_HOOK_TEST
static void *(*cs_test_getter)(void);
void a7_fl_cs_hook_test_getter(void *(*getter)(void)) { cs_test_getter = getter; }
static uintptr_t *icon_test_got;
static gen_set_image_fn icon_test_orig;
static widget_get_parent_fn icon_test_get_parent;
static uintptr_t icon_test_pas_vt;
static uintptr_t icon_test_acm_vt;
static uintptr_t *acm_test_vt;
static pas_set_icon_fn acm_test_pas_set;
void a7_fl_cs_hook_test_gen_icon(uintptr_t *got_slot, void (*orig_set)(void *, uint32_t, uint32_t),
                                 uintptr_t *dgot_slot, void (*orig_set_disp)(void *, uint32_t),
                                 void *(*get_parent)(const void *), uintptr_t pas_vt, uintptr_t acm_vt) {
    (void)dgot_slot;
    (void)orig_set_disp;
    icon_test_got = got_slot;
    icon_test_orig = orig_set;
    icon_test_get_parent = get_parent;
    icon_test_pas_vt = pas_vt;
    icon_test_acm_vt = acm_vt;
}
void a7_fl_cs_hook_test_acm(uintptr_t *acm_vt, void (*pas_set)(void *, uint32_t)) {
    acm_test_vt = acm_vt;
    acm_test_pas_set = pas_set;
}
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

static void acm_update_count(void) {
    uint8_t n = 0;
    for (unsigned i = 0; i < A7_CS_ACM_MAX; i++) {
        if (acm_slots[i].acm) n++;
    }
    cs_status.acm_tracked = n;
}

static int acm_track(void *acm, uint8_t family) {
    if (!acm || ((uintptr_t)acm & 3u)) return -1;
    while (__atomic_exchange_n(&acm_lock, 1u, __ATOMIC_ACQUIRE)) {}
    int idx = -1;
    int free_idx = -1;
    for (unsigned i = 0; i < A7_CS_ACM_MAX; i++) {
        if (acm_slots[i].acm == acm) { idx = (int)i; break; }
        if (!acm_slots[i].acm && free_idx < 0) free_idx = (int)i;
    }
    if (idx < 0 && free_idx >= 0) {
        idx = free_idx;
        acm_slots[idx].acm = acm;
        acm_slots[idx].family = family;
    } else if (idx >= 0 && family != ACM_FAM_NONE) {
        acm_slots[idx].family = family;
    }
    if (family != ACM_FAM_NONE) cs_status.acm_last_family = family;
    acm_update_count();
    __atomic_store_n(&acm_lock, 0u, __ATOMIC_RELEASE);
    return idx;
}

static void acm_untrack(void *acm) {
    if (!acm) return;
    while (__atomic_exchange_n(&acm_lock, 1u, __ATOMIC_ACQUIRE)) {}
    for (unsigned i = 0; i < A7_CS_ACM_MAX; i++) {
        if (acm_slots[i].acm == acm) {
            acm_slots[i].acm = 0;
            acm_slots[i].family = ACM_FAM_NONE;
        }
    }
    acm_update_count();
    __atomic_store_n(&acm_lock, 0u, __ATOMIC_RELEASE);
}

static int acm_is_tracked(const void *acm) {
    if (!acm) return 0;
    while (__atomic_exchange_n(&acm_lock, 1u, __ATOMIC_ACQUIRE)) {}
    int found = 0;
    for (unsigned i = 0; i < A7_CS_ACM_MAX; i++) {
        if (acm_slots[i].acm == acm) { found = 1; break; }
    }
    __atomic_store_n(&acm_lock, 0u, __ATOMIC_RELEASE);
    return found;
}

static uint8_t acm_get_family(const void *acm) {
    uint8_t fam = ACM_FAM_NONE;
    while (__atomic_exchange_n(&acm_lock, 1u, __ATOMIC_ACQUIRE)) {}
    for (unsigned i = 0; i < A7_CS_ACM_MAX; i++) {
        if (acm_slots[i].acm == acm) { fam = acm_slots[i].family; break; }
    }
    __atomic_store_n(&acm_lock, 0u, __ATOMIC_RELEASE);
    return fam;
}

static void acm_set_family(void *acm, uint8_t family) {
    while (__atomic_exchange_n(&acm_lock, 1u, __ATOMIC_ACQUIRE)) {}
    for (unsigned i = 0; i < A7_CS_ACM_MAX; i++) {
        if (acm_slots[i].acm == acm) {
            acm_slots[i].family = family;
            if (family != ACM_FAM_NONE) cs_status.acm_last_family = family;
            break;
        }
    }
    __atomic_store_n(&acm_lock, 0u, __ATOMIC_RELEASE);
}

static uint8_t std_icon_family(uint32_t icon_id) {
    if (icon_id == 0x0205c092u) return ACM_FAM_LCD;
    if (icon_id == 0x0205c7adu) return ACM_FAM_LCD_M1;
    if (icon_id == 0x020e828bu) return ACM_FAM_EVF;
    if (icon_id == 0x020ce09cu || icon_id == 0x020ca0a8u) return ACM_FAM_INFO;
    return ACM_FAM_NONE;
}

static uint32_t family_icon_for_slot(uint8_t fam, int slot) {
    if (slot < 0 || slot > 9) return 0u;
    if (fam == ACM_FAM_LCD) return icon_lcd[slot];
    if (fam == ACM_FAM_LCD_M1) return icon_lcd_m1[slot];
    if (fam == ACM_FAM_EVF) return icon_evf[slot];
    if (fam == ACM_FAM_INFO) return icon_info[slot];
    return 0u;
}

static uint8_t family_from_layout(const void *acm) {
    uint32_t layout = *(const uint32_t *)((uintptr_t)acm + A7_CS_ACM_LAYOUT_OFF);
    uint32_t mode = *(const uint32_t *)((uintptr_t)acm + A7_CS_ACM_MODE_OFF);
    if (layout == 2u) return ACM_FAM_EVF;
    if (layout == 3u) return (mode == 0u) ? ACM_FAM_INFO : ACM_FAM_NONE;
    if (layout <= 1u) return (mode == 1u) ? ACM_FAM_LCD_M1 : ACM_FAM_LCD;
    return ACM_FAM_NONE;
}

static int icon_in_family(uint8_t fam, uint32_t icon_id) {
    for (int s = 0; s <= 9; s++) {
        if (family_icon_for_slot(fam, s) == icon_id) return 1;
    }
    return 0;
}

static void acm_sync_icon(void *acm, int from_sony_cb) {
    if (!acm || !pas_set_icon || ((uintptr_t)acm & 3u)) return;
    if (acm_vtable && *(const uintptr_t *)acm != acm_vtable) return;
    void *pas = (void *)((uintptr_t)acm + A7_CS_ACM_PAS_OFF);
    if (pas_icon_vtable && *(const uintptr_t *)pas != pas_icon_vtable) return;

    uint32_t *cur_ptr = (uint32_t *)((uintptr_t)acm + A7_CS_ACM_ICON_OFF);
    uint32_t cur = *cur_ptr;
    int slot = cs_get_slot ? cs_get_slot() : 0;
    uint8_t std_fam = std_icon_family(cur);

    if (from_sony_cb) {
        if (std_fam != ACM_FAM_NONE) {
            acm_set_family(acm, std_fam);
            if (slot >= 1 && slot <= 9) {
                uint32_t target = family_icon_for_slot(std_fam, slot);
                if (target && target != cur) {
                    *cur_ptr = target;
                    if (!__atomic_exchange_n(&acm_in_sync, 1u, __ATOMIC_ACQUIRE)) {
                        pas_set_icon(pas, target);
                        __atomic_store_n(&acm_in_sync, 0u, __ATOMIC_RELEASE);
                    }
                }
            }
            return;
        }
        uint8_t fam = acm_get_family(acm);
        if (slot >= 1 && slot <= 9 && fam != ACM_FAM_NONE && cur == family_icon_for_slot(fam, slot)) {
            return;
        }
        if (cur != 0u && cur != 0xffffffffu) {
            /* Non-Standard style (Autumn/B&W/Sepia) or Style Box 1..6: never overwrite. */
            acm_set_family(acm, ACM_FAM_NONE);
        }
        return;
    }

    /* Explicit refresh on GFX <-> GFX or Std <-> GFX transition (no @M00B #40 fired). */
    if (!(read_isp_state() & A7_CS_ISP_STYLE_STD)) return;
    uint8_t fam = (std_fam != ACM_FAM_NONE) ? std_fam : acm_get_family(acm);
    if (fam == ACM_FAM_NONE) fam = family_from_layout(acm);
    if (fam == ACM_FAM_NONE) return;
    if (std_fam == ACM_FAM_NONE && !icon_in_family(fam, cur)) return;
    acm_set_family(acm, fam);
    uint32_t target = family_icon_for_slot(fam, slot);
    if (!target || target == cur) return;
    *cur_ptr = target;
    if (!__atomic_exchange_n(&acm_in_sync, 1u, __ATOMIC_ACQUIRE)) {
        pas_set_icon(pas, target);
        __atomic_store_n(&acm_in_sync, 0u, __ATOMIC_RELEASE);
    }
}

int a7_fl_cs_hook_refresh_icon(void) {
    if (!acm_hook_active || !pas_set_icon) return 0;
    void *snapshot[A7_CS_ACM_MAX];
    unsigned count = 0;
    while (__atomic_exchange_n(&acm_lock, 1u, __ATOMIC_ACQUIRE)) {}
    for (unsigned i = 0; i < A7_CS_ACM_MAX; i++) {
        if (acm_slots[i].acm) snapshot[count++] = acm_slots[i].acm;
    }
    __atomic_store_n(&acm_lock, 0u, __ATOMIC_RELEASE);
    for (unsigned i = 0; i < count; i++) {
        acm_sync_icon(snapshot[i], 0);
    }
    return (int)count;
}

static void *hook_acm_d1(void *self) {
    acm_untrack(self);
    return orig_acm_d1(self);
}

static void hook_acm_d0(void *self) {
    acm_untrack(self);
    orig_acm_d0(self);
}

static uintptr_t hook_acm_s31(void *self, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
    acm_track(self, ACM_FAM_NONE);
    uintptr_t r = orig_acm_s31(self, a1, a2, a3);
    acm_sync_icon(self, 1);
    return r;
}

static uintptr_t hook_acm_s61(void *self, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
    acm_track(self, ACM_FAM_NONE);
    uintptr_t r = orig_acm_s61(self, a1, a2, a3);
    acm_sync_icon(self, 1);
    return r;
}

static uintptr_t hook_acm_s80(void *self, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
    acm_track(self, ACM_FAM_NONE);
    uintptr_t r = orig_acm_s80(self, a1, a2, a3);
    acm_sync_icon(self, 1);
    return r;
}

/* Verify that pas is the embedded main PAS_Icon of ACT_IconColorMode
 * (ACT_IconColorMode + 0x1c0 = PAS_Icon; PAS_Icon + 0x1c0 = GEN_Icon). */
static void *acm_from_gen_icon(void *gen_icon) {
    if (!gen_icon) return 0;
    uintptr_t gaddr = (uintptr_t)gen_icon;
    if (gaddr > A7_CS_ACM_GEN_OFF) {
        void *cand = (void *)(gaddr - A7_CS_ACM_GEN_OFF);
        if (acm_is_tracked(cand)) return cand;
    }
    if (!widget_get_parent || !pas_icon_vtable || !acm_vtable) return 0;
    void *pas = widget_get_parent(gen_icon);
    if (!pas || ((uintptr_t)pas & 3u) || (uintptr_t)pas + A7_CS_ACM_PAS_OFF != gaddr) return 0;
    if (*(const uintptr_t *)pas != pas_icon_vtable) return 0;
    void *acm = widget_get_parent(pas);
    if (!acm) {
        uintptr_t pnode = (*(const uintptr_t *)((uintptr_t)pas + 16u)) & ~(uintptr_t)3u;
        uintptr_t expect_acm = (uintptr_t)pas - A7_CS_ACM_PAS_OFF;
        if (pnode != expect_acm + 4u) return 0;
        if (*(const uintptr_t *)(pnode + 24u) != expect_acm) return 0;
        acm = (void *)expect_acm;
    } else if (((uintptr_t)acm & 3u) || (uintptr_t)acm + A7_CS_ACM_PAS_OFF != (uintptr_t)pas) {
        return 0;
    }
    if (*(const uintptr_t *)acm != acm_vtable) return 0;
    acm_track(acm, ACM_FAM_NONE);
    return acm;
}

static uint32_t remap_live_icon(void *gen_icon, uint32_t icon_id) {
    if (__atomic_load_n(&acm_in_sync, __ATOMIC_ACQUIRE)) return icon_id;
    uint8_t fam = std_icon_family(icon_id);
    if (fam == ACM_FAM_NONE) return icon_id;
    void *acm = acm_from_gen_icon(gen_icon);
    if (acm) acm_set_family(acm, fam);
    else if (fam == ACM_FAM_LCD_M1) return icon_id;
    int slot = cs_get_slot ? cs_get_slot() : 0;
    if (slot >= 1 && slot <= 9) {
        uint32_t target = family_icon_for_slot(fam, slot);
        if (target) {
            if (acm) *(uint32_t *)((uintptr_t)acm + A7_CS_ACM_ICON_OFF) = target;
            return target;
        }
    }
    return icon_id;
}

static void hook_gen_set_image(void *gen_icon, uint32_t icon_id, uint32_t flag) {
    if (orig_gen_set_image) {
        orig_gen_set_image(gen_icon, remap_live_icon(gen_icon, icon_id), flag);
    }
}

static void acm_hook_try_install(uintptr_t view_base, a7_cs_readable_fn readable, void *opaque) {
    if (acm_hook_active) return;
#ifdef A7_FL_CS_HOOK_TEST
    if (acm_test_vt && acm_test_pas_set) {
        acm_vt_ptr = acm_test_vt;
        acm_vtable = (uintptr_t)acm_test_vt;
        if (icon_test_pas_vt) pas_icon_vtable = icon_test_pas_vt;
        acm_orig_d1_val = acm_vt_ptr[A7_CS_ACM_SLOT_D1];
        acm_orig_d0_val = acm_vt_ptr[A7_CS_ACM_SLOT_D0];
        acm_orig_s31_val = acm_vt_ptr[A7_CS_ACM_SLOT_S31];
        acm_orig_s61_val = acm_vt_ptr[A7_CS_ACM_SLOT_S61];
        acm_orig_s80_val = acm_vt_ptr[A7_CS_ACM_SLOT_S80];
        orig_acm_d1 = (acm_d1_fn)acm_orig_d1_val;
        orig_acm_d0 = (acm_d0_fn)acm_orig_d0_val;
        orig_acm_s31 = (acm_cb_fn)acm_orig_s31_val;
        orig_acm_s61 = (acm_cb_fn)acm_orig_s61_val;
        orig_acm_s80 = (acm_cb_fn)acm_orig_s80_val;
        pas_set_icon = acm_test_pas_set;
        __atomic_store_n(&acm_vt_ptr[A7_CS_ACM_SLOT_D1], (uintptr_t)hook_acm_d1, __ATOMIC_RELEASE);
        __atomic_store_n(&acm_vt_ptr[A7_CS_ACM_SLOT_D0], (uintptr_t)hook_acm_d0, __ATOMIC_RELEASE);
        __atomic_store_n(&acm_vt_ptr[A7_CS_ACM_SLOT_S31], (uintptr_t)hook_acm_s31, __ATOMIC_RELEASE);
        __atomic_store_n(&acm_vt_ptr[A7_CS_ACM_SLOT_S61], (uintptr_t)hook_acm_s61, __ATOMIC_RELEASE);
        __atomic_store_n(&acm_vt_ptr[A7_CS_ACM_SLOT_S80], (uintptr_t)hook_acm_s80, __ATOMIC_RELEASE);
        acm_hook_active = 1;
        cs_status.acm_hook_active = 1;
        return;
    }
#endif
    if (!pin_ok(view_base, A7_CS_ACM_D1_OFF, pin_acm_d1, readable, opaque) ||
        !pin_ok(view_base, A7_CS_ACM_D0_OFF, pin_acm_d0, readable, opaque) ||
        !pin_ok(view_base, A7_CS_ACM_S31_OFF, pin_acm_s31, readable, opaque) ||
        !pin_ok(view_base, A7_CS_ACM_S61_OFF, pin_acm_s61, readable, opaque) ||
        !pin_ok(view_base, A7_CS_ACM_S80_OFF, pin_acm_s80, readable, opaque) ||
        !pin_ok(view_base, A7_CS_PAS_SET_ICON, pin_pas_set_icon, readable, opaque)) {
        return;
    }
    uintptr_t *vt = (uintptr_t *)(view_base + A7_CS_ACM_VTABLE);
    if (!readable(opaque, (uintptr_t)vt, (A7_CS_ACM_SLOT_S80 + 1u) * sizeof(uintptr_t)) ||
        !readable(opaque, view_base + A7_CS_PAS_VTABLE, sizeof(uintptr_t))) {
        return;
    }
    if (vt[A7_CS_ACM_SLOT_D1] != view_base + A7_CS_ACM_D1_OFF + 1u ||
        vt[A7_CS_ACM_SLOT_D0] != view_base + A7_CS_ACM_D0_OFF + 1u ||
        vt[A7_CS_ACM_SLOT_S31] != view_base + A7_CS_ACM_S31_OFF + 1u ||
        vt[A7_CS_ACM_SLOT_S61] != view_base + A7_CS_ACM_S61_OFF + 1u ||
        vt[A7_CS_ACM_SLOT_S80] != view_base + A7_CS_ACM_S80_OFF + 1u) {
        return;
    }
    acm_vt_ptr = vt;
    acm_vtable = (uintptr_t)vt;
    pas_icon_vtable = view_base + A7_CS_PAS_VTABLE;
    acm_orig_d1_val = vt[A7_CS_ACM_SLOT_D1];
    acm_orig_d0_val = vt[A7_CS_ACM_SLOT_D0];
    acm_orig_s31_val = vt[A7_CS_ACM_SLOT_S31];
    acm_orig_s61_val = vt[A7_CS_ACM_SLOT_S61];
    acm_orig_s80_val = vt[A7_CS_ACM_SLOT_S80];
    orig_acm_d1 = (acm_d1_fn)acm_orig_d1_val;
    orig_acm_d0 = (acm_d0_fn)acm_orig_d0_val;
    orig_acm_s31 = (acm_cb_fn)acm_orig_s31_val;
    orig_acm_s61 = (acm_cb_fn)acm_orig_s61_val;
    orig_acm_s80 = (acm_cb_fn)acm_orig_s80_val;
    pas_set_icon = (pas_set_icon_fn)(view_base + A7_CS_PAS_SET_ICON + 1u);
    __atomic_store_n(&vt[A7_CS_ACM_SLOT_D1], (uintptr_t)hook_acm_d1, __ATOMIC_RELEASE);
    __atomic_store_n(&vt[A7_CS_ACM_SLOT_D0], (uintptr_t)hook_acm_d0, __ATOMIC_RELEASE);
    __atomic_store_n(&vt[A7_CS_ACM_SLOT_S31], (uintptr_t)hook_acm_s31, __ATOMIC_RELEASE);
    __atomic_store_n(&vt[A7_CS_ACM_SLOT_S61], (uintptr_t)hook_acm_s61, __ATOMIC_RELEASE);
    __atomic_store_n(&vt[A7_CS_ACM_SLOT_S80], (uintptr_t)hook_acm_s80, __ATOMIC_RELEASE);
    acm_hook_active = 1;
    cs_status.acm_hook_active = 1;
}

static void got_hook_try_install(uintptr_t view_base, a7_cs_readable_fn readable, void *opaque) {
    if (icon_hook_active) return;
#ifdef A7_FL_CS_HOOK_TEST
    if (icon_test_got && icon_test_orig) {
        icon_got_slot = icon_test_got;
        icon_got_orig = *icon_test_got;
        orig_gen_set_image = icon_test_orig;
        widget_get_parent = icon_test_get_parent;
        pas_icon_vtable = icon_test_pas_vt;
        acm_vtable = icon_test_acm_vt;
        cs_status.got_cur = icon_got_orig;
        cs_status.icon_stage = 10u;
        __atomic_store_n(icon_got_slot, (uintptr_t)hook_gen_set_image, __ATOMIC_RELEASE);
        icon_hook_active = 1;
        return;
    }
#endif
    cs_status.icon_stage = 1u;
    if (!pin_ok(view_base, A7_CS_GEN_PLT_STUB, pin_gen_plt, readable, opaque)) return;
    uintptr_t *got = (uintptr_t *)(view_base + A7_CS_GEN_GOT_SLOT);
    if (!readable(opaque, (uintptr_t)got, sizeof(uintptr_t))) return;
    cs_status.icon_stage = 2u;
    void *(*dlopen_fn)(const char *, int) = (void *(*)(const char *, int))(view_base + A7_CS_DLOPEN_PLT);
    void *(*dlsym_fn)(void *, const char *) = (void *(*)(void *, const char *))(view_base + A7_CS_DLSYM_PLT);
    int (*dlclose_fn)(void *) = (int (*)(void *))(view_base + A7_CS_DLCLOSE_PLT);
    void *h = dlopen_fn("/usr/lib/libObj.so", 6);
    if (!h) h = dlopen_fn("libObj.so", 6);
    if (!h) return;
    cs_status.icon_stage = 3u;
    void *real_sym = dlsym_fn(h, "_ZN8GEN_Icon8setImageEjb");
    if (!real_sym) {
        dlclose_fn(h);
        return;
    }
    cs_status.icon_stage = 4u;
    uintptr_t fn_addr = (uintptr_t)real_sym & ~(uintptr_t)1u;
    if (!pin_ok(fn_addr, 0u, pin_gen_set, readable, opaque)) {
        dlclose_fn(h);
        return;
    }
    cs_status.icon_stage = 5u;
    uintptr_t cur = __atomic_load_n(got, __ATOMIC_ACQUIRE);
    cs_status.got_cur = cur;
    if (cur != (uintptr_t)real_sym && cur != view_base + A7_CS_GEN_PLT0) {
        dlclose_fn(h);
        return;
    }
    cs_status.icon_stage = 6u;
    void *gp_sym = dlsym_fn(h, "_ZNK2ux6wgtsys6Widget9getParentEv");
    if (gp_sym) {
        uintptr_t gp_addr = (uintptr_t)gp_sym & ~(uintptr_t)1u;
        if (pin_ok(gp_addr, 0u, pin_get_parent, readable, opaque) &&
            readable(opaque, view_base + A7_CS_ACM_VTABLE, sizeof(uintptr_t)) &&
            readable(opaque, view_base + A7_CS_PAS_VTABLE, sizeof(uintptr_t))) {
            widget_get_parent = (widget_get_parent_fn)gp_sym;
            pas_icon_vtable = view_base + A7_CS_PAS_VTABLE;
            acm_vtable = view_base + A7_CS_ACM_VTABLE;
        }
    }
    icon_obj_handle = h;
    icon_dlclose = dlclose_fn;
    icon_got_slot = got;
    icon_got_orig = cur;
    orig_gen_set_image = (gen_set_image_fn)real_sym;
    __atomic_store_n(got, (uintptr_t)hook_gen_set_image, __ATOMIC_RELEASE);
    icon_hook_active = 1;
    cs_status.icon_stage = 10u;
}

static void icon_hook_try_install(uintptr_t view_base, a7_cs_readable_fn readable, void *opaque) {
    acm_hook_try_install(view_base, readable, opaque);
    got_hook_try_install(view_base, readable, opaque);
}

static void icon_hook_detach(void) {
    if (acm_hook_active && acm_vt_ptr) {
        if (__atomic_load_n(&acm_vt_ptr[A7_CS_ACM_SLOT_D1], __ATOMIC_ACQUIRE) == (uintptr_t)hook_acm_d1) {
            __atomic_store_n(&acm_vt_ptr[A7_CS_ACM_SLOT_D1], acm_orig_d1_val, __ATOMIC_RELEASE);
        }
        if (__atomic_load_n(&acm_vt_ptr[A7_CS_ACM_SLOT_D0], __ATOMIC_ACQUIRE) == (uintptr_t)hook_acm_d0) {
            __atomic_store_n(&acm_vt_ptr[A7_CS_ACM_SLOT_D0], acm_orig_d0_val, __ATOMIC_RELEASE);
        }
        if (__atomic_load_n(&acm_vt_ptr[A7_CS_ACM_SLOT_S31], __ATOMIC_ACQUIRE) == (uintptr_t)hook_acm_s31) {
            __atomic_store_n(&acm_vt_ptr[A7_CS_ACM_SLOT_S31], acm_orig_s31_val, __ATOMIC_RELEASE);
        }
        if (__atomic_load_n(&acm_vt_ptr[A7_CS_ACM_SLOT_S61], __ATOMIC_ACQUIRE) == (uintptr_t)hook_acm_s61) {
            __atomic_store_n(&acm_vt_ptr[A7_CS_ACM_SLOT_S61], acm_orig_s61_val, __ATOMIC_RELEASE);
        }
        if (__atomic_load_n(&acm_vt_ptr[A7_CS_ACM_SLOT_S80], __ATOMIC_ACQUIRE) == (uintptr_t)hook_acm_s80) {
            __atomic_store_n(&acm_vt_ptr[A7_CS_ACM_SLOT_S80], acm_orig_s80_val, __ATOMIC_RELEASE);
        }
    }
    while (__atomic_exchange_n(&acm_lock, 1u, __ATOMIC_ACQUIRE)) {}
    for (unsigned i = 0; i < A7_CS_ACM_MAX; i++) {
        acm_slots[i].acm = 0;
        acm_slots[i].family = ACM_FAM_NONE;
    }
    acm_update_count();
    __atomic_store_n(&acm_lock, 0u, __ATOMIC_RELEASE);
    acm_hook_active = 0;
    acm_vt_ptr = 0;
    orig_acm_d1 = 0;
    orig_acm_d0 = 0;
    orig_acm_s31 = 0;
    orig_acm_s61 = 0;
    orig_acm_s80 = 0;
    pas_set_icon = 0;
    cs_status.acm_hook_active = 0;
    cs_status.acm_last_family = 0;

    if (!icon_hook_active) return;
    if (icon_got_slot &&
        __atomic_load_n(icon_got_slot, __ATOMIC_ACQUIRE) == (uintptr_t)hook_gen_set_image) {
        __atomic_store_n(icon_got_slot, icon_got_orig, __ATOMIC_RELEASE);
    }
    if (icon_obj_handle && icon_dlclose) {
        icon_dlclose(icon_obj_handle);
    }
    icon_hook_active = 0;
    icon_got_slot = 0;
    icon_got_orig = 0;
    icon_obj_handle = 0;
    icon_dlclose = 0;
    orig_gen_set_image = 0;
    widget_get_parent = 0;
    pas_icon_vtable = 0;
    acm_vtable = 0;
    cs_status.icon_stage = 0;
    cs_status.got_cur = 0;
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
        /* Sony's ISP is already neutral Standard (or a SetColorDepth pulse is in flight).
         * Skipping orig_set5 avoids a same-value no-op; trigger/coalesce the zero-flash
         * SetColorDepth refresh and explicitly update tracked ACT_IconColorMode badges
         * because SetColorDepth emits no @M00B #40 event. */
#ifdef A7_FL_GFX_DIAL
        /* An SD recipe can share the target's Fn number but have other curves. */
        if (st & A7_CS_IMPORTED_LOOK) prev_slot = -1;
#endif
        a7_fl_cs_hook_refresh_icon();
        if (target_slot != prev_slot || pending) {
            int r = cs_refresh_lv ? cs_refresh_lv() : -1;
            return (r == 0) ? 1 : orig_set5(self, 0, 0, 0, 0, 0);
        }
        return 1;
    }

    /* Switching from Autumn/B&W/Sepia/StyleBox -> Standard (or adjusting Standard sliders):
     * orig_set5 transitions the ISP directly and reloads 0x30004 immediately. */
    int ok = orig_set5(self, 0, 0,
                       target_slot ? 0 : c,
                       target_slot ? 0 : s,
                       target_slot ? 0 : sh);
    a7_fl_cs_hook_refresh_icon();
    return ok;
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
        icon_hook_try_install(view_base, readable, opaque);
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
    icon_hook_try_install(view_base, readable, opaque);
    return 0;
}

int a7_fl_cs_hook_detach(void) {
    cancel_dial();
    icon_hook_detach();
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
