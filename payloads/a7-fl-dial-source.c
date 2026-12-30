#include "a7-fl-dial-source.h"

/* Use named read-only APIs. The backup, setter and exposure bias APIs play
 * no part in finding a physical position. */
int a7_dial_bind(struct a7_dial_reader *r, void *obj, void *view, a7_dial_lookup find) {
    if (!r || !obj || !view || !find) return 0;
#define GET(field, library, name) do { r->field = find(library, name); if (!r->field) return 0; } while (0)
    GET(input_instance, obj, "_ZN10InfraInput11GetInstanceEv");
    GET(input_release, obj, "_ZN10InfraInput15ReleaseInstanceEv");
    GET(cached, obj, "_ZN10InfraInput20GetPhyKeyStatusCacheEiP21_InfraInputPhyKeyData");
    GET(view_instance, view, "_ZN19CmnViewBigModelUtil11getInstanceEv");
    GET(top_layer, view, "_ZN19CmnViewBigModelUtil15getTopViewLayerEv");
    GET(status[0], view, "_ZN27CmnForUseMultipleViewStatus22getMenuExistenceStatusEv");
    GET(status[1], view, "_ZN27CmnForUseMultipleViewStatus24getFnMenuExistenceStatusEv");
    GET(status[2], view, "_ZN27CmnForUseMultipleViewStatus27getQNaviMenuExistenceStatusEv");
    GET(status[3], view, "_ZN27CmnForUseMultipleViewStatus20getPbExistenceStatusEv");
    GET(status[4], view, "_ZN27CmnForUseMultipleViewStatus18getMovieModeStatusEv");
    GET(status[5], view, "_ZN27CmnForUseMultipleViewStatus20getCautionModeStatusEv");
    GET(status[6], view, "_ZN27CmnForUseMultipleViewStatus22getStillShootingStatusEv");
    GET(init, obj, "_ZN9ParamListC1Ej");
    GET(destroy, obj, "_ZN9ParamListD1Ev");
    GET(get, obj, "_ZNK9ParamList3getEmm");
    GET(query, view, "_ZN21CmnViewModelIfWrapper12getModelInfoEPKciP9ParamListPKS2_");
    GET(iso_value, view, "_ZN14CmnViewIsoUtil11getISOtoIntEi");
    GET(auto_iso, view, "_ZN14CmnViewIsoUtil9isAutoActEi");
#undef GET
    return 1;
}

static int key(const struct a7_dial_reader *r, void *input, int id) {
    int32_t data[4] = {0, 0, A7_KEY_UNKNOWN, 0};
    int status = r->cached(input, id, data);
    return status == data[2] ? status : A7_KEY_UNKNOWN;
}

static int model(const struct a7_dial_reader *r, int request, unsigned field) {
    /* ParamList occupies five ARM words. Copy the scalar before destruction. */
    uint32_t list[5] = {0};
    r->init(list, 0);
    const int32_t *p = r->query("@M00B", request, list, 0) ? r->get(list, field, 1) : 0;
    int value = p ? p[4] : A7_KEY_UNKNOWN;
    r->destroy(list);
    return value;
}

static void controls(const struct a7_dial_reader *r, void *input, void *view,
                     struct a7_dial_raw *s) {
    s->ev.first = key(r, input, A7_KEY_EV1);
    s->ev.second = key(r, input, A7_KEY_EV2);
    s->mode = key(r, input, A7_KEY_MODE);
    s->lock = key(r, input, A7_KEY_LOCK);
    s->capture = key(r, input, A7_KEY_CAPTURE);
    s->layer = r->top_layer(view);
    s->blocked = 0;
    for (unsigned i = 0; i < 7; ++i)
        if (r->status[i]()) s->blocked |= 1u << i;
}

static int same_pair(struct a7_dial_pair a, struct a7_dial_pair b) {
    return a.first == b.first && a.second == b.second;
}

int a7_dial_read(const struct a7_dial_reader *r, void *input, struct a7_dial_raw *raw) {
    void *view = r->view_instance();
    if (!input || !view) return 0;
    struct a7_dial_raw after;
    controls(r, input, view, raw);
    raw->exposure = model(r, 15, 300);
    raw->iso_code = model(r, 72, 500);
    /* The 4.04 table is sparse. The upper extended ISO codes start at 75. */
    if (raw->exposure == A7_KEY_UNKNOWN || raw->iso_code < 0 || raw->iso_code > 80) {
        /* A closed shooting model in playback can still supply UI evidence.
         * An incomplete reading must never become an eligible live sample. */
        if (!(raw->blocked & ~A7_SHOOTING)) return 0;
        raw->automatic = raw->iso = A7_KEY_UNKNOWN;
    } else {
        raw->automatic = r->auto_iso(raw->iso_code);
        raw->iso = r->iso_value(raw->iso_code);
    }
    controls(r, input, view, &after);
    return same_pair(raw->ev, after.ev) && raw->mode == after.mode &&
        raw->lock == after.lock && raw->capture == after.capture &&
        raw->layer == after.layer && raw->blocked == after.blocked;
}

int a7_dial_profile_valid(const struct a7_dial_profile *p) {
    if (!p || p->mode == A7_KEY_UNKNOWN || p->lock == A7_KEY_UNKNOWN ||
        p->capture == A7_KEY_UNKNOWN || p->exposure <= 0 || p->exposure == A7_KEY_UNKNOWN ||
        p->layer < 0 || p->layer == A7_KEY_UNKNOWN) return 0;
    for (unsigned i = 0; i < A7_DIAL_STOPS; ++i) {
        struct a7_dial_pair pair = p->positions[i];
        if (pair.first == A7_KEY_UNKNOWN && pair.second == A7_KEY_UNKNOWN) return 0;
        if ((pair.first == A7_KEY_UNKNOWN) != (p->positions[0].first == A7_KEY_UNKNOWN) ||
            (pair.second == A7_KEY_UNKNOWN) != (p->positions[0].second == A7_KEY_UNKNOWN)) return 0;
        for (unsigned j = 0; j < i; ++j)
            if (same_pair(pair, p->positions[j])) return 0;
    }
    return 1;
}

/* Only a validated profile, measured in fixed ISO still M, can select a look.
 * On ILCE-7M3 4.04, getStillShootingStatus() (A7_SHOOTING, bit 64) latches to 1
 * after the first shutter press and remains set during idle live view until
 * Playback. Real shutter presses are caught by lock and capture keys below. */
int a7_dial_decode(const struct a7_dial_profile *p, const struct a7_dial_raw *s,
                   uint32_t ms, struct a7_fl_dial_sample *out) {
    if (!p || !s || !out || (s->blocked & ~A7_SHOOTING) || s->mode != p->mode ||
        s->exposure != p->exposure || s->layer != p->layer ||
        s->lock != p->lock || s->capture != p->capture ||
        s->automatic != 0 || s->iso_code <= 0 || s->iso_code == 58 ||
        s->iso_code > 80 || s->iso < 50 || s->iso > 204800) return 0;
    for (int i = 0; i < A7_DIAL_STOPS; ++i) {
        if (same_pair(s->ev, p->positions[i])) {
            out->time_ms = ms;
            out->third_ev = i - 9;
            out->conditions = A7_DIAL_POSITION_VALID | A7_DIAL_STILL_M |
                A7_DIAL_FIXED_ISO | A7_DIAL_EV_INACTIVE | A7_DIAL_IDLE_LIVE_VIEW;
            return 1;
        }
    }
    return 0;
}
