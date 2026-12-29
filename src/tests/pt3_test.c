#include "pt3/producer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Literal little-endian vectors independent of the encoder. */
static const uint8_t discovery[88] = {
    'P','T','3','D',88, [8]=41, [16]=41, [24]=41, [32]=1, [40]=1,
    [48]=1, [56]=1, [64]=1, [72]=0x80,7, [80]=24
};
static const uint8_t offer[128] = {
    'P','T','3','O',128, [8]=41, [16]=41, [24]=41, [32]=1, [40]=1, [48]=1,
    [56]=1, [64]=1, [72]=1, [80]=1, [88]=1, [96]=0x80,7, [100]=24,
    [104]=0,30, [108]=1, [120]=0x80,7, [124]=24
};
static const uint8_t request[96] = {
    'P','T','3','Q',96, [8]=41, [16]=41, [24]=41, [32]=9, [40]=1, [48]=1,
    [56]=1, [72]=0x80,7, [76]=24, [80]=0,0xd0,2
};
static const uint8_t release[96] = {
    'P','T','3','R',96, [8]=41, [16]=41, [24]=41, [32]=11, [40]=1, [48]=1, [56]=1
};
static const struct sophia_sf_resource_status accepted = {1,41,41,1,1,2,0,0,184320};
static const struct sophia_sf_resource_released returned = {1000003,41,41,1,1,0};

/* Check the independent C literals against the pinned Session examples. */
static void vector(FILE *file, const uint8_t *bytes, size_t len)
{
    static const char digits[] = "0123456789abcdef";
    size_t i;
    for (i = 0; i < 4; ++i)
        assert(fgetc(file) == bytes[i]);
    assert(fgetc(file) == '\t');
    for (i = 0; i < len; ++i) {
        assert(fgetc(file) == digits[bytes[i] >> 4]);
        assert(fgetc(file) == digits[bytes[i] & 15]);
    }
    assert(fgetc(file) == '\n');
}

static void terminal(struct pt3 p)
{
    uint8_t buf[128];
    assert(p.phase == FAILED);
    assert(pt3_offer(&p, buf) && pt3_control(&p, release, sizeof release, 11));
    assert(pt3_retired(&p) && pt3_return(&p, &returned));
    assert(p.phase == FAILED);
}

int main(void)
{
    uint8_t buf[128];
    struct pt3 p = {.epoch = 41}, bad;
    struct sophia_sf_resource_status status;
    struct sophia_sf_resource_released r;
    size_t i;

    FILE *file = fopen("spec/golden/private-panel-pt3.tsv", "rb");
    assert(file);
    vector(file, discovery, sizeof discovery);
    vector(file, offer, sizeof offer);
    vector(file, request, sizeof request);
    vector(file, release, sizeof release);
    assert(fgetc(file) == EOF && !ferror(file));
    assert(!fclose(file));
    for (i = 0; i < sizeof discovery; i++) {
        bad = p;
        memcpy(buf, discovery, sizeof discovery);
        buf[i] ^= 1;
        assert(pt3_discover(&bad, buf, sizeof discovery));
        terminal(bad);
    }
    assert(!pt3_discover(&p, discovery, sizeof discovery));
    assert(!pt3_offer(&p, buf) && !memcmp(buf, offer, sizeof offer));
    for (i = 0; i < sizeof request; i++) {
        bad = p;
        memcpy(buf, request, sizeof request);
        buf[i] ^= 1;
        assert(pt3_control(&bad, buf, sizeof request, 9));
        terminal(bad);
    }
    bad = p;
    memcpy(buf, request, sizeof request);
    memset(buf + 64, 0xff, 4); /* x + width would wrap. */
    assert(pt3_control(&bad, buf, sizeof request, 9));
    terminal(bad);
    bad = p;
    assert(pt3_control(&bad, request, sizeof request - 1, 9));
    terminal(bad);
    bad = p;
    status = accepted;
    status.status = 4;
    status.reason = 11;
    status.admitted_bytes = 0;
    assert(pt3_status(&bad, &status)); /* cancelled before request */
    terminal(bad);

    assert(!pt3_control(&p, request, sizeof request, 9));
    bad = p;
    pt3_cancel(&bad);
    assert(pt3_sent(&bad, PT3_BYTES));
    terminal(bad);
    bad = p;
    assert(pt3_sent(&bad, PT3_BYTES - 1));
    terminal(bad);
    assert(!pt3_sent(&p, PT3_BYTES));
    bad = p;
    assert(pt3_control(&bad, release, sizeof release, 11)); /* release before status */
    terminal(bad);
    bad = p;
    status.status = 3; /* issued transfer failed, no retirement */
    status.reason = 5; /* incomplete */
    assert(pt3_status(&bad, &status));
    terminal(bad);
    bad = p;
    status = accepted;
    status.grant_content_epoch++;
    assert(pt3_status(&bad, &status));
    terminal(bad);

    assert(!pt3_status(&p, &accepted));
    for (i = 0; i < sizeof release; i++) {
        bad = p;
        memcpy(buf, release, sizeof release);
        buf[i] ^= 1;
        assert(pt3_control(&bad, buf, sizeof release, 11));
        terminal(bad);
    }
    assert(!pt3_control(&p, release, sizeof release, 11));
    bad = p;
    assert(pt3_return(&bad, &returned)); /* producer release is not retirement */
    terminal(bad);
    assert(!pt3_retired(&p));
    assert(!pt3_offer(&p, buf) && buf[32] == 2 && buf[40] == 2);
    bad = p;
    r = returned;
    r.transaction++;
    assert(pt3_return(&bad, &r));
    terminal(bad);
    assert(!pt3_return(&p, &returned) && p.returned == 1 && p.phase == REQUEST);
    assert(pt3_return(&p, &returned)); /* duplicate */
    terminal(p);
    return 0;
}
