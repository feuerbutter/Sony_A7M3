#include "a7-fl-dial-source.h"
_Static_assert(sizeof(struct a7_dial_row) == 56, "Unexpected observation format");

/* Run on the UI dispatcher that installed the menu. No worker-thread UI calls.
 * The observer has no profile, so it can only populate the in-memory trace. */
enum { PERIOD_NS = 50000000, OBSERVE_MS = 180000 };
static struct {
    struct a7_dial_reader reader;
    struct a7_dial_clock clock;
    struct a7_dial_profile profile;
    struct a7_dial_row rows[A7_DIAL_TRACE_ROWS];
    unsigned count, interrupted;
    uint32_t start, ticks, diag_stage;
    uintptr_t owner;
    void *input;
    void *record;
    int state;
} service;

static void release_input(void) {
    if (service.input) {
        service.input = 0;
        service.reader.input_release();
    }
}

static int time_now(struct stamp *t, uint32_t *ms) {
    if (service.clock.now(1, t) || t->sec < 0 || t->sec == INT32_MAX ||
        t->nsec < 0 || t->nsec >= 1000000000) return 0;
    *ms = (uint32_t)t->sec * 1000u + (uint32_t)t->nsec / 1000000u;
    return 1;
}

static int same(const struct a7_dial_raw *x, const struct a7_dial_raw *y) {
    return x->ev.first == y->ev.first && x->ev.second == y->ev.second &&
        x->mode == y->mode && x->lock == y->lock && x->capture == y->capture &&
        x->exposure == y->exposure && x->iso_code == y->iso_code && x->iso == y->iso &&
        x->automatic == y->automatic && x->layer == y->layer && x->blocked == y->blocked;
}

static void observe(uint32_t elapsed, const struct a7_dial_raw *s) {
    struct a7_dial_row *last = service.count ? service.rows + service.count - 1 : 0;
    if (!service.interrupted && last && elapsed - last->last_ms <= 125 && same(&last->raw, s)) {
        last->last_ms = elapsed;
        last->samples++;
        return;
    }
    if (service.count == A7_DIAL_TRACE_ROWS) {
        service.state = A7_DIAL_TRACE_FULL;
        return;
    }
    service.rows[service.count++] = (struct a7_dial_row){elapsed, elapsed, 1, *s};
    service.interrupted = 0;
}

static void schedule(void);
static void tick(void *record, struct stamp *unused, void *context) {
    (void)unused;
    if (context != &service || !record || record != service.record) return;
    service.record = 0;
    service.ticks++;
    service.clock.remove(service.clock.timer, record);
    if (service.clock.thread() != service.owner) {
        service.state = A7_DIAL_THREAD_ERROR;
        release_input();
        return;
    }
    if (service.state != A7_DIAL_OBSERVING && service.state != A7_DIAL_RUNNING) {
        release_input();
        return;
    }
    struct stamp t;
    uint32_t ms;
    if (!time_now(&t, &ms)) {
        service.state = A7_DIAL_TIMER_ERROR;
        release_input();
        return;
    }
    struct a7_dial_raw raw;
    int valid = a7_dial_read(&service.reader, service.input, &raw);
    if (service.state == A7_DIAL_OBSERVING) {
        if (valid) observe(ms - service.start, &raw);
        else service.interrupted = 1;
        if (ms - service.start >= OBSERVE_MS && service.state == A7_DIAL_OBSERVING)
            service.state = service.count ? A7_DIAL_COMPLETE : A7_DIAL_NO_SOURCE;
    } else if (service.state == A7_DIAL_RUNNING) {
        struct a7_fl_dial_sample sample;
        int eligible = valid && a7_dial_decode(&service.profile, &raw, ms, &sample);
        a7_fl_dial_input(eligible ? &sample : 0);
    }
    if (service.state == A7_DIAL_OBSERVING || service.state == A7_DIAL_RUNNING) schedule();
    if (service.state != A7_DIAL_OBSERVING && service.state != A7_DIAL_RUNNING) release_input();
}

static void schedule(void) {
    struct stamp t;
    uint32_t ms;
    if (time_now(&t, &ms)) {
        t.nsec += PERIOD_NS;
        if (t.nsec >= 1000000000) { t.nsec -= 1000000000; t.sec++; }
        service.record = service.clock.add(service.clock.timer, &t, tick, &service);
        if (service.record) return;
    }
    service.state = A7_DIAL_TIMER_ERROR;
}

int a7_dial_start(const struct a7_dial_reader *r, const struct a7_dial_clock *c,
                  const struct a7_dial_profile *profile) {
    if (service.record || service.state == A7_DIAL_OBSERVING || service.state == A7_DIAL_RUNNING)
        return 0;
    release_input();
    service.state = A7_DIAL_NO_SOURCE;
    service.count = 0;
    if (!r || !c || !c->timer || !c->add || !c->remove || !c->thread || !c->now ||
        !r->input_instance || !r->input_release || !r->cached || !r->view_instance || !r->top_layer ||
        !r->init || !r->destroy || !r->query || !r->get || !r->auto_iso || !r->iso_value ||
        (profile && !a7_dial_profile_valid(profile))) return 0;
    for (unsigned i = 0; i < 7; ++i) if (!r->status[i]) return 0;
    service.reader = *r;
    service.clock = *c;
    service.owner = c->thread();
    struct stamp t;
    if (!service.owner || !time_now(&t, &service.start)) return 0;
    service.input = service.reader.input_instance();
    if (!service.input) return 0;
    service.interrupted = 0;
    if (profile) {
        service.profile = *profile;
        a7_fl_dial_input(0);
    }
    service.state = profile ? A7_DIAL_RUNNING : A7_DIAL_OBSERVING;
    schedule();
    if (!service.record) {
        release_input();
        return 0;
    }
    return 1;
}

void a7_dial_stop(void) {
    void *record = service.record;
    service.record = 0;
    if (record) service.clock.remove(service.clock.timer, record);
    if (service.state == A7_DIAL_RUNNING) a7_fl_dial_input(0);
    release_input();
    service.state = A7_DIAL_STOPPED;
}

int a7_dial_status(void) { return service.state; }
void a7_dial_diag_mark(uint32_t bits) { service.diag_stage |= bits; }

int a7_dial_trace_copy(struct a7_dial_row *out, unsigned capacity) {
    if (service.state == A7_DIAL_RUNNING || service.state == A7_DIAL_OBSERVING) return -1;
    if (!out) return (int)service.count;
    if (capacity < service.count) return -1;
    for (unsigned i = 0; i < service.count; ++i) out[i] = service.rows[i];
    return (int)service.count;
}

#ifdef A7_FL_GFX_DIAL_OBSERVE
#include "a7-fl-sd-files.h"

#ifdef A7_FL_GFX_DIAL_TRIAL
static int start_trial(void) {
    if (service.state != A7_DIAL_COMPLETE || service.clock.thread() != service.owner ||
        !a7_dial_learn(service.rows, service.count, &service.profile)) return -1;
    release_input();
    service.input = service.reader.input_instance();
    if (!service.input) return -1;
    /* Start disarmed. Menu exit and the first stable live-view reading are
     * never instructions to change the current Fn selection. */
    a7_fl_dial_input(0);
    service.state = A7_DIAL_RUNNING;
    schedule();
    if (service.state != A7_DIAL_RUNNING) {
        release_input();
        return -1;
    }
    return 1;
}
#endif

/* Only an explicit SD menu action can export. The card must already carry the
 * exact opt-in marker with no data after it. Never create or truncate files. */
int a7_dial_export(const struct a7_sd_api *sd, int (*seek)(void *,int64_t,int),
                   unsigned (*write)(const void *,unsigned,unsigned,void *)) {
    static const char marker[] = "A7 GFX dial observation v1\n";
#ifdef A7_FL_GFX_DIAL_TRIAL
    static const char trial[] = "A7 GFX dial trial start v1\n";
    _Static_assert(sizeof marker == sizeof trial, "marker length");
#endif
    if (!sd || !sd->mounted || !sd->first || !sd->drive_info || !sd->open ||
        !sd->read || !sd->close || !sd->eof || !sd->error || !seek || !write)
        return 0;
    uint32_t mounted = sd->mounted();
    for (unsigned d = 0; d < 26; ++d) {
        if (!(mounted & (1u << d))) continue;
        union { uint64_t align; unsigned char info[2088]; } entry;
        char root[] = "A:/*";
        root[0] = (char)('A' + d);
        if (sd->first(root, 128, entry.info)) continue;
        const unsigned char *drive = sd->drive_info(entry.info);
        if (!drive || drive[10] < 'A' || drive[10] > 'Z') continue;
        char path[] = "A:/A7DIAL.BIN";
        path[0] = (char)drive[10];
        void *file = sd->open(path, "r+");
        if (!file) continue;
        char prefix[sizeof marker];
        unsigned n = sd->read(prefix, 1, sizeof prefix, file);
        int error = sd->error(file);
        int match = n == sizeof marker - 1 && sd->eof(file) == 1 && (!error || error == 8);
#ifdef A7_FL_GFX_DIAL_TRIAL
        int requested = match;
        for (unsigned i = 0; requested && i < n; ++i) requested = prefix[i] == trial[i];
#endif
        for (unsigned i = 0; match && i < n; ++i) match = prefix[i] == marker[i];
#ifdef A7_FL_GFX_DIAL_TRIAL
        match |= requested;
#endif
        if (!match) {
            (void)sd->close(file);
            continue;
        }
        /* Allow early export once the operator explicitly selects SD import. */
        if (service.state == A7_DIAL_OBSERVING && service.count > 0) {
            void *record = service.record;
            service.record = 0;
            if (record) service.clock.remove(service.clock.timer, record);
            release_input();
            service.state = A7_DIAL_COMPLETE;
        }
        int rc = -1;
        if ((service.state == A7_DIAL_COMPLETE || service.state == A7_DIAL_TRACE_FULL) &&
            service.count > 0) {
            unsigned bytes = service.count * sizeof service.rows[0];
            rc = !seek(file, (int64_t)n, 0) && write(service.rows, 1, bytes, file) == bytes &&
                 write("END1", 1, 4, file) == 4 ? 1 : -1;
        } else {
            uint32_t diag[5] = {
                0x47414944u, /* "DIAG" */
                service.diag_stage,
                (uint32_t)service.state,
                service.count,
                service.ticks,
            };
            (void)(!seek(file, (int64_t)n, 0) && write(diag, 1, sizeof diag, file) == sizeof diag);
            rc = -1;
        }
        if (sd->close(file)) rc = -1;
#ifdef A7_FL_GFX_DIAL_TRIAL
        /* A marker only grants consent. No profile or executable data is read
         * from the card. Even rejected calibrations retain their measurements. */
        if (rc == 1 && requested) return start_trial();
#endif
        return rc;
    }
    return 0;
}
#endif
