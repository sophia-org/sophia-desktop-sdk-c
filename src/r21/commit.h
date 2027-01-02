#ifndef SOPHIA_R21_COMMIT_H
#define SOPHIA_R21_COMMIT_H
/* FrameCommit of draft shell revision 21: the TAKES_KEYS flag of a target. The
 * revision 20 codec checks everything else, and still refuses an overlay.
 * Private like selection.h: the client of revision 22 uses it. */
#include "../sophia_shell_panel.h"
#include "selection.h"

/* A click on this target of a popout starts a key lease. It needs keys_granted
 * in Limits and no drag flag, and does not depend on TARGET_POINTER. After a
 * revocation it is still valid, because Limits do not change, and has no
 * effect. */
#define SF_R21_TAKES_KEYS 64u

/* As sf_r20_commit_encode and sf_r20_commit_decode, also with that flag. */
int sf_r21_commit_encode(void *dst, size_t capacity, const struct sf_r21_limits *limits,
                         const struct sophia_sft_record *commit,
                         const struct sf_r20_target *targets, size_t count, size_t *written);
/* `targets` has room for SF_R20_MAX_TARGETS and is written only on success. */
int sf_r21_commit_decode(const void *src, size_t bytes, const struct sf_r21_limits *limits,
                         struct sophia_sft_record *commit, struct sf_r20_target *targets,
                         size_t *count);
#endif
