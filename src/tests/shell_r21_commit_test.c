/* TAKES_KEYS in a FrameCommit of draft shell revision 21, against rows shared
 * with the Rust SDK that neither codec wrote. */
#include "../r21/commit.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { MAX = SOPHIA_SFT_MAX_BYTES, FLAGS = ROWS_AT + 2 * 96 + FLAGS_AT };

struct bytes {
    uint8_t b[MAX];
    size_t n;
};
/* Rows that the later tests start from. */
static struct bytes every_grant, beside, predecessor, full;

static void unhex(const char *s, struct bytes *v)
{
    unsigned x;
    for (v->n = 0; sscanf(s, "%2x", &x) == 1; s += 2) {
        assert(v->n < MAX);
        v->b[v->n++] = (uint8_t)x;
    }
    assert(!*s);
}

/* Only the permissions and the bound that the codec reads. */
static struct sf_r21_limits limits(const char *grants, unsigned most)
{
    struct sf_r21_limits v;
    memset(&v, 0, sizeof(v));
    v.base.base.max_candidate_targets = most;
    v.base.hover_granted = strchr(grants, 'h') != NULL;
    v.base.press_granted = strchr(grants, 'p') != NULL;
    v.base.drag_granted = strchr(grants, 'd') != NULL;
    v.keys_granted = strchr(grants, 'k') != NULL;
    return v;
}

/* Revision 20 agrees on every commit without the flag and refuses every other. */
static int older_agrees(const struct bytes *d, const struct sf_r21_limits *with, int status,
                        const struct sf_r20_target *targets, size_t count)
{
    static struct sf_r20_target out[SF_R20_MAX_TARGETS];
    struct sophia_sft_record r;
    size_t i, n;
    const int old = sf_r20_commit_decode(d->b, d->n, &with->base, &r, out, &n);
    for (i = 0; !status && i < count; i++)
        if (targets[i].flags & SF_R21_TAKES_KEYS)
            return old == -1;
    return old == status;
}

/* The decoder's answer, or 1 when something else is wrong: an output written on
 * a refusal, other bytes when encoded again, or a disagreement as above. */
static int check(const struct bytes *d, const struct sf_r21_limits *with)
{
    static struct sf_r20_target targets[SF_R20_MAX_TARGETS];
    static uint8_t again[MAX];
    struct sophia_sft_record r, before;
    size_t count = 777, n = 777;
    int status;
    memset(&r, 0xa5, sizeof(r));
    before = r;
    memset(targets, 0xa5, sizeof(targets));
    status = sf_r21_commit_decode(d->b, d->n, with, &r, targets, &count);
    if (!older_agrees(d, with, status, targets, count))
        return 1;
    if (status)
        return memcmp(&r, &before, sizeof(r)) || targets[0].flags != 0xa5a5a5a5u || count != 777
                   ? 1
                   : status;
    if (sf_r21_commit_encode(again, d->n - 1, with, &r, targets, count, &n) != -4 || n != 777)
        return 1;
    return sf_r21_commit_encode(again, d->n, with, &r, targets, count, &n) || n != d->n ||
           memcmp(again, d->b, n);
}

static void commit_row(const char *name, const char *grants, unsigned most, int expected,
                       const char *data)
{
    const struct sf_r21_limits with = limits(grants, most);
    static struct bytes d;
    unhex(data, &d);
    if (check(&d, &with) != expected) {
        fprintf(stderr, "commit %s\n", name);
        abort();
    }
    if (!strcmp(name, "key-on-popout-every-grant"))
        every_grant = d;
    if (!strcmp(name, "bar-beside-key"))
        beside = d;
    if (!strcmp(name, "key-with-predecessor"))
        predecessor = d;
    if (!strcmp(name, "128-with-keys"))
        full = d;
}

/* Every flag word on one target, both read and written. */
static unsigned flags_row(const char *surface, const char *grants, const char *map)
{
    const struct sf_r21_limits with = limits(grants, 128), all = limits("hpdk", 128);
    struct bytes d = every_grant;
    struct sf_r20_target t[SF_R20_MAX_TARGETS];
    struct sophia_sft_record r;
    uint8_t b[MAX];
    unsigned flags, allowed_words = 0;
    size_t n;
    assert(strlen(map) == 32);
    assert(!sf_r21_commit_decode(d.b, d.n, &all, &r, t, &n) && n == 1);
    d.b[FLAGS - FLAGS_AT] = !strcmp(surface, "popout");
    t[0].target.surface_index = d.b[FLAGS - FLAGS_AT];
    for (flags = 0; flags < 128; flags++) {
        const char digit[2] = {map[31 - flags / 4], 0};
        const int expected = (strtoul(digit, NULL, 16) >> (flags % 4)) & 1 ? 0 : -1;
        d.b[FLAGS] = (uint8_t)flags;
        t[0].flags = flags;
        if (check(&d, &with) != expected ||
            sf_r21_commit_encode(b, MAX, &with, &r, t, 1, &n) != expected ||
            (!expected && (n != d.n || memcmp(b, d.b, n)))) {
            fprintf(stderr, "flags %s %s %u\n", surface, grants, flags);
            abort();
        }
        allowed_words += !expected;
    }
    return allowed_words;
}

static void table(void)
{
    static char line[2 * MAX + 256], data[2 * MAX + 1];
    char kind[16], name[64], golden[64], grants[8], result[16];
    unsigned most, maps = 0, allowed_words = 0, seen[3] = {0};
    FILE *f = fopen("src/tests/shell_r21_commits.tsv", "r");
    assert(f);
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#')
            continue;
        assert(sscanf(line, "%15s %63s %63s %7s %u %15s %16384s", kind, name, golden, grants, &most,
                      result, data) == 7);
        if (!strcmp(kind, "flags")) {
            maps++;
            allowed_words += flags_row(name, grants, data);
        } else {
            const int i = !strcmp(result, "accept") ? 0 : !strcmp(result, "refuse") ? 1 : 2;
            assert(!strcmp(kind, "commit") && (i < 2 || !strcmp(result, "limits")));
            seen[i]++;
            commit_row(name, grants, most, i == 2 ? SF_R20_OVER_LIMITS : -i, data);
        }
    }
    fclose(f);
    assert(seen[0] == 15 && seen[1] == 60 && seen[2] == 2);
    assert(maps == 32 && allowed_words == 414);
}

static void by_hand(void)
{
    const struct sf_r21_limits with = limits("hpdk", 128), few = limits("hpdk", 1);
    static struct sf_r20_target t[SF_R20_MAX_TARGETS + 1];
    struct sophia_sft_record r, changed;
    static uint8_t b[MAX];
    size_t n, m = 77, i;
    /* Values named by hand, so that two mistakes cannot cancel out. */
    assert(!sf_r21_commit_decode(beside.b, beside.n, &with, &r, t, &n) && n == 2);
    assert(t[0].target.target_id == 1 && t[0].flags == 3);
    assert(t[1].target.target_id == 2 && t[1].flags == (3 | SF_R21_TAKES_KEYS));
    assert(!r.value.commit.has_retire && !r.value.commit.candidate.target_count);
    assert(!sf_r21_commit_decode(full.b, full.n, &with, &r, t, &n) && n == 128);
    for (i = 0; i < n; i++)
        assert(t[i].flags == (i % 2 ? SF_R21_TAKES_KEYS : 0));
    assert(r.value.commit.has_retire && r.value.commit.retire.resource_id == 5);

    /* No targets and no array. The shared rows pass an array. */
    assert(!sf_r21_commit_encode(b, MAX, &with, &r, NULL, 0, &n));
    assert(!sf_r21_commit_decode(b, n, &with, &changed, t, &i) && !i);
    assert(!memcmp(&changed.value.commit.candidate, &r.value.commit.candidate,
                   sizeof(r.value.commit.candidate)));
    assert(!sf_r21_commit_decode(full.b, full.n, &with, &r, t, &n) && n == 128);

    t[128] = t[127];
    assert(sf_r21_commit_encode(b, MAX, &with, &r, t, 129, &m) == -1);
    assert(sf_r21_commit_encode(b, MAX, &few, &r, t, 2, &m) == SF_R20_OVER_LIMITS);
    for (i = 7; i < 32; i++) {
        t[0] = t[1];
        t[0].flags = SF_R21_TAKES_KEYS | UINT32_C(1) << i;
        assert(sf_r21_commit_encode(b, MAX, &with, &r, t, 1, &m) == -1);
    }
    t[0] = t[1];
    t[0].target.surface_index = 2;
    assert(sf_r21_commit_encode(b, MAX, &with, &r, t, 1, &m) == -1);
    changed = r;
    changed.value.commit.candidate.surfaces[1].role = 4;
    assert(sf_r21_commit_encode(b, MAX, &with, &changed, t + 1, 1, &m) == -1);
    changed = r;
    changed.header.kind = SOPHIA_SFT_OPEN;
    assert(sf_r21_commit_encode(b, MAX, &with, &changed, t + 1, 1, &m) == -1);

    assert(sf_r21_commit_encode(NULL, MAX, &with, &r, t, 1, &m) == -4);
    assert(sf_r21_commit_encode(b, MAX, NULL, &r, t, 1, &m) == -4);
    assert(sf_r21_commit_encode(b, MAX, &with, NULL, t, 1, &m) == -4);
    assert(sf_r21_commit_encode(b, MAX, &with, &r, NULL, 1, &m) == -4);
    assert(sf_r21_commit_encode(b, MAX, &with, &r, t, 1, NULL) == -4);
    assert(sf_r21_commit_decode(NULL, full.n, &with, &r, t, &m) == -4);
    assert(sf_r21_commit_decode(full.b, full.n, NULL, &r, t, &m) == -4);
    assert(sf_r21_commit_decode(full.b, full.n, &with, NULL, t, &m) == -4);
    assert(sf_r21_commit_decode(full.b, full.n, &with, &r, NULL, &m) == -4);
    assert(sf_r21_commit_decode(full.b, full.n, &with, &r, t, NULL) == -4);
    assert(m == 77);
}

static void shorter(const struct bytes *good)
{
    const struct sf_r21_limits with = limits("hpdk", 128);
    static struct sf_r20_target t[SF_R20_MAX_TARGETS];
    struct sophia_sft_record r;
    size_t n, m = 77;
    int declare;
    for (n = 0; n < good->n; n++) {
        /* Exactly n bytes, so that a sanitizer sees a read past them. */
        uint8_t *b = malloc(n ? n : 1);
        assert(b);
        memcpy(b, good->b, n);
        for (declare = 0; declare < 2; declare++) {
            if (declare && n >= 4)
                sf_put(b, n, 4);
            assert(sf_r21_commit_decode(b, n, &with, &r, t, &m) == -1 && m == 77);
        }
        free(b);
    }
}

int main(void)
{
    table();
    by_hand();
    shorter(&every_grant);
    shorter(&predecessor);
    shorter(&full);
    puts("shell revision 21 commit: 77 commits, 32 flag maps, refusals, sizes: ok");
    return 0;
}
