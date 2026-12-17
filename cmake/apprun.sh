#!/usr/bin/env bash

HERE="$(dirname "$(readlink -f "${0}")")"
APPDIR="${APPDIR:-$HERE}"

# Ignore host Qt plugin paths to prevent loading plugins from another Qt.
unset QT_QPA_PLATFORM_PLUGIN_PATH QT_QPA_PLATFORMTHEME QT_QPA_GENERIC_PLUGINS QT_STYLE_OVERRIDE
export QT_PLUGIN_PATH="$APPDIR/usr/plugins"
export QT_QPA_PLATFORM_PLUGIN_PATH="$APPDIR/usr/plugins/platforms"
unset QML_IMPORT_PATH
export QML2_IMPORT_PATH="$APPDIR/usr/qml"

# Keep system Compose tables compatible with the bundled libxkbcommon.
# Explicit user Compose customizations remain supported.
export XLOCALEDIR="$APPDIR/usr/share/X11/locale"

# OpenCV imgcodecs links GDAL on the build distro. Its external driver ABI
# is not portable: never load the host GDAL/OGR shared-object plugins.
export GDAL_DRIVER_PATH=disable
export OGR_DRIVER_PATH=disable

export GST_PLUGIN_PATH="$APPDIR/usr/lib/gstreamer-1.0:$APPDIR/usr/lib/gstreamer1.0:$APPDIR/usr/lib"
export GST_PLUGIN_SYSTEM_PATH="$GST_PLUGIN_PATH"
export GST_PLUGIN_IGNORE="jack,fluidsynthmidi"
# Launch the bundled scanner ELF directly, not a host-shell wrapper. The
# application supplies its bundled library path to scanner children.
scanner="$APPDIR/usr/libexec/gstreamer-1.0/gst-plugin-scanner"
if [ ! -x "$scanner" ]; then
    echo "AmurCore: bundled GStreamer scanner is missing" >&2
    exit 1
fi
export GST_PLUGIN_SCANNER="$scanner"
export GST_PLUGIN_SCANNER_1_0="$scanner"

# Preserve the existing working directory and local database/config. On a
# first launch initialize only the missing config, without overwriting it.
export AMURCORE_ASSET_DIR="$APPDIR/usr/share/amurcore/data"
if [ ! -e AmurCore.cfg ]; then
    (set -o noclobber; cat "$APPDIR/usr/share/amurcore/AmurCore.cfg" > AmurCore.cfg) || exit 1
fi
# Do not expose the bundled libraries to shell utilities used above.
export LD_LIBRARY_PATH="$APPDIR/usr/lib"
exec "$APPDIR/usr/bin/AmurCore" "$@"
