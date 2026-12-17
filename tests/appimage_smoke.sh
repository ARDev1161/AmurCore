#!/usr/bin/env bash
set -euo pipefail
image="$(realpath "$1")"
mode="${2:---widgets}"
case "$mode" in --qml|--widgets) ;; *) echo "Expected --qml or --widgets" >&2; exit 2 ;; esac
tmp="$(mktemp -d)"
weston_pid=""
cleanup() {
    if [[ -n "$weston_pid" ]]; then kill "$weston_pid" 2>/dev/null || true; wait "$weston_pid" 2>/dev/null || true; fi
    rm -rf "$tmp"
}
trap cleanup EXIT
cd "$tmp"
echo "Extracting $image on $(uname -m)"
"$image" --appimage-extract >/dev/null || { echo "AppImage extraction failed" >&2; exit 1; }
root="$tmp/squashfs-root"
for plugin in sqldrivers/libqsqlite.so platforms/libqxcb.so platforms/libqwayland-generic.so \
              wayland-shell-integration/libxdg-shell.so imageformats/libqjpeg.so; do
    test -s "$root/usr/plugins/$plugin"
done
for lib in libQt5XcbQpa.so.5 libQt5WaylandClient.so.5; do
    test -s "$root/usr/lib/$lib" || { echo "Missing private Qt ABI library: $lib"; exit 1; }
done

# A successful launch on the build machine is insufficient: even when its Qt
# version happens to match, host Qt libraries must never satisfy dependencies.
# Invoke glibc directly: ldd is a shell script and setting LD_LIBRARY_PATH
# for it can break the host Bash (e.g. newer Arch readline ABI).
case "$(uname -m)" in
    x86_64) loader=/lib64/ld-linux-x86-64.so.2 ;;
    aarch64) loader=/lib/ld-linux-aarch64.so.1 ;;
    *) echo "Unsupported smoke-test architecture" >&2; exit 1 ;;
esac
test -x "$loader"
# Check all plugins, not just the two platform backends.
check_deps() {
    local elf="$1" deps status=0
    deps="$(env -u LD_LIBRARY_PATH -u LD_PRELOAD "$loader" --library-path "$root/usr/lib" --list "$elf" 2>&1)" || status=$?
    printf '%s\n%s\n' "$elf" "$deps"
    if (( status != 0 )) || grep -Eq 'not found|undefined symbol' <<< "$deps"; then
        echo "Dependency check failed ($status): $elf" >&2
        return 1
    fi
    awk -v prefix="$root/usr/lib/" '
        $1 ~ /^libQt5/ && $2 == "=>" && index($3, prefix) != 1 {
            print "Forbidden host Qt dependency: " $0 > "/dev/stderr"; bad=1
        }
        END {exit bad}
    ' <<< "$deps"
}
check_deps "$root/usr/bin/AmurCore"
while IFS= read -r -d '' plugin; do
    check_deps "$plugin"
done < <(find "$root/usr/plugins" -type f -name '*.so' -print0)

if [[ "$mode" == --qml ]]; then
    for module in QtQuick.2 QtQuick/Layouts QtQuick/Window.2 QtQuick/Controls.2 QtQuick/Templates.2; do
        test -s "$root/usr/qml/$module/qmldir"
    done
    while IFS= read -r -d '' plugin; do
        check_deps "$plugin"
    done < <(find "$root/usr/qml" -type f -name '*.so' -print0)
fi
test -s "$root/usr/share/amurcore/data/images/no_picture.jpeg"
test -s "$root/usr/share/amurcore/AmurCore.cfg"
test -s "$root/usr/share/X11/locale/en_US.UTF-8/Compose"
test -s "$root/usr/share/X11/locale/compose.dir"
test -s "$root/usr/share/X11/locale/locale.alias"

# Use the actual AppImage runtime, with a fresh working directory and DB
# for every platform. Wait for a genuinely exposed window, not merely a
# process that is still running while Qt cannot display anything.
cat > "$tmp/check.py" <<'PY'
import os, pathlib, re, signal, sqlite3, subprocess, sys, time
image, platform, mode = sys.argv[1:]
cwd = pathlib.Path(platform)
cwd.mkdir()
env = dict(os.environ, QT_QPA_PLATFORM=platform, QT_DEBUG_PLUGINS="1",
           APPIMAGE_EXTRACT_AND_RUN="1",
           GDAL_DRIVER_PATH="/usr/lib/gdalplugins", OGR_DRIVER_PATH="/usr/lib/gdalplugins",
           XLOCALEDIR="/usr/share/X11/locale", LC_ALL="C.UTF-8")
for key in ("QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH", "LD_LIBRARY_PATH", "XCOMPOSEFILE"):
    env.pop(key, None)
log = cwd / "startup.log"
with log.open("w") as output:
    args = [image, "--appimage-smoke-test"]
    if mode == "--qml":
        args.append("--qml")
    p = subprocess.Popen(args, cwd=cwd, env=env,
                         stdout=output, stderr=subprocess.STDOUT, start_new_session=True)
    try:
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            if p.poll() is not None:
                raise RuntimeError(f"AppImage exited: {p.returncode}")
            if "AMURCORE_GUI_READY" in log.read_text(errors="replace"):
                break
            time.sleep(.2)
        else:
            raise RuntimeError("GUI window was not exposed")
        time.sleep(2)
        if p.poll() is not None:
            raise RuntimeError(f"AppImage exited after startup: {p.returncode}")
        contents = log.read_text(errors="replace")
        for error in ("Driver not loaded", "Database not open", "Database is not open",
                      "Failed to open database", "Loading shell integration failed",
                      "Cannot open myRobots.db", "undefined symbol",
                      "Could not load the Qt platform plugin", "xkbcommon: ERROR:"):
            if error in contents:
                raise RuntimeError(error)
        if mode == "--qml":
            if "keeping Widgets" in contents:
                raise RuntimeError("Qt Quick silently fell back to Widgets")
            if not re.search(r'loaded library "[^"]*/usr/qml/QtQuick[.]2/[^"]+[.]so"', contents):
                raise RuntimeError("No bundled QtQuick plugin load observed")
        if re.search(r"(?m)^ERROR [0-9]+:", contents):
            raise RuntimeError("GDAL or image-codec error during startup")
        # The main process must override even explicitly supplied host paths.
        # AppImage extract-and-run can leave a runtime parent, so find the ELF
        # in its process group rather than assume the initial PID is AmurCore.
        found = False
        for proc in pathlib.Path("/proc").glob("[0-9]*"):
            try:
                if os.getpgid(int(proc.name)) != p.pid:
                    continue
                if pathlib.Path(os.readlink(proc / "exe")).name != "AmurCore":
                    continue
                process_env = (proc / "environ").read_bytes().split(b"\0")
                assert b"GDAL_DRIVER_PATH=disable" in process_env
                assert b"OGR_DRIVER_PATH=disable" in process_env
                appdir = pathlib.Path(os.readlink(proc / "exe")).parents[2]
                locale_dir = appdir / "usr/share/X11/locale"
                assert os.fsencode("XLOCALEDIR=" + str(locale_dir)) in process_env
                assert (locale_dir / "en_US.UTF-8/Compose").is_file()
                found = True
            except (FileNotFoundError, ProcessLookupError, PermissionError):
                continue
        if not found:
            raise RuntimeError("Cannot verify GDAL and XKB data isolation in AmurCore process")
        if "loaded library" not in contents or "/usr/plugins/sqldrivers/libqsqlite.so" not in contents:
            raise RuntimeError("No bundled SQLite plugin diagnostics")
        db = cwd / "myRobots.db"
        with sqlite3.connect(db.resolve().as_uri() + "?mode=ro", uri=True) as conn:
            assert conn.execute("PRAGMA integrity_check").fetchone() == ("ok",)
            assert conn.execute("SELECT name FROM sqlite_master WHERE type='table' AND name='robots'").fetchone() == ("robots",)
        assert (cwd / "AmurCore.cfg").is_file()
        print(f"{platform}: exposed GUI, valid SQLite database and initial config")
    finally:
        if p.poll() is None:
            os.killpg(p.pid, signal.SIGKILL)
            p.wait()
        print(log.read_text(errors="replace"))
PY
xvfb-run -a python3 "$tmp/check.py" "$image" xcb "$mode"

export XDG_RUNTIME_DIR="$tmp/wayland-runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
export WAYLAND_DISPLAY=amurcore-test
# Weston 10 uses the module name; current Weston uses backend=headless.
weston_help="$(weston --help 2>&1 || true)"
backend=headless
if grep -q 'headless-backend.so' <<< "$weston_help"; then backend=headless-backend.so; fi
weston --backend="$backend" --socket="$WAYLAND_DISPLAY" --idle-time=0 --log="$tmp/weston.log" &
weston_pid=$!
for i in {1..100}; do
    [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && break
    if ! kill -0 "$weston_pid" 2>/dev/null; then cat "$tmp/weston.log"; exit 1; fi
    sleep .1
done
test -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" || { cat "$tmp/weston.log"; exit 1; }
python3 "$tmp/check.py" "$image" wayland "$mode"
