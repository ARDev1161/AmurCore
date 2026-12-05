# RC API v2: operator parity acceptance

Baseline to compare: AmurCore `dev` at `e0fb7fe` and rc_agent `dev` at
`052bcf8d`. Inventory comes from the existing UI, handlers and wire types.
A visible button or schema field is not evidence that the old robot handled
it. Use both v2 feature builds; no old binary/RPC fallback counts. Reusing
an unchanged typed message over the v2 session does not require renumbering it.

| Operator path | What must be demonstrated in v2 | Evidence or remaining gate |
| --- | --- | --- |
| Connect, Robot Info, reconnect | Connect to one configured robot; capabilities match. Reconnect replaces stale snapshots. | Loopback tests cover descriptor and snapshots. Verify GUI on v2 session. |
| Joystick, manual base, measured velocity | SI values on the configured ROS topic; only advertised axes; release, TTL and disconnect publish zero. | mTLS transport smoke green; isolated Humble DDS suite in rc_agent e3dfdac under CI. Physical joystick and hardware not run. |
| 2D map, live pose, center on robot, zones | OccupancyGrid and coordinate transforms land in the map UI; updates and reconnect do not mix old map/pose/zones. | Authenticated peers cover independent updates and reconnect. The offscreen Qt dialog checks centering and world coordinates; live ROS TF freshness and real robot remain open. |
| Points on map | Add/edit/clear points, undo/redo, send single or multiple goals and confirm correct action and frame. | The offscreen Qt dialog covers right-click, remove, clear, undo/redo, and both route encodings ([Qt CI](https://github.com/ARDev1161/AmurCore/actions/runs/47278742745)). The Humble fixture sends two ordered map-frame waypoints to fake Nav2. Simulator UI remains separate. |
| Navigation actions | Feedback and actual completion/failure/cancel appear; a request or goal acceptance is never displayed as completion. Check initial pose and spin where exposed. | Humble real mTLS + fake Nav2 covers request-matched feedback, success, failure, cancellation, disconnect and deduplication. Offscreen Qt checks stale-result rejection. No physical robot run. |
| Cameras and video receiver | Robot advertises a receiver pipeline and available sources; GUI selects source, starts receiver and discards stale pipeline on disconnect. | Robot-supplied string is covered by new mTLS regression. Actual GStreamer playback, source switch and sender shutdown still need testing. |
| Video parameters | GUI sends requested width, height, fps and bitrate; resize is debounced. Verify actual transmitted stream and applied status after changing the request. | Real synthetic RTP receiver sees 640×480 @ 30 then 320×240 @ 15; target bitrate configured, not measured. mTLS exercises both request and simulated backend response; the production agent also passed an [isolated ROS parameter service test](https://github.com/ARDev1161/rc_agent/actions/runs/47286173551/job/144883266373): delayed/rejected requests retain the last accepted format; accepted retry updates it. Installed GSCam/V4L2 and interactive GUI resize remain untested; adaptation to bad links is out of scope. |
| Battery | Present battery, real zero charge, absent sensor, and reconnect render correctly. | Humble freshness, expiry and recovery plus Qt absent/zero/charging tests pass. Old dev agent had battery subscription commented out; physical capture still open. |
| Remaining old UI operations | Inventory joystick selection, camera calibration UI, light/relay toggles and reboot/halt separately. | Establish an actual pre-v2 robot-side handler before calling any of these a regression. Do not use a real power action in acceptance tests; use a simulator or fake. |
| Raw wheel/hand control | Deliberately replaced by authorized SI commands and capability-based controls, not a legacy compatibility requirement. | Do not restore raw actuator control to get parity. |

Priority: manual base, map/pose/points, then GStreamer and other confirmed
previously working functions. Multi-robot, tasks and fleet work are outside
this pass. Record exact SHAs and expected/observed evidence; leave untested
paths open.
