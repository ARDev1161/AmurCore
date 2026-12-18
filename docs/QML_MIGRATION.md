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
   Qt Quick; discovery is native, saved addresses retain their manager. The occupancy
   map, robot pose and zone layers are native and read-only. The draft preview also supports local reordering, removal, and numeric map-coordinate edits.
   The map's navigation status observes the existing navigation dialog's
   command/result. Other waypoint edits, sending and cancelling commands, and
   joystick profiles/calibration still use Widgets.
3. Keep Widgets as default until offline parity and manual acceptance
   against the peer pass. Do not infer physical testing from Qt offscreen CI.

| Surface | Dashboard migration stage |
|---|---|
| Main dashboard, video, camera source and live robot/base/battery status | Native QML, existing C++ backend |
| Camera receipt | Local decoded frames only; when configured, the preview waits for the first frame and dims the retained image after 1.5 seconds without new frames. This is separate from advertised format, not a network latency metric. |
| Video details | Read-only confirmed format and encoder target from the same source as Widgets, separate from local frame receipt. The encoder target is not a network speed measurement. |
| Battery details and advertised robot capabilities | Native QML; same summary and descriptor formatter as Widgets |
| Discovery list, explicit endpoint invitation and TLS-mode guidance | Native QML; existing endpoint validator and network service, no invites in TLS |
| Occupancy map, robot pose and zone layers | Native QML with pan, zoom and fit; bounded snapshots from the existing map state |
| Draft waypoint list and numbered markers | Native QML, shared local Widgets draft, selection, guarded reorder, removal, and coordinate editing |
| Navigation execution status | Native QML, reads the same matched route/cancel acknowledgements as Widgets |
| Saved robots | QML connection dialog shows up to 100 local name/address records, read-only. Opening the list never selects an endpoint or sends an invitation. Editing remains in Widgets. |
| Joystick status | Local applied device/profile and fresh input only; not a motion/lease indicator. The Joystick button still opens the existing Widgets settings. |
| Saved joystick profiles | Explicit read-only preview of local saved names and device layout. Reads at most 48 candidate files on a worker, no binding, edit, auto-selection, or device access. Use the existing Joystick dialog to apply a profile. |
| Other waypoint edits, task commands and calibration | Existing dialogs opened from QML |
| SDL joystick, deadman, lease, TTL, watchdog and robot safety gates | Existing backend; profile/calibration dialog stays Widgets |
| Old menu/system controls | Existing menu retained; no new direct navigation, video-pipeline or drive APIs |

To build with Qt 5 Declarative and installed Qt Quick Controls 2 / Layouts QML
modules, add `-DAMURCORE_QML_UI=ON` (off by default). Launch from the build
directory with `./AmurCore --qml`. Without the switch, Widgets is unchanged.
Run the offline test target with `-DRC_API_V2_TESTING=ON` and
`ctest -R rc_api_v2_qml_dashboard --output-on-failure`.


The preview reads the latest map, pose and zones under the existing MapStream
mutex; it renders outside the lock, only refreshes while visible, and does not
re-upload pixels on pose-only updates. The preview rejects oversized/invalid
grids and out-of-grid pose markers, supports planar rotated origins, and treats
a legacy all-zero origin quaternion as identity. It shows the latest received
map, not a separate claim of live tracking. Map points cannot send commands
from the preview. Use **Waypoints and tasks** to open the current Widgets
navigation window for existing commands. **Zone layers** expands a panel with
independent Contours, Fill, Names and Passages checkboxes without resetting pan
or zoom. Passages follow the supplied geometry and connect known, distinct
zones by their full 64-bit IDs. Labels are drawn inside a zone only if they fit.
Missing or invalid data does not invent edges; a cleared/invalid grid clears the
overlay. Zone limits: 512 zones, 2,048 points per contour, 128 per passage, and
32,768 total copied points. The overlay paints only the viewport, not the whole
zoomed image, and does not repaint contours on pose-only updates.


**Route draft** lists the existing navigation dialog's local waypoints and
marks in-grid positions using the same projection as the robot pose. The
preview preserves the draft order and highlights the selected row and
marker without changing the camera or sending a command. Coordinates are
in the map frame, in metres. A point outside the grid is listed without
a marker; nonfinite points are omitted and display is limited to the
first 128 draft positions. This is the existing workstation draft, not
robot-reported task state or a validated executable route. With the full
finite draft visible, select a row and choose **Move up** or **Move down**.
This only swaps two positions in the existing local draft and records
the change in Widgets undo/redo.
The successfully moved waypoint remains selected and is scrolled into view,
so repeated moves do not require a new click on the row. Stale clicks do not
move or remove a different point. Removal or an unrelated draft change
clears the selection.
Reordering is locked while the Widgets
editor is open, patrol is armed or a navigation/cancel result is
pending. The C++ editor rejects stale clicks and sends nothing. A
cleared grid clears the preview. **Edit coordinates** opens numeric map-frame
X/Y fields (metres, decimal point). **Apply to draft** checks that the selected
point still belongs to the same local revision, the displayed map is still
current, and the new coordinates are inside it. A changed occupancy raster
or map transform dismisses the editor; a pose-only update does not. This
does not validate the route for navigation. Submitting, patrol and canceling
remain in the Widgets navigation dialog.


**Navigation status** in **Map and navigation** is separate from the local
draft and works without an occupancy grid. It reports only this workstation's
navigation command. A submitted route waits for a reply; a matching robot
reply can report in progress, an optional waypoint, or a terminal result.
The current protocol does not expose a separate accepted state. Opening the
preview does not submit a route, consume an acknowledgement, cancel, or
advance a patrol. A cancel request still waits for the robot: only a
matching canceled result confirms cancellation. If the route finishes
instead, the preview shows completion without confirmed cancellation. A
lost session makes the outstanding result unavailable; “Last command”
labels local history, not another robot's current task. There is no
task-tree or orchestrator status in this slice.

### Add waypoints without opening Widgets

Open the occupancy map and toggle **Route draft → Add point to draft**.
Enter map-frame X/Y in metres, or right-click the painted map to fill
both fields, then click **Apply to draft**. Right-clicking alone does not
edit the route; the existing click-and-drag pan still uses the left
button. This can add the first waypoint or append to the existing
local route; Widgets Undo
reverts the addition. Coordinates must be inside the current map. This
does not check reachability or send a command. Changing the map or draft
cancels a pending addition; the form is unavailable while a task, cancel
or patrol is active, while the Widgets editor is visible, or at 128 points.
Sending, canceling and patrol stay in Widgets.

### Undo and redo local draft edits

The **Route draft** panel shares the same history as the Widgets editor.
It can undo adding the last point or restore the first point to an empty
draft. The adjacent history entry must fit the current map, and the action
is checked again on click. A visible Widgets editor, active task, pending
cancel or patrol locks these actions, just like other local draft edits.
Undo and redo do not submit, cancel, or check reachability of a route.

### Clear the local route draft

Choose **Map and navigation → Route draft → Clear draft…** and confirm the
number of points. **Undo** restores the entire draft as one step. This is
available only while the full draft is visible, within the current grid
and not locked by the Widgets editor, patrol, or an active command or
cancellation. A changed map or draft dismisses the confirmation.
Clearing the draft neither sends a route nor stops the robot.

### Read the metric scale

The occupancy map shows a scale in the lower-right corner when the painted
grid has usable metric dimensions. It scales with the fitted image and zoom
and stays in place while you pan. A valid resolution change updates the
scale independently of the raster. The bar is a distance on the displayed
map, not a navigation distance or a robot footprint.

### Offline parity check

With `AMURCORE_QML_UI=ON` and `RC_API_V2_TESTING=ON`, run
`ctest --test-dir build --output-on-failure -R '^rc_api_v2_qml_dashboard$'`.
It checks that QML Clear and history share the existing Widgets draft:
a stale confirmation does nothing, Widgets Undo restores exact coordinates,
and QML Redo/Undo uses the same entries without any change to serialized
robot controls. This does not check live navigation or joystick input.

### Inspect base telemetry

Use **Base details** on the dashboard to read the full reported base
status, measured velocity and odometry metadata when available. The
dialog updates in place when telemetry goes stale, no odometry is
reported, or a connection ends. Reported base state is not permission to
drive; this dialog does not issue any requests.

### Locate the robot on the map

**Locate robot** pans once to the current plotted pose, preserving an existing zoom
or using 2.8× from Fit. It stops at the map viewport bounds and is disabled
without a valid plotted pose. Later pose messages never move the viewport.
It doesn't send a command, change the draft, or enable a follow mode.

### Select a route point directly on the map

With **Route draft** visible, click a numbered marker to highlight it and
its row and scroll the list to it. If two markers overlap, the one drawn
on top is picked; all visible draft rows are still reachable in the list.
Dragging still pans, right-click still fills the Add point form when it
is open, and a changed draft between press and release cannot select a
different point. Selection changes neither the draft nor robot commands.

### See the order of draft points

The purple lines connect consecutive visible-on-map entries of the local
draft. If a point is missing or outside the map, the line breaks there.
The lines are only a visual ordering aid; they show neither a planned
path nor whether the robot can travel between those points.

### Locate a selected draft point

Select a row and press **Locate point** to center the map once on that
waypoint, bounded by the map viewport. It preserves an existing zoom;
from Fit it uses 2.8×. The button is disabled for off-map or missing
points. This never changes the draft, follows the robot, or sends a goal.

### Inspect local joystick input

The dashboard shows the existing controller's evaluated **local deadman**:
engaged, released, or no current reading. The status clears for stale,
disconnected or replaced input and does not report a robot lease,
motion permission, or whether the robot is moving. It does not issue a request.

The **Input monitor** dialog shows raw and profile-processed axis counts
side by side, plus currently pressed button numbers, using the existing
selected device snapshot. Axes and buttons are numbered from 1 in this
preview. The dialog shows up to 16 axes and 64 buttons while open; stale
or disconnected readings clear rather than freezing. This is not a
velocity display, device selector, calibration editor, deadman or lease
indicator and does not send robot commands. Use the existing **Joystick**
settings for device selection and calibration. For a bench input check,
leave the robot disconnected: opening this dialog does not disable the
existing teleop loop.

Qt Quick map cursor readout shows map-frame X/Y in metres when the mouse
is over the painted raster. This is not robot pose or a draft command;
it is available without an editable route. It uses the same inverse
transform as point picking and does not issue any request.

For a distance reference, open **Zone layers → Metric raster grid**. It is
off by default and clips lines to the visible part of the map. Spacing is
shown in metres and becomes coarser at low zoom; at most 64 lines per
direction are rendered. It follows the occupancy raster's local axes
even when the map is rotated relative to world X/Y. It is not a zone
boundary, path overlay or robot command, and it leaves the Widgets grid
unchanged.

### Compatibility trial on the current dev branch

Widgets remains the default even in a Quick-enabled build, and its existing
mixed-fleet Connect dialog is preserved. The native QML invitation panel still
does not invite in TLS mode. Both builds retain the existing SQLite startup
check and GUI-ready signal; a Widgets-only binary rejects `--qml` explicitly.
When a navigation request receives no matched reply within the existing
five-second deadline, the shared navigation dialog releases the pending
request and both presentations show the same outcome. This is neither a
robot-issued cancellation nor evidence that a route ran.

### QML camera repaint cadence

The Quick preview uploads only the newest decoded frame since the last UI
tick. Polling an unchanged frame no longer reconverts and uploads it, while
the reception warning still updates from monotonic capture time and can keep
the last frame visible. Switching streams resets the pending preview through a
new capture state and retains the existing placeholder path. Widgets drawing,
video input and selection, calibration and computer-vision processing keep
their existing paths. This is not a video bitrate or hardware FPS change.
