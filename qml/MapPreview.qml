import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12

Dialog {
    id: preview
    parent: Overlay.overlay
    title: qsTr("Occupancy map")
    modal: true
    standardButtons: Dialog.Close
    width: parent ? Math.min(parent.width, 900) : 900
    height: parent ? Math.min(parent.height, 620) : 620
    x: parent ? Math.max(0, (parent.width - width)/2) : 0
    y: parent ? Math.max(0, (parent.height - height)/2) : 0
    property real zoom: 1

    onOpened: dashboard.mapPreviewRefreshRequested()
    Timer {
        interval: 200
        repeat: true
        running: preview.visible
        onTriggered: dashboard.mapPreviewRefreshRequested()
    }

    contentItem: ColumnLayout {
        RowLayout {
            Layout.fillWidth: true
            Button {
                text: qsTr("−")
                Accessible.name: qsTr("Zoom out")
                enabled: preview.zoom > 1
                onClicked: preview.zoom = Math.max(1, preview.zoom / 1.4)
            }
            Button {
                text: qsTr("+")
                Accessible.name: qsTr("Zoom in")
                enabled: preview.zoom < 6 && dashboard.mapUrl.toString() !== ""
                onClicked: preview.zoom = Math.min(6, preview.zoom * 1.4)
            }
            Button {
                text: qsTr("Fit")
                onClicked: {
                    preview.zoom = 1
                    viewport.contentX = 0
                    viewport.contentY = 0
                }
            }
            Item { Layout.fillWidth: true }
            Button {
                objectName: "legacyNavigationButton"
                text: qsTr("Waypoints and tasks")
                onClicked: {
                    preview.close()
                    dashboard.navigationRequested()
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#111822"
            Flickable {
                id: viewport
                anchors.fill: parent
                clip: true
                contentWidth: width * preview.zoom
                contentHeight: height * preview.zoom
                boundsBehavior: Flickable.StopAtBounds
                Image {
                    id: occupancy
                    objectName: "occupancyImage"
                    width: viewport.contentWidth
                    height: viewport.contentHeight
                    source: dashboard.mapUrl
                    cache: false
                    smooth: false
                    fillMode: Image.PreserveAspectFit
                    Rectangle {
                        objectName: "mapPoseMarker"
                        visible: occupancy.status === Image.Ready && dashboard.mapPose.valid
                        width: 12
                        height: width
                        radius: width / 2
                        border.color: "white"
                        border.width: 2
                        color: "#0b78d1"
                        x: visible ? (occupancy.width - occupancy.paintedWidth)/2 +
                                     occupancy.paintedWidth * dashboard.mapPose.u - width/2 : 0
                        y: visible ? (occupancy.height - occupancy.paintedHeight)/2 +
                                     occupancy.paintedHeight * dashboard.mapPose.v - height/2 : 0
                        rotation: visible && dashboard.mapPose.heading ? dashboard.mapPose.degrees : 0
                        Rectangle {
                            visible: parent.visible && dashboard.mapPose.heading
                            x: parent.width - 1
                            anchors.verticalCenter: parent.verticalCenter
                            width: 9
                            height: 4
                            radius: 2
                            color: "#0b78d1"
                            border.color: "white"
                        }
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                visible: dashboard.mapUrl.toString() === ""
                text: qsTr("No valid occupancy map")
                color: "white"
            }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: qsTr("Read-only preview of the latest received map. Use the navigation window for zone layers and commands.")
        }
    }
}
