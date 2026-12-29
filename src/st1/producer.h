/* Opt-in ST1 conformance profile. Never installed or selected by a public client. */
#ifndef ST1_PRODUCER_H
#define ST1_PRODUCER_H
#include "../sophia_shell_files.h"

enum { ST1_WIDTH = 1920, ST1_HEIGHT = 24, ST1_BYTES = ST1_WIDTH * ST1_HEIGHT * 4 };
enum st1_phase { NEGOTIATING, DISCOVERY, AVAILABLE, REQUEST, SENDING, STATUS, RELEASE, RETIRE, FAILED };
struct st1 {
    uint64_t epoch, frame, returned;
    enum st1_phase phase;
};

extern const struct sophia_sf_negotiate st1_hello;
int st1_welcome(struct st1 *, const struct sophia_sf_negotiated *);
int st1_discover(struct st1 *, const uint8_t *, size_t);
int st1_offer(struct st1 *, uint8_t out[128]);
int st1_control(struct st1 *, const uint8_t *, size_t, uint64_t sequence);
int st1_sent(struct st1 *, size_t);
int st1_status(struct st1 *, const struct sophia_sf_resource_status *);
int st1_retired(struct st1 *);
int st1_return(struct st1 *, const struct sophia_sf_resource_released *);
void st1_cancel(struct st1 *);
#endif
