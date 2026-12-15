## 2.0.2 (2026-12-15)

### Fix

- **appimage**: bundle compatible X11 Compose locale data
- **appimage**: isolate GDAL driver discovery from host plugins

## 2.0.1 (2026-12-14)

### Fix

- **appimage**: avoid contaminating host shell with bundled readline
- **ci**: install host USB and graphics runtime dependencies and preserve loader diagnostics
- **cmake**: keep dependency scan compatible with script mode policies
- **appimage**: bundle Qt private ABI dependencies and test clean distros

## 2.0.0 (2026-12-14)

### Feat

- **network**: plaintext robots can be controlled (shown INSECURE); navigation failure reasons
- **network**: Connect button invites a robot by IP
- **joystick**: per-profile deadman and 6-DoF axis mapping
- **base**: connect fresh joystick input to leased SI velocity
- **base**: show measured six-axis velocity and authenticated robot status
- **network**: configure mutual TLS and bind robot stream identity
- **base**: mirror stream lease negotiation and gate operator replies
- **api**: define universal base profile and feedback contract
- **protocol**: define fail-closed v2 velocity lease envelope
- **ui**: show optional ROS battery percentage and charging in status bar
- **ui**: reserve optional battery status label in operator workstation
- **ui**: inspect received robot info under stream mutex
- **ui**: display advertised robot capabilities
- **ui**: expose robot descriptor in robot info dialog
- **protocol**: attach optional robot info to legacy telemetry stream
- **protocol**: add minimal additive rc api v2 message contract
- Add video source controls and status updates
- **video**: added auto connection to robot gstreamer stream
- added sending zones for drawing
- **nav**: add patrol loop for navigation goals
- add navigation goals history

### Fix

- races, server lifetime, status and calibration bugs from two review passes
- **server**: no spurious rejection of concurrent plaintext streams
- **ui**: validate telemetry transitions and contain zone labels
- **telemetry**: use shared server handle and document validation
- **build**: resolve OpenCV headers via the discovered include path
- **ui**: verify map waypoint behavior and display accepted video format
- **nav**: correlate authenticated v2 waypoint status
- **map**: discard stale snapshots on authenticated reconnect
- **video**: clear stale v2 stream state on authenticated disconnect
- **map**: reject nonpositive occupancy grid resolution
- **map**: reject non-finite occupancy grid resolution
- **test**: supply complete OccupancyGrid in real-peer smoke
- **map**: preserve explicit empty-grid reset while rejecting partial payloads
- **map**: reject incomplete OccupancyGrid payloads before publication
- **stream**: preserve zones on absent zone payload
- **map**: ignore empty pose stream updates
- **map**: ignore incomplete streamed OccupancyGrid snapshots
- **stream**: propagate zone revision with zone snapshot
- **stream**: propagate zone revision with zone snapshot
- **stream**: propagate zone revision with zone snapshot
- **map**: isolate map revision stream from pose and zone state
- **map**: reject stale map stream graceful EOF after robot replacement
- **map**: reject stale map pose and zone streams after rebinding
- **map**: track map state generation on robot rebinding
- **grpc**: track operator transport state generation
- **grpc**: reject stale operator control streams after state rebind
- **joystick**: clear cached motion on device disconnect
- **control**: block raw actuator commands on v2 generic exchange
- **joystick**: guard light button access for incomplete input states
- **joystick**: guard configured button indices against short device states
- **joystick**: restore base control method declaration
- **joystick**: restore generic linear and angular velocity updates
- **network**: suppress stale UI updates after failed streaming I/O
- **network**: propagate failed map pose and zone stream writes
- **test**: assert v2-only fail-closed streamed velocity
- **grpc**: report failed control stream writes
- **test**: assert fail-closed zero velocity on legacy and disconnected transport
- **test**: assert fail-closed zero velocity on legacy and disconnected transport
- **network**: enforce v2-only zero velocity on generic operator RPC
- **network**: propagate map and pose stream cancellation
- **ci**: assert fail-closed controls invalidation on disconnect
- **joystick**: stop sending unleased legacy velocity in generic controls
- **network**: report cancelled sensor stream instead of successful completion
- **network**: reject cancelled and unbound operator RPC state
- **robot-info**: reject whitespace-only robot identifiers
- **ui**: reject unsupported RobotInfo protocol major
- **network**: preserve independently streamed pose and zones on map updates
- **grpc**: stop map, pose and zone streams on failed acknowledgements
- **ci**: trigger P1 verification for Python and shell regression changes
- **ui**: guard battery refresh against disconnected robot snapshots
- **ui**: hide battery indicator when no robot is connected
- **test**: bind real-peer harness to correct transport headers
- **ci**: correct CTest selector quoting in transport workflow
- **grpc**: avoid blocking operator mutex during stream read/write
- **ui**: include generated v2 protobuf using build-root-relative path
- **nav**: avoid Abseil type dependency for protobuf enum names
- **build**: use system gRPC libraries when Ubuntu lacks gRPCConfig.cmake
- **build**: support system protobuf via module fallback on Ubuntu 22.04
- **build**: support proto3 optional with system protoc 3.12
- **test**: assert protobuf oneof discriminator instead of scalar has methods
- **ci**: support proto3 optional with Ubuntu 22 protoc 3.12
- **test**: use valid NUL char literal in protobuf C++ smoke
- **protocol**: use absolute v2 protobuf message name
- improve joystick and grpc thread safety
- **logic**: draw axis at world origin
- appimage gstreamer scanner
- appimage build
- appimage
- **nav**: wait for nav ack and validate map data
- navigation cancel and network updates
- removed dot
- **nav**: stop background map updates when hidden
- **nav**: throttle map refresh to ease UI load
- **nav**: enable send goals after adding waypoint
- add qt network deps for navdialog
- **navdialog.cpp**: fix convert ‘absl::lts_20250512::string_view’ to ‘const std::string&’

### Refactor

- **v2**: remove unreachable legacy velocity path
- **v2**: remove unreachable legacy velocity path
- **teleop**: remove obsolete raw wheel control declaration
- **teleop**: stop emitting raw actuator power from operator joystick
- **ui**: share tested battery formatting with operator indicator
- **ui**: isolate battery presentation policy for deterministic testing
- introduce nav command builder
- apply strategy to base control

## 1.0.0 (2025-02-28)

### BREAKING CHANGE

- changed proto file
- Many changes at NetworkController

### Feat

- version with follow waypoints & show pose and map
- **GUI**: added logo, removed speech from menu & added map, robot info entries
- added dialog & widget for showing global map & robot. added robot info dialog
- **protos**: splitted proto files & added global map recieving with robot pose
- added lookup table for robots with storing in database, grpc build related fixes & added config controller

### Fix

- changed raw pointers to shared_ptr
- **speech**: removed unused speech processor

## 0.2.0 (2023-04-30)

### Feat

- **NetworkController**: Add finding robots by broadcast request
- **NetworkController**: Added first arp message via JSON

### Fix

- **CMakeLists**: Fix some problems with compiling SpeechProccessor
- **NetworkController**: Removed forgotten include to nonexisted file
- **AmurCore.pro**: Fix gRPC linking error & add commitizen config
- **CamCalibrate**: Fixed waiting new frame with chessboard, changed to std::chrono lib
- **JSONWorker**: Disable JSONWorker, for possible building
