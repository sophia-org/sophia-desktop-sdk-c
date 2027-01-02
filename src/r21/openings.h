#ifndef SOPHIA_R21_OPENINGS_H
#define SOPHIA_R21_OPENINGS_H
/* NAMED_OPENINGS of draft shell revision 21: the client's list of names, the
 * Action of kind 5 that asks for one and its ActionAck. Private like
 * selection.h: the client of revision 22 uses them. */
#include "selection.h"

#define SF_R21_NAMED_OPENINGS 284u
#define SF_R21_LIST_BYTES (SOPHIA_SF_HEADER_BYTES + 416u)
#define SF_R21_MAX_OPENINGS 8u
#define SF_R21_MAX_NAME 32u
/* Asks for the opening whose number is action_id. */
#define SF_R21_ACTION_OPENING 5u

struct sf_r21_opening {
    uint64_t number;
    char name[SF_R21_MAX_NAME + 1]; /* 1 to 32 ASCII letters, digits, '-' and '_', then 0 */
};
/* The whole list. An empty one withdraws every name. grant_connection_epoch on
 * the wire is header.epoch. */
struct sf_r21_openings {
    struct sophia_sf_header header;
    uint64_t transaction, grant_content_epoch;
    uint16_t count;
    struct sf_r21_opening entries[SF_R21_MAX_OPENINGS];
};

/* Each returns 0, -1 for a value the contract refuses, or -4 for a bad
 * argument, and writes its output only on success. A list is refused without
 * SF_R21_OPENINGS. */
int sf_r21_openings_encode(void *dst, size_t capacity, uint64_t extensions,
                           const struct sf_r21_openings *list, size_t *written);
int sf_r21_openings_decode(const void *src, size_t bytes, uint64_t extensions,
                           struct sf_r21_openings *out);

/* The rule that a number means one name for the whole connection. Zero it for
 * each connection and pass it every well-formed list in the order sent, also one
 * that waits or is replaced. */
struct sf_r21_numbers {
    uint64_t highest;
    uint16_t count;
    struct sf_r21_opening previous[SF_R21_MAX_OPENINGS];
};
/* -1 is a malformed list: a new entry's number is not above every number sent
 * before. The state is then as it was. */
int sf_r21_numbers_accept(struct sf_r21_numbers *state, const struct sf_r21_openings *list);
/* Fills count and entries of `out` with these names, in this order. One that stays from the
 * last list keeps its number, and every other gets one that was never sent. -1 for more names
 * than a list holds or a longer one. The encoder checks the rest. */
int sf_r21_numbers_list(const struct sf_r21_numbers *state, const char *const *names,
                        size_t count, struct sf_r21_openings *out);
/* The name of this number in the last list, or NULL. */
const char *sf_r21_numbers_name(const struct sf_r21_numbers *state, uint64_t number);

/* Action, event 37. Kind 5 needs NAMED_OPENINGS, which `limits` shows by
 * max_named_openings. The revision 20 codec checks the other kinds. */
int sf_r21_action_encode(void *dst, size_t capacity, const struct sf_r21_limits *limits,
                         const struct sophia_sf_record *action, size_t *written);
int sf_r21_action_decode(const void *src, size_t bytes, const struct sf_r21_limits *limits,
                         struct sophia_sf_record *out);

/* ActionAck. Only the answer to an opening has an action_id and no target, and
 * it needs NAMED_OPENINGS. The older codec checks the other forms. */
int sf_r21_action_ack_encode(void *dst, size_t capacity, const struct sf_r21_limits *limits,
                             const struct sophia_sf_record *ack, size_t *written);
/* The record alone. A host must also match an opening's ack, as below. */
int sf_r21_action_ack_decode(const void *src, size_t bytes, const struct sf_r21_limits *limits,
                             struct sophia_sf_record *out);
/* 1 if `ack` answers `pending`, an opening that the host sent and has not
 * settled. Otherwise 0: the ack has no effect and is not an error. */
int sf_r21_answers_opening(const struct sophia_sf_action_ack *ack,
                           const struct sophia_sf_action *pending);
#endif
