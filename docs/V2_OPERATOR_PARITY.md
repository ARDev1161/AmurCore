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
| 2D map, live pose, center on robot, zones | OccupancyGrid and coordinate transforms land in the map UI; updates and reconnect do not mix old map/pose/zones. | Authenticated real-peer checks cover independent updates, clearing at disconnect, rejecting an old stream and republishing after reconnect. Qt rendering, click coordinates and real ROS TF freshness remain to verify. |
| Points on map | Add/edit/clear points, undo/redo, send single or multiple goals and confirm correct action and frame. | Existing GUI and adapters are not an end-to-end acceptance. Check Follow Waypoints and Go Through Poses against known synthetic Nav2 action servers. |
| Navigation actions | Feedback and actual completion/failure/cancel appear; a request or goal acceptance is never displayed as completion. Check initial pose and spin where exposed. | Handler/lifecycle tests exist; need v2 GUI-to-ROS verification. |
| Cameras and video receiver | Robot advertises a receiver pipeline and available sources; GUI selects source, starts receiver and discards stale pipeline on disconnect. | Robot-supplied string is covered by new mTLS regression. Actual GStreamer playback, source switch and sender shutdown still need testing. |
| Video parameters | GUI sends requested width, height, fps and bitrate; resize is debounced. Verify actual transmitted stream and applied status after changing the request. | Existing request plumbing, not proof of applied formats. ROS relay can reuse an unchanged pipeline and status can be optimistic. Test ROS and V4L2 separately; automatic adaptation to bad links is not yet verified. |
| Battery | Present battery, real zero charge, absent sensor, and reconnect render correctly. | Existing wire and GUI tests; capture on actual configured robot when available. |
| Remaining old UI operations | Inventory joystick selection, camera calibration UI, light/relay toggles and reboot/halt separately. | Establish an actual pre-v2 robot-side handler before calling any of these a regression. Do not use a real power action in acceptance tests; use a simulator or fake. |
| Raw wheel/hand control | Deliberately replaced by authorized SI commands and capability-based controls, not a legacy compatibility requirement. | Do not restore raw actuator control to get parity. |

Priority: manual base, map/pose/points, then GStreamer and other confirmed
previously working functions. Multi-robot, tasks and fleet work are outside
this pass. Record exact SHAs and expected/observed evidence; leave untested
paths open.
