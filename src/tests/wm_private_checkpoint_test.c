#include "wm_session_peer.h"
#include "../wm_session/fixture_checkpoint.h"

static void save(unsigned fault) {
  struct wm_rig *r = wr_new();
  unsigned step;
  uint8_t payload[16385];
  uint64_t transaction = UINT64_C(0x0102030405060708);
  int status = 0;
  memset(payload, 0xa5, sizeof(payload));
  r->peer.save_fault = fault;
  wr_ready(r);
  assert(sophia_ws_fixture_save(r->session, transaction, payload, 1048577,
                                r->now + 500) == SOPHIA_9P_ARGUMENT);
  assert(!sophia_ws_fixture_save(r->session, transaction, payload, sizeof(payload),
                                  r->now + (fault == 3 ? 1 : 500)));
  assert(sophia_ws_fixture_save(r->session, transaction, payload, 1,
                                r->now + 500) == SOPHIA_9P_BUSY);
  /* Continue to consume WM events while this write owns a different tag. */
  wp_outcome(&r->peer, 77);
  for (step = 0; step < 150 && !status; ++step)
    status = wr_step(r);
  assert(!sophia_ws_fixture_pending(r->session));
  if (fault) {
    assert(status < 0 && !r->peer.save_clunks);
    if (fault == 1)
      assert(sophia_ws_remote_error(r->session) == 13);
    if (fault == 3)
      assert(!r->peer.saved_bytes);
  } else {
    assert(!status && r->peer.save_clunks == 1);
    assert(r->peer.saved_bytes == sizeof(payload) + 12);
    assert(wp_get(r->peer.saved, 8) == transaction);
    assert(wp_get(r->peer.saved + 8, 4) == sizeof(payload));
    assert(!memcmp(r->peer.saved + 12, payload, sizeof(payload)));
    assert(!sophia_ws_consume(r->session));
    for (step = 0; step < 10; ++step)
      assert(!wr_step(r));
    assert(r->peer.acked == 3);
  }
  wr_drop(r);
}

int main(void) {
  unsigned fault;
  wm_attached_mode = 1;
  for (fault = 0; fault < 4; ++fault)
    save(fault);
  puts("private checkpoint dispatch passed");
  return 0;
}
