/* NAMED_OPENINGS of draft shell revision 21: the list, Action of kind 5
 * and ActionAck. */
#include "openings.h"
#include "../shell_files/internal.h"

enum {
    ENTRIES_AT = SOPHIA_SF_HEADER_BYTES + 32,
    ENTRY_BYTES = 48,
    ACTION_BYTES = SOPHIA_SF_HEADER_BYTES + 120,
    TARGET_AT = SOPHIA_SF_HEADER_BYTES + 80,
    KIND_AT = SOPHIA_SF_HEADER_BYTES + 112
};

/* The length of a valid name, or 0. */
static size_t name_size(const char *name)
{
    size_t n;
    for (n = 0; n <= SF_R21_MAX_NAME && name[n]; n++) {
        char c = name[n];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '-' || c == '_'))
            return 0;
    }
    return n <= SF_R21_MAX_NAME ? n : 0;
}

static int list_ok(const struct sf_r21_openings *v)
{
    size_t i, j;
    if (v->header.kind != SF_R21_NAMED_OPENINGS || !v->header.epoch || !v->header.submission ||
        v->header.sequence || !v->transaction || !v->grant_content_epoch ||
        v->count > SF_R21_MAX_OPENINGS)
        return 0;
    for (i = 0; i < v->count; i++) {
        if (!v->entries[i].number || !name_size(v->entries[i].name))
            return 0;
        for (j = 0; j < i; j++)
            if (v->entries[j].number == v->entries[i].number ||
                !strcmp(v->entries[j].name, v->entries[i].name))
                return 0;
    }
    return 1;
}

int sf_r21_openings_encode(void *dst, size_t capacity, uint64_t extensions,
                           const struct sf_r21_openings *v, size_t *written)
{
    uint8_t b[SF_R21_LIST_BYTES] = {0};
    size_t i;
    if (!dst || !v || !written || capacity < sizeof(b) || extensions & ~SF_R21_EXTENSIONS)
        return -4;
    if (!(extensions & SF_R21_OPENINGS) || !list_ok(v))
        return -1;
    sf_put(b, sizeof(b), 4);
    sf_put(b + 4, 1, 2);
    sf_put(b + 6, v->header.kind, 2);
    sf_put(b + 8, v->header.epoch, 8);
    sf_put(b + 16, v->header.submission, 8);
    sf_put(b + SOPHIA_SF_HEADER_BYTES, v->transaction, 8);
    sf_put(b + SOPHIA_SF_HEADER_BYTES + 8, v->header.epoch, 8);
    sf_put(b + SOPHIA_SF_HEADER_BYTES + 16, v->grant_content_epoch, 8);
    sf_put(b + SOPHIA_SF_HEADER_BYTES + 24, v->count, 2);
    for (i = 0; i < v->count; i++) {
        uint8_t *x = b + ENTRIES_AT + i * ENTRY_BYTES;
        size_t n = name_size(v->entries[i].name);
        sf_put(x, v->entries[i].number, 8);
        sf_put(x + 8, n, 2);
        memcpy(x + 12, v->entries[i].name, n);
    }
    memcpy(dst, b, sizeof(b));
    *written = sizeof(b);
    return 0;
}

int sf_r21_openings_decode(const void *src, size_t bytes, uint64_t extensions,
                           struct sf_r21_openings *out)
{
    const uint8_t *b = src;
    struct sf_r21_openings v;
    size_t i;
    if (!src || !out || extensions & ~SF_R21_EXTENSIONS)
        return -4;
    if (!(extensions & SF_R21_OPENINGS) || bytes != SF_R21_LIST_BYTES || sf_get(b, 4) != bytes ||
        sf_get(b + 4, 2) != 1)
        return -1;
    memset(&v, 0, sizeof(v));
    v.header.kind = (uint16_t)sf_get(b + 6, 2);
    v.header.epoch = sf_get(b + 8, 8);
    v.header.submission = sf_get(b + 16, 8);
    v.header.sequence = sf_get(b + 24, 8);
    v.transaction = sf_get(b + SOPHIA_SF_HEADER_BYTES, 8);
    v.grant_content_epoch = sf_get(b + SOPHIA_SF_HEADER_BYTES + 16, 8);
    v.count = (uint16_t)sf_get(b + SOPHIA_SF_HEADER_BYTES + 24, 2);
    if (sf_get(b + SOPHIA_SF_HEADER_BYTES + 8, 8) != v.header.epoch ||
        !sf_zero(b + SOPHIA_SF_HEADER_BYTES + 26, 6) || v.count > SF_R21_MAX_OPENINGS)
        return -1;
    for (i = 0; i < v.count; i++) {
        const uint8_t *x = b + ENTRIES_AT + i * ENTRY_BYTES;
        size_t n = (size_t)sf_get(x + 8, 2);
        if (n > SF_R21_MAX_NAME || !sf_zero(x + 10, 2) ||
            !sf_zero(x + 12 + n, SF_R21_MAX_NAME - n + 4))
            return -1;
        v.entries[i].number = sf_get(x, 8);
        memcpy(v.entries[i].name, x + 12, n);
        /* A zero byte inside the name would otherwise shorten it. */
        if (name_size(v.entries[i].name) != n)
            return -1;
    }
    if (!sf_zero(b + ENTRIES_AT + i * ENTRY_BYTES, (SF_R21_MAX_OPENINGS - i) * ENTRY_BYTES) ||
        !list_ok(&v))
        return -1;
    *out = v;
    return 0;
}

static int survives(const struct sf_r21_numbers *s, const struct sf_r21_opening *entry)
{
    size_t i;
    for (i = 0; i < s->count; i++)
        if (s->previous[i].number == entry->number && !strcmp(s->previous[i].name, entry->name))
            return 1;
    return 0;
}

int sf_r21_numbers_accept(struct sf_r21_numbers *s, const struct sf_r21_openings *list)
{
    size_t i;
    if (!s || !list || list->count > SF_R21_MAX_OPENINGS)
        return -4;
    for (i = 0; i < list->count; i++)
        if (list->entries[i].number <= s->highest && !survives(s, &list->entries[i]))
            return -1;
    for (i = 0; i < list->count; i++)
        if (list->entries[i].number > s->highest)
            s->highest = list->entries[i].number;
    s->count = list->count;
    memcpy(s->previous, list->entries, sizeof(s->previous));
    return 0;
}

int sf_r21_numbers_list(const struct sf_r21_numbers *s, const char *const *names, size_t count,
                        struct sf_r21_openings *out)
{
    uint64_t highest;
    size_t i, j;
    if (!s || !out || (count && !names))
        return -4;
    if (count > SF_R21_MAX_OPENINGS)
        return -1;
    highest = s->highest;
    memset(out->entries, 0, sizeof(out->entries));
    out->count = (uint16_t)count;
    for (i = 0; i < count; i++) {
        struct sf_r21_opening *v = &out->entries[i];
        const size_t n = names[i] ? strlen(names[i]) : SF_R21_MAX_NAME + 1;
        if (n > SF_R21_MAX_NAME)
            return -1;
        memcpy(v->name, names[i], n);
        for (j = 0; j < s->count && strcmp(s->previous[j].name, v->name); j++)
            ;
        v->number = j < s->count ? s->previous[j].number : ++highest;
    }
    return 0;
}

const char *sf_r21_numbers_name(const struct sf_r21_numbers *s, uint64_t number)
{
    size_t i;
    for (i = 0; s && number && i < s->count; i++)
        if (s->previous[i].number == number)
            return s->previous[i].name;
    return NULL;
}

/* An opening has the rules of a click, but its target is zero. */
int sf_r21_action_encode(void *dst, size_t capacity, const struct sf_r21_limits *limits,
                         const struct sophia_sf_record *action, size_t *written)
{
    struct sophia_sf_record r;
    struct sophia_sf_action *v = &r.value.action;
    int status;
    if (!dst || !limits || !action || !written)
        return -4;
    if (action->header.kind != SOPHIA_SF_ACTION ||
        action->value.action.kind != SF_R21_ACTION_OPENING)
        return sf_r20_action_encode(dst, capacity, &limits->base, action, written);
    r = *action;
    if (!limits->max_named_openings || v->target_id || v->target_generation)
        return -1;
    v->kind = 1;
    v->target_id = v->target_generation = 1;
    status = sf_r20_action_encode(dst, capacity, &limits->base, &r, written);
    if (!status) {
        memset((uint8_t *)dst + TARGET_AT, 0, 16);
        sf_put((uint8_t *)dst + KIND_AT, SF_R21_ACTION_OPENING, 2);
    }
    return status;
}

int sf_r21_action_decode(const void *src, size_t bytes, const struct sf_r21_limits *limits,
                         struct sophia_sf_record *out)
{
    const uint8_t *b = src;
    uint8_t click[ACTION_BYTES];
    struct sophia_sf_record r;
    int status;
    if (!src || !limits || !out)
        return -4;
    if (bytes != sizeof(click) || sf_get(b + KIND_AT, 2) != SF_R21_ACTION_OPENING)
        return sf_r20_action_decode(src, bytes, &limits->base, out);
    if (!limits->max_named_openings || !sf_zero(b + TARGET_AT, 16))
        return -1;
    memcpy(click, b, sizeof(click));
    sf_put(click + KIND_AT, 1, 2);
    sf_put(click + TARGET_AT, 1, 8);
    sf_put(click + TARGET_AT + 8, 1, 8);
    status = sf_r20_action_decode(click, sizeof(click), &limits->base, &r);
    if (status)
        return status;
    r.value.action.kind = SF_R21_ACTION_OPENING;
    r.value.action.target_id = r.value.action.target_generation = 0;
    *out = r;
    return 0;
}

static int answers_form(const struct sophia_sf_action_ack *v)
{
    return !v->target_id && !v->target_generation && v->action_id;
}

/* The older codec wants a target with every action_id. */
int sf_r21_action_ack_encode(void *dst, size_t capacity, const struct sf_r21_limits *limits,
                             const struct sophia_sf_record *ack, size_t *written)
{
    struct sophia_sf_record r;
    int opening, status;
    if (!dst || !limits || !ack || !written)
        return -4;
    if (ack->header.kind != SOPHIA_SF_ACTION_ACK)
        return -1;
    r = *ack;
    opening = answers_form(&r.value.action_ack);
    if (opening) {
        if (!limits->max_named_openings)
            return -1;
        r.value.action_ack.target_id = r.value.action_ack.target_generation = 1;
    }
    status = sophia_sf_encode(dst, capacity, &r, written);
    if (!status && opening)
        memset((uint8_t *)dst + TARGET_AT, 0, 16);
    return status;
}

int sf_r21_action_ack_decode(const void *src, size_t bytes, const struct sf_r21_limits *limits,
                             struct sophia_sf_record *out)
{
    const uint8_t *b = src;
    uint8_t old[ACTION_BYTES];
    struct sophia_sf_record r;
    int opening;
    if (!src || !limits || !out)
        return -4;
    if (bytes != sizeof(old) || sf_get(b + 6, 2) != SOPHIA_SF_ACTION_ACK)
        return -1;
    memcpy(old, b, sizeof(old));
    opening = sf_zero(b + TARGET_AT, 16) && !sf_zero(b + TARGET_AT + 16, 8);
    if (opening) {
        if (!limits->max_named_openings)
            return -1;
        sf_put(old + TARGET_AT, 1, 8);
        sf_put(old + TARGET_AT + 8, 1, 8);
    }
    if (sophia_sf_decode(old, sizeof(old), &r))
        return -1;
    if (opening)
        r.value.action_ack.target_id = r.value.action_ack.target_generation = 0;
    *out = r;
    return 0;
}

int sf_r21_answers_opening(const struct sophia_sf_action_ack *a, const struct sophia_sf_action *p)
{
    return a && p && p->kind == SF_R21_ACTION_OPENING &&
           a->grant_connection_epoch == p->grant_connection_epoch &&
           a->grant_content_epoch == p->grant_content_epoch && a->output_id == p->output_id &&
           a->output_generation == p->output_generation &&
           a->candidate_generation == p->candidate_generation &&
           a->presentation_epoch == p->presentation_epoch &&
           a->interaction_generation == p->interaction_generation &&
           a->allocation_id == p->allocation_id &&
           a->allocation_generation == p->allocation_generation && a->target_id == p->target_id &&
           a->target_generation == p->target_generation && a->action_id == p->action_id &&
           a->event_id == p->event_id;
}
