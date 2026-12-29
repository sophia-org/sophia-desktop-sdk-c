# Private PT3 conformance fixture

Linux only. Run `make check-pt3` for local controls. `make pt3-peer` builds
`build/pt3-peer` for the isolated Session harness. Neither target is in the
default build or install. No installed header, feature fallback or public
revision is added. No public SDK parity or production admission is claimed.

The caller supplies one line on stdin with the positive grant epoch, absolute
role socket path and positive frame count separated by single spaces. Both
grant epochs and the channel equal that epoch. The peer opens only the role
and its sibling t533.sock and compares their same-user, visible process
credentials. The harness owns the private directory and launch identity.
This check alone cannot authorize a desktop connection.

The peer negotiates exactly revision 16. Ordinary records reuse the shared
revision 8 layouts. The private offer and events follow the
[pinned Session test profile](../../spec/private-panel-pt3.kdl). The sole output and allocation are 1/1,
scale one, full damage, 1920 by 24 pixels. Drawing follows the runtime
ring_workload/pixels.rs vector. No descriptors or shared mappings move.

Wait for ready, send go, wait for settled, release the final reader, wait
for returned and send exit. Each marker is one newline-terminated line.
Settled covers every retire submission receipt. Returned covers every
matching resource return and its ACK. No more than one producer loan is
outstanding. The source is reused only after successful status and PT3R.
Cancellation, rejection, malformed input, loss or timeout ends this run
without replay. Poll waits are bounded at five seconds, the entire process
at thirty seconds. The peer has no reconnect or recovery path.
