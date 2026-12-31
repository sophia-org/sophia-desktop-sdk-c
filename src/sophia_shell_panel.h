#ifndef SOPHIA_PANEL_PULL_H
#define SOPHIA_PANEL_PULL_H
/* Revision 19 retained bar and optional popout. The caller owns the authenticated shell,
 * allocations, open O_RDWR pixel-pull-v1 fid, sole mapped source and journal.
 * Keep all of them live until disconnect. Never copy or reset a live panel. */
#include "sophia_shell_files.h"
#include "sophia_9p_client.h"
#include "sophia_shell_frame_stream.h"
#include "sophia_shell_frames.h"

#define SOPHIA_PANEL_REQUIRED UINT64_C(0x30040781)
#define SOPHIA_PANEL_WELCOME UINT64_C(0x30040783)
enum { SOPHIA_PANEL_BYTES = 4194304, SOPHIA_PANEL_IDS = 4096 };

struct sophia_panel_resource {
    uint64_t id, generation, allocation, version, retiring;
    unsigned target, admitted;
};
struct sophia_panel_loan {
    uint64_t epoch, frame;
    unsigned phase;
};
struct sophia_panel {
    struct sophia_panel_loan loan;
    struct sophia_sf_limits limits;
    struct sophia_9p_client *wire;
    struct sophia_ss_frame_stream *stream;
    struct sophia_9p_handle op;
    uint32_t fid;
    uint8_t *source;
    uint64_t grant, channel, topology;
    struct sophia_sf_allocation_result site[2];
    struct sophia_panel_resource resources[SOPHIA_PANEL_IDS], *active, *shown[2], *next[2];
    struct sophia_panel_resource *predecessor;
    uint64_t retire;
    unsigned writing, filling, reason, dismissed;
};

/* Use this exact offer on the authenticated shell connection. */
struct sophia_sf_negotiate sophia_panel_hello(void);

/* SDK-owned fields. Keep this object at a stable address. Pointers passed
 * to these functions must be valid. During discovery or a pending write,
 * route only replies for the current op handle to sophia_panel_reply.
 * Zero initialize. The allocation results must already have passed the
 * ordinary allocation, output, scale and limits checks. */
int sophia_panel_bind(struct sophia_panel *, struct sophia_9p_client *, uint32_t fid,
                      const struct sophia_sf_negotiate *, const struct sophia_sf_negotiated *,
                      const struct sophia_sf_limits *, const struct sophia_sf_allocation_result *,
                      uint64_t channel, uint64_t topology, void *source, size_t capacity);
int sophia_panel_popout(struct sophia_panel *, const struct sophia_sf_allocation_result *);
int sophia_panel_release_popout(struct sophia_panel *, uint64_t allocation, uint64_t version);
int sophia_panel_reply(struct sophia_panel *, const struct sophia_9p_reply *);
/* Fill exactly one granted extent. Write only until abort or offer.
 * A successful write alone never frees a loan. Wait for the matching
 * status and return as well. A protocol or transport error ends the session. */
uint8_t *sophia_panel_fill(struct sophia_panel *, uint64_t allocation, uint64_t version, size_t bytes);
void sophia_panel_abort(struct sophia_panel *);
int sophia_panel_offer(struct sophia_panel *, uint64_t id, uint64_t generation);
/* Supply the next sequence from the single shell journal. Only ACK valid
 * events. A malformed reply/event or transport loss requires disconnect. */
int sophia_panel_event(struct sophia_panel *, const uint8_t *, size_t, uint64_t sequence);
int sophia_panel_ready(const struct sophia_panel *);

/* Caller owns stream open/close, queueing and Submitted. Commit spends the
 * credit on success. Disconnect if this exact record cannot be submitted. */
int sophia_panel_encode(uint64_t capabilities, const struct sophia_sft_record *, void *, size_t, size_t *);
int sophia_panel_decode(uint64_t capabilities, const void *, size_t, struct sophia_sft_record *);
int sophia_panel_commit(struct sophia_panel *, struct sophia_ss_frame_stream *, const struct sophia_sf_record *,
                        void *, size_t, size_t *);
int sophia_panel_outcome(struct sophia_panel *, struct sophia_ss_frame_stream *, const struct sophia_sf_record *);
int sophia_panel_retiring(struct sophia_panel *, const struct sophia_sf_resource_retire *);
int sophia_panel_returned(struct sophia_panel *, const struct sophia_sf_resource_released *);
#endif
