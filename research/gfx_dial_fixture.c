/* Simulated switches and dispatcher. The reader, timer lifecycle, gating,
 * calibration decoder and Fn path are the same C used in the ARM module. */
#include "a7-fl-dial-source.h"
#include "a7-fl-dial-profile.h"
#ifdef A7_FL_GFX_DIAL_OBSERVE
#include "a7-fl-sd-files.h"
#endif

static int object, mode, exposure, iso, layer, lock, capture, drop, torn, wrong, ui;
static int32_t param[5];
static unsigned ms, constructed, destroyed, polls;
static struct a7_dial_pair ev;
static a7_dial_alarm callback;
static void *context;
static void *instance(void) { return &object; }
static int cached(void *obj, int id, int32_t *data) {
    int value = A7_KEY_UNKNOWN;
    if (obj != &object) return value;
    if (id == A7_KEY_EV1) value = ev.first;
    if (id == A7_KEY_EV2) value = ev.second;
    if (id == A7_KEY_MODE) value = mode;
    if (id == A7_KEY_LOCK) value = lock;
    if (id == A7_KEY_CAPTURE) value = capture;
    data[2] = value;
    return value;
}
static int top(void *obj) { return obj == &object ? layer : -1; }
static int flag(void) { return ui; }
static int clear(void) { return 0; }
static void init(void *list, unsigned unused) {
    (void)unused;
    ((uint32_t *)list)[0] = 0;
    constructed++;
}
static void destroy(void *list) { (void)list; destroyed++; }
static int query(const char *topic, int request, void *list, const void *in) {
    if (drop || in || topic[0] != '@' || topic[1] != 'M' || topic[2] != '0' ||
        topic[3] != '0' || topic[4] != 'B' || topic[5]) return 0;
    if (torn && request == 72) lock ^= 1;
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
static int numeric(int code) { return code == 11 ? 100 : code == 77 ? 204800 : 0; }
static int automatic(int code) { return code == 0 || code == 58; }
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
        ms += 50;
        polls++;
        callback(&object, 0, context);
    }
}
static const struct a7_dial_reader reader = {
    instance, cached, instance, top, {clear,flag,clear,clear,clear,clear,clear},
    init, destroy, get, query, numeric, automatic
};
static const struct a7_dial_clock timer = {&object, add, remove_alarm, now, thread};
static struct a7_dial_profile fixture;

void a7_dial_native_begin(uintptr_t base, int (*readable)(void *,uintptr_t,unsigned), void *opaque) {
    (void)base; (void)readable; (void)opaque;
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
    a7_dial_start(&reader, &timer, 0);
}

#define REQUIRE(x) do { if (!(x)) return __LINE__; } while (0)
#ifdef A7_FL_GFX_DIAL_OBSERVE
static unsigned char card[512] = "A7 GFX dial observation v1\n";
static unsigned card_size = sizeof("A7 GFX dial observation v1\n") - 1, cursor;
static uint32_t mounted(void) { return 1; }
static int first(const char *path, unsigned flags, void *entry) {
    (void)entry;
    return path[0] != 'A' || flags != 128;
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
static int seek_marker(void *f, long offset, int whence) {
    return f != card || offset != (long)card_size || whence != 0;
}
static int end(void *f) { return f == card && cursor == card_size; }
static int close_marker(void *f) { return f != card; }
static int last_error(void *f) { return end(f) ? 8 : 0; }
static int test_export(void) {
    const struct a7_sd_api sd = {first, 0, open_marker, read_marker, close_marker,
                                 end, last_error, drive, mounted};
    unsigned original = card_size;
    card[0] = 'X';
    REQUIRE(!a7_dial_export(&sd, seek_marker, append) && card_size == original);
    card[0] = 'A';
    REQUIRE(a7_dial_export(&sd, seek_marker, append) == 1);
    REQUIRE(card_size == original + 3 * sizeof(struct a7_dial_row) + 4);
    REQUIRE(card[card_size - 4] == 'E' && card[card_size - 1] == '1');
    unsigned saved = card_size;
    REQUIRE(!a7_dial_export(&sd, seek_marker, append) && saved == card_size);
    return 0;
}
#endif

int a7_dial_fixture_test(int (*active)(int *)) {
    int selected = -1;
    REQUIRE(a7_dial_status() == A7_DIAL_OBSERVING && callback);
    run(8);
    ev = fixture.positions[10];
    run(8);
    REQUIRE(active(&selected) && selected == 0 && a7_dial_trace_copy(0, 0) < 0);
    ms += 180000;
    run(1);
    REQUIRE(a7_dial_status() == A7_DIAL_COMPLETE && !callback);
    struct a7_dial_row rows[3];
    REQUIRE(a7_dial_trace_copy(rows, 3) == 3 && rows[0].samples == 8 && rows[1].samples == 8);
    REQUIRE(rows[0].raw.iso == 100 && rows[1].raw.ev.first == ev.first);
#ifdef A7_FL_GFX_DIAL_OBSERVE
    REQUIRE(test_export() == 0);
#endif
    struct a7_dial_profile bad = fixture;
    bad.positions[4] = bad.positions[3];
    REQUIRE(!a7_dial_start(&reader, &timer, &bad) && !callback);
    REQUIRE(a7_dial_start(&reader, &timer, &fixture));
    run(3);
    REQUIRE(active(&selected) && selected == 0);
    const int slots[] = {1,2,3,4,5,6,7,8,9,0,1,2,3,4,5,6,7,8,9};
    for (unsigned i = 0; i < 19; ++i) {
        ev = fixture.positions[i];
        run(3);
        REQUIRE(active(&selected) && selected == slots[i]);
    }
    int *controls[] = {&mode, &exposure, &layer, &lock, &capture, &ui, &drop};
    for (unsigned i = 0; i < sizeof controls / sizeof controls[0]; ++i) {
        *controls[i] ^= 1;
        ev = fixture.positions[i]; run(4);
        *controls[i] ^= 1;
        run(4);
        REQUIRE(active(&selected) && selected == 9);
    }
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
    REQUIRE(!callback && a7_dial_status() == A7_DIAL_THREAD_ERROR);
    REQUIRE(a7_dial_start(&reader, &timer, 0));
    a7_dial_stop();
    REQUIRE(!callback && a7_dial_status() == A7_DIAL_STOPPED);
    REQUIRE(constructed == destroyed && polls > 100);
    return 0;
}
