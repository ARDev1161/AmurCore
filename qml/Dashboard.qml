import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12

Rectangle {
    id: scene
    color: "#101722"
    implicitWidth: 960
    implicitHeight: 600

    StatusDetails {
        id: batteryDialog
        objectName: "batteryDetailsDialog"
        title: qsTr("Battery details")
        details: dashboard.batteryDetails
    }
    StatusDetails {
        id: baseDialog
        objectName: "baseDetailsDialog"
        title: qsTr("Base details")
        details: {
            var summary = dashboard.baseStatus
            var diagnostic = dashboard.baseDetails
            // The existing formatter begins the live diagnostic with a status
            // line; the summary contains that status plus measured velocities.
            var newline = diagnostic.indexOf("\n")
            var first = newline < 0 ? diagnostic : diagnostic.slice(0, newline)
            if (first !== "" && (summary === first || summary.indexOf(first + " | ") === 0))
                diagnostic = newline < 0 ? "" : diagnostic.slice(newline + 1)
            return summary && diagnostic ? summary + "\n" + diagnostic :
                   summary || diagnostic || qsTr("No base data")
        }
    }
    StatusDetails {
        id: robotDialog
        objectName: "robotDetailsDialog"
        title: qsTr("Robot info")
        details: dashboard.robotDetails
    }

    Timer {
        running: robotDialog.visible
        repeat: true
        interval: 500
        onTriggered: dashboard.robotInfoRequested()
    }

    StatusDetails {
        id: joystickInput
        objectName: "joystickInputDialog"
        title: qsTr("Joystick input")
        details: dashboard.joystickInputDetails || qsTr("No current joystick input.")
        onAboutToShow: dashboard.setJoystickInputVisible(true)
        onAboutToHide: dashboard.setJoystickInputVisible(false)
    }

    StatusDetails {
        id: savedJoystickProfiles
        objectName: "savedJoystickProfilesDialog"
        title: qsTr("Saved joystick profiles")
        details: dashboard.savedJoystickProfiles
        onAboutToShow: dashboard.savedJoystickProfilesRequested()
    }

    StatusDetails {
        id: videoDialog
        objectName: "videoDetailsDialog"
        title: qsTr("Video details")
        details: {
            var advertised = dashboard.videoFormat || qsTr("No camera format reported")
            if (dashboard.videoFormat && dashboard.videoEncoderTarget)
                advertised += "\n" + dashboard.videoEncoderTarget
            return advertised + "\n\n" + (dashboard.cameraReception || qsTr("Camera frames are arriving"))
        }
    }

    ConnectionDialog {
        id: discovery
        objectName: "connectionDialog"
    }

    MapPreview {
        id: mapPreview
        objectName: "mapPreviewDialog"
        viewportHost: scene
    }

    Timer {
        interval: 500
        repeat: true
        triggeredOnStart: true
        // The map already refreshes the same snapshot while open.
        running: scene.visible && !mapPreview.visible
        onTriggered: dashboard.navigationSummaryRefreshRequested()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: actions.columns === 3 ? 6 : 8

        RowLayout {
            Layout.fillWidth: true
            Label {
                objectName: "robotStatusText"
                text: dashboard.robotStatus
                color: "#f4f7fb"
                font.bold: true
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Button {
                objectName: "batteryButton"
                text: qsTr("Battery %1").arg(dashboard.batteryText)
                Accessible.name: qsTr("Show battery details: %1").arg(dashboard.batteryText)
                onClicked: batteryDialog.open()
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 3
                    color: "#526171"
                    Rectangle {
                        width: parent.width * Math.max(0, dashboard.batteryFraction)
                        height: parent.height
                        color: dashboard.batteryCharging ? "#ffd074" :
                               dashboard.batteryFraction < .15 ? "#fb8276" : "#65d4a6"
                    }
                }
            }
        }

        GridLayout {
            id: actions
            Layout.fillWidth: true

            // With two columns, the extra action row can push Base details
            // below the window when the navigation summary is visible.
            // Use the translated buttons' natural widths, not fixed strings.
            readonly property real availableWidth: Math.max(0, scene.width - 24)
            readonly property real compactWidth: Math.max(connectAction.implicitWidth, infoAction.implicitWidth)
                                                 + Math.max(mapAction.implicitWidth, setupAction.implicitWidth)
                                                 + joystickAction.implicitWidth + 2 * columnSpacing
            columns: scene.width >= 620 ? 5
                     : compactWidth <= availableWidth ? 3 : 2
            Button {
                Layout.fillWidth: true
                id: connectAction
                objectName: "connectionButton"
                text: qsTr("Connect")
                onClicked: discovery.open()
            }
            Button {
                id: mapAction
                objectName: "navigationButton"
                Layout.fillWidth: true
                text: qsTr("Map and navigation")
                onClicked: mapPreview.open()
            }
            Button {
                Layout.fillWidth: true
                id: joystickAction
                objectName: "joystickSettingsButton"
                text: qsTr("Joystick")
                onClicked: dashboard.joystickRequested()
            }
            Button {
                Layout.fillWidth: true
                id: infoAction
                objectName: "robotInfoButton"
                text: qsTr("Robot info")
                onClicked: {
                    dashboard.robotInfoRequested()
                    robotDialog.open()
                }
            }
            Button {
                Layout.fillWidth: true
                id: setupAction
                text: qsTr("Camera setup")
                onClicked: dashboard.calibrationRequested()
            }
        }

        Label {
            objectName: "dashboardNavigationStatus"
            Layout.fillWidth: true
            visible: dashboard.navigationStatus.length > 0
            text: qsTr("Workstation navigation: %1").arg(dashboard.navigationStatus)
            color: "#ced7e3"
            textFormat: Text.PlainText
            elide: Text.ElideRight
            Accessible.name: text
        }

        RowLayout {
            Layout.fillWidth: true
            ComboBox {
                objectName: "videoSourceSelector"
                Layout.fillWidth: true
                Layout.maximumWidth: 320
                model: dashboard.videoSources
                currentIndex: dashboard.activeVideoSource
                enabled: count > 1
                Accessible.name: qsTr("Video source")
                onActivated: dashboard.requestVideoSource(index)
            }
            Label {
                Layout.fillWidth: true
                text: dashboard.videoFormat
                color: "#ced7e3"
                elide: Text.ElideRight
            }
            Button {
                objectName: "videoDetailsButton"
                text: qsTr("Video details")
                onClicked: videoDialog.open()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Label {
                objectName: "joystickStatusText"
                Layout.fillWidth: true
                text: dashboard.joystickStatus
                textFormat: Text.PlainText
                color: "#ced7e3"
                elide: Text.ElideRight
                Accessible.name: text
            }
            Button {
                objectName: "joystickInputButton"
                text: qsTr("Input monitor")
                onClicked: joystickInput.open()
            }
            Button {
                objectName: "savedJoystickProfilesButton"
                text: qsTr("Saved profiles")
                Accessible.name: qsTr("View saved joystick profiles")
                onClicked: savedJoystickProfiles.open()
            }
        }

        Label {
            objectName: "localDeadmanStatusText"
            Layout.fillWidth: true
            text: dashboard.localDeadmanStatus
            textFormat: Text.PlainText
            color: "#ced7e3"
            elide: Text.ElideRight
            Accessible.name: text
            Accessible.description: qsTr("Local input only. This does not show permission to drive.")
        }

        Label {
            objectName: "leaseObservationText"
            Layout.fillWidth: true
            text: dashboard.leaseObservation
            textFormat: Text.PlainText
            color: "#ced7e3"
            elide: Text.ElideRight
            Accessible.name: text
            Accessible.description: qsTr("Last robot report only. This does not show permission to drive.")
        }

        Rectangle {
            objectName: "videoViewport"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 60
            color: "#080e16"
            border.color: "#334357"
            radius: 6
            clip: true
            Image {
                objectName: "videoImage"
                anchors.fill: parent
                anchors.margins: 1
                source: dashboard.frameUrl
                fillMode: Image.PreserveAspectFit
                cache: false
            }
            Rectangle {
                anchors.fill: parent
                visible: cameraNotice.visible
                color: "#a6080e16"
            }
            Label {
                id: cameraNotice
                objectName: "cameraReceptionNotice"
                anchors.centerIn: parent
                width: Math.max(0, parent.width - 24)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                visible: dashboard.cameraReception !== "" || dashboard.frameUrl.toString() === ""
                color: "#e4edf7"
                text: dashboard.cameraReception || qsTr("No camera image")
                Accessible.name: text
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                color: "#ced7e3"
                text: dashboard.baseStatus
                textFormat: Text.PlainText
                elide: Text.ElideRight
                Accessible.description: dashboard.baseDetails
                ToolTip.visible: baseHover.containsMouse && dashboard.baseDetails !== ""
                ToolTip.text: dashboard.baseDetails
                MouseArea { id: baseHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
            }
            Button {
                objectName: "baseDetailsButton"
                text: qsTr("Base details")
                onClicked: baseDialog.open()
            }
        }
    }
}
