import QtQuick 2.12
import QtQuick.Controls 2.12

Dialog {
    id: detailsDialog
    property string details
    parent: Overlay.overlay
    x: parent ? Math.max(0, (parent.width - width) / 2) : 0
    y: parent ? Math.max(0, (parent.height - height) / 2) : 0
    width: parent ? Math.min(parent.width, 520) : 520
    height: parent ? Math.min(parent.height, 420) : 420
    modal: true
    standardButtons: Dialog.Close

    contentItem: ScrollView {
        clip: true
        contentWidth: availableWidth
        TextArea {
            objectName: "detailsText"
            text: detailsDialog.details
            readOnly: true
            selectByMouse: true
            wrapMode: TextEdit.Wrap
            textFormat: TextEdit.PlainText
        }
    }
}
