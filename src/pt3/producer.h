/* Private PT3 fixture profile. Never installed or selected by a public client. */
#ifndef PT3_PRODUCER_H
#define PT3_PRODUCER_H
#include "../sophia_shell_files.h"

enum { PT3_WIDTH = 1920, PT3_HEIGHT = 24, PT3_BYTES = PT3_WIDTH * PT3_HEIGHT * 4 };
enum pt3_phase { DISCOVERY, AVAILABLE, REQUEST, SENDING, STATUS, RELEASE, RETIRE, FAILED };
struct pt3 {
    uint64_t epoch, frame, returned;
    enum pt3_phase phase;
};

int pt3_discover(struct pt3 *, const uint8_t *, size_t);
int pt3_offer(struct pt3 *, uint8_t out[128]);
int pt3_control(struct pt3 *, const uint8_t *, size_t, uint64_t sequence);
int pt3_sent(struct pt3 *, size_t);
int pt3_status(struct pt3 *, const struct sophia_sf_resource_status *);
int pt3_retired(struct pt3 *);
int pt3_return(struct pt3 *, const struct sophia_sf_resource_released *);
void pt3_cancel(struct pt3 *);
#endif
