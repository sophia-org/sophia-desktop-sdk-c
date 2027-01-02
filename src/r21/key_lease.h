#ifndef SOPHIA_R21_KEY_LEASE_H
#define SOPHIA_R21_KEY_LEASE_H
/* POPOUT_KEYS of draft shell revision 21: the three events of a key lease and
 * the client's ack. Private like selection.h: the client of revision 22 uses them.
 *
 * Each codec checks one record by itself. That a lease number rises, that input
 * sequences have no gap and what is owed an ack are for tracker.h. */
#include "selection.h"

enum {
    SF_R21_KEY_LEASE_BEGIN = 65,
    SF_R21_KEY_LEASE_INPUT = 66,
    SF_R21_KEY_LEASE_END = 67,
    SF_R21_KEY_LEASE_ACK = 285
};
#define SF_R21_KEY_BEGIN_BYTES (SOPHIA_SF_HEADER_BYTES + 112u)
#define SF_R21_KEY_INPUT_BYTES (SOPHIA_SF_HEADER_BYTES + 320u)
#define SF_R21_KEY_END_BYTES (SOPHIA_SF_HEADER_BYTES + 56u)
#define SF_R21_KEY_ACK_BYTES (SOPHIA_SF_HEADER_BYTES + 40u)
#define SF_R21_KEY_MAX_TEXT 256u
#define SF_R21_KEY_TEXT 1u

/* grant_connection_epoch on the wire is header.epoch. `kind` and `reason` are
 * numbers of the contract's tables. */
struct sf_r21_key_event {
    struct sophia_sf_header header;
    uint64_t transaction, grant_content_epoch, lease, event_id;
    union {
        struct {
            uint64_t output_id, output_generation, allocation_id, allocation_generation;
            uint64_t candidate_generation, presentation_epoch;
            /* The clicked target. 0 0 is a lease that starts at presentation, which
             * also needs NAMED_OPENINGS. */
            uint64_t target_id, target_generation;
        } begin;
        struct {
            uint64_t sequence, issued_mono_usec;
            uint16_t kind, repeat;
            /* Only for SF_R21_KEY_TEXT, and then not empty. A decoded one points
             * into the record's bytes. */
            struct sophia_sf_text text;
        } input;
        struct {
            uint16_t reason;
            uint64_t last_sequence; /* the highest input sent on the connection, or 0 */
        } end;
    } value;
};
/* Settles every input up to and including `sequence`. */
struct sf_r21_key_ack {
    struct sophia_sf_header header;
    uint64_t transaction, grant_content_epoch, lease, sequence;
};

/* Each returns 0, -1 for a value the contract refuses, or -4 for a bad
 * argument, and writes its output only on success. Every event is refused unless
 * `limits` has keys_granted. */
int sf_r21_key_event_encode(void *dst, size_t capacity, const struct sf_r21_limits *limits,
                            const struct sf_r21_key_event *event, size_t *written);
int sf_r21_key_event_decode(const void *src, size_t bytes, const struct sf_r21_limits *limits,
                            struct sf_r21_key_event *out);
/* The same rules for values that are not encoded: 0 or -1. */
int sf_r21_key_event_check(const struct sf_r21_key_event *event,
                           const struct sf_r21_limits *limits);
/* An ack needs only SF_R21_KEYS. One that no lease waits for has no effect, and
 * one that Session cannot place ends the lease and not the connection, so
 * neither is malformed. */
int sf_r21_key_ack_encode(void *dst, size_t capacity, uint64_t extensions,
                          const struct sf_r21_key_ack *ack, size_t *written);
int sf_r21_key_ack_decode(const void *src, size_t bytes, uint64_t extensions,
                          struct sf_r21_key_ack *out);
#endif
