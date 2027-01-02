/* FrameCommit of draft shell revision 21: TAKES_KEYS. */
#include "commit.h"
#include "../shell_files/internal.h"

enum {
    ROW = SF_R20_TARGET_BYTES,
    /* The scene's counts, then its rows: surfaces with a placement each, then
     * targets. */
    SURFACES_AT = SOPHIA_SF_HEADER_BYTES + 16 + 64,
    TARGETS_AT = SURFACES_AT + 4,
    ROWS_AT = SOPHIA_SF_HEADER_BYTES + 16 + 72,
    /* The low byte of a target's flags. */
    FLAGS_AT = 44,
    POPOUT = 2
};

static int allowed(const struct sf_r21_limits *limits, const struct sophia_sft_record *r,
                   const struct sf_r20_target *t)
{
    const struct sophia_sf_candidate *scene = &r->value.commit.candidate;
    return !(t->flags & SF_R21_TAKES_KEYS) ||
           (limits->keys_granted && !(t->flags & (SF_R20_DRAG_X | SF_R20_DRAG_Y)) &&
            t->target.surface_index < scene->surface_count &&
            scene->surfaces[t->target.surface_index].role == POPOUT);
}

int sf_r21_commit_encode(void *dst, size_t capacity, const struct sf_r21_limits *limits,
                         const struct sophia_sft_record *commit,
                         const struct sf_r20_target *targets, size_t count, size_t *written)
{
    struct sf_r20_target old[SF_R20_MAX_TARGETS];
    size_t i, at;
    int status;
    if (!dst || !limits || !commit || (count && !targets) || !written)
        return -4;
    if (count > SF_R20_MAX_TARGETS || commit->header.kind != SOPHIA_SFT_COMMIT)
        return -1;
    if (count > limits->base.base.max_candidate_targets)
        return SF_R20_OVER_LIMITS;
    for (i = 0; i < count; i++) {
        if (!allowed(limits, commit, &targets[i]))
            return -1;
        old[i] = targets[i];
        old[i].flags &= ~SF_R21_TAKES_KEYS;
    }
    status = sf_r20_commit_encode(dst, capacity, &limits->base, commit, count ? old : NULL, count,
                                  written);
    if (status)
        return status;
    at = ROWS_AT + commit->value.commit.candidate.surface_count * 96u + FLAGS_AT;
    for (i = 0; i < count; i++)
        ((uint8_t *)dst)[at + i * ROW] |= (uint8_t)(targets[i].flags & SF_R21_TAKES_KEYS);
    return 0;
}

int sf_r21_commit_decode(const void *src, size_t bytes, const struct sf_r21_limits *limits,
                         struct sophia_sft_record *commit, struct sf_r20_target *targets,
                         size_t *count)
{
    uint8_t old[SOPHIA_SFT_MAX_BYTES];
    struct sf_r20_target rows[SF_R20_MAX_TARGETS];
    struct sophia_sft_record r;
    size_t i, n, at;
    int status;
    if (!src || !limits || !commit || !targets || !count)
        return -4;
    if (bytes < ROWS_AT || bytes > sizeof(old))
        return -1;
    memcpy(old, src, bytes);
    n = (size_t)sf_get(old + TARGETS_AT, 2);
    at = ROWS_AT + (size_t)sf_get(old + SURFACES_AT, 2) * 96 + FLAGS_AT;
    if (n > SF_R20_MAX_TARGETS || (n && at + (n - 1) * ROW >= bytes))
        return -1;
    for (i = 0; i < n; i++)
        old[at + i * ROW] &= (uint8_t)~SF_R21_TAKES_KEYS;
    status = sf_r20_commit_decode(old, bytes, &limits->base, &r, rows, &n);
    if (status)
        return status;
    for (i = 0; i < n; i++) {
        rows[i].flags |= ((const uint8_t *)src)[at + i * ROW] & SF_R21_TAKES_KEYS;
        if (!allowed(limits, &r, &rows[i]))
            return -1;
    }
    *commit = r;
    if (n)
        memcpy(targets, rows, n * sizeof(*rows));
    *count = n;
    return 0;
}
