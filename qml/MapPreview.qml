import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import AmurCore.MapView 1.0

Dialog {
    id: preview
    parent: Overlay.overlay
    title: qsTr("Occupancy map")
    modal: true
    standardButtons: Dialog.Close
    // QQuickWidget's overlay can transiently resize while focus enters it.
    // Keep the popup sized to its owning dashboard, not its focus overlay.
    property Item viewportHost
    readonly property Item layoutHost: viewportHost || parent
    width: layoutHost ? Math.min(layoutHost.width, 900) : 900
    height: layoutHost ? Math.min(layoutHost.height, 620) : 620
    x: layoutHost ? Math.max(0, (layoutHost.width - width)/2) : 0
    y: layoutHost ? Math.max(0, (layoutHost.height - height)/2) : 0
    property real zoom: 1
    property int selectedDraftWaypoint: -1
    property int waypointMarkerGeneration: 0
    property int coordinateOrdinal: 0
    property string coordinateRevision: ""
    property bool coordinateError: false
    property string pendingClearRevision: ""

    readonly property var selectedDraftPoint: selectedDraftWaypoint >= 0 &&
        selectedDraftWaypoint < dashboard.mapWaypoints.points.length ?
        dashboard.mapWaypoints.points[selectedDraftWaypoint] : null

    function centerOnMapPoint(point) {
        if (!preview.visible || !point || !point.valid || occupancy.status !== Image.Ready ||
                occupancy.paintedWidth <= 0 || occupancy.paintedHeight <= 0)
            return
        viewport.cancelFlick()
        if (preview.zoom === 1)
            preview.zoom = 2.8
        const x = (occupancy.width - occupancy.paintedWidth) / 2 + occupancy.paintedWidth * point.u
        const y = (occupancy.height - occupancy.paintedHeight) / 2 + occupancy.paintedHeight * point.v
        viewport.contentX = Math.max(0, Math.min(viewport.contentWidth - viewport.width,
                                                x - viewport.width / 2))
        viewport.contentY = Math.max(0, Math.min(viewport.contentHeight - viewport.height,
                                                y - viewport.height / 2))
    }

    function cancelCoordinateEdit() {
        coordinateOrdinal = 0
        coordinateRevision = ""
        coordinateError = false
    }

    function draftMarkerAt(scenePoint) {
        const p = viewport.mapFromItem(null, scenePoint.x, scenePoint.y)
        const panelPoint = draftPanel.mapFromItem(null, scenePoint.x, scenePoint.y)
        if (p.x < 0 || p.y < 0 || p.x >= viewport.width || p.y >= viewport.height ||
                (draftPanel.visible && panelPoint.x >= 0 && panelPoint.y >= 0 &&
                 panelPoint.x < draftPanel.width && panelPoint.y < draftPanel.height))
            return -1
        var hit = -1
        // Match paint order: the selected marker is raised, otherwise later
        // delegates are on top. The list still reaches overlapping points.
        for (var i = draftMarkers.count - 1; i >= 0; --i) {
            const marker = draftMarkers.itemAt(i)
            if (!marker || !marker.visible)
                continue
            const radius = marker.width / 2
            const dx = p.x - marker.x - radius
            const dy = p.y - marker.y - radius
            if (dx * dx + dy * dy > radius * radius)
                continue
            if (marker.selected)
                return i
            if (hit < 0)
                hit = i
        }
        return hit
    }

    Connections {
        target: dashboard
        function onMapWaypointsChanged() {
            ++preview.waypointMarkerGeneration
            preview.selectedDraftWaypoint = -1
            preview.cancelCoordinateEdit()
        }
        function onDraftWaypointReordered(ordinal, revision) {
            var index = ordinal - 1
            if (!preview.visible || !draftToggle.checked || dashboard.draftEditRevision !== revision ||
                    index < 0 || index >= dashboard.mapWaypoints.points.length)
                return
            preview.selectedDraftWaypoint = index
            draftList.forceLayout()
            draftList.positionViewAtIndex(index, ListView.Contain)
        }
        function onDraftClearRevisionChanged() {
            if (preview.pendingClearRevision !== dashboard.draftClearRevision)
                preview.pendingClearRevision = ""
        }
        function onDraftCoordinateRevisionChanged() {
            if (preview.coordinateOrdinal > 0 && preview.coordinateRevision !== dashboard.draftCoordinateRevision)
                preview.cancelCoordinateEdit()
        }
    }
    Connections {
        target: dashboard
        function onDraftAppendRevisionChanged() {
            if (preview.coordinateOrdinal < 0 && preview.coordinateRevision !== dashboard.draftAppendRevision)
                preview.cancelCoordinateEdit()
        }
    }
    onClosed: {
        preview.pendingClearRevision = ""
        preview.selectedDraftWaypoint = -1
        preview.cancelCoordinateEdit()
    }
    onSelectedDraftWaypointChanged: {
        if (coordinateOrdinal && coordinateOrdinal !== selectedDraftWaypoint + 1)
            cancelCoordinateEdit()
    }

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
                objectName: "mapZoomIn"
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
            ToolButton {
                id: layersToggle
                objectName: "zoneLayerToggle"
                text: qsTr("Zone layers")
                checkable: true
                enabled: dashboard.mapUrl.toString() !== ""
            }
            ToolButton {
                id: draftToggle
                objectName: "draftWaypointsToggle"
                text: qsTr("Route draft")
                checkable: true
                enabled: dashboard.mapUrl.toString() !== ""
                onCheckedChanged: if (!checked) preview.pendingClearRevision = ""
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
        Label {
            objectName: "navigationStatusText"
            Layout.fillWidth: true
            visible: text.length > 0
            text: dashboard.navigationStatus
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            Accessible.name: qsTr("Navigation status: %1").arg(text)
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#111822"
            Flickable {
                id: viewport
                objectName: "mapViewport"
                anchors.fill: parent
                clip: true
                contentWidth: width * preview.zoom
                contentHeight: height * preview.zoom
                boundsBehavior: Flickable.StopAtBounds
                activeFocusOnTab: true
                enabled: occupancy.status === Image.Ready
                Accessible.name: qsTr("Map viewport")
                Accessible.description: qsTr("When zoomed in, use the arrow keys to pan the map.")
                Keys.onPressed: function(event) {
                    if (!preview.visible || !viewport.activeFocus || occupancy.status !== Image.Ready ||
                            preview.zoom <= 1 || event.modifiers !== Qt.NoModifier)
                        return
                    var dx = 0
                    var dy = 0
                    if (event.key === Qt.Key_Left)
                        dx = -viewport.width / 8
                    else if (event.key === Qt.Key_Right)
                        dx = viewport.width / 8
                    else if (event.key === Qt.Key_Up)
                        dy = -viewport.height / 8
                    else if (event.key === Qt.Key_Down)
                        dy = viewport.height / 8
                    else
                        return
                    viewport.cancelFlick()
                    viewport.contentX = Math.max(0, Math.min(viewport.contentWidth - viewport.width,
                                                          viewport.contentX + dx))
                    viewport.contentY = Math.max(0, Math.min(viewport.contentHeight - viewport.height,
                                                          viewport.contentY + dy))
                    event.accepted = true
                }
                TapHandler {
                    // Passive until a tap is confirmed. Flickable handles drags,
                    // including a drag that starts directly over a marker.
                    gesturePolicy: TapHandler.DragThreshold
                    acceptedButtons: Qt.LeftButton
                    enabled: preview.visible && draftToggle.checked &&
                             occupancy.status === Image.Ready &&
                             preview.coordinateOrdinal === 0 && preview.pendingClearRevision === ""
                    property int pressedMarker: -1
                    property int pressedGeneration: -1
                    property string pressedMap: ""
                    onPressedChanged: if (pressed) {
                        pressedMarker = preview.draftMarkerAt(point.scenePosition)
                        pressedGeneration = preview.waypointMarkerGeneration
                        pressedMap = dashboard.mapUrl.toString()
                    }
                    onTapped: {
                        if (pressedMarker < 0 || pressedGeneration !== preview.waypointMarkerGeneration ||
                                pressedMap !== dashboard.mapUrl.toString() ||
                                preview.draftMarkerAt(eventPoint.scenePosition) !== pressedMarker)
                            return
                        preview.selectedDraftWaypoint = pressedMarker
                        draftList.forceLayout()
                        draftList.positionViewAtIndex(pressedMarker, ListView.Contain)
                    }
                }
                Image {
                    id: occupancy
                    objectName: "occupancyImage"
                    width: viewport.contentWidth
                    height: viewport.contentHeight
                    source: dashboard.mapUrl
                    cache: false
                    smooth: false
                    fillMode: Image.PreserveAspectFit
                }
            }
            Rectangle {
                objectName: "mapViewportFocusRing"
                anchors.fill: viewport
                z: 8
                visible: viewport.activeFocus && occupancy.status === Image.Ready
                color: "transparent"
                border.color: "#b3d6ff"
                border.width: 2
            }
            Item {
                id: rasterGrid
                objectName: "mapRasterGrid"
                anchors.fill: viewport
                clip: true
                readonly property rect raster: zoneOverlay.mapRect
                readonly property real pixelPerMeter: dashboard.mapWidthMeters > 0 ?
                    raster.width / dashboard.mapWidthMeters : 0
                readonly property real spacingMeters: {
                    if (!isFinite(pixelPerMeter) || pixelPerMeter <= 0)
                        return 0
                    const minPixels = Math.max(24, width / 60, height / 60)
                    const targetMeters = Math.max(1, minPixels / pixelPerMeter)
                    if (!isFinite(targetMeters))
                        return 0
                    const decade = Math.pow(10, Math.floor(Math.log(targetMeters) / Math.LN10))
                    const ratio = targetMeters / decade
                    const meters = decade * (ratio <= 1 ? 1 : ratio <= 2 ? 2 : ratio <= 5 ? 5 : 10)
                    return isFinite(meters * pixelPerMeter) && meters * pixelPerMeter >= minPixels - 0.001 ? meters : 0
                }
                readonly property real spacingPixels: spacingMeters > 0 ? spacingMeters * pixelPerMeter : 0
                visible: gridCheck.checked && occupancy.status === Image.Ready &&
                         raster.width > 0 && raster.height > 0 && spacingPixels > 0
                readonly property real leftEdge: Math.max(0, raster.x)
                readonly property real rightEdge: Math.min(width, raster.x + raster.width)
                readonly property real topEdge: Math.max(0, raster.y)
                readonly property real bottomEdge: Math.min(height, raster.y + raster.height)
                // Anchor to the image's lower-left local origin, including its vertical flip.
                readonly property real firstColumn: spacingPixels > 0 ?
                    raster.x + Math.ceil((leftEdge - raster.x) / spacingPixels) * spacingPixels : 0
                readonly property real firstRow: spacingPixels > 0 ?
                    raster.y + raster.height - Math.floor((raster.y + raster.height - topEdge) / spacingPixels) * spacingPixels : 0
                readonly property int columns: !visible || bottomEdge <= topEdge ? 0 :
                    Math.min(64, Math.max(0, 1 + Math.floor((rightEdge - firstColumn) / spacingPixels)))
                readonly property int rows: !visible || rightEdge <= leftEdge ? 0 :
                    Math.min(64, Math.max(0, 1 + Math.floor((bottomEdge - firstRow) / spacingPixels)))
                Repeater {
                    model: rasterGrid.columns
                    Rectangle {
                        x: rasterGrid.firstColumn + index * rasterGrid.spacingPixels
                        y: rasterGrid.topEdge
                        width: 1
                        height: Math.max(0, rasterGrid.bottomEdge - y)
                        color: "#663a7191"
                    }
                }
                Repeater {
                    model: rasterGrid.rows
                    Rectangle {
                        x: rasterGrid.leftEdge
                        y: rasterGrid.firstRow + index * rasterGrid.spacingPixels
                        width: Math.max(0, rasterGrid.rightEdge - x)
                        height: 1
                        color: "#663a7191"
                    }
                }
            }
            MapZoneLayer {
                id: zoneOverlay
                objectName: "mapZoneOverlay"
                anchors.fill: viewport
                visible: occupancy.status === Image.Ready &&
                         dashboard.mapLayers.zones !== undefined && dashboard.mapLayers.zones.length > 0
                mapRect: Qt.rect((occupancy.width-occupancy.paintedWidth)/2-viewport.contentX,
                                 (occupancy.height-occupancy.paintedHeight)/2-viewport.contentY,
                                 occupancy.paintedWidth,occupancy.paintedHeight)
                layers: dashboard.mapLayers
                showContours: outlineCheck.checked
                showFill: fillCheck.checked
                showNames: nameCheck.checked
                showPassages: passageCheck.checked
            }
            Item {
                anchors.fill: viewport
                clip: true
                Rectangle {
                    objectName: "mapPoseMarker"
                    visible: occupancy.status === Image.Ready && dashboard.mapPose.valid
                    width: 12
                    height: width
                    radius: width/2
                    border.color: "white"
                    border.width: 2
                    color: "#0b78d1"
                    x: visible ? zoneOverlay.mapRect.x + zoneOverlay.mapRect.width * dashboard.mapPose.u - width/2 : 0
                    y: visible ? zoneOverlay.mapRect.y + zoneOverlay.mapRect.height * dashboard.mapPose.v - height/2 : 0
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
            Item {
                anchors.fill: viewport
                clip: true
                visible: draftToggle.checked && occupancy.status === Image.Ready
                Item {
                    objectName: "draftOrderOverlay"
                    anchors.fill: parent
                    // Only connect adjacent draft entries, not a Nav2 path.
                    Repeater {
                        model: dashboard.mapWaypoints.points
                        delegate: Rectangle {
                            objectName: "draftOrderLeg" + modelData.ordinal
                            readonly property var points: dashboard.mapWaypoints.points
                            readonly property var nextPoint: index + 1 < points.length ? points[index + 1] : null
                            readonly property bool adjacent: modelData.valid && nextPoint !== null &&
                                nextPoint.valid && nextPoint.ordinal === modelData.ordinal + 1
                            readonly property real dx: adjacent ? zoneOverlay.mapRect.width *
                                (nextPoint.u - modelData.u) : 0
                            readonly property real dy: adjacent ? zoneOverlay.mapRect.height *
                                (nextPoint.v - modelData.v) : 0
                            visible: adjacent && width > 0
                            x: adjacent ? zoneOverlay.mapRect.x + zoneOverlay.mapRect.width * modelData.u : 0
                            y: adjacent ? zoneOverlay.mapRect.y + zoneOverlay.mapRect.height * modelData.v - height/2 : 0
                            width: Math.sqrt(dx*dx + dy*dy)
                            height: 3
                            color: "#9468c8"
                            transformOrigin: Item.Left
                            rotation: adjacent ? Math.atan2(dy, dx) * 180 / Math.PI : 0
                        }
                    }
                }
                Repeater {
                    id: draftMarkers
                    objectName: "draftWaypointMarkers"
                    model: dashboard.mapWaypoints.points
                    delegate: Rectangle {
                        objectName: "draftWaypointMarker" + modelData.ordinal
                        property bool selected: index === preview.selectedDraftWaypoint
                        visible: modelData.valid
                        width: selected ? 26 : 20
                        height: width
                        radius: width/2
                        x: visible ? zoneOverlay.mapRect.x + zoneOverlay.mapRect.width * modelData.u - width/2 : 0
                        y: visible ? zoneOverlay.mapRect.y + zoneOverlay.mapRect.height * modelData.v - height/2 : 0
                        z: selected ? 1 : 0
                        color: selected ? "#ffb943" : "#7335ab"
                        border.color: "white"
                        border.width: 1
                        Text {
                            anchors.centerIn: parent
                            text: modelData.ordinal
                            color: parent.selected ? "black" : "white"
                            font.pixelSize: 10
                        }
                    }
                }
            }
            Button {
                objectName: "locateRobotButton"
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 7
                text: qsTr("Locate robot")
                enabled: preview.visible && occupancy.status === Image.Ready &&
                         occupancy.paintedWidth > 0 && occupancy.paintedHeight > 0 &&
                         dashboard.mapPose.valid
                onClicked: preview.centerOnMapPoint(dashboard.mapPose)
            }
            // A passive scale uses the actual painted raster width (not the viewport
            // or the underlying grid resolution alone), including aspect-fit and zoom.
            Rectangle {
                id: mapScale
                objectName: "mapScale"
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 7
                color: "#d8111822"
                radius: 3
                width: Math.max(scaleLabel.implicitWidth, scaleLine.width) + 16
                height: scaleLabel.implicitHeight + 17
                readonly property real metersPerPixel: occupancy.paintedWidth > 0 ?
                    dashboard.mapWidthMeters / occupancy.paintedWidth : 0
                readonly property real availablePixels: Math.min(112, viewport.width / 3, occupancy.paintedWidth * 0.85)
                readonly property real distanceMeters: {
                    var target = availablePixels * metersPerPixel
                    if (!isFinite(target) || target < 0.01 || target > 10000000 || availablePixels < 30)
                        return 0
                    var factor = Math.pow(10, Math.floor(Math.log(target) / Math.LN10))
                    var ratio = target / factor
                    return (ratio >= 5 ? 5 : (ratio >= 2 ? 2 : 1)) * factor
                }
                visible: occupancy.status === Image.Ready && distanceMeters > 0
                Label {
                    id: scaleLabel
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    anchors.topMargin: 3
                    color: "white"
                    textFormat: Text.PlainText
                    text: !mapScale.visible ? "" : mapScale.distanceMeters >= 1000
                        ? qsTr("%1 km").arg(Math.round(mapScale.distanceMeters / 1000))
                        : mapScale.distanceMeters < 1
                          ? qsTr("%1 cm").arg(Math.round(mapScale.distanceMeters * 100))
                          : qsTr("%1 m").arg(Math.round(mapScale.distanceMeters))
                    Accessible.name: qsTr("Map scale: %1").arg(text)
                }
                Rectangle {
                    objectName: "mapScaleLine"
                    id: scaleLine
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 6
                    width: mapScale.visible ? mapScale.distanceMeters / mapScale.metersPerPixel : 0
                    height: 2
                    color: "white"
                    Rectangle { anchors.left: parent.left; anchors.bottom: parent.bottom; width: 2; height: 5; color: "white" }
                    Rectangle { anchors.right: parent.right; anchors.bottom: parent.bottom; width: 2; height: 5; color: "white" }
                }
            }
            HoverHandler {
                id: mapPointer
                enabled: preview.visible && occupancy.status === Image.Ready
            }
            Label {
                objectName: "mapCursorCoordinates"
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: 7
                anchors.bottomMargin: mapScale.visible ? mapScale.height + 12 : 7
                padding: 5
                color: "white"
                textFormat: Text.PlainText
                readonly property var sample: {
                    if (!mapPointer.hovered || !mapPointer.enabled || viewport.moving)
                        return {}
                    const bounds = zoneOverlay.mapRect
                    const pos = mapPointer.point.position
                    if (bounds.width <= 0 || bounds.height <= 0)
                        return {}
                    return dashboard.mapCoordinateAt((pos.x - bounds.x) / bounds.width,
                                                     (pos.y - bounds.y) / bounds.height,
                                                     dashboard.mapCoordinateFrame)
                }
                visible: sample.x !== undefined && sample.y !== undefined
                text: visible ? qsTr("Map cursor: X %1 m, Y %2 m")
                    .arg(Number(sample.x).toFixed(2)).arg(Number(sample.y).toFixed(2)) : ""
                background: Rectangle { color: "#d8111822"; radius: 3 }
            }
            MouseArea {
                anchors.fill: viewport
                acceptedButtons: Qt.RightButton
                enabled: preview.visible && draftToggle.checked && preview.coordinateOrdinal < 0 &&
                         occupancy.status === Image.Ready
                onClicked: {
                    const bounds = zoneOverlay.mapRect
                    if (bounds.width <= 0 || bounds.height <= 0)
                        return
                    const point = dashboard.draftPointFromMap(
                        (mouse.x - bounds.x) / bounds.width,
                        (mouse.y - bounds.y) / bounds.height, preview.coordinateRevision)
                    if (point.x === undefined || point.y === undefined)
                        return
                    coordinateX.text = String(point.x)
                    coordinateY.text = String(point.y)
                    preview.coordinateError = false
                }
            }
            Pane {
                id: draftPanel
                objectName: "draftWaypointsPanel"
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.margins: 6
                visible: draftToggle.checked && draftToggle.enabled
                width: Math.max(0, Math.min(224, viewport.width - 12))
                padding: 6
                ColumnLayout {
                    width: parent.width
                    spacing: 4
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: qsTr("Local route draft")
                        }
                        Button {
                            objectName: "locateDraftPointButton"
                            text: qsTr("Locate point")
                            enabled: preview.visible && draftPanel.visible &&
                                     preview.selectedDraftPoint !== null && preview.selectedDraftPoint.valid &&
                                     occupancy.status === Image.Ready
                            onClicked: {
                                if (enabled)
                                    preview.centerOnMapPoint(preview.selectedDraftPoint)
                            }
                        }
                    }
                    RowLayout {
                        Button {
                            objectName: "undoDraftEdit"
                            text: qsTr("Undo")
                            enabled: dashboard.draftUndoRevision !== ""
                            onClicked: {
                                if (preview.visible && draftToggle.checked && enabled) {
                                    dashboard.requestDraftHistory(false,dashboard.draftUndoRevision)
                                    preview.cancelCoordinateEdit()
                                }
                            }
                        }
                        Button {
                            objectName: "redoDraftEdit"
                            text: qsTr("Redo")
                            enabled: dashboard.draftRedoRevision !== ""
                            onClicked: {
                                if (preview.visible && draftToggle.checked && enabled) {
                                    dashboard.requestDraftHistory(true,dashboard.draftRedoRevision)
                                    preview.cancelCoordinateEdit()
                                }
                            }
                        }
                    }
                    Button {
                        objectName: "clearDraft"
                        text: qsTr("Clear draft…")
                        visible: preview.pendingClearRevision === ""
                        enabled: dashboard.draftClearRevision !== "" && preview.coordinateOrdinal === 0
                        onClicked: {
                            if (preview.visible && draftToggle.checked && enabled)
                                preview.pendingClearRevision = dashboard.draftClearRevision
                        }
                    }
                    ColumnLayout {
                        visible: preview.pendingClearRevision !== ""
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Remove all %1 draft points?").arg(dashboard.mapWaypoints.points.length)
                            wrapMode: Text.WordWrap
                        }
                        RowLayout {
                            Button {
                                objectName: "confirmClearDraft"
                                text: qsTr("Clear")
                                enabled: preview.pendingClearRevision !== "" &&
                                         preview.pendingClearRevision === dashboard.draftClearRevision
                                onClicked: {
                                    if (!preview.visible || !draftToggle.checked || !enabled)
                                        return
                                    const confirmed = preview.pendingClearRevision
                                    preview.pendingClearRevision = ""
                                    dashboard.requestDraftClear(confirmed)
                                }
                            }
                            Button {
                                objectName: "cancelClearDraft"
                                text: qsTr("Cancel")
                                onClicked: preview.pendingClearRevision = ""
                            }
                        }
                    }
                    Label {
                        visible: dashboard.mapWaypoints.points.length === 0
                        text: qsTr("No waypoints in the draft")
                    }
                    ListView {
                        id: draftList
                        objectName: "draftWaypointsList"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(0, Math.min(contentHeight, 140, viewport.height - 128))
                        clip: true
                        model: dashboard.mapWaypoints.points
                        currentIndex: preview.selectedDraftWaypoint
                        delegate: ItemDelegate {
                            objectName: "draftWaypointRow" + modelData.ordinal
                            width: draftList.width
                            text: qsTr("%1: X=%2 Y=%3").arg(modelData.ordinal)
                                                      .arg(modelData.x.toFixed(2)).arg(modelData.y.toFixed(2))
                            highlighted: index === preview.selectedDraftWaypoint
                            onClicked: preview.selectedDraftWaypoint = index
                        }
                    }
                    RowLayout {
                        Button {
                            objectName: "moveDraftWaypointUp"
                            text: qsTr("Move up")
                            enabled: preview.selectedDraftWaypoint > 0 &&
                                     dashboard.draftEditRevision !== ""
                            onClicked: {
                                if (preview.visible && enabled)
                                    dashboard.requestDraftWaypointReorder(
                                        preview.selectedDraftWaypoint + 1, -1, dashboard.draftEditRevision)
                            }
                        }
                        Button {
                            objectName: "moveDraftWaypointDown"
                            text: qsTr("Move down")
                            enabled: preview.selectedDraftWaypoint >= 0 &&
                                     preview.selectedDraftWaypoint + 1 < dashboard.mapWaypoints.points.length &&
                                     dashboard.draftEditRevision !== ""
                            onClicked: {
                                if (preview.visible && enabled)
                                    dashboard.requestDraftWaypointReorder(
                                        preview.selectedDraftWaypoint + 1, 1, dashboard.draftEditRevision)
                            }
                        }
                    }
                    Button {
                        objectName: "removeDraftWaypoint"
                        text: qsTr("Remove from draft")
                        enabled: preview.selectedDraftWaypoint >= 0 &&
                                 preview.selectedDraftWaypoint < dashboard.mapWaypoints.points.length &&
                                 dashboard.draftEditRevision !== ""
                        onClicked: {
                            if (preview.visible && enabled)
                                dashboard.requestDraftWaypointRemove(
                                    preview.selectedDraftWaypoint + 1, dashboard.draftEditRevision)
                        }
                    }
                    Button {
                        objectName: "appendDraftWaypoint"
                        text: qsTr("Add point to draft")
                        enabled: dashboard.draftAppendRevision !== ""
                        onClicked: {
                            if (!preview.visible || !enabled)
                                return
                            preview.coordinateOrdinal = -1
                            preview.coordinateRevision = dashboard.draftAppendRevision
                            preview.coordinateError = false
                            coordinateX.text = ""
                            coordinateY.text = ""
                            coordinateX.forceActiveFocus()
                        }
                    }
                    Button {
                        objectName: "editDraftCoordinate"
                        text: qsTr("Edit coordinates")
                        enabled: preview.selectedDraftWaypoint >= 0 &&
                                 preview.selectedDraftWaypoint < dashboard.mapWaypoints.points.length &&
                                 dashboard.draftEditRevision !== ""
                        onClicked: {
                            if (!preview.visible || !enabled)
                                return
                            const row = dashboard.mapWaypoints.points[preview.selectedDraftWaypoint]
                            preview.coordinateRevision = dashboard.draftCoordinateRevision
                            preview.coordinateOrdinal = row.ordinal
                            preview.coordinateError = false
                            coordinateX.text = String(row.x)
                            coordinateY.text = String(row.y)
                        }
                    }
                    ColumnLayout {
                        visible: preview.coordinateOrdinal !== 0
                        spacing: 2
                        Label {
                            Layout.fillWidth: true
                            visible: preview.coordinateOrdinal < 0
                            wrapMode: Text.WordWrap
                            text: qsTr("Right-click the map to fill X and Y.")
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            TextField {
                                id: coordinateX
                                objectName: "draftCoordinateX"
                                Layout.fillWidth: true
                                Accessible.name: qsTr("Map X coordinate")
                                placeholderText: "X, m"
                                validator: DoubleValidator { locale: "C" }
                            }
                            TextField {
                                id: coordinateY
                                objectName: "draftCoordinateY"
                                Layout.fillWidth: true
                                Accessible.name: qsTr("Map Y coordinate")
                                placeholderText: "Y, m"
                                validator: DoubleValidator { locale: "C" }
                            }
                        }
                        RowLayout {
                            Button {
                                objectName: "applyDraftCoordinate"
                                text: qsTr("Apply to draft")
                                enabled: coordinateX.acceptableInput && coordinateY.acceptableInput &&
                                         preview.coordinateRevision !== ""
                                onClicked: {
                                    if (!preview.visible || !preview.coordinateOrdinal || !enabled)
                                        return
                                    // Keep the fields active if map bounds reject these coordinates.
                                    const x = Number(coordinateX.text)
                                    const y = Number(coordinateY.text)
                                    const accepted = preview.coordinateOrdinal < 0
                                        ? dashboard.requestDraftWaypointAppend(x,y,preview.coordinateRevision)
                                        : dashboard.requestDraftWaypointEdit(preview.coordinateOrdinal,x,y,preview.coordinateRevision)
                                    if (accepted)
                                        preview.cancelCoordinateEdit()
                                    else
                                        preview.coordinateError = true
                                }
                            }
                            Button {
                                text: qsTr("Cancel")
                                onClicked: preview.cancelCoordinateEdit()
                            }
                        }
                        Label {
                            visible: preview.coordinateError
                            text: qsTr("Enter coordinates within the visible map.")
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                        }
                    }
                    Label {
                        visible: dashboard.mapWaypoints.more
                        text: qsTr("Showing the first 128 waypoints")
                    }
                }
            }
            Pane {
                objectName: "zoneLayerPanel"
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 6
                visible: layersToggle.checked
                padding: 6
                ColumnLayout {
                    spacing: 0
                    CheckBox { id: outlineCheck; objectName: "zoneContours"; text: qsTr("Contours"); checked: true }
                    CheckBox { id: fillCheck; objectName: "zoneFill"; text: qsTr("Fill"); checked: true }
                    CheckBox { id: nameCheck; objectName: "zoneNames"; text: qsTr("Names"); checked: true }
                    CheckBox { id: passageCheck; objectName: "zonePassages"; text: qsTr("Passages"); checked: true }
                    CheckBox { id: gridCheck; objectName: "mapRasterGridToggle"; text: qsTr("Metric raster grid") }
                    Label {
                        visible: rasterGrid.visible
                        text: qsTr("Grid spacing: %1 m").arg(rasterGrid.spacingMeters)
                        textFormat: Text.PlainText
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
            text: draftToggle.checked ?
                qsTr("Lines show draft order, not a planned path. Use Waypoints and tasks to send.") :
                qsTr("Changes here only affect the local draft. Use Waypoints and tasks to send.")
        }
    }
}
