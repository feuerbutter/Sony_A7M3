/* ARM QEMU integration and cold-boot verification for the 9-look Fujifilm GFX ETERNA 55 a7fl.so.
 * Executes real Sony 4.04 libbackup.so, backup.ko, CautionConfig.so nodes, and viewUnified2.so dispatch. */
#define guest_main component_guest_main
#define A7_FL_SEPARATE_KERNEL_STACK 1
#include "native_fl_runtime_harness.c"
#undef guest_main

#include "a7-fl-module.h"
#define a7_fl_install a7_fl_install_prepared
#include "native_adjust.h"
#include "a7-fl-module-data.h"
#include "a7-fl-fivepoint-preview.h"
#include "a7-fl-worklog.h"
#include "a7-fl-capture-controls.h"
#include "a7-fl-fuji-models.h"
#include "a7-fl-sd-files.h"
#include "a7-fl-custom-store.h"
#include "a7-fl-custom-effective.h"
#ifdef A7_FL_GFX_DIAL
#include "a7-fl-dial.h"
#endif
#ifdef A7_FL_CS_HOOK
#include "a7-fl-cs-hook.h"
#include "a7-fl-preview-cycle.h"
#endif

extern int stock_get(void *, int, int *);
extern int stock_set(void *, int, int);
extern void original_action(void *);
extern void a7_fl_sd_test_api(const struct a7_sd_api *);

static uintptr_t manager_words[2], manager_vtable_words[28], process_element[2], process_vtable[28];
static int process_id, stock_value, stock_calls, event_ok;
static unsigned module_checks, slot_writes, work_writes, heap_used;
static uint8_t slot_bytes[2][128], work_bytes[2][128];
static unsigned slot_exists[2], work_exists[2];
static uint32_t node_heap[262144];
static a7_menu_node parent, creative, siblings[5], *parent_children[6];
static uint8_t action_view[0x248];
static a7_menu_node *action_selected;
static unsigned preview_requests, stock_actions, action_flags, action_fallbacks;

static int (*dialog_commit)(void);
static int (*dialog_owns_root)(const void *);
static int (*sd_select_cb)(unsigned);
static const char *(*sd_name_cb)(unsigned);
static unsigned sd_file_count;
static const char *(*custom_names)(uint32_t);
static unsigned char custom_disk[2][A7_CUSTOM_RECORD_BYTES];
static unsigned custom_sizes[2], custom_writes;
static int custom_exists[2];
#if !defined(A7_FL_TEST_FUJI9_COLD_BOOT) && !defined(A7_FL_HIDE_MENU_ENTRY)
static unsigned sd_position;
static unsigned char sd_device[16];
#endif

static struct a7_capture_controls ref_cap;
static uint8_t ref_pv[9][1280];

#ifdef A7_FL_CS_HOOK
/* Mock CmnViewProcessDataElementCustomCreativeStyle singleton matching Sony 4.04 layout */
static uintptr_t mock_cs_obj[6];
static uintptr_t mock_cs_vtable[30];
static int mock_cs_isp_style, mock_cs_isp_box, mock_cs_isp_c, mock_cs_isp_s, mock_cs_isp_sh;
static int mock_cs_inhibited;
static unsigned mock_cs_set5_calls, mock_cs_set1_calls;
static struct a7_fl_preview_cycle_report mock_cycle_report;

const struct a7_fl_preview_cycle_report *a7_fl_preview_cycle_status(void) {
    return &mock_cycle_report;
}

/* Map UI style enum (0=Std, 10=Autumn, 11=B&W, ...) to Sony BK4 0x1070175 code (1=Std, 12=B&W, ...) */
static uint8_t mock_bk4_style_code(void) {
    if (mock_cs_isp_box != 0) return 7u; /* Style Box != Standard */
    if (mock_cs_isp_style == 0) return 1u;
    if (mock_cs_isp_style == 2) return 7u;
    if (mock_cs_isp_style == 11) return 12u;
    return (uint8_t)(mock_cs_isp_style + 1);
}

static int wrap_backup_size(uint32_t id) {
    if (id == 0x1070175u || id == 0x1070178u || id == 0x1070187u ||
        id == 0x107018au || id == 0x1070762u) return 1;
    return api.size(id);
}
static int wrap_backup_read(uint32_t id, void *out) {
    uint8_t *b = (uint8_t *)out;
    if (id == 0x1070175u) { b[0] = mock_bk4_style_code(); return 1; }
    if (id == 0x1070178u) { b[0] = (uint8_t)(int8_t)mock_cs_isp_c; return 1; }
    if (id == 0x1070187u) { b[0] = (uint8_t)(int8_t)mock_cs_isp_s; return 1; }
    if (id == 0x107018au) { b[0] = (uint8_t)(int8_t)mock_cs_isp_sh; return 1; }
    if (id == 0x1070762u) { b[0] = (uint8_t)mock_cs_isp_box; return 1; }
    return api.read(id, out);
}

static int mock_cs_get1(void *self, int *out_val) {
    check(self == mock_cs_obj && out_val, "mock cs_get1");
    *out_val = mock_cs_inhibited ? 100 : mock_cs_isp_style;
    return 1;
}
static int mock_cs_get4(void *self, int *out_style, int *out_c, int *out_s, int *out_sh) {
    check(self == mock_cs_obj && out_style, "mock cs_get4");
    if (mock_cs_inhibited) { *out_style = 100; return 1; }
    *out_style = mock_cs_isp_style;
    if (out_c) *out_c = mock_cs_isp_c;
    if (out_s) *out_s = mock_cs_isp_s;
    if (out_sh) *out_sh = mock_cs_isp_sh;
    return 1;
}
static int mock_cs_get7(void *self, int *out_style, int *out_box, int *out_c, int *out_s, int *out_sh,
                        int query_style, int query_box) {
    check(self == mock_cs_obj && out_style && out_box, "mock cs_get7");
    if (mock_cs_inhibited) { *out_style = 100; return 1; }
    if (query_style == 98 && query_box == 0) {
        *out_style = mock_cs_isp_style;
        *out_box = mock_cs_isp_box;
        if (out_c) *out_c = mock_cs_isp_c;
        if (out_s) *out_s = mock_cs_isp_s;
        if (out_sh) *out_sh = mock_cs_isp_sh;
    } else {
        *out_style = query_style;
        *out_box = query_box;
        if (out_c) *out_c = (query_style == 0 ? mock_cs_isp_c : 2);
        if (out_s) *out_s = (query_style == 0 ? mock_cs_isp_s : -1);
        if (out_sh) *out_sh = (query_style == 0 ? mock_cs_isp_sh : 1);
    }
    return 1;
}
static int mock_cs_set5(void *self, int style, int box, int c, int s, int sh) {
    check(self == mock_cs_obj, "mock cs_set5");
    mock_cs_isp_style = style;
    mock_cs_isp_box = box;
    mock_cs_isp_c = c;
    mock_cs_isp_s = s;
    mock_cs_isp_sh = sh;
    mock_cs_set5_calls++;
    return 1;
}
static int mock_cs_set1(void *self, int val) {
    check(self == mock_cs_obj, "mock cs_set1");
    mock_cs_isp_style = val;
    mock_cs_isp_box = 0;
    mock_cs_set1_calls++;
    return 1;
}
static void *mock_cs_getter(void) { return mock_cs_obj; }

static uintptr_t mock_gen_got_slot;
static uintptr_t mock_disp_got_slot;
static uint32_t mock_icon_drawn, mock_icon_flag;
static void *mock_icon_drawn_target;
static unsigned mock_disp_calls;
static void *mock_disp_target;
static uint32_t mock_disp_val;
static uint8_t mock_gen_icon_obj[64];
/* Mock Sony widget hierarchy matching ILCE-7M3 4.04 viewUnified2.so + libObj.so:
 *   ACT_IconColorMode (vtable 0x408c77a8):
 *     +0x1c0 = main PAS_Icon (vtable 0x408cded0), +0x380 = main GEN_Icon
 *     +0x5a8 = contrast sub PAS_Icon, +0x768 = sub GEN_Icon
 *   Fn Menu tile (separate parent): PAS_Icon + 0x1c0 = GEN_Icon */
static uintptr_t mock_acm_words[0x11a0u / sizeof(uintptr_t)];
static uintptr_t mock_acm_vtable[84];
static uint32_t mock_acm_next_icon;
static uint32_t mock_pas_set_calls, mock_pas_last_icon;
static void *mock_pas_last_target;
static uintptr_t mock_fn_pas_words[0x3c0u / sizeof(uintptr_t)];
static uintptr_t mock_fn_menu_words[16];
static int mock_acm_attached;
static uintptr_t mock_acm_vt_val;
static const uintptr_t mock_pas_vt_val = 0x408cded0u;
static void *mock_acm_ptr(void) { return (void *)mock_acm_words; }
static void *mock_acm_main_pas(void) { return (uint8_t *)mock_acm_words + 0x1c0u; }
static void *mock_acm_main_gen(void) { return (uint8_t *)mock_acm_words + 0x380u; }
static void *mock_acm_sub_pas(void) { return (uint8_t *)mock_acm_words + 0x5a8u; }
static void *mock_acm_sub_gen(void) { return (uint8_t *)mock_acm_words + 0x768u; }
static void *mock_fn_pas_ptr(void) { return (void *)mock_fn_pas_words; }
static void *mock_fn_gen_ptr(void) { return (uint8_t *)mock_fn_pas_words + 0x1c0u; }
static void *mock_orig_acm_d1(void *self) { return self; }
static void mock_orig_acm_d0(void *self) { (void)self; }
static uintptr_t mock_orig_acm_s61(void *self, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
    (void)self; (void)a1; (void)a2; (void)a3;
    return 1u;
}
static uintptr_t mock_orig_acm_s31(void *self, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
    (void)a1; (void)a2; (void)a3;
    *(uint32_t *)((uint8_t *)self + 0x1160u) = mock_acm_next_icon;
    return 0u;
}
static uintptr_t mock_orig_acm_s80(void *self, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
    (void)a1; (void)a2; (void)a3;
    *(uint32_t *)((uint8_t *)self + 0x1160u) = mock_acm_next_icon;
    return 0u;
}
static void mock_pas_set_icon_id(void *pas, uint32_t icon_id) {
    mock_pas_set_calls++;
    mock_pas_last_target = pas;
    mock_pas_last_icon = icon_id;
}
static void *mock_widget_get_parent(const void *w) {
    if (w == mock_acm_main_gen()) return mock_acm_main_pas();
    if (w == mock_acm_main_pas()) return mock_acm_attached ? mock_acm_ptr() : 0;
    if (w == mock_acm_sub_gen()) return mock_acm_sub_pas();
    if (w == mock_acm_sub_pas()) return mock_acm_attached ? mock_acm_ptr() : 0;
    if (w == mock_fn_gen_ptr()) return mock_fn_pas_ptr();
    if (w == mock_fn_pas_ptr()) return (void *)mock_fn_menu_words;
    return 0;
}
static void mock_orig_gen_set_image(void *gen_icon, uint32_t id, uint32_t flag) {
    mock_icon_drawn_target = gen_icon;
    mock_icon_drawn = id;
    mock_icon_flag = flag;
}
static void call_gen_set_image(void *gen_icon, uint32_t id, uint32_t flag) {
    ((void (*)(void *, uint32_t, uint32_t))mock_gen_got_slot)(gen_icon, id, flag);
}
static void mock_orig_set_disp_state(void *widget, uint32_t disp) {
    mock_disp_calls++;
    mock_disp_target = widget;
    mock_disp_val = disp;
}

static void init_mock_cs_singleton(void) {
    for (unsigned i = 0; i < 30; i++) mock_cs_vtable[i] = 0;
    for (unsigned i = 0; i < 6; i++) mock_cs_obj[i] = 0;
    mock_cs_vtable[1] = 0xdeadbeefu; /* RTTI typeinfo slot */
    mock_cs_vtable[2 + 5]  = (uintptr_t)mock_cs_get1;
    mock_cs_vtable[2 + 7]  = (uintptr_t)mock_cs_get4;
    mock_cs_vtable[2 + 10] = (uintptr_t)mock_cs_get7;
    mock_cs_vtable[2 + 22] = (uintptr_t)mock_cs_set1;
    mock_cs_vtable[2 + 23] = (uintptr_t)mock_cs_set5;
    mock_cs_obj[0] = (uintptr_t)(mock_cs_vtable + 2);
    mock_cs_isp_style = mock_cs_isp_box = mock_cs_isp_c = mock_cs_isp_s = mock_cs_isp_sh = 0;
    mock_cs_inhibited = 0;
    mock_cs_set5_calls = mock_cs_set1_calls = 0;
    clear(&mock_cycle_report, sizeof(mock_cycle_report));
    clear(mock_acm_words, sizeof(mock_acm_words));
    clear(mock_acm_vtable, sizeof(mock_acm_vtable));
    clear(mock_fn_pas_words, sizeof(mock_fn_pas_words));
    clear(mock_fn_menu_words, sizeof(mock_fn_menu_words));
    mock_acm_vtable[0]  = (uintptr_t)mock_orig_acm_d1;
    mock_acm_vtable[1]  = (uintptr_t)mock_orig_acm_d0;
    mock_acm_vtable[31] = (uintptr_t)mock_orig_acm_s31;
    mock_acm_vtable[61] = (uintptr_t)mock_orig_acm_s61;
    mock_acm_vtable[80] = (uintptr_t)mock_orig_acm_s80;
    mock_acm_vt_val = (uintptr_t)mock_acm_vtable;
    mock_acm_next_icon = 0u;
    mock_pas_set_calls = mock_pas_last_icon = 0u;
    mock_pas_last_target = 0;
    *(uintptr_t *)mock_acm_ptr() = mock_acm_vt_val;
    *(uintptr_t *)((uint8_t *)mock_acm_ptr() + 28u) = (uintptr_t)mock_acm_ptr();
    *(uintptr_t *)mock_acm_main_pas() = mock_pas_vt_val;
    *(uintptr_t *)((uint8_t *)mock_acm_main_pas() + 16u) = ((uintptr_t)mock_acm_ptr() + 4u) | 1u;
    *(uintptr_t *)mock_acm_sub_pas() = mock_pas_vt_val;
    *(uintptr_t *)((uint8_t *)mock_acm_sub_pas() + 16u) = ((uintptr_t)mock_acm_ptr() + 4u) | 1u;
    *(uintptr_t *)mock_fn_pas_ptr() = mock_pas_vt_val;
    *(uintptr_t *)mock_fn_menu_words = 0x40999998u;
    mock_acm_attached = 1;
    a7_fl_cs_hook_test_getter(mock_cs_getter);
    mock_gen_got_slot = (uintptr_t)mock_orig_gen_set_image;
    mock_disp_got_slot = (uintptr_t)mock_orig_set_disp_state;
    mock_icon_drawn = mock_icon_flag = 0;
    mock_icon_drawn_target = 0;
    mock_disp_calls = 0;
    mock_disp_target = 0;
    mock_disp_val = 0;
    a7_fl_cs_hook_test_gen_icon(&mock_gen_got_slot, mock_orig_gen_set_image,
                                &mock_disp_got_slot, mock_orig_set_disp_state,
                                mock_widget_get_parent, mock_pas_vt_val, mock_acm_vt_val);
    a7_fl_cs_hook_test_acm(mock_acm_vtable, mock_pas_set_icon_id);
}
static int call_cs_get1(int *val) {
    uintptr_t *vt = (uintptr_t *)mock_cs_obj[0];
    return ((int (*)(void *, int *))vt[5])(mock_cs_obj, val);
}
static int call_cs_get4(int *s, int *c, int *sat, int *sh) {
    uintptr_t *vt = (uintptr_t *)mock_cs_obj[0];
    return ((int (*)(void *, int *, int *, int *, int *))vt[7])(mock_cs_obj, s, c, sat, sh);
}
static int call_cs_get7(int *s, int *b, int *c, int *sat, int *sh, int qs, int qb) {
    uintptr_t *vt = (uintptr_t *)mock_cs_obj[0];
    return ((int (*)(void *, int *, int *, int *, int *, int *, int, int))vt[10])(mock_cs_obj, s, b, c, sat, sh, qs, qb);
}
static int call_cs_set5(int s, int b, int c, int sat, int sh) {
    uintptr_t *vt = (uintptr_t *)mock_cs_obj[0];
    return ((int (*)(void *, int, int, int, int, int))vt[23])(mock_cs_obj, s, b, c, sat, sh);
}
#ifndef A7_FL_TEST_FUJI9_COLD_BOOT
static int call_cs_set1(int val) {
    uintptr_t *vt = (uintptr_t *)mock_cs_obj[0];
    return ((int (*)(void *, int))vt[22])(mock_cs_obj, val);
}
#endif
#endif

int a7_fl_dialog_watch_menu(uintptr_t base, void *manager, int (*owns)(const void *)) {
    check(base == 0x40000000 && manager == process_element && owns, "menu observer platform");
    dialog_owns_root = owns;
    return 0;
}
int a7_fl_dialog_open(uintptr_t base, void *manager, int (*commit)(void)) {
    check(base == 0x40000000 && manager == process_element && commit, "save dialog platform");
    dialog_commit = commit;
    return 0;
}
int a7_fl_dialog_files(uintptr_t base, void *manager, unsigned count,
                       const char *(*name)(unsigned), int (*select_file)(unsigned), int (*commit)(void)) {
    check(count && name && select_file, "file dialog callbacks");
    sd_select_cb = select_file; sd_name_cb = name; sd_file_count = count;
    return a7_fl_dialog_open(base, manager, commit);
}
int a7_fl_dialog_delete(uintptr_t view, void *manager, const char *name, int (*commit)(void)) {
    check(view == 0x40000000 && manager == process_element && name && name[0], "delete dialog platform");
    dialog_commit = commit;
    return 0;
}
int a7_fl_dialog_names(uintptr_t view, void *manager, const char *(*name)(uint32_t)) {
    check(view == 0x40000000 && manager == process_element && name, "custom name binding");
    custom_names = name;
    return 0;
}
int a7_fl_preview_request(uintptr_t base, const struct a7_fl_api *a,
                          int (*r)(void *, uintptr_t, unsigned), void *o) {
    (void)a; (void)r; (void)o;
    check(base == 0x40000000, "preview refresh base");
    preview_requests++;
    return 1;
}
#if !defined(A7_FL_TEST_FUJI9_COLD_BOOT) && !defined(A7_FL_HIDE_MENU_ENTRY)
static int confirm_dialog(void) {
    int (*c)(void) = dialog_commit;
    dialog_commit = 0;
    return c ? c() : -1;
}
#endif

/* Native CautionConfig / viewUnified2 mock hooks */
void *allocate(unsigned n) {
    unsigned w = (n + 7u) / 4u;
    check(heap_used + w <= sizeof(node_heap) / 4u, "node heap capacity");
    void *p = node_heap + heap_used;
    heap_used += w;
    for (unsigned i = 0; i < w; i++) ((uint32_t *)p)[i] = 0;
    return p;
}
void release(void *p) { (void)p; }
void unexpected(void) { check(0, "unexpected pure virtual"); }
static int element_init(void *e, int id) { (void)e; process_id = id; return 1; }
static int element_get(void *e, int *v) { (void)e; stock_calls++; *v = stock_value; return 1; }
static int element_set(void *e, int v) { (void)e; stock_calls++; stock_value = v; return 1; }
void *mock_element_factory(void *m, int id) { (void)m; process_id = id; return process_element; }
void *mock_action_select(void *view) { check(view == action_view, "action view ABI"); return action_selected; }
int mock_action_process(void *view, void *node) {
    check(view == action_view && node == action_selected, "selected action");
    int id = -1; ((int (*)(void *, int, int *))0x40683297)(node, 0xe, &id); return id;
}
void mock_action_flag(int value) { check(value == 1, "action flag"); action_flags++; }
static int stock_action(void *manager, int id) { (void)id; check(manager == manager_words, "stock action"); stock_actions++; return 1; }
static int stock_condition(void *manager, int id, int value) { (void)id; (void)value; check(manager == manager_words, "stock cond"); action_fallbacks++; return 1; }

#ifndef A7_FL_HIDE_MENU_ENTRY
#ifndef A7_FL_TEST_FUJI9_COLD_BOOT
static int set_value(int id, int value) { uintptr_t *vt = (uintptr_t *)manager_words[0]; return ((int (*)(void *, int, int))vt[17])(manager_words, id, value); }
static int exec_action(int id) { uintptr_t *vt = (uintptr_t *)manager_words[0]; return ((int (*)(void *, int))vt[21])(manager_words, id); }
#endif
static int get_value(int id, int *value) { uintptr_t *vt = (uintptr_t *)manager_words[0]; return ((int (*)(void *, int, int *))vt[3])(manager_words, id, value); }
#endif

static int store_read(void *ctx, unsigned slot, uint8_t *buf, unsigned cap, unsigned *len) {
    (void)ctx; check(slot < 2 && cap >= 128, "store read bounds");
    if (!slot_exists[slot]) { *len = 0; return 1; }
    bytes(buf, slot_bytes[slot], 128); *len = 128; return 0;
}
static int store_replace(void *ctx, unsigned slot, const uint8_t *before, unsigned blen, int exists, const uint8_t next[128]) {
    (void)ctx;
    check(slot < 2 && exists == (int)slot_exists[slot] && (!exists || (blen == 128 && same(before, slot_bytes[slot], 128))), "store preimage");
    bytes(slot_bytes[slot], next, 128); slot_exists[slot] = 1; slot_writes++; return 0;
}
static int work_read(void *ctx, unsigned slot, uint8_t *buf, unsigned cap, unsigned *len) {
    (void)ctx; check(slot < 2 && cap >= 128, "work read bounds");
    if (!work_exists[slot]) { *len = 0; return 1; }
    bytes(buf, work_bytes[slot], 128); *len = 128; return 0;
}
static int work_replace(void *ctx, unsigned slot, const uint8_t *before, unsigned blen, int exists, const uint8_t next[128]) {
    (void)ctx;
    check(slot < 2 && exists == (int)work_exists[slot] && (!exists || (blen == 128 && same(before, work_bytes[slot], 128))), "work preimage");
    bytes(work_bytes[slot], next, 128); work_exists[slot] = 1; work_writes++; return 0;
}
static int custom_read_slot(void *ctx, unsigned i, unsigned char *b, unsigned cap, unsigned *n) {
    (void)ctx; check(i < 2 && custom_sizes[i] <= cap, "custom read bounds");
    *n = custom_sizes[i]; bytes(b, custom_disk[i], *n); return custom_exists[i] ? 0 : 1;
}
static int custom_replace_slot(void *ctx, unsigned i, const unsigned char *before, unsigned n, int exists, const unsigned char *after, unsigned size) {
    (void)ctx;
    check(i < 2 && size == A7_CUSTOM_RECORD_BYTES && exists == custom_exists[i] && n == custom_sizes[i] && same(before, custom_disk[i], n), "custom preimage");
    bytes(custom_disk[i], after, size); custom_sizes[i] = size; custom_exists[i] = 1; custom_writes++; return 0;
}
void a7_custom_posix_io(struct a7_custom_io *io) { *io = (struct a7_custom_io){custom_read_slot, custom_replace_slot, 0}; }

static int mock_identity(void *o) { (void)o; return 1; }
static int mock_event(void *o, enum a7_fl_platform_event e) { (void)o; (void)e; return event_ok; }
static int mock_readable(void *o, uintptr_t p, unsigned n) { (void)o; return p != 0 && n > 0; }

#if (!defined(A7_FL_TEST_FUJI9_COLD_BOOT) || defined(A7_FL_GFX_DIAL_OBSERVE)) && !defined(A7_FL_HIDE_MENU_ENTRY)
void fixture_sd_action(void) {
    *(uint32_t *)(action_view + 0x130) = 1;
    *(uintptr_t *)(action_view + 0x150) = (uintptr_t)manager_words;
    *(int *)(action_view + 0x158) = 7;
    action_selected = parent.children[4];
    original_action(action_view);
}
#endif

#if !defined(A7_FL_TEST_FUJI9_COLD_BOOT) && !defined(A7_FL_HIDE_MENU_ENTRY)
/* SD card mock for testing import on top of the 3 auto-seeded GFX looks */
static const char sd_recipe_json[] = "{\"format\":\"A7FL-LOOK/1\",\"id\":\"gfx-acros-punch\",\"name\":\"ACROS Punch\",\"base\":\"FL9\",\"parameters\":{\"contrast\":5,\"highlights\":2,\"shadows\":-3,\"fade\":1,\"saturation\":0,\"sharpness\":0,\"sharpness_range\":3,\"clarity\":0,\"grain\":0,\"halation\":0,\"black\":-2,\"curve_shadow\":-1,\"midtone\":1,\"curve_highlight\":2,\"white\":1,\"vignette\":0}}";
static int sd_first(const char *p, unsigned flags, void *info) {
    check(p[0] == 'A' && flags == 128, "sd drive listing");
    *(const char **)info = "ACROS-punch.a7look";
    sd_device[10] = 'B';
    return 0;
}
static int sd_next(void *p) { (void)p; return 2; }
static const unsigned char *sd_drive(void *p) { (void)p; return sd_device; }
static uint32_t sd_mounted(void) { return 1u; }
static void *sd_open(const char *p, const char *m) {
    check(p[0] == 'B' && m[0] == 'r', "sd internal drive");
    sd_position = 0; return sd_device;
}
static unsigned sd_read_f(void *b, unsigned sz, unsigned cnt, void *f) {
    (void)f; check(sz == 1, "sd byte read");
    unsigned left = (unsigned)(sizeof(sd_recipe_json) - 1u) - sd_position;
    if (cnt > left) cnt = left;
    bytes(b, sd_recipe_json + sd_position, cnt);
    sd_position += cnt;
    return cnt;
}
static int sd_close(void *f) { (void)f; return 0; }
static int sd_eof(void *f) { (void)f; return sd_position == sizeof(sd_recipe_json) - 1u; }
static int sd_err(void *f) { return sd_eof(f) ? 8 : 0; }
#endif

#ifndef A7_FL_HIDE_MENU_ENTRY
static int str_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
#endif

static void init_platform_graph(struct a7_fl_platform *plat) {
    for (unsigned i = 0; i < 28; i++) manager_vtable_words[i] = process_vtable[i] = 0;
    manager_vtable_words[1] = 0x12345678u;
    manager_vtable_words[5] = (uintptr_t)stock_get;
    manager_vtable_words[19] = (uintptr_t)stock_set;
    manager_vtable_words[23] = (uintptr_t)stock_action;
    manager_vtable_words[24] = (uintptr_t)stock_condition;
    manager_words[0] = (uintptr_t)(manager_vtable_words + 2);
    process_element[0] = (uintptr_t)process_vtable;
    process_vtable[2] = (uintptr_t)element_init;
    process_vtable[5] = (uintptr_t)element_get;
    process_vtable[22] = (uintptr_t)element_set;

    typedef void *(*Ctor)(void *, void *, int, const void *);
    Ctor ctor = (Ctor)0x4068338du;
    ctor(&creative, 0, 0, 0);
    for (unsigned i = 0; i < 5; i++) ctor(siblings + i, 0, 0, 0);
    parent_children[0] = siblings; parent_children[1] = siblings + 1; parent_children[2] = &creative;
    parent_children[3] = siblings + 2; parent_children[4] = siblings + 3; parent_children[5] = siblings + 4;
    ctor(&parent, parent_children, 6, 0);
    parent.depth = 2;

    clear(plat, sizeof(*plat));
    plat->view_base = 0x40000000u;
    plat->caution_base = 0x40000000u;
    plat->view_manager = process_element;
    plat->manager = manager_words;
    plat->manager_vtable = manager_vtable_words + 2;
    plat->parent_vtable = (uintptr_t *)0x40918ec8u;
    plat->creative_style = &creative;
    plat->parents[0] = &parent;
    plat->parent_count = 1;
    plat->backup = api;
#ifdef A7_FL_CS_HOOK
    plat->backup.size = wrap_backup_size;
    plat->backup.read = wrap_backup_read;
#endif
    plat->storage = (struct a7_fl_store_io){store_read, store_replace, 0};
    plat->film_storage = (struct a7_fl_store_io){work_read, work_replace, 0};
    plat->identity = mock_identity;
    plat->event = mock_event;
    plat->readable = mock_readable;
    event_ok = 1;
}

static void init_reference_tables(void) {
    const uint8_t *stock[] = {a7_pkg_original[1], a7_pkg_original[2]};
    const uint8_t *legacy[] = {a7_pkg_capture1, a7_pkg_capture2};
    check(a7_capture_prepare(&ref_cap, &api, stock, legacy, a7_pkg_expand, a7_pkg_compress) == 0, "ref capture prepare");
    for (unsigned m = 0; m < A7_FL_FUJI_MODELS; m++) {
        check(a7_fuji_base(m, a7_pkg_original[0], a7_pkg_expand, a7_pkg_compress, ref_pv[m]) == 0, "ref fuji preview base");
    }
}

static void verify_live_tables(unsigned model, const A7FLColorParams *color, const int curve[5], const char *label) {
    uint8_t got[1280], exp[1280];
    if (model == 0) {
        for (unsigned t = 0; t < 3; t++) {
            check(api.read(0x30004u + t, got) == 1280, "read stock LUT");
            check(same(got, a7_pkg_original[t], 1280), label);
        }
    } else {
        check(a7_fl_fivepoint_preview(ref_pv[model - 1], a7_pkg_expand, a7_pkg_compress, color, curve, exp) == 0, "exp preview");
        check(api.read(0x30004u, got) == 1280 && same(got, exp, 1280), label);
        for (unsigned t = 0; t < 2; t++) {
            check(a7_capture_generate_curve(&ref_cap, t, (int)model, color, curve, exp) == 0, "exp cap");
            check(api.read(0x30005u + t, got) == 1280 && same(got, exp, 1280), label);
        }
    }
    check(api.read(0x30007u, got) == 1280 && same(got, a7_pkg_original[3], 1280), "0x30007 immutable");
    module_checks++;
}

static void setup_backup_tables(const uint8_t *t0, const uint8_t *t1, const uint8_t *t2) {
    reset();
    bytes(data_guarded + 1, t0, 1280);
    bytes(other_tables_data[0], t1, 1280);
    bytes(other_tables_data[1], t2, 1280);
    bytes(other_tables_data[2], a7_pkg_original[3], 1280);
}

#if defined(A7_FL_GFX_DIAL) && !defined(A7_FL_TEST_FUJI9_COLD_BOOT)
#ifdef A7_FL_GFX_DIAL_NATIVE
static int native_dial_selection(int *slot) {
    const A7FLColorParams zero = {0};
    const int curve[5] = {0};
    if (!call_cs_get1(slot) || *slot < 0 || *slot > 9) return 0;
#ifndef A7_FL_HIDE_MENU_ENTRY
    int menu = -1;
    if (!get_value(0x7000, &menu) || menu != *slot) return 0;
#endif
    verify_live_tables((unsigned)*slot, &zero, curve, "raw switches update preview and capture tables");
    return !a7_fl_status()->dirty && !a7_fl_status()->fault;
}
#endif
static const unsigned eligible = A7_DIAL_POSITION_VALID | A7_DIAL_STILL_M |
    A7_DIAL_FIXED_ISO | A7_DIAL_EV_INACTIVE | A7_DIAL_IDLE_LIVE_VIEW;
static uint32_t dial_ms;

static int tick(int pos, unsigned flags) {
    dial_ms += 50;
    struct a7_fl_dial_sample sample = {dial_ms, pos, flags};
    return a7_fl_dial_input(&sample);
}

static int settle(int pos, unsigned flags) {
    check(tick(pos, flags) == A7_DIAL_UNCHANGED, "first reading cannot apply");
    check(tick(pos, flags) == A7_DIAL_UNCHANGED, "50 ms cannot apply");
    return tick(pos, flags);
}

static void dial_flow(const A7FLColorParams *zero, const int zcurve[5]) {
    static const int slots[] = {1,2,3,4,5,6,7,8,9,0,1,2,3,4,5,6,7,8,9};
    static const unsigned guards[] = {A7_DIAL_POSITION_VALID, A7_DIAL_STILL_M,
        A7_DIAL_FIXED_ISO, A7_DIAL_EV_INACTIVE, A7_DIAL_IDLE_LIVE_VIEW};
    int fn = -1, menu = -1;
    unsigned sw = slot_writes, ww = work_writes, cw = custom_writes, pv = preview_requests;
    check(settle(4, eligible) == A7_DIAL_UNCHANGED, "parked dial at boot");
    for (unsigned i = 0; i < sizeof guards / sizeof guards[0]; i++) {
        check(tick(6, eligible) == 0, "start pending change");
        check(settle(6, eligible & ~guards[i]) == 0, "cancel on ineligible reading");
        check(settle(7, eligible & ~guards[i]) == 0, "ignore rotation while ineligible");
        check(settle(7, eligible) == 0, "no replay on re-entry");
    }
    check(settle(-10, eligible) == 0 && settle(10, eligible) == 0, "reject bad position");
    check(settle(0, eligible) == 0 && tick(-4, eligible) == 0, "pending before sleep");
    dial_ms += 5000;
    check(settle(-4, eligible) == 0, "wake does not complete an old change");
    check(a7_fl_dial_input(0) == 0 && settle(0, eligible) == 0, "lost sample re-arms");
    check(tick(1, eligible) == 0 && tick(2, eligible) == 0 && settle(0, eligible) == 0,
          "bounce back to original detent");
    mock_cs_inhibited = 1;
    check(settle(1, eligible) == A7_DIAL_REJECTED, "inhibited Creative Style");
    mock_cs_inhibited = 0;
    check(settle(1, eligible) == 0, "never retry a rejected move on a timer");
    check(slot_writes == sw && work_writes == ww && custom_writes == cw &&
          preview_requests == pv, "ignored dial readings cause zero writes or refreshes");

    for (int pos = -9; pos <= 9; pos++) {
        int want = slots[pos + 9];
        check(settle(pos, eligible) == A7_DIAL_APPLIED, "settled position selected");
        check(call_cs_get1(&fn) && fn == want, "dial and Fn agree");
#ifndef A7_FL_HIDE_MENU_ENTRY
        check(get_value(0x7000, &menu) && menu == want, "dial and Creative Look menu agree");
#else
        (void)menu;
#endif
        check(!a7_fl_status()->dirty && !a7_fl_status()->fault, "clean switch");
        verify_live_tables((unsigned)want, zero, zcurve, "19 detents exact preview and capture");
        sw = slot_writes; ww = work_writes; cw = custom_writes; pv = preview_requests;
        check(settle(pos, eligible) == 0 && sw == slot_writes && ww == work_writes &&
              cw == custom_writes && pv == preview_requests, "parked dial does no work");
    }
    check(tick(8, eligible) == 0 && tick(7, eligible) == 0 && settle(6, eligible) == 1 &&
          preview_requests == pv + 1, "fast spin applies only the last position");
    check(tick(-1, eligible) == 0 && call_cs_set1(4) && settle(-1, eligible) == 0 &&
          call_cs_get1(&fn) && fn == 4, "Fn wins over a pending change");
    check(tick(-2, eligible) == 0 && call_cs_set5(2, 0, 0, 0, 0) && settle(-2, eligible) == 0 &&
          call_cs_get1(&fn) && fn == 2, "Fn five-parameter selection also wins");
    check(settle(0, eligible) == 1, "return to Standard");
    verify_live_tables(0, zero, zcurve, "dial restores factory tables");
}
#endif

void guest_main(void) {
    *(volatile uint32_t *)0x43ffe008 = 0x5f000000u;
    setup_backup_tables(a7_pkg_original[0], a7_pkg_original[1], a7_pkg_original[2]);
    init_reference_tables();

    /* Verify all 9 Fujifilm models produce 9 distinct preview LUTs */
    for (unsigned i = 0; i < 9; i++) {
        check(!same(ref_pv[i], a7_pkg_original[0], 1280), "fuji preview differs from stock");
        for (unsigned j = i + 1; j < 9; j++) {
            check(!same(ref_pv[i], ref_pv[j], 1280), "all 9 fuji preview LUTs distinct");
        }
    }

    struct a7_fl_platform plat;
    init_platform_graph(&plat);
#ifdef A7_FL_CS_HOOK
    init_mock_cs_singleton();
#endif

#ifdef A7_FL_TEST_FUJI9_COLD_BOOT
    /* Simulate a cold boot AFTER user saved GFX ACROS (slot 9, base=9) AND suffered a power cut
     * mid-transition from GFX Classic Neg. (preset 4) -> GFX ACROS (model 9). */
    struct a7_fl_preference p4 = {0}, p9 = {0};
    p4.generation = 5; p4.schema = 6; p4.enabled = 4;
    for (unsigned i = 0; i < 8; i++) p4.parameters[i] = (i == 6 ? 3 : 0);
    p4.other_parameters[6] = p4.third_parameters[6] = 3;
    for (unsigned b = 0; b < 3; b++) p4.extra_parameters[b][6] = 3;
    A7FLColorParams zero = {0, 0, 0, 0, 0};
    int zcurve[5] = {0, 0, 0, 0, 0};
    uint8_t t0_p4[1280], t1_p4[1280], t2_p4[1280];
    check(a7_fl_fivepoint_preview(ref_pv[3], a7_pkg_expand, a7_pkg_compress, &zero, zcurve, t0_p4) == 0, "boot p4 t0");
    check(a7_capture_generate_curve(&ref_cap, 0, 4, &zero, zcurve, t1_p4) == 0, "boot p4 t1");
    check(a7_capture_generate_curve(&ref_cap, 1, 4, &zero, zcurve, t2_p4) == 0, "boot p4 t2");
    p4.candidate_crc = a7_fl_crc(t0_p4, 1280);
    check(a7_fl_preference_encode(slot_bytes[0], &p4, a7_pkg_original_sha, a7_pkg_build) == 0, "encode A7FL0");
    slot_exists[0] = 1;

    struct a7_custom_catalog cat;
    a7_custom_empty(&cat);
    for (unsigned k = 0; k < 3; k++) {
        struct a7_custom_look l = {0};
        for (unsigned j = 0; a7_fuji_extra_seed[k].id[j]; j++) l.id[j] = a7_fuji_extra_seed[k].id[j];
        for (unsigned j = 0; a7_fuji_extra_seed[k].name[j]; j++) l.name[j] = a7_fuji_extra_seed[k].name[j];
        l.base = a7_fuji_extra_seed[k].base; l.values[6] = 3;
        if (k == 2) { l.values[0] = 3; l.values[10] = -2; } /* ACROS: contrast +3, black -2 */
        struct a7_custom_catalog step;
        check(a7_custom_append(&cat, &l, &step) == 0, "boot append seed");
        cat = step;
    }
    cat.active = 9; cat.wet_initialized = 1; cat.generation = 10;
    check(a7_custom_encode(&cat, custom_disk[0]) == 0, "encode A7CU0");
    custom_sizes[0] = A7_CUSTOM_RECORD_BYTES; custom_exists[0] = 1;

    check(a7_custom_effective(&cat, 9, &p4, &p9) == 0, "boot effective p9");
    check(p9.enabled == 1 && p9.fuji_model == 9 && p9.parameters[0] == 3 && p9.film[0][2] == -2, "p9 fields");
    A7FLColorParams c9 = {3, 0, 0, 0, 0};
    int k9[5] = {-2, 0, 0, 0, 0};
    uint8_t t0_p9[1280];
    check(a7_fl_fivepoint_preview(ref_pv[8], a7_pkg_expand, a7_pkg_compress, &c9, k9, t0_p9) == 0, "boot p9 t0");
    p9.candidate_crc = a7_fl_crc(t0_p9, 1280);

    struct a7_fl_worklog wl;
    struct a7_fl_store_io wio = {work_read, work_replace, 0};
    check(a7_fl_worklog_open(&wl, &wio, a7_pkg_original_sha, a7_pkg_build) == 0, "wl open");
    check(a7_fl_worklog_prepare(&wl, &p4) == 0, "wl prep p4");
    check(a7_fl_worklog_prepare(&wl, &p9) == 0, "wl prep p9");

    /* Torn power cut: 0x30004 already has ACROS, while 0x30005 & 0x30006 still have Classic Neg.! */
    setup_backup_tables(t0_p9, t1_p4, t2_p4);

    check(a7_fl_prepare(&plat) == 0, "boot prepare");
    check(a7_fl_initialize_color_prepared() == 0, "boot initialize_color recovers torn GFX ACROS");
    check(!a7_fl_status()->fault, "boot healthy");
    verify_live_tables(9, &c9, k9, "cold boot restored GFX ACROS across all 3 LUTs");

#ifdef A7_FL_CS_HOOK
    /* Verify Fn Menu / Custom Key Creative Style hook is ALREADY active on cold boot BEFORE MENU opens! */
    check(a7_fl_cs_hook_status()->active == 1, "cold boot CS hook active before MENU");
    check(mock_cs_obj[0] != (uintptr_t)(mock_cs_vtable + 2), "cold boot singleton vtable hooked");
    {
        int s = -1, b = -1, c = -1, sat = -1, sh = -1, v1 = -1;
        check(call_cs_get7(&s, &b, &c, &sat, &sh, 98, 0) == 1 && s == 9 && b == 0 && c == 0 && sat == 0 && sh == 0,
              "cold boot Fn getValue7 reports GFX ACROS (slot 9)");
        check(call_cs_get4(&s, &c, &sat, &sh) == 1 && s == 9 && c == 0 && sat == 0 && sh == 0,
              "cold boot getValue4 reports GFX ACROS");
        check(call_cs_get1(&v1) == 1 && v1 == 9, "cold boot getValue1 reports GFX ACROS");

        /* Switch from ACROS (9) -> Classic Neg. (4) via Fn BEFORE MENU is ever opened! */
        unsigned prev_pv = preview_requests;
        check(call_cs_get7(&s, &b, &c, &sat, &sh, 4, 0) == 1 && s == 4 && b == 0 && c == 0 && sat == 0 && sh == 0,
              "cold boot Fn preview query slot 4 neutral");
        check(call_cs_set5(4, 0, 0, 0, 0) == 1, "cold boot Fn setValue5 slot 4");
        check(preview_requests == prev_pv + 1, "cold boot Fn triggered Live View preview cycle");
        check(mock_cs_isp_style == 0 && mock_cs_isp_box == 0 && mock_cs_isp_c == 0 && mock_cs_isp_s == 0 && mock_cs_isp_sh == 0,
              "cold boot Fn locks Sony ISP to neutral Standard");
        verify_live_tables(4, &zero, zcurve, "cold boot Fn switched LUTs to Classic Neg.");
        check(call_cs_get7(&s, &b, &c, &sat, &sh, 98, 0) == 1 && s == 4, "cold boot Fn reports slot 4");

        /* Switch back to ACROS (9) via Fn and verify saved ACROS tweaks (+3 contrast, -2 black) survived! */
        check(call_cs_set5(9, 0, 0, 0, 0) == 1, "cold boot Fn setValue5 back to slot 9");
        check(preview_requests == prev_pv + 2, "cold boot Fn triggered 2nd Live View preview cycle");
        check(mock_cs_isp_style == 0 && mock_cs_isp_box == 0, "cold boot Fn still locks Sony ISP to Standard");
        verify_live_tables(9, &c9, k9, "cold boot Fn restored saved GFX ACROS tweaks");
    }
#endif

    check(a7_fl_install_prepared(0x40000000u, process_element) == 0, "boot menu install");
#ifdef A7_FL_HIDE_MENU_ENTRY
    check(parent.count == 6 && a7_fl_status()->parents == 0, "Creative Look menu hidden on cold boot");
    /* Verify Live View GOT icon hook maps mode==0 AND mode==1 Std -> ACROS (0x0205c7b6) right from cold boot,
     * while leaving Fn Menu Std tile (0x0205c7ad) untouched! */
    call_gen_set_image(mock_gen_icon_obj, 0x0205c092u, 0u);
    check(mock_icon_drawn == 0x0205c7b6u, "cold boot mode==0 Live View icon shows GFX ACROS");
    call_gen_set_image(mock_acm_main_gen(), 0x0205c7adu, 0u);
    check(mock_icon_drawn == 0x0205c7b6u, "cold boot mode==1 Live View icon shows GFX ACROS (attached)");
    mock_acm_attached = 0;
    call_gen_set_image(mock_acm_main_gen(), 0x0205c7adu, 0u);
    check(mock_icon_drawn == 0x0205c7b6u, "cold boot mode==1 Live View icon shows GFX ACROS (pre-attach)");
    mock_acm_attached = 1;
    call_gen_set_image(mock_fn_gen_ptr(), 0x0205c7adu, 0u);
    check(mock_icon_drawn == 0x0205c7adu, "cold boot Fn Menu Std tile stays untouched");
    check(a7_fl_cs_hook_status()->acm_hook_active == 1, "cold boot ACM vtable active");
    mock_pas_set_calls = 0;
    mock_acm_next_icon = 0x0205c7adu;
    ((uintptr_t (*)(void *, uintptr_t, uintptr_t, uintptr_t))mock_acm_vtable[80])(mock_acm_ptr(), 0u, 0u, 0u);
    check(mock_pas_set_calls == 1 && mock_pas_last_icon == 0x0205c7b6u &&
          *(uint32_t *)((uint8_t *)mock_acm_ptr() + 0x1160u) == 0x0205c7b6u,
          "cold boot slot 80 remaps Std to GFX ACROS (AC)");
    put("FUJI_GFX9_COLD_BOOT_PASSED: torn worklog recovery + GFX ACROS + hidden menu + Live View icon\n");
#else
    int cur = -1;
    check(get_value(0x7000, &cur) && cur == 9, "cold boot menu selects slot 9 (GFX ACROS)");
    check(str_eq(custom_names(A7_FL_CUSTOM_TITLE_FIRST + 0), "GFX ASTIA"), "cold boot name 7");
    check(str_eq(custom_names(A7_FL_CUSTOM_TITLE_FIRST + 1), "GFX PRO Neg.Std"), "cold boot name 8");
    check(str_eq(custom_names(A7_FL_CUSTOM_TITLE_FIRST + 2), "GFX ACROS"), "cold boot name 9");
    put("FUJI_GFX9_COLD_BOOT_PASSED: torn worklog recovery + GFX ACROS persistence + menu sync\n");
#endif
    finish();
#else
    /* Virgin stock 4.04 boot + all 9 Fujifilm GFX looks + sliders + 5-point curve + SD import + delete */
    check(a7_fl_prepare(&plat) == 0, "virgin prepare");
#ifdef A7_FL_HIDE_MENU_ENTRY
    /* Verify cold-boot initialize_color starts dial & CS hook BEFORE MENU is ever opened! */
    check(a7_fl_initialize_color_prepared() == 0, "virgin cold-boot color init");
    check(custom_writes == 1, "one-time fuji seed saved to A7CU0");
    check(a7_fl_cs_hook_status()->active == 1, "CS hook active on cold boot before MENU");
    A7FLColorParams zero = {0, 0, 0, 0, 0};
    int zcurve[5] = {0, 0, 0, 0, 0};
    verify_live_tables(0, &zero, zcurve, "initial Off matches stock 4.04");
#ifdef A7_FL_GFX_DIAL_NATIVE
    extern int a7_dial_fixture_test(int (*)(int *), void (*)(const char *));
    int failure_line = a7_dial_fixture_test(native_dial_selection, put);
    if (failure_line) {
        char line[4] = {'0' + failure_line / 100, '0' + failure_line / 10 % 10, '0' + failure_line % 10, 0};
        put("Dial fixture line "); put(line); put("\n");
    }
    check(!failure_line, "raw dial input, clock and Fn integration BEFORE MENU");
    verify_live_tables(0, &zero, zcurve, "input reader restored Standard");
    put("GFX_DIAL_READER_PASSED: 4.04 cache and ISO getters, simulated keys, clock, Fn and stop\n");
#endif
#ifdef A7_FL_GFX_DIAL
    dial_flow(&zero, zcurve);
    put("GFX_DIAL_SIMULATION_PASSED: 19 positions, eligibility, Fn priority, cold-boot dial\n");
#endif
    check(a7_fl_install_prepared(0x40000000u, process_element) == 0, "virgin menu install (hidden)");
    check(!a7_fl_status()->fault && a7_fl_status()->installed && a7_fl_status()->parents == 0 && parent.count == 6,
          "Creative Look & SD Import cleanly hidden from MENU");
#else
    check(a7_fl_install_prepared(0x40000000u, process_element) == 0, "virgin install");
    check(!a7_fl_status()->fault && a7_fl_status()->installed, "module installed cleanly");

    /* Verify auto-seeded 3 extra Fujifilm looks exist immediately on first boot! */
    check(custom_writes == 1, "one-time fuji seed saved to A7CU0");
    check(str_eq(custom_names(A7_FL_CUSTOM_TITLE_FIRST + 0), "GFX ASTIA"), "seed slot 7 = GFX ASTIA");
    check(str_eq(custom_names(A7_FL_CUSTOM_TITLE_FIRST + 1), "GFX PRO Neg.Std"), "seed slot 8 = GFX PRO Neg.Std");
    check(str_eq(custom_names(A7_FL_CUSTOM_TITLE_FIRST + 2), "GFX ACROS"), "seed slot 9 = GFX ACROS");
    check(custom_names(A7_FL_CUSTOM_TITLE_FIRST + 3) == 0, "no extra seed beyond 9");

    a7_menu_node *look = parent.children[3];
    check(look && parent.count == 8, "Creative Look + SD Import attached");
    check(look->children[0]->children[0]->count == 10, "mode selector has Off + 9 GFX looks = 10 entries");

    /* Switch through ALL 9 Fujifilm looks and verify exact Live View (0x30004) + Capture (0x30005, 0x30006) bytes */
    A7FLColorParams zero = {0, 0, 0, 0, 0};
    int zcurve[5] = {0, 0, 0, 0, 0};
    verify_live_tables(0, &zero, zcurve, "initial Off matches stock 4.04");
#ifdef A7_FL_GFX_DIAL_NATIVE
    extern int a7_dial_fixture_test(int (*)(int *), void (*)(const char *));
    int failure_line = a7_dial_fixture_test(native_dial_selection, put);
    if (failure_line) {
        char line[4] = {'0' + failure_line / 100, '0' + failure_line / 10 % 10, '0' + failure_line % 10, 0};
        put("Dial fixture line "); put(line); put("\n");
    }
    check(!failure_line, "raw dial input, clock and Fn integration");
    verify_live_tables(0, &zero, zcurve, "input reader restored Standard");
    put("GFX_DIAL_READER_PASSED: 4.04 cache and ISO getters, simulated keys, clock, Fn and stop\n");
#endif
#ifdef A7_FL_GFX_DIAL
    dial_flow(&zero, zcurve);
#endif
    for (unsigned slot = 1; slot <= 9; slot++) {
        check(set_value(0x7000, (int)slot), "select GFX look");
        int readback = -1;
        check(get_value(0x7000, &readback) && readback == (int)slot, "mode enum readback");
        verify_live_tables(slot, &zero, zcurve, "GFX look 1..9 exact preview + AdobeRGB + sRGB");
    }

    /* Native UI uses nonnegative enums (signed -9..+9 maps to 0..18).
     * Test sliders + 5-point curve on extended look 9 (GFX ACROS), Save, and Cancel */
    check(set_value(0x7001, 4 + 9), "ACROS contrast +4");
    check(set_value(native_adjust_field_id(8), -3 + 9), "ACROS black -3");
    A7FLColorParams c_acros = {4, 0, 0, 0, 0};
    int k_acros[5] = {-3, 0, 0, 0, 0};
    verify_live_tables(9, &c_acros, k_acros, "ACROS contrast+curve live update");
    check(exec_action(0x7009) && confirm_dialog() == 0, "save ACROS");
    check(!a7_fl_status()->dirty, "ACROS clean after save");

    /* Unsaved edit on ACROS followed by Cancel restores saved ACROS */
    check(set_value(0x7001, -5 + 9), "unsaved ACROS contrast -5");
#ifdef A7_FL_GFX_DIAL
    check(a7_fl_dial_input(0) == 0 && settle(0, eligible) == 0 &&
          settle(3, eligible) == A7_DIAL_REJECTED && a7_fl_status()->dirty,
          "dial cannot save or discard an unsaved ACROS edit");
#endif
    check(a7_fl_cancel() == 0, "cancel ACROS edit");
    verify_live_tables(9, &c_acros, k_acros, "cancel restores saved ACROS");

    /* Switch from extended look 9 back to built-in look 4 (GFX Classic Neg.), edit, Save */
    check(set_value(0x7000, 4), "switch ACROS -> Classic Neg.");
    verify_live_tables(4, &zero, zcurve, "Classic Neg. base tables");
    check(set_value(0x7001, 2 + 9), "Classic Neg. contrast +2");
    check(set_value(0x7005, -2 + 9), "Classic Neg. saturation -2");
    check(set_value(native_adjust_field_id(10), 3 + 9), "Classic Neg. midtone +3");
    A7FLColorParams c_cn = {2, 0, 0, 0, -2};
    int k_cn[5] = {0, 0, 3, 0, 0};
    verify_live_tables(4, &c_cn, k_cn, "Classic Neg. sliders+curve live update");
    check(exec_action(0x7009) && confirm_dialog() == 0, "save Classic Neg.");

    /* Test SD card import using base FL9 (ACROS) into slot 10 without disturbing slots 7..9 */
    struct a7_sd_api fs = {sd_first, sd_next, sd_open, sd_read_f, sd_close, sd_eof, sd_err, sd_drive, sd_mounted};
    a7_fl_sd_test_api(&fs);
    fixture_sd_action();
    check(dialog_commit && sd_file_count == 1 && sd_select_cb(0) == 0 && confirm_dialog() == 0, "import FL9-based SD recipe");
    check(look->children[0]->children[0]->count == 11, "mode selector grew to 11");
    check(str_eq(custom_names(A7_FL_CUSTOM_TITLE_FIRST + 3), "ACROS Punch"), "imported slot 10 name");
#ifdef A7_FL_GFX_DIAL
    check(a7_fl_dial_input(0) == 0 && settle(0, eligible) == 0 &&
          settle(-1, eligible) == A7_DIAL_APPLIED, "ACROS with imported variant present");
    verify_live_tables(9, &c_acros, k_acros, "select seeded ACROS with saved edits");
    check(settle(4, eligible) == A7_DIAL_APPLIED, "dial selects saved Classic Neg.");
    verify_live_tables(4, &c_cn, k_cn, "dial preserves Classic Neg. edits");
#endif
    check(set_value(0x7000, 10), "select imported FL9 recipe");
    A7FLColorParams c_imp = {5, 2, -3, 1, 0};
    int k_imp[5] = {-2, -1, 1, 2, 1};
    verify_live_tables(9, &c_imp, k_imp, "imported FL9 recipe exact tables");
#ifdef A7_FL_GFX_DIAL
    check(exec_action(0x7009) && confirm_dialog() == 0, "save imported variant");
    unsigned pv_imported = preview_requests;
    check(a7_fl_dial_input(0) == 0 && settle(0, eligible) == 0 &&
          settle(9, eligible) == A7_DIAL_APPLIED, "leave imported ACROS for seeded ACROS");
    verify_live_tables(9, &c_acros, k_acros, "seeded ACROS replaces imported ACROS");
    check(preview_requests == pv_imported + 1, "refresh after same-base import");
    check(set_value(0x7000, 10), "return to the imported variant from the menu");
    verify_live_tables(9, &c_imp, k_imp, "imported recipe unchanged by dial");
    put("GFX_DIAL_SIMULATION_PASSED: 19 positions, eligibility, Fn priority, edits, SD isolation\n");
#endif

    /* Delete imported slot 10 and confirm fallback to saved Classic Neg., then Off -> stock 4.04 */
    check(exec_action(0x7013) && confirm_dialog() == 0, "delete imported slot 10");
    check(look->children[0]->children[0]->count == 10, "mode selector back to 10");
    verify_live_tables(4, &c_cn, k_cn, "delete restored Classic Neg.");
    check(set_value(0x7000, 0), "switch Off");
    verify_live_tables(0, &zero, zcurve, "Off restored exact stock 4.04 LUTs");
    check(exec_action(0x7009) && confirm_dialog() == 0, "save Off before Fn sweep");
#endif

#ifdef A7_FL_CS_HOOK
    /* Comprehensive Fn Menu / Custom Key / Inhibition / Pass-through / Bi-directional Sync tests */
    check(a7_fl_cs_hook_status()->active == 1, "CS hook active after install");
    {
        int s = -1, b = -1, c = -1, sat = -1, sh = -1, v1 = -1, menu_val = -1;
        /* Initial Off -> Fn sees Standard (0) */
        check(call_cs_get7(&s, &b, &c, &sat, &sh, 98, 0) == 1 && s == 0 && b == 0, "Fn sees Standard when Off");

        /* Spin Fn dial across all 9 Fujifilm GFX looks */
        for (unsigned slot = 1; slot <= 9; slot++) {
            unsigned prev_pv = preview_requests;
            unsigned prev_set5 = mock_cs_set5_calls;
            check(call_cs_get7(&s, &b, &c, &sat, &sh, (int)slot, 0) == 1 &&
                  s == (int)slot && b == 0 && c == 0 && sat == 0 && sh == 0, "Fn query GFX slot neutral");
            check(call_cs_set5((int)slot, 0, 0, 0, 0) == 1, "Fn select GFX slot");
            check(preview_requests == prev_pv + 1, "Fn triggered Live View preview cycle");
            check(mock_cs_set5_calls == prev_set5, "Fn skipped no-op orig_set5 while already neutral Standard");
            check(mock_cs_isp_style == 0 && mock_cs_isp_box == 0 &&
                  mock_cs_isp_c == 0 && mock_cs_isp_s == 0 && mock_cs_isp_sh == 0,
                  "Fn locked Sony ISP to neutral Standard");
#ifndef A7_FL_HIDE_MENU_ENTRY
            if (slot == 4) {
                verify_live_tables(4, &c_cn, k_cn, "Fn slot 4 preserved saved Classic Neg. tweaks");
            } else if (slot == 9) {
                verify_live_tables(9, &c_acros, k_acros, "Fn slot 9 preserved saved ACROS tweaks");
            } else {
                verify_live_tables(slot, &zero, zcurve, "Fn slot 1..9 exact preview + AdobeRGB + sRGB");
            }
#else
            verify_live_tables(slot, &zero, zcurve, "Fn slot 1..9 exact preview + AdobeRGB + sRGB");
#endif
            check(!a7_fl_status()->dirty, "Fn switch durably persisted");
            check(call_cs_get7(&s, &b, &c, &sat, &sh, 98, 0) == 1 && s == (int)slot && b == 0, "Fn get7 active");
            check(call_cs_get4(&s, &c, &sat, &sh) == 1 && s == (int)slot, "Fn get4 active");
            check(call_cs_get1(&v1) == 1 && v1 == (int)slot, "Fn get1 active");
#ifndef A7_FL_HIDE_MENU_ENTRY
            check(get_value(0x7000, &menu_val) && menu_val == (int)slot, "Fn synced Creative Look menu");
#else
            (void)menu_val;
#endif
        }

        /* Redundant Fn setValue5 on already-active slot 9 performs zero flash writes AND zero flicker */
        unsigned sw0 = slot_writes, ww0 = work_writes, cw0 = custom_writes;
        unsigned set5_0 = mock_cs_set5_calls, pv_0 = preview_requests;
        check(call_cs_set5(9, 0, 3, -2, 2) == 1, "redundant Fn set5 with Sony CS sliders");
        check(slot_writes == sw0 && work_writes == ww0 && custom_writes == cw0, "redundant Fn switch zero flash writes");
        check(mock_cs_set5_calls == set5_0 && preview_requests == pv_0 &&
              mock_cs_isp_style == 0 && mock_cs_isp_c == 0 && mock_cs_isp_s == 0 && mock_cs_isp_sh == 0,
              "redundant Fn OK causes zero flicker and strips Sony CS sliders");

        /* Rapid spin while preview cycle is in-flight (pending == 2): coalesces without calling orig_set5 */
        mock_cycle_report.pending = 2;
        unsigned pv_p = preview_requests, set5_p = mock_cs_set5_calls;
        check(call_cs_set5(5, 0, 0, 0, 0) == 1, "rapid spin during pending preview cycle");
        check(preview_requests == pv_p + 1 && mock_cs_set5_calls == set5_p,
              "pending cycle coalesced via refresh_preview without premature orig_set5");
        verify_live_tables(5, &zero, zcurve, "rapid spin wrote GFX REALA ACE");
        mock_cycle_report.pending = 0;

        /* setValue1 path (Custom Key / direct setter) */
        unsigned pv_s1 = preview_requests;
        check(call_cs_set1(6) == 1, "cs_set1 selects GFX Velvia (6)");
        check(preview_requests == pv_s1 + 1, "cs_set1 triggered Live View preview cycle");
        check(mock_cs_isp_style == 0 && mock_cs_isp_box == 0, "cs_set1 locks ISP to Standard");
        verify_live_tables(6, &zero, zcurve, "cs_set1 exact GFX Velvia tables");
        check(call_cs_get1(&v1) == 1 && v1 == 6, "cs_get1 reports 6");

        /* Picture Profile inhibition pass-through (100) */
        mock_cs_inhibited = 1;
        check(call_cs_get7(&s, &b, &c, &sat, &sh, 98, 0) == 1 && s == 100, "PP inhibit preserved in get7");
        check(call_cs_get4(&s, &c, &sat, &sh) == 1 && s == 100, "PP inhibit preserved in get4");
        check(call_cs_get1(&v1) == 1 && v1 == 100, "PP inhibit preserved in get1");
        mock_cs_inhibited = 0;
        check(call_cs_get1(&v1) == 1 && v1 == 6, "un-inhibited get1 returns 6");

        /* Stock B&W (11) pass-through turns GFX Off and forwards (11, 0, ...) untouched */
        check(call_cs_set5(11, 0, 1, 0, -1) == 1, "stock B&W pass-through");
        check(mock_cs_isp_style == 11 && mock_cs_isp_box == 0 && mock_cs_isp_c == 1 && mock_cs_isp_sh == -1,
              "stock B&W forwarded untouched to Sony ISP");
        verify_live_tables(0, &zero, zcurve, "stock B&W turned GFX LUT Off");
        check(call_cs_get7(&s, &b, &c, &sat, &sh, 98, 0) == 1 && s == 11 && b == 0, "Fn reports B&W (11)");
#ifndef A7_FL_HIDE_MENU_ENTRY
        check(get_value(0x7000, &menu_val) && menu_val == 0, "Creative Look menu reports Off during B&W");
#endif

        /* Switching from B&W (non-Standard) -> GFX Classic Chrome (3) calls orig_set5(0,0,0,0,0) directly! */
        unsigned set5_bw = mock_cs_set5_calls, pv_bw = preview_requests;
        check(call_cs_set5(3, 0, 0, 0, 0) == 1, "Fn switch B&W -> GFX Classic Chrome (3)");
        check(mock_cs_set5_calls == set5_bw + 1 && preview_requests == pv_bw,
              "B&W -> GFX uses direct ISP transition (instant reload)");
        check(mock_cs_isp_style == 0 && mock_cs_isp_box == 0 && mock_cs_isp_c == 0 && mock_cs_isp_s == 0 && mock_cs_isp_sh == 0,
              "B&W -> GFX reset Sony ISP to neutral Standard");
        verify_live_tables(3, &zero, zcurve, "GFX Classic Chrome active before Style Box");

        /* Style Box 1 (box=1) pass-through turns GFX Off and forwards untouched */
        check(call_cs_set5(2, 1, 1, -1, 0) == 1, "Style Box 1 pass-through");
        check(mock_cs_isp_style == 2 && mock_cs_isp_box == 1 && mock_cs_isp_c == 1 && mock_cs_isp_s == -1,
              "Style Box 1 forwarded untouched");
        verify_live_tables(0, &zero, zcurve, "Style Box 1 turned GFX LUT Off");
        check(call_cs_get7(&s, &b, &c, &sat, &sh, 98, 0) == 1 && s == 2 && b == 1, "Fn reports Style Box 1");

        /* GFX ETERNA (1) -> neutral Standard (0) triggers Live View refresh AND masks temporary Neutral! */
        check(call_cs_set5(1, 0, 0, 0, 0) == 1, "Fn select GFX ETERNA (1) from Style Box");
        verify_live_tables(1, &zero, zcurve, "GFX ETERNA active");
        unsigned pv_off = preview_requests;
        check(call_cs_set5(0, 0, 0, 0, 0) == 1, "Fn switch GFX ETERNA -> neutral Standard (Off)");
        check(preview_requests == pv_off + 1, "GFX -> Standard triggered Live View reload");
        verify_live_tables(0, &zero, zcurve, "Standard turned GFX LUT Off");

        /* Anti-flicker guard: while preview cycle temporarily sets ISP to Neutral (2) with GFX Off (0),
         * Fn Menu getters still report Standard (0) instead of flickering to GFX ETERNA-BB (2)! */
        mock_cs_isp_style = 2;
        mock_cycle_report.pending = 2;
        check(call_cs_get7(&s, &b, &c, &sat, &sh, 98, 0) == 1 && s == 0 && b == 0, "anti-flicker get7 masks Neutral");
        check(call_cs_get4(&s, &c, &sat, &sh) == 1 && s == 0, "anti-flicker get4 masks Neutral");
        check(call_cs_get1(&v1) == 1 && v1 == 0, "anti-flicker get1 masks Neutral");
        mock_cs_isp_style = 0;
        mock_cycle_report.pending = 0;

        /* Live View OSD ACT_IconColorMode vtable hook + GEN_Icon::setImage GOT hook tests */
        {
            static const uint32_t lcd_want[10] = {
                0x0205c092u, 0x0205c093u, 0x0205c7afu, 0x0205c7b0u, 0x0205c7b1u,
                0x0205c7b2u, 0x0205c094u, 0x0205c095u, 0x0205c096u, 0x0205c7b6u,
            };
            static const uint32_t evf_want[10] = {
                0x020e828bu, 0x020e828cu, 0x020e828du, 0x020e828eu, 0x020e828fu,
                0x020e8290u, 0x020e8291u, 0x020e8292u, 0x020e8293u, 0x020e8294u,
            };
            static const uint32_t info_want[10] = {
                0x020ce09cu, 0x020ce09du, 0x0205c7afu, 0x0205c7b0u, 0x0205c7b1u,
                0x0205c7b2u, 0x020ce09eu, 0x020ce09fu, 0x020ce0a0u, 0x0205c7b6u,
            };
            static const uint32_t lcd_m1_want[10] = {
                0x0205c7adu, 0x0205c7aeu, 0x0205c7afu, 0x0205c7b0u, 0x0205c7b1u,
                0x0205c7b2u, 0x0205c7b3u, 0x0205c7b4u, 0x0205c7b5u, 0x0205c7b6u,
            };
            typedef uintptr_t (*acm_cb_t)(void *, uintptr_t, uintptr_t, uintptr_t);
            typedef void *(*acm_d1_t)(void *);
            typedef void (*acm_d0_t)(void *);
            uint32_t *acm_icon_field = (uint32_t *)((uint8_t *)mock_acm_ptr() + 0x1160u);
            uint32_t *acm_layout_field = (uint32_t *)((uint8_t *)mock_acm_ptr() + 0x1174u);
            uint32_t *acm_mode_field = (uint32_t *)((uint8_t *)mock_acm_ptr() + 0x1178u);

            check(a7_fl_cs_hook_status()->acm_hook_active == 1, "ACT_IconColorMode vtable hooked");
            check(mock_acm_vtable[61] != (uintptr_t)mock_orig_acm_s61 &&
                  mock_acm_vtable[80] != (uintptr_t)mock_orig_acm_s80 &&
                  mock_acm_vtable[31] != (uintptr_t)mock_orig_acm_s31 &&
                  mock_acm_vtable[0]  != (uintptr_t)mock_orig_acm_d1 &&
                  mock_acm_vtable[1]  != (uintptr_t)mock_orig_acm_d0, "all 5 ACM slots hooked");
            check(mock_gen_got_slot != (uintptr_t)mock_orig_gen_set_image, "GEN_Icon::setImage GOT hooked");

            /* Register ACM via slot 61 while slot 0 is active, then Sony emits @M00B #40 (0x0205c7ad). */
            *acm_layout_field = 0u;
            *acm_mode_field = 1u;
            *acm_icon_field = 0u;
            ((acm_cb_t)mock_acm_vtable[61])(mock_acm_ptr(), 0u, 0u, 0u);
            check(a7_fl_cs_hook_status()->acm_tracked == 1, "slot 61 registered ACM instance");
            check(mock_pas_set_calls == 0, "slot 61 leaves uninitialized icon_id untouched");

            mock_acm_next_icon = 0x0205c7adu;
            ((acm_cb_t)mock_acm_vtable[80])(mock_acm_ptr(), 0u, 0u, 0u);
            check(a7_fl_cs_hook_status()->acm_last_family == 2, "slot 80 recorded LCD mode==1 family");
            check(mock_pas_set_calls == 0, "slot 0 leaves Std icon untouched");

            /* Direct GFX-to-GFX transitions with ZERO @M00B #40 update Live View icon immediately! */
            for (int sl = 1; sl <= 9; sl++) {
                mock_pas_set_calls = 0;
                check(call_cs_set5(sl, 0, 0, 0, 0) == 1, "ACM refresh select GFX slot");
                check(mock_pas_set_calls == 1 && mock_pas_last_target == mock_acm_main_pas() &&
                      mock_pas_last_icon == lcd_m1_want[sl] && *acm_icon_field == lcd_m1_want[sl],
                      "GFX switch updates ACM Live View icon with zero @M00B #40");

                /* Timer expiry (slot 31) where Sony recomputes Std must be remapped back to GFX. */
                mock_pas_set_calls = 0;
                mock_acm_next_icon = 0x0205c7adu;
                ((acm_cb_t)mock_acm_vtable[31])(mock_acm_ptr(), 0u, 0u, 0u);
                check(mock_pas_set_calls == 1 && mock_pas_last_icon == lcd_m1_want[sl] &&
                      *acm_icon_field == lcd_m1_want[sl],
                      "slot 31 timer expiry preserves GFX icon");

                /* GOT[0x8e4ce0] hook fast-paths LCD mode==0/1, EVF, and Info. */
                call_gen_set_image(mock_gen_icon_obj, 0x0205c092u, 0u);
                check(mock_icon_drawn == lcd_want[sl] && mock_icon_drawn_target == mock_gen_icon_obj && mock_icon_flag == 0u,
                      "LCD mode==0 Live View icon matches GFX slot");
                call_gen_set_image(mock_acm_main_gen(), 0x0205c7adu, 0u);
                check(mock_icon_drawn == lcd_m1_want[sl] && mock_icon_drawn_target == mock_acm_main_gen(),
                      "LCD mode==1 Live View icon matches GFX slot");
                /* Unrelated Fn Menu PAS_Icon & ACT_IconColorMode sub-icons MUST stay untouched! */
                call_gen_set_image(mock_fn_gen_ptr(), 0x0205c7adu, 0u);
                check(mock_icon_drawn == 0x0205c7adu, "Fn Menu PAS_Icon Std tile untouched");
                call_gen_set_image(mock_acm_sub_gen(), 0x0205c7adu, 0u);
                check(mock_icon_drawn == 0x0205c7adu, "ACT_IconColorMode sub-icon untouched");
                call_gen_set_image(mock_gen_icon_obj, 0x020e828bu, 0u);
                check(mock_icon_drawn == evf_want[sl], "EVF Live View icon matches GFX slot");
                call_gen_set_image(mock_gen_icon_obj, 0x020ce09cu, 0u);
                check(mock_icon_drawn == info_want[sl], "Info Display icon matches GFX slot (Clear avoids blank)");
                call_gen_set_image(mock_gen_icon_obj, 0x020ca0a8u, 0u);
                check(mock_icon_drawn == info_want[sl], "Alt Display icon matches GFX slot");
            }

            /* EVF and Info family updates on slot 80 + direct GFX switch */
            mock_acm_next_icon = 0x020e828bu;
            ((acm_cb_t)mock_acm_vtable[80])(mock_acm_ptr(), 0u, 0u, 0u);
            check(*acm_icon_field == evf_want[9], "EVF slot 80 remaps to AC");
            mock_pas_set_calls = 0;
            check(call_cs_set5(4, 0, 0, 0, 0) == 1, "EVF switch to CN");
            check(mock_pas_set_calls == 1 && mock_pas_last_icon == evf_want[4], "EVF direct switch updates to CN");
            mock_acm_next_icon = 0x020ce09cu;
            ((acm_cb_t)mock_acm_vtable[80])(mock_acm_ptr(), 0u, 0u, 0u);
            check(*acm_icon_field == info_want[4], "Info slot 80 remaps to CN");
            mock_pas_set_calls = 0;
            check(call_cs_set5(3, 0, 0, 0, 0) == 1, "Info switch to CC");
            check(mock_pas_set_calls == 1 && mock_pas_last_icon == info_want[3], "Info direct switch avoids blank Clear");

            /* Restore LCD mode==1 family, then switch GFX -> Standard (0): restores 0x0205c7ad with zero @M00B #40 */
            mock_acm_next_icon = 0x0205c7adu;
            ((acm_cb_t)mock_acm_vtable[80])(mock_acm_ptr(), 0u, 0u, 0u);
            check(*acm_icon_field == lcd_m1_want[3], "LCD m1 slot 80 remaps to CC");
            mock_pas_set_calls = 0;
            check(call_cs_set5(0, 0, 0, 0, 0) == 1, "GFX -> Standard restores Std icon");
            check(mock_pas_set_calls == 1 && mock_pas_last_icon == 0x0205c7adu && *acm_icon_field == 0x0205c7adu,
                  "GFX -> Standard restored 0x0205c7ad immediately");

            /* Style Box (0x01070762 != 0) must not be treated as neutral Standard by cs_isp_state() */
            mock_cs_isp_style = 0;
            mock_cs_isp_box = 2;
            unsigned pv_box = preview_requests, set5_box = mock_cs_set5_calls;
            check(call_cs_set5(5, 0, 0, 0, 0) == 1, "exit Style Box 2 to GFX RA");
            check(mock_cs_set5_calls == set5_box + 1 && preview_requests == pv_box,
                  "Style Box 2 uses direct orig_set5 instead of SetColorDepth pulse");
            check(call_cs_set5(0, 0, 0, 0, 0) == 1, "back to Standard after Box test");

            /* Non-Standard icon on slot 80 (Autumn) clears family and is never overwritten */
            mock_acm_next_icon = 0x0205c7b7u;
            ((acm_cb_t)mock_acm_vtable[80])(mock_acm_ptr(), 0u, 0u, 0u);
            check(*acm_icon_field == 0x0205c7b7u, "non-Standard Autumn icon untouched on Live View");
            mock_pas_set_calls = 0;
            check(call_cs_set5(2, 0, 0, 0, 0) == 1, "select EB while Autumn icon shown");
            check(mock_pas_set_calls == 0 && *acm_icon_field == 0x0205c7b7u, "Autumn icon not clobbered before @M00B #40");
            check(call_cs_set5(0, 0, 0, 0, 0) == 1, "return to Standard");

            /* Bare GEN_Icon Std (0x0205c7ad), Fn orange Std, and Playback MUST stay untouched! */
            call_gen_set_image(mock_gen_icon_obj, 0x0205c7adu, 0u);
            check(mock_icon_drawn == 0x0205c7adu, "Bare GEN_Icon Std icon untouched");
            call_gen_set_image(mock_gen_icon_obj, 0x0205c9ebu, 0u);
            check(mock_icon_drawn == 0x0205c9ebu, "Fn Menu orange Std icon untouched");
            call_gen_set_image(mock_gen_icon_obj, 0x0205c076u, 0u);
            check(mock_icon_drawn == 0x0205c076u, "Playback icon untouched");

            /* Pre-attach fallback via GOT[0x8e4ce0] auto-tracks ACM */
            ((acm_d1_t)mock_acm_vtable[0])(mock_acm_ptr());
            check(a7_fl_cs_hook_status()->acm_tracked == 0, "slot 0 D1 destructor untracks ACM");
            check(call_cs_set5(6, 0, 0, 0, 0) == 1, "select VV for pre-attach GOT test");
            mock_acm_attached = 0;
            call_gen_set_image(mock_acm_main_gen(), 0x0205c7adu, 0u);
            check(mock_icon_drawn == lcd_m1_want[6] && a7_fl_cs_hook_status()->acm_tracked == 1,
                  "LCD mode==1 pre-attach GOT auto-tracks and remaps to VV");
            mock_acm_attached = 1;
            ((acm_d0_t)mock_acm_vtable[1])(mock_acm_ptr());
            check(a7_fl_cs_hook_status()->acm_tracked == 0, "slot 1 D0 destructor untracks ACM");
            check(call_cs_set5(0, 0, 0, 0, 0) == 1, "return to Standard after ACM tests");
        }

        /* Standard (0) pass-through with Sony sliders forwards (c, s, sh) untouched */
        check(call_cs_set5(0, 0, 2, -1, 1) == 1, "Standard pass-through with Sony sliders");
        check(mock_cs_isp_style == 0 && mock_cs_isp_box == 0 && mock_cs_isp_c == 2 && mock_cs_isp_s == -1 && mock_cs_isp_sh == 1,
              "Standard sliders preserved when GFX Off");
        check(call_cs_get7(&s, &b, &c, &sat, &sh, 98, 0) == 1 && s == 0 && c == 2 && sat == -1 && sh == 1,
              "Fn reports stock Standard sliders when Off");
    }
#endif
    check(preview_requests >= 12 && !a7_fl_status()->fault, "preview refresh active and zero faults");

    put("FUJI_GFX9_FLOW_PASSED: all 9 GFX looks (preview+AdobeRGB+sRGB), Fn Creative Style hook, auto-seed, sliders, 5-point curve, SD import/delete, stock restore\n");
    finish();
#endif
}
