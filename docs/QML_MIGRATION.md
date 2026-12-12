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
   Qt Quick; discovery is native, saved addresses retain their manager; navigation map, layers,
   task and waypoint workflows next; joystick profiles/calibration last.
3. Keep Widgets as default until offline parity and manual acceptance
   against the peer pass. Do not infer physical testing from Qt offscreen CI.

| Surface | Dashboard migration stage |
|---|---|
| Main dashboard, video, camera source and live robot/base/battery status | Native QML, existing C++ backend |
| Battery details and advertised robot capabilities | Native QML; same summary and descriptor formatter as Widgets |
| Discovery list, explicit endpoint invitation and TLS-mode guidance | Native QML; existing endpoint validator and network service, no invites in TLS |
| Saved robot database, calibration, map/waypoints/tasks | Existing dialogs opened from QML |
| SDL joystick, deadman, lease, TTL, watchdog and robot safety gates | Existing backend; profile/calibration dialog stays Widgets |
| Old menu/system controls | Existing menu retained; no new direct navigation, video-pipeline or drive APIs |

To build with Qt 5 Declarative and installed Qt Quick Controls 2 / Layouts QML
modules, add `-DAMURCORE_QML_UI=ON` (off by default). Launch from the build
directory with `./AmurCore --qml`. Without the switch, Widgets is unchanged.
Run the offline test target with `-DRC_API_V2_TESTING=ON` and
`ctest -R rc_api_v2_qml_dashboard --output-on-failure`.
