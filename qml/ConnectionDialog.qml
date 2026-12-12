import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12

Dialog {
    id: connection
    parent: Overlay.overlay
    title: qsTr("Robot connection")
    modal: true
    standardButtons: Dialog.Close
    width: parent ? Math.min(parent.width, 540) : 540
    height: parent ? Math.min(parent.height, 370) : 370
    x: parent ? Math.max(0, (parent.width - width) / 2) : 0
    y: parent ? Math.max(0, (parent.height - height) / 2) : 0
    onOpened: dashboard.discoveryRefreshRequested()

    Timer {
        interval: 1000
        repeat: true
        running: connection.visible && !dashboard.authenticatedMode
        onTriggered: dashboard.discoveryRefreshRequested()
    }

    contentItem: ScrollView {
        id: viewport
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: viewport.availableWidth
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: dashboard.authenticatedMode
                      ? qsTr("TLS mode: start the configured robot. It opens its authenticated connection to AmurCore.")
                      : qsTr("Invite a robot that is looking for this operator station. An invitation is not a connection.")
            }
            ComboBox {
                Layout.fillWidth: true
                visible: !dashboard.authenticatedMode
                enabled: count > 0
                model: dashboard.discoveryEndpoints
                Accessible.name: qsTr("Discovered robot addresses")
                onActivated: endpoint.text = currentText
            }
            TextField {
                id: endpoint
                objectName: "discoveryEndpoint"
                Layout.fillWidth: true
                visible: !dashboard.authenticatedMode
                enabled: !dashboard.authenticatedMode
                placeholderText: qsTr("Robot host or IPv4[:UDP port]")
                Accessible.name: qsTr("Robot discovery endpoint")
                onAccepted: if (invite.enabled) dashboard.requestDiscoveryInvite(text)
            }
            Button {
                id: invite
                objectName: "inviteButton"
                text: qsTr("Send discovery invitation")
                visible: !dashboard.authenticatedMode
                enabled: !dashboard.authenticatedMode && endpoint.text.trim().length > 0
                onClicked: dashboard.requestDiscoveryInvite(endpoint.text)
            }
            Label {
                objectName: "discoveryFeedback"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                text: dashboard.discoveryFeedback
            }
            Button {
                text: qsTr("Manage saved robots…")
                onClicked: {
                    connection.close()
                    dashboard.connectionRequested()
                }
            }
        }
    }
}
