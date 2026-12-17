# linuxdeploy.cmake
#
# This file provides a CMake function "build_appimage"
# that uses linuxdeploy to create an AppImage from
# a given executable, desktop file, and icon.
#
# Usage:
#   build_appimage(
#       APP_NAME         "MyApp"
#       APP_VERSION      "1.0.0"
#       EXECUTABLE       "/path/to/MyApp"
#       ICON             "/path/to/myapp.png"
#       DESKTOP_NAME     "myapp.desktop"         # optional
#       DESKTOP_CATEGORIES "Utility;"            # optional
#       APP_ARCH         "aarch64"               # optional (default x86_64)
#   )
#
# Note on cross-compilation:
#   If you specify APP_ARCH != the host architecture,
#   make sure you have:
#     1) A cross-compiled executable (ELF for the target arch).
#     2) linuxdeploy-<ARCH>.AppImage for that target.
#     3) A suitable environment (QEMU / Docker / etc.) so that
#        linuxdeploy can run and detect libraries.

function(build_appimage)
    # We expect user to pass these named arguments:
    set(optional_args WITH_QML)
    set(single_args
        APP_NAME
        APP_VERSION
        EXECUTABLE
        ICON
        APPRUN
        DESKTOP_NAME
        DESKTOP_CATEGORIES
        APP_ARCH
        SOURCE_DIR
    )
    set(multi_value_args)

    cmake_parse_arguments(
        APPIMG
        "${optional_args}"
        "${single_args}"
        "${multi_value_args}"
        ${ARGN}
    )

    # Basic checks
    if(NOT APPIMG_APP_NAME)
        message(FATAL_ERROR "build_appimage: APP_NAME is not specified!")
    endif()
    if(NOT APPIMG_EXECUTABLE)
        message(FATAL_ERROR "build_appimage: EXECUTABLE is not specified!")
    endif()
    if(NOT EXISTS "${APPIMG_EXECUTABLE}")
        message(FATAL_ERROR "build_appimage: EXECUTABLE does not exist: ${APPIMG_EXECUTABLE}")
    endif()
    if(NOT APPIMG_ICON)
        message(FATAL_ERROR "build_appimage: ICON is not specified!")
    endif()
    if(NOT APPIMG_APPRUN)
        message(FATAL_ERROR "build_appimage: APPRUN is not specified!")
    endif()
    if(NOT EXISTS "${APPIMG_ICON}")
        message(FATAL_ERROR "build_appimage: ICON does not exist: ${APPIMG_ICON}")
    endif()

    # If DESKTOP_NAME is not provided, use appname.desktop
    if(NOT APPIMG_DESKTOP_NAME)
        set(APPIMG_DESKTOP_NAME "${APPIMG_APP_NAME}.desktop")
    endif()

    # If DESKTOP_CATEGORIES is not provided, use Utility;
    if(NOT APPIMG_DESKTOP_CATEGORIES)
        set(APPIMG_DESKTOP_CATEGORIES "Utility;")
    endif()

    # If APP_ARCH is not specified, default to x86_64
    if(NOT APPIMG_APP_ARCH)
        set(APPIMG_APP_ARCH "x86_64")
    endif()

    # Decide on final AppImage name
    if(APPIMG_APP_VERSION)
        set(APPIMAGE_NAME "${APPIMG_APP_NAME}-${APPIMG_APP_VERSION}-${APPIMG_APP_ARCH}.AppImage")
    else()
        set(APPIMAGE_NAME "${APPIMG_APP_NAME}-${APPIMG_APP_ARCH}.AppImage")
    endif()

    # Download tools atomically; a failed download must not poison later builds.
    set(LINUXDEPLOY_BIN "${CMAKE_BINARY_DIR}/linuxdeploy-${APPIMG_APP_ARCH}.AppImage")
    set(LINUXDEPLOY_GSTREAMER_BIN "${CMAKE_BINARY_DIR}/linuxdeploy-plugin-gstreamer.sh")
    foreach(tool IN ITEMS LINUXDEPLOY GStreamer)
        if(tool STREQUAL "LINUXDEPLOY")
            set(path "${LINUXDEPLOY_BIN}")
            set(url "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-${APPIMG_APP_ARCH}.AppImage")
        else()
            set(path "${LINUXDEPLOY_GSTREAMER_BIN}")
            set(url "https://raw.githubusercontent.com/linuxdeploy/linuxdeploy-plugin-gstreamer/master/linuxdeploy-plugin-gstreamer.sh")
        endif()
        if(NOT EXISTS "${path}")
            file(DOWNLOAD "${url}" "${path}.tmp" STATUS status TLS_VERIFY ON SHOW_PROGRESS)
            list(GET status 0 status_code)
            if(NOT status_code EQUAL 0)
                file(REMOVE "${path}.tmp")
                message(FATAL_ERROR "Download failed: ${url}: ${status}")
            endif()
            file(RENAME "${path}.tmp" "${path}")
        endif()
        execute_process(COMMAND chmod +x "${path}" RESULT_VARIABLE rc)
        if(NOT rc STREQUAL "0")
            message(FATAL_ERROR "Cannot make ${path} executable: ${rc}")
        endif()
    endforeach()

    # Checking if patchelf installed. Need for linuxdeploy Gstreamer plugin
    find_program(PATCHELF_EXECUTABLE patchelf)
    if(NOT PATCHELF_EXECUTABLE)
        message(FATAL_ERROR "Error: patchelf not found. Please install patchelf (e.g., sudo apt-get install patchelf) before building the AppImage.")
    endif()

    # Create an AppDir folder in the build directory
    set(APPDIR "${CMAKE_BINARY_DIR}/${APPIMG_APP_NAME}.AppDir")
    file(REMOVE_RECURSE "${APPDIR}")
    file(MAKE_DIRECTORY "${APPDIR}")
    file(MAKE_DIRECTORY "${APPDIR}/usr/bin")
    file(MAKE_DIRECTORY "${APPDIR}/usr/share/applications")
    file(MAKE_DIRECTORY "${APPDIR}/usr/share/icons/hicolor/256x256/apps")

    # Copy the executable into AppDir/usr/bin
    file(COPY "${APPIMG_EXECUTABLE}" DESTINATION "${APPDIR}/usr/bin")
    get_filename_component(EXE_BASENAME "${APPIMG_EXECUTABLE}" NAME)

    # Write or copy a .desktop file
    # If you already have a .desktop file, you could copy it,
    # but here we'll generate one for simplicity.
    set(DESKTOP_PATH "${APPDIR}/usr/share/applications/${APPIMG_DESKTOP_NAME}")
    file(WRITE "${DESKTOP_PATH}"
    "[Desktop Entry]
Type=Application
Name=${APPIMG_APP_NAME}
Exec=${EXE_BASENAME}
Icon=${APPIMG_APP_NAME}
Categories=${APPIMG_DESKTOP_CATEGORIES}
")

    # Copy the icon (PNG)
    file(COPY "${APPIMG_ICON}" DESTINATION "${APPDIR}/usr/share/icons/hicolor/256x256/apps/")
    set(ICON_FILEPATH "${APPDIR}/usr/share/icons/hicolor/256x256/apps/${APPIMG_APP_NAME}.png")
    # Rename it so that it matches the Icon= name in the .desktop
    get_filename_component(ICON_BASENAME "${APPIMG_ICON}" NAME)
    file(RENAME
        "${APPDIR}/usr/share/icons/hicolor/256x256/apps/${ICON_BASENAME}"
        "${ICON_FILEPATH}"
    )

    # Explicitly stage runtime-loaded Qt plugins before linuxdeploy scans the
    # AppDir. Avoid bundling unrelated SQL drivers and mixing Qt installations.
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "QT_SELECT=5" "$ENV{QMAKE}" -query QT_VERSION
        OUTPUT_VARIABLE qt_version OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rc)
    if(NOT rc STREQUAL "0" OR NOT qt_version MATCHES "^5\\.")
        message(FATAL_ERROR "AppImage requires Qt5 qmake, got: ${qt_version} (${rc})")
    endif()
    execute_process(COMMAND "$ENV{QMAKE}" -query QT_INSTALL_PLUGINS
        OUTPUT_VARIABLE QT_PLUGINS_DIR OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rc)
    if(NOT rc STREQUAL "0" OR NOT IS_DIRECTORY "${QT_PLUGINS_DIR}")
        message(FATAL_ERROR "Cannot query Qt5 plugin directory: ${QT_PLUGINS_DIR}")
    endif()
    foreach(plugin IN ITEMS
        sqldrivers/libqsqlite.so
        platforms/libqxcb.so
        platforms/libqoffscreen.so
        platforms/libqwayland-generic.so
        wayland-shell-integration/libxdg-shell.so
        imageformats/libqjpeg.so)
        if(NOT EXISTS "${QT_PLUGINS_DIR}/${plugin}")
            message(FATAL_ERROR "Missing required Qt5 plugin: ${plugin}. Install Qt5 SQLite, Wayland and image plugins.")
        endif()
        get_filename_component(group "${plugin}" DIRECTORY)
        file(COPY "${QT_PLUGINS_DIR}/${plugin}" DESTINATION "${APPDIR}/usr/plugins/${group}")
    endforeach()
    foreach(group IN ITEMS xcbglintegrations wayland-shell-integration
        wayland-graphics-integration-client wayland-decoration-client imageformats iconengines)
        if(IS_DIRECTORY "${QT_PLUGINS_DIR}/${group}")
            file(COPY "${QT_PLUGINS_DIR}/${group}" DESTINATION "${APPDIR}/usr/plugins")
        endif()
    endforeach()
    if(EXISTS "${QT_PLUGINS_DIR}/platforms/libqwayland-egl.so")
        file(COPY "${QT_PLUGINS_DIR}/platforms/libqwayland-egl.so" DESTINATION "${APPDIR}/usr/plugins/platforms")
    endif()
    if(APPIMG_WITH_QML)
        execute_process(COMMAND "${CMAKE_COMMAND}" -E env "QT_SELECT=5"
            "$ENV{QMAKE}" -query QT_INSTALL_QML
            OUTPUT_VARIABLE qt_qml_dir OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rc)
        if(NOT rc STREQUAL "0" OR NOT IS_DIRECTORY "${qt_qml_dir}")
            message(FATAL_ERROR "Cannot query Qt5 QML module directory: ${qt_qml_dir}")
        endif()
        foreach(module IN ITEMS QtQuick.2 QtQuick/Layouts QtQuick/Window.2
                                QtQuick/Controls.2 QtQuick/Templates.2)
            if(NOT EXISTS "${qt_qml_dir}/${module}/qmldir")
                message(FATAL_ERROR "Missing required Qt5 QML module: ${module}")
            endif()
            get_filename_component(group "${module}" DIRECTORY)
            file(COPY "${qt_qml_dir}/${module}" DESTINATION "${APPDIR}/usr/qml/${group}")
        endforeach()
        # Imagine is optional and uses GraphicalEffects; do not ship a broken style.
        if(EXISTS "${qt_qml_dir}/QtGraphicalEffects/qmldir")
            file(COPY "${qt_qml_dir}/QtGraphicalEffects" DESTINATION "${APPDIR}/usr/qml")
        else()
            file(REMOVE_RECURSE "${APPDIR}/usr/qml/QtQuick/Controls.2/Imagine")
        endif()
    endif()
    file(WRITE "${APPDIR}/usr/bin/qt.conf" "[Paths]\nPrefix=..\nPlugins=plugins\nQml2Imports=qml\n")

    # linuxdeploy does not reliably scan plugins in usr/plugins. Explicitly
    # deploy their complete Qt dependency closure from the *build* Qt, never
    # let a distro-provided Qt private-API library satisfy these dependencies.
    execute_process(COMMAND "$ENV{QMAKE}" -query QT_INSTALL_LIBS
        OUTPUT_VARIABLE QT_LIBS_DIR OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rc)
    if(NOT rc STREQUAL "0" OR NOT IS_DIRECTORY "${QT_LIBS_DIR}")
        message(FATAL_ERROR "Cannot query Qt5 library directory: ${QT_LIBS_DIR}")
    endif()
    file(GLOB_RECURSE qt_plugins "${APPDIR}/usr/plugins/*.so" "${APPDIR}/usr/qml/*.so")
    set(qt_deploy_args "")
    set(plugin_sonames "")
    file(MAKE_DIRECTORY "${APPDIR}/usr/lib")
    foreach(plugin IN LISTS qt_plugins)
        execute_process(COMMAND "${CMAKE_COMMAND}" -E env
            "LD_LIBRARY_PATH=${QT_LIBS_DIR}" ldd "${plugin}"
            OUTPUT_VARIABLE deps ERROR_VARIABLE errors RESULT_VARIABLE rc)
        if(NOT rc STREQUAL "0" OR deps MATCHES "not found")
            message(FATAL_ERROR "Unresolved Qt plugin dependencies: ${plugin}\n${deps}\n${errors}")
        endif()
        string(REGEX MATCHALL "[^ \t\n]+[ \t]+=>[ \t]+/[^ \t\n]+" entries "${deps}")
        foreach(entry IN LISTS entries)
            string(REGEX REPLACE "^([^ \t]+)[ \t]+=>[ \t]+(.+)$" "\\1" soname "${entry}")
            string(REGEX REPLACE "^([^ \t]+)[ \t]+=>[ \t]+(.+)$" "\\2" source "${entry}")
            if(soname MATCHES "^libQt5")
                set(source "${QT_LIBS_DIR}/${soname}")
            elseif(NOT soname MATCHES "^lib(xcb-(icccm|image|keysyms|render-util|util|xinerama|xinput|xkb|xfixes|shape|sync|randr|render|shm)|xkbcommon(-x11)?)\\.so")
                continue()
            endif()
            if(NOT EXISTS "${source}")
                message(FATAL_ERROR "Missing bundled plugin dependency: ${source}")
            endif()
            list(FIND plugin_sonames "${soname}" soname_index)
            if(soname_index EQUAL -1)
                list(APPEND plugin_sonames "${soname}")
                # Use the requested SONAME as the filename, dereferencing
                # source symlinks. Also ask linuxdeploy to scan the library.
                configure_file("${source}" "${APPDIR}/usr/lib/${soname}" COPYONLY)
                list(APPEND qt_deploy_args --library "${source}")
                message(STATUS "Explicit Qt plugin dependency: ${soname}")
            endif()
        endforeach()
    endforeach()
    foreach(required IN ITEMS libQt5XcbQpa.so.5 libQt5WaylandClient.so.5)
        if(NOT EXISTS "${APPDIR}/usr/lib/${required}")
            message(FATAL_ERROR "Qt private ABI library missing: ${required}")
        endif()
    endforeach()

    # The bundled libxkbcommon must parse Compose tables from the same
    # build distribution. Newer host libX11 locale data can contain keysyms
    # unknown to this older library (e.g. dead_hamza).
    set(X11_LOCALE_DIR "/usr/share/X11/locale" CACHE PATH "X11 locale data matching the build Qt/XKB stack")
    if(NOT EXISTS "${X11_LOCALE_DIR}/en_US.UTF-8/Compose" OR
       NOT EXISTS "${X11_LOCALE_DIR}/compose.dir" OR
       NOT EXISTS "${X11_LOCALE_DIR}/locale.alias")
        message(FATAL_ERROR "Missing X11 Compose data: ${X11_LOCALE_DIR}")
    endif()
    file(MAKE_DIRECTORY "${APPDIR}/usr/share/X11/locale")
    file(COPY "${X11_LOCALE_DIR}/" DESTINATION "${APPDIR}/usr/share/X11/locale")
    if(EXISTS "/usr/share/doc/libx11-data/copyright")
        file(MAKE_DIRECTORY "${APPDIR}/usr/share/doc/libx11-data")
        file(COPY "/usr/share/doc/libx11-data/copyright"
            DESTINATION "${APPDIR}/usr/share/doc/libx11-data")
    endif()

    # Only ship the public config template, never the machine-local config
    # (which may contain TLS paths). Keep application data outside the mount.
    file(MAKE_DIRECTORY "${APPDIR}/usr/share/amurcore")
    file(COPY "${APPIMG_SOURCE_DIR}/data" DESTINATION "${APPDIR}/usr/share/amurcore")
    configure_file("${APPIMG_SOURCE_DIR}/AmurCore.cfg.in"
        "${APPDIR}/usr/share/amurcore/AmurCore.cfg" COPYONLY)

    execute_process(
        COMMAND "${LINUXDEPLOY_BIN}"
            --appdir "${APPDIR}"
            --desktop-file "${DESKTOP_PATH}"
            --icon-file "${ICON_FILEPATH}"
            --custom-apprun "${APPIMG_APPRUN}"
            ${qt_deploy_args}
            --plugin gstreamer
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
        RESULT_VARIABLE rc
    )
    if(NOT rc STREQUAL "0")
        message(FATAL_ERROR "linuxdeploy dependency/GStreamer stage failed: ${rc}")
    endif()

    set(GST_SCANNER_CANDIDATES "")
    set(GST_LIBEXECDIR "")
    execute_process(
        COMMAND pkg-config --variable=libexecdir gstreamer-1.0
        OUTPUT_VARIABLE GST_LIBEXECDIR
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(GST_LIBEXECDIR)
        list(APPEND GST_SCANNER_CANDIDATES
            "${GST_LIBEXECDIR}/gstreamer-1.0/gst-plugin-scanner")
    endif()
    set(GST_LIBDIR "")
    execute_process(
        COMMAND pkg-config --variable=libdir gstreamer-1.0
        OUTPUT_VARIABLE GST_LIBDIR
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(GST_LIBDIR)
        list(APPEND GST_SCANNER_CANDIDATES
            "${GST_LIBDIR}/gstreamer1.0/gst-plugin-scanner"
            "${GST_LIBDIR}/gstreamer-1.0/gst-plugin-scanner")
    endif()
    list(APPEND GST_SCANNER_CANDIDATES
        "/usr/libexec/gstreamer-1.0/gst-plugin-scanner"
        "/usr/lib/gstreamer1.0/gst-plugin-scanner"
        "/usr/lib/gstreamer-1.0/gst-plugin-scanner"
        "/usr/lib/${APPIMG_APP_ARCH}-linux-gnu/gstreamer1.0/gstreamer-1.0/gst-plugin-scanner"
        "/usr/lib/x86_64-linux-gnu/gstreamer1.0/gst-plugin-scanner"
        "/usr/lib/x86_64-linux-gnu/gstreamer-1.0/gst-plugin-scanner"
    )

    set(GST_SCANNER_PATH "")
    foreach(candidate IN LISTS GST_SCANNER_CANDIDATES)
        if(EXISTS "${candidate}")
            set(GST_SCANNER_PATH "${candidate}")
            break()
        endif()
    endforeach()
    if(GST_SCANNER_PATH)
        file(MAKE_DIRECTORY "${APPDIR}/usr/libexec/gstreamer-1.0")
        file(COPY "${GST_SCANNER_PATH}"
             DESTINATION "${APPDIR}/usr/libexec/gstreamer-1.0")
    else()
        message(FATAL_ERROR "GStreamer plugin scanner not found")
    endif()

    # Check the staged Qt libraries after dependency deployment. CI repeats
    # this against the actual extracted image on multiple distributions.
    foreach(soname IN LISTS plugin_sonames)
        if(NOT EXISTS "${APPDIR}/usr/lib/${soname}")
            message(FATAL_ERROR "Deployment removed required plugin dependency: ${soname}")
        endif()
    endforeach()

    # Force an exact output filename and remove stale output before packaging.
    set(ENV{LDAI_OUTPUT} "${CMAKE_BINARY_DIR}/${APPIMAGE_NAME}")
    file(REMOVE "${CMAKE_BINARY_DIR}/${APPIMAGE_NAME}")
    execute_process(
        COMMAND "${LINUXDEPLOY_BIN}"
            --appdir "${APPDIR}"
            --desktop-file "${DESKTOP_PATH}"
            --icon-file "${ICON_FILEPATH}"
            --custom-apprun "${APPIMG_APPRUN}"
            --output appimage
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
        RESULT_VARIABLE rc
    )
    if(NOT rc STREQUAL "0" OR NOT EXISTS "${CMAKE_BINARY_DIR}/${APPIMAGE_NAME}")
        message(FATAL_ERROR "AppImage packaging failed: ${rc}")
    endif()
    execute_process(COMMAND chmod +x "${CMAKE_BINARY_DIR}/${APPIMAGE_NAME}" RESULT_VARIABLE rc)
    if(NOT rc STREQUAL "0")
        message(FATAL_ERROR "Cannot make AppImage executable: ${rc}")
    endif()
    message(STATUS "AppImage created at: ${CMAKE_BINARY_DIR}/${APPIMAGE_NAME}")
endfunction()
