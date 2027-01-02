#ifndef SOPHIA_R22_ALLOCATION_H
#define SOPHIA_R22_ALLOCATION_H
/* Draft shell revision 22: AllocationRequest and AllocationResult with the
 * generation of their binding. Codecs and checks only: the session of session.h
 * neither submits the one nor accepts the other. Private like selection.h. */
#include "../r21/allocation.h"

#define SF_R22_REQUEST_BYTES (SOPHIA_SF_HEADER_BYTES + 144u)
#define SF_R22_RESULT_BYTES (SOPHIA_SF_HEADER_BYTES + 176u)

struct sf_r22_allocation_request {
    struct sophia_sf_header header;
    struct sophia_sf_allocation_request base;
    uint64_t binding_generation; /* of the named output's bar */
    uint64_t opening_event_id;   /* the Action of kind 5 that this popout answers, or 0 */
};
struct sf_r22_allocation_result {
    struct sophia_sf_header header;
    struct sophia_sf_allocation_result base;
    uint64_t binding_generation;
};

/* The whole record, envelope included. Each returns 0, -1 for a value the
 * contract refuses, or -4 for a bad argument, and writes its output only on
 * success. They compare nothing with the connection: a foreign grant or a
 * generation that was never issued decodes, and Session judges it. The
 * opening_event_id needs both SF_R21_OPENINGS and SF_R21_KEYS in `extensions`,
 * which are a set of SF_R22_EXTENSIONS. */
int sf_r22_request_encode(void *dst, size_t capacity, uint64_t extensions,
                          const struct sf_r22_allocation_request *, size_t *written);
int sf_r22_request_decode(const void *src, size_t bytes, uint64_t extensions,
                          struct sf_r22_allocation_request *);
int sf_r22_result_encode(void *dst, size_t capacity, const struct sf_r22_allocation_result *,
                         size_t *written);
int sf_r22_result_decode(const void *src, size_t bytes, struct sf_r22_allocation_result *);

#endif
