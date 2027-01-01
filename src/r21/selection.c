/* Draft shell revision 21: selection and Limits. The revision 20 codec checks
 * the first 296 bytes of Limits. */
#include "selection.h"
#include "../shell_files/internal.h"

#define OLD_EXTENSIONS (SF_R20_POINTER | SF_R20_OVERLAY)
#define EXTENSIONS (OLD_EXTENSIONS | SF_R21_OPENINGS | SF_R21_KEYS)

int sf_r21_offer(uint64_t extensions, struct sophia_sf_negotiate *offer)
{
    if (!offer || extensions & ~EXTENSIONS)
        return -4;
    *offer = (struct sophia_sf_negotiate){SF_R21_REVISION, SF_R21_REVISION,
                                          SF_R20_BASE | extensions};
    return 0;
}

int sf_r21_select(const struct sophia_sf_negotiate *offer, uint64_t implemented,
                  uint64_t *capabilities)
{
    if (!offer || !capabilities || implemented & ~EXTENSIONS)
        return -4;
    if (offer->minimum_revision != SF_R21_REVISION || offer->maximum_revision != SF_R21_REVISION ||
        (offer->required_capabilities & ~implemented) != SF_R20_BASE)
        return -1;
    *capabilities = offer->required_capabilities | 2;
    return 0;
}

int sf_r21_reply(const struct sophia_sf_negotiate *offer, const struct sophia_sf_negotiated *reply)
{
    uint64_t expected;
    int status;
    if (!reply)
        return -4;
    status = sf_r21_select(offer, EXTENSIONS, &expected);
    if (status)
        return status;
    return reply->selected_revision == SF_R21_REVISION && reply->capabilities == expected &&
                   reply->limits_published == 1
               ? 0
               : -1;
}

static int within(uint32_t v, uint32_t low, uint32_t high) { return v >= low && v <= high; }

/* The added fields. The revision 20 codec checks the rest. */
static int check(const struct sf_r21_limits *v, uint64_t extensions)
{
    int openings = (extensions & SF_R21_OPENINGS) != 0;
    if (v->keys_granted > 1 || (v->keys_granted && !(extensions & SF_R21_KEYS)))
        return -1;
    if (openings ? v->max_named_openings != 8 || !within(v->opening_list_interval_ms, 250, 10000)
                 : v->max_named_openings || v->opening_list_interval_ms)
        return -1;
    if (openings && v->keys_granted ? !within(v->opening_claim_ms, 100, 5000)
                                    : v->opening_claim_ms != 0)
        return -1;
    return 0;
}

int sf_r21_limits_encode(void *dst, size_t capacity, uint64_t extensions,
                         const struct sf_r21_limits *v, size_t *written)
{
    uint8_t b[SF_R21_LIMITS_BYTES] = {0}, *x = b + SF_R20_LIMITS_BYTES;
    size_t n;
    int status;
    if (!dst || !v || !written || capacity < sizeof(b) || extensions & ~EXTENSIONS)
        return -4;
    if (check(v, extensions))
        return -1;
    status = sf_r20_limits_encode(b, sizeof(b), extensions & OLD_EXTENSIONS, &v->base, &n);
    if (status)
        return status;
    sf_put(b, sizeof(b), 4);
    sf_put(x, v->max_named_openings, 2);
    sf_put(x + 2, v->keys_granted, 2);
    sf_put(x + 4, v->opening_claim_ms, 4);
    sf_put(x + 8, v->opening_list_interval_ms, 4);
    memcpy(dst, b, sizeof(b));
    *written = sizeof(b);
    return 0;
}

int sf_r21_limits_decode(const void *src, size_t bytes, uint64_t extensions,
                         struct sf_r21_limits *out)
{
    const uint8_t *b = src, *x;
    uint8_t base[SF_R20_LIMITS_BYTES];
    struct sf_r21_limits v;
    if (!src || !out || extensions & ~EXTENSIONS)
        return -4;
    if (bytes != SF_R21_LIMITS_BYTES || sf_get(b, 4) != bytes)
        return -1;
    memcpy(base, b, sizeof(base));
    sf_put(base, sizeof(base), 4);
    if (sf_r20_limits_decode(base, sizeof(base), extensions & OLD_EXTENSIONS, &v.base))
        return -1;
    x = b + SF_R20_LIMITS_BYTES;
    v.max_named_openings = (uint16_t)sf_get(x, 2);
    v.keys_granted = (uint16_t)sf_get(x + 2, 2);
    v.opening_claim_ms = (uint32_t)sf_get(x + 4, 4);
    v.opening_list_interval_ms = (uint32_t)sf_get(x + 8, 4);
    if (!sf_zero(x + 12, 4) || check(&v, extensions))
        return -1;
    *out = v;
    return 0;
}
