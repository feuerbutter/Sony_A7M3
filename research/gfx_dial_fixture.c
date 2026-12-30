/* Simulated switches and dispatcher. QEMU executes the stock 4.04 cache
 * lookup and ISO getters over fixture data, then the module's C reader. */
#include "a7-fl-dial-source.h"
#include "a7-fl-dial-profile.h"
#ifdef A7_FL_GFX_DIAL_OBSERVE
#include "a7-fl-sd-files.h"
extern void a7_fl_sd_test_api(const struct a7_sd_api *);
extern void a7_fl_sd_test_writer(int (*)(void *,int64_t,int),
                                 unsigned (*)(const void *,unsigned,unsigned,void *));
extern void fixture_sd_action(void);
#endif

static int object, mode, exposure, iso, layer, lock, capture, drop, torn, wrong, ui;
static int32_t param[5];
static unsigned ms, constructed, destroyed, polls;
static struct a7_dial_pair ev;
static a7_dial_alarm callback;
static void *context;
static void *instance(void) { return &object; }

extern int dial_cache(void *, int, int32_t *);
extern int dial_numeric(int);
extern int dial_auto(int);
static int32_t keys[5][12], values[5][10];
static struct {
    unsigned reserved[6];
    int32_t (*keys)[12];
    int count;
    unsigned unused;
    int32_t (*values)[10];
} input = {{0}, keys, 0, 0, values};

static int input_refs, input_acquires;
static void *sync_input(void) {
    const int ids[] = {A7_KEY_CAPTURE, A7_KEY_LOCK, A7_KEY_MODE, A7_KEY_EV1, A7_KEY_EV2};
    const int states[] = {capture, lock, mode, ev.first, ev.second};
    input.count = 0;
    for (unsigned i = 0; i < 5; ++i) {
        if (states[i] == A7_KEY_UNKNOWN) continue; /* exercise a real cache miss */
        keys[input.count][2] = ids[i];
        values[input.count++][2] = states[i];
    }
    return &input;
}
static void *input_instance(void) {
    input_refs++;
    input_acquires++;
    return sync_input();
}
static void input_release(void) { input_refs--; }
static int top(void *obj) { return obj == &object ? layer : -1; }
static int menu(void) { return ui & A7_MENU; }
static int fn(void) { return ui & A7_FN; }
static int quick(void) { return ui & A7_QUICK; }
static int play(void) { return ui & A7_PLAYBACK; }
static int movie(void) { return ui & A7_MOVIE; }
static int caution(void) { return ui & A7_CAUTION; }
static int shooting(void) { return ui & A7_SHOOTING; }
static void init(void *list, unsigned unused) {
    (void)unused;
    ((uint32_t *)list)[0] = 0;
    constructed++;
}
static void destroy(void *list) { (void)list; destroyed++; }
static int query(const char *topic, int request, void *list, const void *in) {
    if (drop || in || topic[0] != '@' || topic[1] != 'M' || topic[2] != '0' ||
        topic[3] != '0' || topic[4] != 'B' || topic[5]) return 0;
    if (torn && request == 72) { lock ^= 1; sync_input(); }
    ((uint32_t *)list)[0] = (unsigned)request;
    return 1;
}
static const int32_t *get(const void *list, unsigned long id, unsigned long count) {
    if (count != 1) return 0;
    unsigned request = ((const uint32_t *)list)[0];
    if (request == 15 && id == 300) param[4] = exposure;
    else if (request == 72 && id == 500) param[4] = iso;
    else return 0;
    return param;
}
static int now(int clock, struct stamp *t) {
    if (clock != 1) return -1;
    t->sec = ms / 1000;
    t->nsec = (int)(ms % 1000) * 1000000;
    return 0;
}
static uintptr_t thread(void) { return wrong ? 2 : 1; }
static void *add(void *manager, struct stamp *t, a7_dial_alarm action, void *arg) {
    if (manager != &object || callback || t->nsec < 0 || t->nsec >= 1000000000 ||
        (unsigned)t->sec * 1000 + (unsigned)t->nsec / 1000000 != ms + 50) return 0;
    callback = action;
    context = arg;
    return &object;
}
static int remove_alarm(void *manager, void *record) {
    if (record != &object || manager != &object) return -1;
    callback = 0;
    return 0;
}
static void run(unsigned count) {
    while (count-- && callback) {
        sync_input();
        ms += 50;
        polls++;
        callback(&object, 0, context);
    }
}
static const struct a7_dial_reader reader = {
    input_instance, input_release, dial_cache, instance, top, {menu,fn,quick,play,movie,caution,shooting},
    init, destroy, get, query, dial_numeric, dial_auto
};
static const struct a7_dial_clock timer = {&object, add, remove_alarm, now, thread};
static struct a7_dial_profile fixture;

void a7_dial_native_begin(uintptr_t base, int (*readable)(void *,uintptr_t,unsigned), void *opaque) {
    (void)base; (void)readable; (void)opaque;
    if (a7_dial_status() == A7_DIAL_OBSERVING || a7_dial_status() == A7_DIAL_RUNNING) return;
    const struct a7_dial_profile *profile = A7_DIAL_LOCAL_PROFILE;
    if (profile) fixture = *profile;
    else {
        fixture.mode = 37; fixture.exposure = 4; fixture.layer = 9;
        for (int i = 0; i < 19; ++i) {
            fixture.positions[i].first = (i * 13 + 7) % 5;
            fixture.positions[i].second = i / 5;
        }
    }
    mode = fixture.mode; exposure = fixture.exposure; layer = fixture.layer;
    lock = fixture.lock; capture = fixture.capture;
    ev = fixture.positions[9]; iso = 11;
    a7_dial_start(&reader, &timer, profile);
}

#define REQUIRE(x) do { if (!(x)) return __LINE__; } while (0)
#ifdef A7_FL_GFX_DIAL_OBSERVE
static unsigned char card[16384] = "A7 GFX dial observation v1\n";
static unsigned card_size = sizeof("A7 GFX dial observation v1\n") - 1, cursor;
static uint32_t mount_mask = 1u;
static char mount_drive = 'A';
static uint32_t mounted(void) { return mount_mask; }
static int first(const char *path, unsigned flags, void *entry) {
    (void)entry;
    return path[0] != mount_drive || flags != 128;
}
static const unsigned char *drive(void *entry) {
    static const unsigned char info[11] = {[10] = 'Z'};
    (void)entry;
    return info;
}
static void *open_marker(const char *name, const char *access) {
    const char expected[] = "Z:/A7DIAL.BIN";
    for (unsigned i = 0; i < sizeof expected; ++i) if (name[i] != expected[i]) return 0;
    cursor = 0;
    return access[0]=='r' && access[1]=='+' && !access[2] ? card : 0;
}
static unsigned read_marker(void *buf, unsigned size, unsigned count, void *file) {
    if (size != 1 || file != card) return 0;
    unsigned n = 0;
    while (n < count && cursor < card_size) ((unsigned char *)buf)[n++] = card[cursor++];
    return n;
}
static unsigned append(const void *buf, unsigned size, unsigned count, void *file) {
    if (size != 1 || file != card || cursor != card_size || count > sizeof card - cursor) return 0;
    for (unsigned i = 0; i < count; ++i) card[cursor++] = ((const unsigned char *)buf)[i];
    card_size = cursor;
    return count;
}
static int seek_marker(void *f, int64_t offset, int whence) {
    return f != card || offset != (int64_t)card_size || whence != 0;
}
static int end(void *f) { return f == card && cursor == card_size; }
static int fail_close;
static int close_marker(void *f) { return f != card || fail_close; }
static int last_error(void *f) { return end(f) ? 8 : 0; }
static const struct a7_sd_api sd = {first, 0, open_marker, read_marker, close_marker,
                                    end, last_error, drive, mounted};
static void prepare(const char *text) {
    card_size = 0;
    while (*text) card[card_size++] = *text++;
}

#ifdef A7_FL_GFX_DIAL_TRIAL
static int check_calibration(void) {
    static struct a7_dial_row rows[A7_DIAL_TRACE_ROWS];
    struct a7_dial_profile p;
    int n = a7_dial_trace_copy(rows, A7_DIAL_TRACE_ROWS);
    REQUIRE(n > 39 && a7_dial_learn(rows, (unsigned)n, &p));
    struct a7_dial_raw saved = rows[19].raw;
    rows[19].raw = rows[18].raw; /* missed the first reverse step */
    REQUIRE(!a7_dial_learn(rows, (unsigned)n, &p));
    rows[19].raw = saved;
    rows[38].raw.ev = fixture.positions[8]; /* reversed final click */
    REQUIRE(!a7_dial_learn(rows, (unsigned)n, &p));
    rows[38].raw.ev = fixture.positions[10];
    int automatic_row = 0;
    for (int i = 39; i < n; ++i) if (rows[i].raw.automatic == 1) automatic_row = i;
    REQUIRE(automatic_row);
    rows[automatic_row].raw.ev = fixture.positions[9]; /* followed exposure instead of the dial */
    REQUIRE(!a7_dial_learn(rows, (unsigned)n, &p));
    rows[automatic_row].raw.ev = fixture.positions[10];
    for (int i = 0; i < n; ++i) rows[i].raw.blocked &= ~A7_SHOOTING;
    REQUIRE(!a7_dial_learn(rows, (unsigned)n, &p));
    return 0;
}
#endif

static int test_export(void (*put)(const char *)) {
    unsigned original = card_size;
    card[0] = 'X';
    REQUIRE(!a7_dial_export(&sd, seek_marker, append) && card_size == original);
    card[0] = 'A';
    /* Verify export succeeds when the card is mounted on drive B (not A). */
    mount_mask = 2u; mount_drive = 'B';
    REQUIRE(a7_dial_export(&sd, seek_marker, append) == 1);
    mount_mask = 1u; mount_drive = 'A';
    REQUIRE(card_size == original + 3 * sizeof(struct a7_dial_row) + 4);
    REQUIRE(card[card_size - 4] == 'E' && card[card_size - 1] == '1');
    unsigned saved = card_size;
    REQUIRE(!a7_dial_export(&sd, seek_marker, append) && saved == card_size);
    const char trial[] = "A7 GFX dial trial start v1\n";
    prepare(trial);
#ifdef A7_FL_GFX_DIAL_TRIAL
    REQUIRE(a7_dial_export(&sd, seek_marker, append) < 0 && card_size == saved);
#else
    REQUIRE(!a7_dial_export(&sd, seek_marker, append) && card_size == original);
#endif
    REQUIRE(a7_dial_status() == A7_DIAL_COMPLETE && !callback && input_refs == 0);

    /* Verify early export finalizes an active observation cleanly before 180s. */
    REQUIRE(a7_dial_start(&reader, &timer, 0) && input_refs == 1);
    run(6);
    prepare("A7 GFX dial observation v1\n");
    REQUIRE(a7_dial_export(&sd, seek_marker, append) == 1);
    REQUIRE(a7_dial_status() == A7_DIAL_COMPLETE && !callback && input_refs == 0);

    /* Exercise the full three-minute recording. These are virtual ticks,
     * including the final parked dial while working through the controls. */
    REQUIRE(a7_dial_start(&reader, &timer, 0));
    unsigned deadline = ms + 180000;
    for (int i = 0; i < 19; i++) { ev = fixture.positions[i]; run(20); }
    for (int i = 17; i >= 0; i--) { ev = fixture.positions[i]; run(20); }
    ev = fixture.positions[9]; run(20);
    ev = fixture.positions[10]; run(20);
    lock = 1; run(10);
    capture = 1; ui = A7_SHOOTING; run(2);
    capture = lock = ui = 0; run(10);
    iso = 58; run(10);
    iso = 11; mode = 5; exposure = 2; run(10);
    mode = fixture.mode; exposure = fixture.exposure;
    const int views[] = {A7_MENU, A7_FN, A7_PLAYBACK, A7_MOVIE};
    for (unsigned i = 0; i < 4; ++i) {
        ui = views[i]; run(10);
        ui = 0; run(10);
    }
    ui = A7_MENU; run((deadline - ms) / 50);
    REQUIRE(a7_dial_status() == A7_DIAL_COMPLETE && !callback && input_refs == 0);
    a7_fl_sd_test_api(&sd);
    a7_fl_sd_test_writer(seek_marker, append);
    prepare("A7 GFX dial observation v1\n");
    fixture_sd_action();
    REQUIRE(card_size == original + (unsigned)a7_dial_trace_copy(0, 0) * sizeof(struct a7_dial_row) + 4);
    REQUIRE(a7_dial_status() == A7_DIAL_COMPLETE && !callback && input_refs == 0);
#ifdef A7_FL_GFX_DIAL_TRIAL
    int failure = check_calibration();
    if (failure) return failure;
    prepare(trial);
    fail_close = 1;
    REQUIRE(a7_dial_export(&sd, seek_marker, append) < 0 && !callback);
    fail_close = 0;
    prepare(trial);
    fixture_sd_action();
    REQUIRE(a7_dial_status() == A7_DIAL_RUNNING && callback);
    run(4); /* menu is still open */
#endif
    a7_fl_sd_test_writer(0, 0);
    ui = 0;
    put("DIAL_TEST_CARD ");
    for (unsigned i = 0; i < card_size; ++i) {
        const char digits[] = "0123456789abcdef";
        char pair[3] = {digits[card[i] >> 4], digits[card[i] & 15], 0};
        put(pair);
    }
    put("\n");
    return 0;
}
#endif

int a7_dial_fixture_test(int (*active)(int *), void (*put)(const char *)) {
    int selected = -1;
    const struct a7_dial_profile *compiled = A7_DIAL_LOCAL_PROFILE;
    REQUIRE(dial_numeric(11) == 100 && dial_numeric(59) == 100 && dial_numeric(77) == 204800);
    REQUIRE(dial_auto(0) && dial_auto(58) && !dial_auto(11));
    REQUIRE(dial_cache(sync_input(), -1, 0) == A7_KEY_UNKNOWN);
    REQUIRE(input_refs == 1);
    if (!compiled) {
        REQUIRE(a7_dial_status() == A7_DIAL_OBSERVING && callback);
        run(8);
        ev = fixture.positions[10];
        run(8);
        REQUIRE(active(&selected) && selected == 0 && a7_dial_trace_copy(0, 0) < 0);
        ms += 180000;
        run(1);
        REQUIRE(a7_dial_status() == A7_DIAL_COMPLETE && !callback && input_refs == 0);
        struct a7_dial_row rows[3];
        REQUIRE(a7_dial_trace_copy(rows, 3) == 3 && rows[0].samples == 8 && rows[1].samples == 8);
        REQUIRE(rows[0].raw.iso == 100 && rows[1].raw.ev.first == ev.first);
#ifdef A7_FL_GFX_DIAL_OBSERVE
        int failure = test_export(put);
        if (failure) return failure;
#else
        (void)put;
#endif
#ifndef A7_FL_GFX_DIAL_TRIAL
        struct a7_dial_profile bad = fixture;
        bad.positions[4] = bad.positions[3];
        REQUIRE(!a7_dial_start(&reader, &timer, &bad) && !callback);
        REQUIRE(a7_dial_start(&reader, &timer, &fixture));
#endif
    } else {
        (void)put;
        REQUIRE(a7_dial_status() == A7_DIAL_RUNNING && callback);
        /* Verify A7_SHOOTING (bit 64) sticky latch after shutter press does NOT block live dial! */
        ui = A7_SHOOTING;
    }
    run(3);
    REQUIRE(active(&selected) && selected == 0);
    const int slots[] = {1,2,3,4,5,6,7,8,9,0,1,2,3,4,5,6,7,8,9};
    for (unsigned i = 0; i < 19; ++i) {
        ev = fixture.positions[i];
        run(3);
        REQUIRE(active(&selected) && selected == slots[i]);
    }
    for (int i = 17; i >= 0; --i) {
        ev = fixture.positions[i]; run(3);
        REQUIRE(active(&selected) && selected == slots[i]);
    }
    ev = fixture.positions[18]; run(3);
    REQUIRE(active(&selected) && selected == 9);
    ui = 0;
    int *controls[] = {&mode, &exposure, &layer, &lock, &capture, &ui, &drop};
    for (unsigned i = 0; i < sizeof controls / sizeof controls[0]; ++i) {
        *controls[i] ^= 1;
        ev = fixture.positions[i]; run(4);
        *controls[i] ^= 1;
        run(4);
        REQUIRE(active(&selected) && selected == 9);
    }
    /* Real A7M3 4.04 shutter press sets lock/capture (blocked) and leaves bit 64 latched after release. */
    lock = 1; capture = 1; ev = fixture.positions[11]; run(4);
    lock = 0; capture = 0; ui = A7_SHOOTING; run(4);
    REQUIRE(active(&selected) && selected == 9);
    ev = fixture.positions[12]; run(3);
    REQUIRE(active(&selected) && selected == 3);
    ev = fixture.positions[18]; run(3);
    REQUIRE(active(&selected) && selected == 9);
    ui = 0;
    iso = 0; ev = fixture.positions[12]; run(4);
    iso = 58; ev = fixture.positions[13]; run(4);
    iso = 11; run(4);
    REQUIRE(active(&selected) && selected == 9);
    ev = fixture.positions[9]; run(2); torn = 1; run(2); torn = 0; run(4);
    REQUIRE(active(&selected) && selected == 9 && lock == fixture.lock);
    ev.first = ev.second = A7_KEY_UNKNOWN; run(3);
    ev = fixture.positions[5]; run(3);
    REQUIRE(active(&selected) && selected == 9);
    iso = 77; ev = fixture.positions[9]; run(3);
    REQUIRE(active(&selected) && selected == 0);
    wrong = 1; run(1); wrong = 0;
    REQUIRE(!callback && a7_dial_status() == A7_DIAL_THREAD_ERROR && input_refs == 0);
    REQUIRE(a7_dial_start(&reader, &timer, 0) && input_refs == 1);
    a7_dial_stop();
    REQUIRE(!callback && a7_dial_status() == A7_DIAL_STOPPED && input_refs == 0);
    REQUIRE(constructed == destroyed && polls > 100 && input_acquires <= 7);
#ifdef A7_FL_GFX_DIAL_TRIAL
    put("GFX_DIAL_TRIAL_PASSED: measured in RAM from simulated turns, both directions, export consent\n");
#endif
    return 0;
}
