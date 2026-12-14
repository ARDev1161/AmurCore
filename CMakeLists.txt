cmake_minimum_required(VERSION 3.16)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/GetVersionFromGit.cmake")
project(AmurCore VERSION ${PROJECT_VERSION_SEMVER} LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

#option(AMURCLIENT_TESTING "Включить модульное тестирование" ON)
#option(AMURCLIENT_COVERAGE "Включить измерение покрытия кода тестами" OFF)

#enable_testing()
#find_package(GTest REQUIRED)

if(NOT IS_SUBPROJECT)
    find_package(Doxygen)
    message(STATUS "Doxygen ${DOXYGEN_FOUND} - version ${DOXYGEN_VERSION} ")
    message(STATUS "Doxygen dot ${DOXYGEN_DOT_FOUND}")

#    add_subdirectory(doc)

    if (Doxygen_FOUND)
        if (NOT MYLIB_DOXYGEN_LANGUAGE)
            set(MYLIB_DOXYGEN_LANGUAGE Russian)
        endif()

        message(STATUS "Doxygen documentation will be generated in ${MYLIB_DOXYGEN_LANGUAGE}")

        add_custom_target(doc COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile)
    endif ()
endif()

# add_compile_options(
# #    -Werror

#     -Wall
#     -Wextra
#     -Wpedantic

#     -Wcast-align
#     -Wcast-qual
# #    -Wconversion
#     -Wsign-conversion
# #    -Wsign-promo
#     -Wdisabled-optimization
#     -Wctor-dtor-privacy
#     -Wformat=2
#     -Winit-self
#     -Wlogical-op
#     -Wmissing-declarations
#     -Wmissing-include-dirs
#     -Wnoexcept
# #    -Wshadow
#     -Wenum-compare
#     -Wfloat-equal
#     -Wnon-virtual-dtor
#     -Wold-style-cast
#     -Woverloaded-virtual
#     -Wredundant-decls
#     -Wstrict-null-sentinel
#     -Wstrict-overflow=5
#     -Wswitch-default
#     -Wundef
#     -Wno-unused
# )

find_library(libСonfig_LIB config++)

# Copy config from source to build. AMURCORE_LOCAL_CFG (cache, optional) points at a
# machine-local config kept outside the build dir, so reconfiguring does not wipe local
# settings such as TLS paths.
set(AMURCORE_LOCAL_CFG "" CACHE FILEPATH "Optional local AmurCore.cfg used instead of AmurCore.cfg.in")
if(AMURCORE_LOCAL_CFG AND EXISTS "${AMURCORE_LOCAL_CFG}")
    configure_file("${AMURCORE_LOCAL_CFG}" AmurCore.cfg COPYONLY)
else()
    configure_file(
            AmurCore.cfg.in
            AmurCore.cfg
            )
endif()

#set(GRPC_FETCHCONTENT true CACHE BOOL "Use FetchContent for download gRPC, or use system gRPC? YES/no.")
#include(cmake/grpc.cmake)
include_directories("${CMAKE_CURRENT_BINARY_DIR}/_deps/grpc-src/include/")
include_directories("${CMAKE_CURRENT_BINARY_DIR}/_deps/grpc-src/third_party/protobuf/src/")
include_directories("${CMAKE_CURRENT_BINARY_DIR}/_deps/grpc-src/third_party/abseil-cpp/")

# for generated pb files
include_directories("${CMAKE_CURRENT_BINARY_DIR}")

set(QT_VERSION_MAJOR 5)
find_package(Qt5 REQUIRED COMPONENTS Widgets Network Sql LinguistTools)

find_package(SDL2 REQUIRED)
include_directories(${SDL2_INCLUDE_DIRS})

find_package(OpenCV REQUIRED)
include_directories( ${OpenCV_INCLUDE_DIRS} )

set(TS_FILES AmurCore_ru_RU.ts)

set(IMAGES
    data/images/no_picture.jpeg
)


add_subdirectory(camera)
add_subdirectory(network)
add_subdirectory(joystick)
add_subdirectory(threads)
add_subdirectory(logic)
add_subdirectory(config)

set(CONFIG_PROCESSOR
    config/configprocessor.h
    config/configprocessor.cpp
   )

set(PROJECT_SOURCES
        main.cpp
        pch.h
        amurcore.cpp    amurcore.h
        AmurCore.ui

        ${CONFIG_PROCESSOR}

        ${TS_FILES}
        ${IMAGES}
)

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(${PROJECT_NAME}
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
    )
# Define target properties for Android with Qt 6 as:
#    set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR
#                 ${CMAKE_CURRENT_SOURCE_DIR}/android)
# For more information, see https://doc.qt.io/qt-6/qt-add-executable.html#target-creation

    qt_create_translation(QM_FILES ${CMAKE_SOURCE_DIR} ${TS_FILES})
else()
    if(ANDROID)
        add_library(${PROJECT_NAME} SHARED
            ${PROJECT_SOURCES}
        )
# Define properties for Android with Qt 5 after find_package() calls as:
#    set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
    else()
        add_executable(${PROJECT_NAME}
            ${PROJECT_SOURCES}
        )
    endif()

    qt5_create_translation(QM_FILES ${CMAKE_SOURCE_DIR} ${TS_FILES})
endif()

file(COPY "${CMAKE_SOURCE_DIR}/data"
     DESTINATION "${CMAKE_BINARY_DIR}")

target_link_libraries(${PROJECT_NAME} PRIVATE
                        LogicCore
                        CameraSetup
                        ThreadsHandler
                        JoystickHandler
                        NetworkController

                        config++
                        ${SDL2_LIBRARIES}
                        Qt${QT_VERSION_MAJOR}::Widgets
)

# Keep Quick optional; normal builds do not need the QML SDK or runtime.
option(AMURCORE_QML_UI "Build the opt-in Qt Quick dashboard" OFF)
if(AMURCORE_QML_UI)
    find_package(Qt5 REQUIRED COMPONENTS QuickWidgets Concurrent)
    add_library(amurcore_qml OBJECT
        qml/dashboardwidget.cpp qml/dashboardwidget.h qml/mappreview.h qml/mapzones.h
        qml/mapzonelayer.cpp qml/mapzonelayer.h qml/dashboard.qrc
        qml/localdrafthistory.cpp qml/localdrafthistory.h
    )
    target_link_libraries(amurcore_qml PUBLIC Qt5::QuickWidgets PRIVATE LogicCore AMURProtos)
    target_link_libraries(${PROJECT_NAME} PRIVATE amurcore_qml Qt5::Concurrent)
    target_compile_definitions(${PROJECT_NAME} PRIVATE AMURCORE_QML_UI)
endif()

# Opt-in headless gRPC acceptance checks; no Qt event loop or robot required.
option(RC_API_V2_TESTING "Build loopback protocol integration tests" OFF)
if(RC_API_V2_TESTING)
    enable_testing()
    if(AMURCORE_QML_UI)
        find_package(Qt5 REQUIRED COMPONENTS Test)
        add_executable(rc_api_v2_qml_dashboard_test tests/qml_dashboard_smoke.cpp tests/nav_fixture.qrc)
        target_include_directories(rc_api_v2_qml_dashboard_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(rc_api_v2_qml_dashboard_test PRIVATE amurcore_qml LogicCore NetworkController Qt5::Test)
        add_test(NAME rc_api_v2_qml_dashboard COMMAND rc_api_v2_qml_dashboard_test)
        set_tests_properties(rc_api_v2_qml_dashboard PROPERTIES TIMEOUT 15
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    endif()

    add_executable(rc_api_v2_transport_test
        tests/grpc_server_smoke.cpp
        network/server.cpp
    )
    target_include_directories(rc_api_v2_transport_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR}
    )
    target_link_libraries(rc_api_v2_transport_test PRIVATE AMURProtos)
    add_test(NAME rc_api_v2_transport COMMAND rc_api_v2_transport_test)
    set_tests_properties(rc_api_v2_transport PROPERTIES TIMEOUT 12)

    # UI behavior is tested headlessly; only Qt widgets and generated protobufs.
    add_executable(rc_api_v2_ui_test
        tests/robot_info_dialog_smoke.cpp
        logic/robotinfodialog.cpp
        logic/robotinfodialog.h
        logic/robotinfodialog.ui
    )
    target_include_directories(rc_api_v2_ui_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR}
    )
    target_link_libraries(rc_api_v2_ui_test PRIVATE AMURProtos Qt5::Widgets)
    add_executable(rc_api_v2_battery_ui_test tests/battery_status_smoke.cpp)
    target_include_directories(rc_api_v2_battery_ui_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(rc_api_v2_battery_ui_test PRIVATE AMURProtos Qt5::Widgets)
    add_test(NAME rc_api_v2_battery_ui COMMAND rc_api_v2_battery_ui_test)
    set_tests_properties(rc_api_v2_battery_ui PROPERTIES TIMEOUT 12 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(rc_api_v2_battery_indicator_test tests/battery_indicator_smoke.cpp)
    target_include_directories(rc_api_v2_battery_indicator_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(rc_api_v2_battery_indicator_test PRIVATE AMURProtos Qt5::Widgets)
    add_test(NAME rc_api_v2_battery_indicator COMMAND rc_api_v2_battery_indicator_test)
    set_tests_properties(rc_api_v2_battery_indicator PROPERTIES TIMEOUT 12 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(rc_api_v2_base_status_test tests/base_status_smoke.cpp)
    target_include_directories(rc_api_v2_base_status_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(rc_api_v2_base_status_test PRIVATE AMURProtos Qt5::Core)
    add_test(NAME rc_api_v2_base_status COMMAND rc_api_v2_base_status_test)
    set_tests_properties(rc_api_v2_base_status PROPERTIES TIMEOUT 12)

    add_executable(rc_api_v2_nav_ui_test tests/nav_dialog_smoke.cpp)
    target_include_directories(rc_api_v2_nav_ui_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(rc_api_v2_nav_ui_test PRIVATE LogicCore NetworkController AMURProtos Qt5::Widgets)
    add_test(NAME rc_api_v2_nav_ui COMMAND rc_api_v2_nav_ui_test)
    set_tests_properties(rc_api_v2_nav_ui PROPERTIES TIMEOUT 12 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(rc_api_v2_joystick_profile_test tests/joystick_profile_smoke.cpp joystick/joystickprofile.cpp)
    target_include_directories(rc_api_v2_joystick_profile_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(rc_api_v2_joystick_profile_test PRIVATE Qt5::Core)
    add_test(NAME rc_api_v2_joystick_profile COMMAND rc_api_v2_joystick_profile_test)
    add_executable(rc_api_v2_axis_response_test tests/axis_response_smoke.cpp)
    target_include_directories(rc_api_v2_axis_response_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME rc_api_v2_axis_response COMMAND rc_api_v2_axis_response_test)
    add_executable(rc_api_v2_joystick_hotplug_test tests/joystick_hotplug_smoke.cpp)
    target_include_directories(rc_api_v2_joystick_hotplug_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(rc_api_v2_joystick_hotplug_test PRIVATE JoystickHandler AMURProtos Qt5::Widgets ${SDL2_LIBRARIES})
    add_test(NAME rc_api_v2_joystick_hotplug COMMAND rc_api_v2_joystick_hotplug_test)
    set_tests_properties(rc_api_v2_joystick_hotplug PROPERTIES TIMEOUT 12 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME rc_api_v2_ui COMMAND rc_api_v2_ui_test)
    set_tests_properties(rc_api_v2_ui PROPERTIES
        TIMEOUT 12
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER AmurClient.online
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION_SEMVER}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_SEMVER_MAJOR}.${PROJECT_VERSION_SEMVER_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(${PROJECT_NAME})
endif()

# Optionally add an option to enable/disable AppImage build
option(BUILD_APPIMAGE "Generate .AppImage using linuxdeploy" ON)

if(CMAKE_BUILD_TYPE STREQUAL Release)
    include("${CMAKE_SOURCE_DIR}/cmake/linuxdeploy.cmake")

    set(APPIMAGE_QMAKE "")
    find_program(QMAKE_PROGRAM NAMES qmake-qt5 qmake)
    if(QMAKE_PROGRAM)
        set(APPIMAGE_QMAKE "${QMAKE_PROGRAM}")
    endif()
    if(APPIMAGE_QMAKE STREQUAL "" AND TARGET Qt5::qmake)
        get_target_property(QMAKE_LOCATION Qt5::qmake IMPORTED_LOCATION)
        if(QMAKE_LOCATION AND NOT QMAKE_LOCATION MATCHES "-NOTFOUND$")
            set(APPIMAGE_QMAKE "${QMAKE_LOCATION}")
        endif()
    endif()
    if(APPIMAGE_QMAKE STREQUAL "")
        if(DEFINED Qt5Core_QMAKE_EXECUTABLE AND NOT Qt5Core_QMAKE_EXECUTABLE MATCHES "-NOTFOUND$")
            if(Qt5Core_QMAKE_EXECUTABLE MATCHES "^Qt5::")
                if(TARGET ${Qt5Core_QMAKE_EXECUTABLE})
                    get_target_property(QMAKE_LOCATION ${Qt5Core_QMAKE_EXECUTABLE} IMPORTED_LOCATION)
                    if(QMAKE_LOCATION AND NOT QMAKE_LOCATION MATCHES "-NOTFOUND$")
                        set(APPIMAGE_QMAKE "${QMAKE_LOCATION}")
                    endif()
                endif()
            else()
                set(APPIMAGE_QMAKE "${Qt5Core_QMAKE_EXECUTABLE}")
            endif()
        elseif(DEFINED QT_QMAKE_EXECUTABLE AND NOT QT_QMAKE_EXECUTABLE MATCHES "-NOTFOUND$")
            set(APPIMAGE_QMAKE "${QT_QMAKE_EXECUTABLE}")
        endif()
    endif()

    set(APPIMAGE_QMAKE_LINE "")
    if(NOT APPIMAGE_QMAKE STREQUAL "")
        set(APPIMAGE_QMAKE_LINE "set(ENV{QMAKE} \"${APPIMAGE_QMAKE}\")\n")
    endif()

    file(WRITE "${CMAKE_BINARY_DIR}/appimage_invoke.cmake" "
include(\"${CMAKE_SOURCE_DIR}/cmake/linuxdeploy.cmake\")
set(ENV{NO_STRIP} \"1\")
set(ENV{LINUXDEPLOY_EXCLUDED_LIBRARIES} \"libsybdb.so.5\")
${APPIMAGE_QMAKE_LINE}

build_appimage(
    APP_NAME         \"${PROJECT_NAME}\"
    APP_VERSION      \"${PROJECT_VERSION_SEMVER}\"
    EXECUTABLE       \"${PROJECT_NAME}\"
    ICON             \"${CMAKE_SOURCE_DIR}/data/images/logo.png\"
    APPRUN           \"${CMAKE_SOURCE_DIR}/cmake/apprun.sh\"
    APP_ARCH         \"${CMAKE_SYSTEM_PROCESSOR}\"
)
")
    add_custom_target(appimage ALL
        COMMAND ${CMAKE_COMMAND} -E echo "Building AppImage..."
        COMMAND ${CMAKE_COMMAND} -P "${CMAKE_BINARY_DIR}/appimage_invoke.cmake"
        DEPENDS ${PROJECT_NAME}
    )
endif()
