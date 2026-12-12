#ifndef A7_FL_CS_HOOK_H
#define A7_FL_CS_HOOK_H
#include <stdint.h>

enum {
    A7_CS_ISP_STYLE_STD = 1u << 0,
    A7_CS_ISP_NEUTRAL   = 1u << 1,
    A7_CS_ISP_PENDING   = 1u << 2,
    A7_CS_IMPORTED_LOOK = 1u << 3,
};

typedef int (*a7_cs_readable_fn)(void *opaque, uintptr_t address, unsigned bytes);
typedef int (*a7_cs_get_slot_fn)(void);
typedef int (*a7_cs_set_slot_fn)(int slot);
#ifdef A7_FL_GFX_DIAL
#include "a7-fl-dial.h"
int a7_fl_cs_dial_dispatch(const struct a7_fl_dial_sample *sample, a7_cs_set_slot_fn select_dial);
#endif
typedef unsigned (*a7_cs_isp_state_fn)(void);
typedef int (*a7_cs_refresh_fn)(void);

struct a7_fl_cs_hook_status {
    int active;
    int last_error;
    uintptr_t singleton;
    uintptr_t orig_vtable;
};

int a7_fl_cs_hook_install(uintptr_t view_base, a7_cs_readable_fn readable, void *opaque,
                          a7_cs_get_slot_fn get_slot, a7_cs_set_slot_fn set_slot,
                          a7_cs_isp_state_fn isp_state, a7_cs_refresh_fn refresh_lv);
int a7_fl_cs_hook_detach(void);
const struct a7_fl_cs_hook_status *a7_fl_cs_hook_status(void);

#ifdef A7_FL_CS_HOOK_TEST
void a7_fl_cs_hook_test_getter(void *(*getter)(void));
#endif

#endif
