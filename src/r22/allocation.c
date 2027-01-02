/* Draft shell revision 22: allocation records. The older codecs check every
 * field that revision 22 does not add. */
#include "allocation.h"
#include "selection.h"
#include "../shell_files/internal.h"

enum { RESULT_BASE = SOPHIA_SF_HEADER_BYTES + 168 };

int sf_r22_request_encode(void *dst, size_t capacity, uint64_t extensions,
                          const struct sf_r22_allocation_request *v, size_t *written)
{
    uint8_t b[SF_R22_REQUEST_BYTES];
    struct sf_r21_allocation_request old;
    size_t n;
    if (!dst || !v || !written || capacity < sizeof(b) || extensions & ~SF_R22_EXTENSIONS)
        return -4;
    old = (struct sf_r21_allocation_request){v->header, v->base, v->opening_event_id};
    if (!v->binding_generation || sf_r21_request_encode(b, sizeof(b), extensions, &old, &n))
        return -1;
    sf_put(b, sizeof(b), 4);
    sf_put(b + n, v->binding_generation, 8);
    memcpy(dst, b, sizeof(b));
    *written = sizeof(b);
    return 0;
}

int sf_r22_request_decode(const void *src, size_t bytes, uint64_t extensions,
                          struct sf_r22_allocation_request *out)
{
    const uint8_t *b = src;
    uint8_t old[SF_R21_REQUEST_BYTES];
    struct sf_r21_allocation_request v;
    uint64_t binding;
    if (!src || !out || extensions & ~SF_R22_EXTENSIONS)
        return -4;
    if (bytes != SF_R22_REQUEST_BYTES || sf_get(b, 4) != bytes)
        return -1;
    memcpy(old, b, sizeof(old));
    sf_put(old, sizeof(old), 4);
    binding = sf_get(b + sizeof(old), 8);
    if (!binding || sf_r21_request_decode(old, sizeof(old), extensions, &v))
        return -1;
    *out = (struct sf_r22_allocation_request){v.header, v.base, binding, v.opening_event_id};
    return 0;
}

int sf_r22_result_encode(void *dst, size_t capacity, const struct sf_r22_allocation_result *v,
                         size_t *written)
{
    uint8_t b[SF_R22_RESULT_BYTES] = {0};
    struct sophia_sf_record r = {0};
    size_t n;
    if (!dst || !v || !written || capacity < sizeof(b))
        return -4;
    r.header = v->header;
    r.value.allocation_result = v->base;
    if (v->header.kind != SOPHIA_SF_ALLOCATION_RESULT || !v->binding_generation ||
        sophia_sf_encode(b, RESULT_BASE, &r, &n))
        return -1;
    sf_put(b, sizeof(b), 4);
    sf_put(b + RESULT_BASE, v->binding_generation, 8);
    memcpy(dst, b, sizeof(b));
    *written = sizeof(b);
    return 0;
}

int sf_r22_result_decode(const void *src, size_t bytes, struct sf_r22_allocation_result *out)
{
    const uint8_t *b = src;
    uint8_t old[RESULT_BASE];
    struct sophia_sf_record r;
    uint64_t binding;
    if (!src || !out)
        return -4;
    if (bytes != SF_R22_RESULT_BYTES || sf_get(b, 4) != bytes ||
        sf_get(b + 6, 2) != SOPHIA_SF_ALLOCATION_RESULT)
        return -1;
    memcpy(old, b, sizeof(old));
    sf_put(old, sizeof(old), 4);
    binding = sf_get(b + RESULT_BASE, 8);
    if (!binding || sophia_sf_decode(old, sizeof(old), &r))
        return -1;
    *out = (struct sf_r22_allocation_result){r.header, r.value.allocation_result, binding};
    return 0;
}
