/* Draft shell revision 21: AllocationRequest. The older codec checks the first
 * 128 bytes of the body, except what an overlay changes. */
#include "allocation.h"
#include "../shell_files/internal.h"

enum {
    OLD_BYTES = SOPHIA_SF_HEADER_BYTES + 128,
    ROLE_AT = SOPHIA_SF_HEADER_BYTES + 50,
    ANCHOR_AT = SOPHIA_SF_HEADER_BYTES + 96,
    POPOUT = 2
};

/* What depends on the selection. */
static int allowed(uint64_t operation, uint64_t role, uint64_t opening, uint64_t extensions)
{
    const uint64_t both = SF_R21_OPENINGS | SF_R21_KEYS;
    if (role == SF_R21_ROLE_OVERLAY && !(extensions & SF_R20_OVERLAY))
        return 0;
    return !opening || ((extensions & both) == both && operation == 1 && role == POPOUT);
}

int sf_r21_request_encode(void *dst, size_t capacity, uint64_t extensions,
                          const struct sf_r21_allocation_request *v, size_t *written)
{
    uint8_t b[SF_R21_REQUEST_BYTES] = {0};
    struct sophia_sf_record r = {0};
    struct sophia_sf_allocation_request *q = &r.value.allocation_request;
    size_t n;
    int overlay;
    if (!dst || !v || !written || capacity < sizeof(b) || extensions & ~SF_R21_EXTENSIONS)
        return -4;
    if (v->header.kind != SOPHIA_SF_ALLOCATION_REQUEST ||
        !allowed(v->base.operation, v->base.role, v->opening_event_id, extensions))
        return -1;
    r.header = v->header;
    *q = v->base;
    overlay = q->role == SF_R21_ROLE_OVERLAY;
    if (overlay) {
        /* An overlay has the rules of a popout, but its anchor is zero. */
        if (q->anchor_x || q->anchor_y || q->anchor_width || q->anchor_height)
            return -1;
        q->role = POPOUT;
        if (q->operation != 3)
            q->anchor_width = q->anchor_height = 1;
    }
    if (sophia_sf_encode(b, OLD_BYTES, &r, &n))
        return -1;
    if (overlay) {
        sf_put(b + ROLE_AT, SF_R21_ROLE_OVERLAY, 2);
        memset(b + ANCHOR_AT, 0, 16);
    }
    sf_put(b, sizeof(b), 4);
    sf_put(b + OLD_BYTES, v->opening_event_id, 8);
    memcpy(dst, b, sizeof(b));
    *written = sizeof(b);
    return 0;
}

int sf_r21_request_decode(const void *src, size_t bytes, uint64_t extensions,
                          struct sf_r21_allocation_request *out)
{
    const uint8_t *b = src;
    uint8_t old[OLD_BYTES];
    struct sophia_sf_record r;
    struct sophia_sf_allocation_request *q = &r.value.allocation_request;
    uint64_t operation, role, opening;
    if (!src || !out || extensions & ~SF_R21_EXTENSIONS)
        return -4;
    if (bytes != SF_R21_REQUEST_BYTES || sf_get(b, 4) != bytes ||
        sf_get(b + 6, 2) != SOPHIA_SF_ALLOCATION_REQUEST)
        return -1;
    operation = sf_get(b + ROLE_AT - 2, 2);
    role = sf_get(b + ROLE_AT, 2);
    opening = sf_get(b + OLD_BYTES, 8);
    if (!allowed(operation, role, opening, extensions))
        return -1;
    memcpy(old, b, sizeof(old));
    sf_put(old, sizeof(old), 4);
    if (role == SF_R21_ROLE_OVERLAY) {
        if (!sf_zero(old + ANCHOR_AT, 16))
            return -1;
        sf_put(old + ROLE_AT, POPOUT, 2);
        if (operation != 3) {
            sf_put(old + ANCHOR_AT + 8, 1, 4);
            sf_put(old + ANCHOR_AT + 12, 1, 4);
        }
    }
    if (sophia_sf_decode(old, sizeof(old), &r))
        return -1;
    if (role == SF_R21_ROLE_OVERLAY) {
        q->role = SF_R21_ROLE_OVERLAY;
        q->anchor_width = q->anchor_height = 0;
    }
    *out = (struct sf_r21_allocation_request){r.header, *q, opening};
    return 0;
}
