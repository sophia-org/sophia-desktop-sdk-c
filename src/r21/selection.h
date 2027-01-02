#ifndef SOPHIA_R21_SELECTION_H
#define SOPHIA_R21_SELECTION_H
/* Draft shell revision 21: selection and Limits (spec/sophia-shell-r21.md).
 * Private: only the tests and the OUTPUT_BAR=1 trial of revision 22 build this, so no
 * ordinary library contains it, and no client offers the revision. */
#include "../shell_files/r20.h"

#define SF_R21_REVISION 21u
#define SF_R21_OPENINGS UINT64_C(0x100000000)
#define SF_R21_KEYS UINT64_C(0x200000000)
#define SF_R21_EXTENSIONS (SF_R20_POINTER | SF_R20_OVERLAY | SF_R21_OPENINGS | SF_R21_KEYS)
#define SF_R21_LIMITS_BYTES (SOPHIA_SF_HEADER_BYTES + 312u)

struct sf_r21_limits {
    struct sf_r20_limits base;         /* the first 296 bytes */
    uint16_t max_named_openings;       /* 8 with OPENINGS, otherwise 0; not a permission */
    uint16_t keys_granted;             /* the permission for a key lease */
    uint32_t opening_claim_ms;         /* 100 to 5000 with both and the permission, otherwise 0 */
    uint32_t opening_list_interval_ms; /* 250 to 10000 with OPENINGS, otherwise 0 */
};

/* `extensions` and `implemented` are any set of SF_R20_POINTER, SF_R20_OVERLAY,
 * SF_R21_OPENINGS and SF_R21_KEYS. Each function returns 0, -1 for a value the
 * contract refuses, or -4 for a bad argument. The output is written only on
 * success. */
int sf_r21_offer(uint64_t extensions, struct sophia_sf_negotiate *offer);
/* A host's answer to an offer, given the extensions it implements in full. */
int sf_r21_select(const struct sophia_sf_negotiate *offer, uint64_t implemented,
                  uint64_t *capabilities);
/* The client's check of the answer to its own offer. */
int sf_r21_reply(const struct sophia_sf_negotiate *offer, const struct sophia_sf_negotiated *reply);
int sf_r21_limits_encode(void *dst, size_t capacity, uint64_t extensions,
                         const struct sf_r21_limits *limits, size_t *written);
int sf_r21_limits_decode(const void *src, size_t bytes, uint64_t extensions,
                         struct sf_r21_limits *out);
#endif
