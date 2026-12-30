#ifndef SOPHIA_WM_FIXTURE_CHECKPOINT_H
#define SOPHIA_WM_FIXTURE_CHECKPOINT_H
/* Uninstalled test extension for an explicitly paired private export. */
#include "../sophia_wm_session.h"
#ifdef SOPHIA_PRIVATE_WM_CHECKPOINT
/* Borrow the immutable payload until pending returns zero, the session
 * terminates or the caller closes it. Only the normal dispatch loop reads
 * replies. Failure ends the session and never retries an uncertain write. */
int sophia_ws_fixture_save(struct sophia_ws *, uint64_t transaction,
                           const void *payload, size_t bytes, uint64_t deadline);
int sophia_ws_fixture_pending(const struct sophia_ws *);
#endif
#endif
