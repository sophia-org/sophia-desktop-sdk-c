#ifndef SOPHIA_R22_INPUT_H
#define SOPHIA_R22_INPUT_H
/* Draft shell revision 22: Action, the pointer records of TARGET_POINTER and their two acks.
 * Pure state over that of revision 20, which is one for the connection: event ids, hover, a
 * press and the three pointer sequences run across all outputs. Private like selection.h. */
#include "../shell_files/r20.h"
#include "streams.h"

/* SDK-owned fields. */
struct sf_r22_input {
    struct sf_r20_limits limits;
    struct sf_r20_pointer_state state;
    struct sf_r20_pointer pointer; /* the last pointer record */
};

/* Takes the decoded Limits. Their pointer grants are 0 if TARGET_POINTER was not selected. */
void sf_r22_input_init(struct sf_r22_input *, const struct sf_r22_limits *);
/* Is this the kind of an Action or a pointer record? */
int sf_r22_input_kind(uint16_t kind);
/* One of those, envelope included, in journal order. Returns 0, or -1 if Session may not send
 * it: then the connection must end. Besides the rules of revision 20, a place may not name an
 * allocation that was never granted, a held one with another output or a later generation, or
 * a candidate that was never sent. Input for an allocation that has ended can cross, and is
 * answered like any other. Hover leaves one output before it enters another. */
int sf_r22_input_event(struct sf_r22_input *, const struct sf_r22_client *,
                       const struct sf_r22_streams *, const void *src, size_t bytes);

/* Each writes one record with submission 0 and a transaction of the connection's series. They
 * wait for no file, event or read. Returns 0, -1 if there is nothing to answer, or -4 for a
 * bad argument.
 *
 * Disposition 1 is consumed and 2 stale. An Action is held until it is answered or cancelled. */
int sf_r22_input_answer(struct sf_r22_input *, struct sf_r22_streams *, uint64_t event_id,
                        uint16_t disposition, void *out, size_t room, size_t *written);
/* Every pointer record of one kind so far. Call until -1. */
int sf_r22_input_ack(struct sf_r22_input *, struct sf_r22_streams *, void *out, size_t room,
                     size_t *written);
#endif
