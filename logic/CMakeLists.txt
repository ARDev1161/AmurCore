project(LogicCore LANGUAGES CXX)

get_directory_property(IS_SUBPROJECT PARENT_DIRECTORY)

set(LOGIC_SOURCES
    movements.cpp movements.h
    system.cpp    system.h
    logic.cpp     logic.h

    mapwidget.h mapwidget.cpp
    navdialog.h   navdialog.cpp
    navdialog.ui

    robotinfodialog.h   robotinfodialog.cpp
    robotinfodialog.ui

    speechwidget.h speechwidget.cpp
    chatwidget.h chatwidget.cpp
    audioreceiver.h audioreceiver.cpp
    robotaudiowidget.h robotaudiowidget.cpp
)

add_library(${PROJECT_NAME}
            STATIC
            ${LOGIC_SOURCES}
           )

target_include_directories(${PROJECT_NAME}
    PUBLIC
        ${CMAKE_SOURCE_DIR}
        ${CMAKE_BINARY_DIR}
)

target_link_libraries(${PROJECT_NAME} PRIVATE
                    JoystickHandler
                    AMURProtos
                    ${OpenCV_LIBS}
                    Qt${QT_VERSION_MAJOR}::Widgets
                    Qt${QT_VERSION_MAJOR}::Network
                )
amurcore_use_gstreamer(${PROJECT_NAME})
