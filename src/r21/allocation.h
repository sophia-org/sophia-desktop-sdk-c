#ifndef SOPHIA_R21_ALLOCATION_H
#define SOPHIA_R21_ALLOCATION_H
/* Draft shell revision 21: AllocationRequest with opening_event_id, 136 bytes
 * for all sixteen selections. AllocationResult is unchanged. Private like
 * selection.h. */
#include "selection.h"

#define SF_R21_REQUEST_BYTES (SOPHIA_SF_HEADER_BYTES + 136u)
/* A role that exists only with SF_R20_OVERLAY. */
#define SF_R21_ROLE_OVERLAY 4u

struct sf_r21_allocation_request {
    struct sophia_sf_header header;
    struct sophia_sf_allocation_request base;
    uint64_t opening_event_id; /* the Action of kind 5 that this popout answers, or 0 */
};

/* The whole record, envelope included. Each returns 0, -1 for a value the
 * contract refuses, or -4 for a bad argument, and writes its output only on
 * success. They check one record by itself: an id that Session does not hold
 * still decodes, because it is not an error and gives nothing. */
int sf_r21_request_encode(void *dst, size_t capacity, uint64_t extensions,
                          const struct sf_r21_allocation_request *request, size_t *written);
int sf_r21_request_decode(const void *src, size_t bytes, uint64_t extensions,
                          struct sf_r21_allocation_request *out);
#endif
