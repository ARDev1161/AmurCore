# AmurCore Qt Quick migration

Approach: preserve one composed application and the existing RC v2 C++
transport, timers, SDL and motion authorization. The opt-in Qt Quick
dashboard replaces the camera surface and main controls; the Widgets build
and normal startup remain unchanged. The dashboard can only request named
local workflow actions; it has no API to publish motion, override video
pipelines, change security settings, or bypass the existing joystick
safety checks.

1. Build an opt-in shell with dynamic video frame ownership, telemetry,
   user-only camera selection, and reliable routes to the current workflows.
2. Replace dialogs feature-by-feature, migrating presentation separately
   from C++ controls: battery details and robot information now use native
   Qt Quick; discovery is native, saved addresses retain their manager; the occupancy map and
   robot pose have a native, read-only preview. Zone layers, waypoint/task workflows
   and joystick profiles/calibration are still in Widgets.
3. Keep Widgets as default until offline parity and manual acceptance
   against the peer pass. Do not infer physical testing from Qt offscreen CI.

| Surface | Dashboard migration stage |
|---|---|
| Main dashboard, video, camera source and live robot/base/battery status | Native QML, existing C++ backend |
| Battery details and advertised robot capabilities | Native QML; same summary and descriptor formatter as Widgets |
| Discovery list, explicit endpoint invitation and TLS-mode guidance | Native QML; existing endpoint validator and network service, no invites in TLS |
| Occupancy map and robot pose | Native QML display with pan, zoom and fit; bounded snapshots from the existing MapStream |
| Saved robot database, map zone layers, waypoints, tasks and calibration | Existing dialogs opened from QML |
| SDL joystick, deadman, lease, TTL, watchdog and robot safety gates | Existing backend; profile/calibration dialog stays Widgets |
| Old menu/system controls | Existing menu retained; no new direct navigation, video-pipeline or drive APIs |

To build with Qt 5 Declarative and installed Qt Quick Controls 2 / Layouts QML
modules, add `-DAMURCORE_QML_UI=ON` (off by default). Launch from the build
directory with `./AmurCore --qml`. Without the switch, Widgets is unchanged.
Run the offline test target with `-DRC_API_V2_TESTING=ON` and
`ctest -R rc_api_v2_qml_dashboard --output-on-failure`.


The preview reads the map and pose together while holding the existing MapStream
mutex; it renders outside the lock, only refreshes while visible, and does not
re-upload pixels on pose-only updates. The preview rejects oversized/invalid
grids and out-of-grid pose markers, supports planar rotated origins, and treats
a legacy all-zero origin quaternion as identity. It shows the latest received
map, not a separate claim of live tracking. Map points cannot send commands
from the preview. Use **Waypoints and tasks** to open the current Widgets
navigation window for existing commands and independent zone layer switches.
