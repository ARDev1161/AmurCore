# Amur Core
This is application for communicate with robot on RPi base with [AmurClient](https://github.com/ARDev1161/AmurClient).

## Requirements:
  1) Qt 5.12.2 + qmake
  2) OpenCV 4.0.1
  3) Protobuf 3.7.0
  4) SDL 2.0
  5) PocketSphinx+SphinxBase 5prealpha-2
  6) qt5-speech 5.12.2-1

## Sensors of robot:
  1) Camera - OV5647
  2) Accelerometer & Gyroscope & Magnitometer - MPU-9250
  3) Barometer - BMP-280
  4) Encoders: left wheel, right wheel & hands 
  5) Gas sensor - MQ-7
  6) Battery voltage

## Controls of Robot:
  1) Camera servoX, servoY - MG90S
  2) Motors: left wheel, right wheel & hand


[AmurCore]:https://github.com/ARDev1161/AmurCore


## Experimental RC API v2 capability discovery (feature branch)

This branch **preserves the legacy gRPC services and all existing map/Navigation/GStreamer messages**.
`Sensors.robot_info = 9` is an optional additive field. When a v2-aware
`rc_agent` sends it, open **Robot → Robot Info** to inspect the advertised
robot ID, API version, capabilities and supported velocity axes. This is
currently single-session inspection; multi-robot session isolation is P3 in
[PLAN.md](PLAN.md). No dynamic UI factory or new motion command transport
has been enabled.

See [rc_agent/robot.cfg.in](https://github.com/ARDev1161/rc_agent/blob/dev/robot.cfg.in)
for capability declaration. Empty `Amur.API.robot_id` leaves v2 advertisement
disabled to preserve existing deployments. For a robot with a configured ID,
legacy controls, Nav2 map and video continue to use the old wire fields.

## Linux AppImage

Build locally in Release mode with Qt5 (including SQLite and Wayland plugins),
GStreamer, patchelf and the other development dependencies:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGRPC_FETCHCONTENT=OFF -DBUILD_APPIMAGE=ON
cmake --build build --target appimage --parallel 2
./build/AmurCore-*.AppImage
```

The AppImage bundles Qt5 runtime plugins and default assets. It keeps
`AmurCore.cfg` and `myRobots.db` in the working directory as before; if the
config is absent, AppRun creates it from the public template. Existing files
are not replaced. Configure TLS before using robots on an untrusted network.

The **Linux AppImage** GitHub Actions workflow builds the x86_64 package on
Ubuntu 22.04 and verifies GUI exposure under X11 and Wayland plus creation of
the SQLite database. Pull requests and branch pushes produce an Actions
artifact. Pushing a tag publishes that same tested AppImage and SHA256SUMS
to the corresponding GitHub Release (e.g. `git tag v1.2.3 && git push origin v1.2.3`).

The runtime checks also reject host Qt5 dependencies and run the same artifact
in clean Arch Linux and Ubuntu 24.04 environments. Release publication requires
all runtime checks to pass.
