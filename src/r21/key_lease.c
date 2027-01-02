/* POPOUT_KEYS of draft shell revision 21: KeyLeaseBegin, Input, End and Ack. */
#include "key_lease.h"
#include "../shell_files/roles_internal.h"

enum { BODY = SOPHIA_SF_HEADER_BYTES };

static size_t event_bytes(uint64_t kind)
{
    switch (kind) {
    case SF_R21_KEY_LEASE_BEGIN:
        return SF_R21_KEY_BEGIN_BYTES;
    case SF_R21_KEY_LEASE_INPUT:
        return SF_R21_KEY_INPUT_BYTES;
    case SF_R21_KEY_LEASE_END:
        return SF_R21_KEY_END_BYTES;
    default:
        return 0;
    }
}

static int event_ok(const struct sf_r21_key_event *v, const struct sf_r21_limits *limits)
{
    if (!limits->keys_granted || !v->header.epoch || v->header.submission || !v->header.sequence ||
        !v->transaction || !v->grant_content_epoch || !v->lease || !v->event_id)
        return 0;
    if (v->header.kind == SF_R21_KEY_LEASE_BEGIN)
        return v->value.begin.output_id && v->value.begin.output_generation &&
               v->value.begin.allocation_id && v->value.begin.allocation_generation &&
               v->value.begin.candidate_generation && v->value.begin.presentation_epoch &&
               sf_pair(v->value.begin.target_id, v->value.begin.target_generation) &&
               (v->value.begin.target_id || limits->max_named_openings);
    if (v->header.kind == SF_R21_KEY_LEASE_INPUT) {
        const unsigned kind = v->value.input.kind;
        return v->value.input.sequence && v->value.input.issued_mono_usec && kind >= 1 &&
               kind <= 19 && kind != 12 && kind != 13 &&
               v->value.input.repeat <= (kind < 17 ? 1 : 0) &&
               (kind == SF_R21_KEY_TEXT) == (v->value.input.text.size != 0) &&
               !sf_launcher_text_check(v->value.input.text, SF_R21_KEY_MAX_TEXT);
    }
    return v->value.end.reason >= 1 && v->value.end.reason <= 11;
}

int sf_r21_key_event_check(const struct sf_r21_key_event *v, const struct sf_r21_limits *limits)
{
    return event_bytes(v->header.kind) && event_ok(v, limits) ? 0 : -1;
}

static void put_start(uint8_t *b, size_t size, const struct sophia_sf_header *h,
                      uint64_t transaction, uint64_t content_epoch)
{
    sf_put(b, size, 4);
    sf_put(b + 4, 1, 2);
    sf_put(b + 6, h->kind, 2);
    sf_put(b + 8, h->epoch, 8);
    sf_put(b + 16, h->submission, 8);
    sf_put(b + 24, h->sequence, 8);
    sf_put(b + BODY, transaction, 8);
    sf_put(b + BODY + 8, h->epoch, 8);
    sf_put(b + BODY + 16, content_epoch, 8);
}

/* The header of a record of the right size whose two epochs agree. */
static int take_start(const uint8_t *b, size_t size, struct sophia_sf_header *h)
{
    if (sf_get(b, 4) != size || sf_get(b + 4, 2) != 1 || sf_get(b + 8, 8) != sf_get(b + BODY + 8, 8))
        return -1;
    h->kind = (uint16_t)sf_get(b + 6, 2);
    h->epoch = sf_get(b + 8, 8);
    h->submission = sf_get(b + 16, 8);
    h->sequence = sf_get(b + 24, 8);
    return 0;
}

int sf_r21_key_event_encode(void *dst, size_t capacity, const struct sf_r21_limits *limits,
                            const struct sf_r21_key_event *v, size_t *written)
{
    uint8_t b[SF_R21_KEY_INPUT_BYTES] = {0}, *x = b + BODY + 24;
    size_t size;
    if (!dst || !limits || !v || !written)
        return -4;
    size = event_bytes(v->header.kind);
    if (sf_r21_key_event_check(v, limits))
        return -1;
    if (capacity < size)
        return -4;
    put_start(b, size, &v->header, v->transaction, v->grant_content_epoch);
    if (v->header.kind == SF_R21_KEY_LEASE_BEGIN) {
        sf_put(x, v->value.begin.output_id, 8);
        sf_put(x + 8, v->value.begin.output_generation, 8);
        sf_put(x + 16, v->value.begin.allocation_id, 8);
        sf_put(x + 24, v->value.begin.allocation_generation, 8);
        sf_put(x + 32, v->value.begin.candidate_generation, 8);
        sf_put(x + 40, v->value.begin.presentation_epoch, 8);
        x += 48;
        sf_put(x + 16, v->value.begin.target_id, 8);
        sf_put(x + 24, v->value.begin.target_generation, 8);
    } else if (v->header.kind == SF_R21_KEY_LEASE_INPUT) {
        sf_put(x + 16, v->value.input.sequence, 8);
        sf_put(x + 24, v->value.input.issued_mono_usec, 8);
        sf_put(x + 32, v->value.input.kind, 2);
        sf_put(x + 34, v->value.input.repeat, 2);
        sf_text_put(x + 36, SF_R21_KEY_MAX_TEXT, v->value.input.text);
    } else {
        sf_put(x + 16, v->value.end.reason, 2);
        sf_put(x + 24, v->value.end.last_sequence, 8);
    }
    sf_put(x, v->lease, 8);
    sf_put(x + 8, v->event_id, 8);
    memcpy(dst, b, size);
    *written = size;
    return 0;
}

int sf_r21_key_event_decode(const void *src, size_t bytes, const struct sf_r21_limits *limits,
                            struct sf_r21_key_event *out)
{
    const uint8_t *b = src, *x;
    struct sf_r21_key_event v;
    if (!src || !limits || !out)
        return -4;
    memset(&v, 0, sizeof(v));
    if (bytes < SF_R21_KEY_END_BYTES || event_bytes(sf_get(b + 6, 2)) != bytes ||
        take_start(b, bytes, &v.header))
        return -1;
    x = b + BODY + 24;
    v.transaction = sf_get(b + BODY, 8);
    v.grant_content_epoch = sf_get(b + BODY + 16, 8);
    if (v.header.kind == SF_R21_KEY_LEASE_BEGIN) {
        v.value.begin.output_id = sf_get(x, 8);
        v.value.begin.output_generation = sf_get(x + 8, 8);
        v.value.begin.allocation_id = sf_get(x + 16, 8);
        v.value.begin.allocation_generation = sf_get(x + 24, 8);
        v.value.begin.candidate_generation = sf_get(x + 32, 8);
        v.value.begin.presentation_epoch = sf_get(x + 40, 8);
        x += 48;
        v.value.begin.target_id = sf_get(x + 16, 8);
        v.value.begin.target_generation = sf_get(x + 24, 8);
        if (!sf_zero(x + 32, 8))
            return -1;
    } else if (v.header.kind == SF_R21_KEY_LEASE_INPUT) {
        v.value.input.sequence = sf_get(x + 16, 8);
        v.value.input.issued_mono_usec = sf_get(x + 24, 8);
        v.value.input.kind = (uint16_t)sf_get(x + 32, 2);
        v.value.input.repeat = (uint16_t)sf_get(x + 34, 2);
        if (sf_text_take(x + 36, SF_R21_KEY_MAX_TEXT, &v.value.input.text))
            return -1;
    } else {
        v.value.end.reason = (uint16_t)sf_get(x + 16, 2);
        v.value.end.last_sequence = sf_get(x + 24, 8);
        if (!sf_zero(x + 18, 6))
            return -1;
    }
    v.lease = sf_get(x, 8);
    v.event_id = sf_get(x + 8, 8);
    if (sf_r21_key_event_check(&v, limits))
        return -1;
    *out = v;
    return 0;
}

static int ack_ok(const struct sf_r21_key_ack *v, uint64_t extensions)
{
    return extensions & SF_R21_KEYS && v->header.kind == SF_R21_KEY_LEASE_ACK && v->header.epoch &&
           v->header.submission && !v->header.sequence && v->transaction &&
           v->grant_content_epoch && v->lease && v->sequence;
}

int sf_r21_key_ack_encode(void *dst, size_t capacity, uint64_t extensions,
                          const struct sf_r21_key_ack *v, size_t *written)
{
    uint8_t *b = dst;
    if (!dst || !v || !written || capacity < SF_R21_KEY_ACK_BYTES ||
        extensions & ~SF_R21_EXTENSIONS)
        return -4;
    if (!ack_ok(v, extensions))
        return -1;
    put_start(b, SF_R21_KEY_ACK_BYTES, &v->header, v->transaction, v->grant_content_epoch);
    sf_put(b + BODY + 24, v->lease, 8);
    sf_put(b + BODY + 32, v->sequence, 8);
    *written = SF_R21_KEY_ACK_BYTES;
    return 0;
}

int sf_r21_key_ack_decode(const void *src, size_t bytes, uint64_t extensions,
                          struct sf_r21_key_ack *out)
{
    const uint8_t *b = src;
    struct sf_r21_key_ack v;
    if (!src || !out || extensions & ~SF_R21_EXTENSIONS)
        return -4;
    if (bytes != SF_R21_KEY_ACK_BYTES || take_start(b, bytes, &v.header))
        return -1;
    v.transaction = sf_get(b + BODY, 8);
    v.grant_content_epoch = sf_get(b + BODY + 16, 8);
    v.lease = sf_get(b + BODY + 24, 8);
    v.sequence = sf_get(b + BODY + 32, 8);
    if (!ack_ok(&v, extensions))
        return -1;
    *out = v;
    return 0;
}
