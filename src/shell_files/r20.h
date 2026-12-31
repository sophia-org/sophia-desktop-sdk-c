#ifndef SOPHIA_SHELL_FILES_R20_H
#define SOPHIA_SHELL_FILES_R20_H
/* Draft shell revision 20, selection and Limits only (spec/sophia-shell-r20.md).
 * Private: this header is not installed, and no client offers the revision. */
#include "../sophia_shell_files.h"

#define SF_R20_REVISION 20u
#define SF_R20_BASE UINT64_C(0x30040781)
#define SF_R20_POINTER UINT64_C(0x40000000)
#define SF_R20_OVERLAY UINT64_C(0x80000000)
#define SF_R20_LIMITS_BYTES (SOPHIA_SF_HEADER_BYTES + 296u)

/* `base` may hold the two raised ceilings, which revision 19 refuses. */
struct sf_r20_limits {
    struct sophia_sf_header header;
    struct sophia_sf_limits base;
    uint16_t hover_granted, press_granted, drag_granted;
    uint32_t drag_axis_steps, drag_max_rate_millihz;
    uint32_t max_overlays, max_overlay_extent_px, max_overlay_bytes, overlay_lifetime_ms;
};

/* `extensions` is SF_R20_POINTER, SF_R20_OVERLAY, both or 0. Each function
 * returns 0, -1 for a value the contract refuses, or -4 for a bad argument.
 * The output is written only on success. */
int sf_r20_offer(uint64_t extensions, struct sophia_sf_negotiate *offer);
/* A host's answer to an offer, given the extensions it implements in full. */
int sf_r20_select(const struct sophia_sf_negotiate *offer, uint64_t implemented,
                  uint64_t *capabilities);
/* The client's check of the answer to its own offer. */
int sf_r20_reply(const struct sophia_sf_negotiate *offer, const struct sophia_sf_negotiated *reply);
int sf_r20_limits_encode(void *dst, size_t capacity, uint64_t extensions,
                         const struct sf_r20_limits *limits, size_t *written);
int sf_r20_limits_decode(const void *src, size_t bytes, uint64_t extensions,
                         struct sf_r20_limits *out);
#endif
