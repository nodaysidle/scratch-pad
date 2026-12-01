import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: root
    objectName: "confirmDialog"

    signal confirmed()
    signal cancelled()

    property string titleText: ""
    property string messageText: ""
    property string confirmLabel: qsTr("Confirm")
    property string cancelLabel: qsTr("Cancel")
    property bool _didConfirm: false

    function openPrompt(title, message, confirmText, cancelText) {
        titleText = title || ""
        messageText = message || ""
        confirmLabel = confirmText || qsTr("Confirm")
        cancelLabel = cancelText || qsTr("Cancel")
        _didConfirm = false
        open()
    }

    function acceptAndClose() {
        _didConfirm = true
        backend.autosavePaused = false
        close()
        confirmed()
    }

    function cancelAndClose() {
        _didConfirm = false
        backend.autosavePaused = false
        close()
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(420, Overlay.overlay ? Math.max(300, Overlay.overlay.width - 36) : 420)
    modal: true
    focus: true
    padding: 20
    closePolicy: Popup.NoAutoClose

    Overlay.modal: Rectangle {
        color: Qt.rgba(theme.darkerBackground.r, theme.darkerBackground.g, theme.darkerBackground.b, 0.65)
    }

    background: Rectangle {
        color: theme.lighterBackground
        border.width: 1
        border.color: theme.selection
        radius: theme.radius
    }

    onAboutToShow: {
        backend.autosavePaused = true
    }

    onOpened: {
        backend.autosavePaused = true
        cancelButton.forceActiveFocus()
    }

    onAboutToHide: {
        backend.autosavePaused = false
    }

    Component.onCompleted: {
        backend.autosavePaused = root.opened
    }

    Component.onDestruction: {
        backend.autosavePaused = false
    }

    onClosed: {
        backend.autosavePaused = false
        if (!_didConfirm)
            cancelled()
        _didConfirm = false
    }

    contentItem: ColumnLayout {
        spacing: 14
        LayoutMirroring.enabled: translator.rtl
        LayoutMirroring.childrenInherit: true

        Keys.onEscapePressed: root.cancelAndClose()

        Label {
            objectName: "confirmTitle"
            visible: root.titleText !== ""
            Layout.fillWidth: true
            text: root.titleText
            color: theme.brightForeground
            font.pixelSize: Math.max(14, theme.baseTextSize + 2)
            font.bold: true
            wrapMode: Text.Wrap
        }

        Label {
            objectName: "confirmMessage"
            Layout.fillWidth: true
            text: root.messageText
            color: theme.foreground
            font.pixelSize: Math.max(12, theme.baseTextSize)
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8

            Item { Layout.fillWidth: true }

            Button {
                id: cancelButton
                objectName: "confirmCancelButton"
                implicitHeight: 32
                leftPadding: 14
                rightPadding: 14
                topPadding: 0
                bottomPadding: 0
                topInset: 0
                bottomInset: 0
                text: root.cancelLabel
                Material.roundedScale: theme.smallRadius
                KeyNavigation.tab: confirmButton
                KeyNavigation.backtab: confirmButton
                KeyNavigation.right: confirmButton
                onClicked: root.cancelAndClose()
                Keys.onReturnPressed: root.cancelAndClose()
                Keys.onEnterPressed: root.cancelAndClose()
                Keys.onEscapePressed: root.cancelAndClose()

                background: Rectangle {
                    radius: theme.smallRadius
                    color: cancelButton.down
                        ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.85)
                        : cancelButton.hovered
                            ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.45)
                            : theme.background
                    border.width: cancelButton.activeFocus ? 2 : 1
                    border.color: cancelButton.activeFocus ? theme.accent : theme.selection
                }

                contentItem: Label {
                    text: cancelButton.text
                    font.pixelSize: Math.max(12, theme.baseTextSize)
                    color: theme.foreground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }

            Button {
                id: confirmButton
                objectName: "confirmAcceptButton"
                implicitHeight: 32
                leftPadding: 14
                rightPadding: 14
                topPadding: 0
                bottomPadding: 0
                topInset: 0
                bottomInset: 0
                text: root.confirmLabel
                highlighted: true
                Material.roundedScale: theme.smallRadius
                KeyNavigation.tab: cancelButton
                KeyNavigation.backtab: cancelButton
                KeyNavigation.left: cancelButton
                onClicked: root.acceptAndClose()
                Keys.onReturnPressed: root.acceptAndClose()
                Keys.onEnterPressed: root.acceptAndClose()
                Keys.onEscapePressed: root.cancelAndClose()

                background: Rectangle {
                    radius: theme.smallRadius
                    color: confirmButton.down
                        ? Qt.darker(theme.accent, 1.15)
                        : confirmButton.hovered
                            ? Qt.lighter(theme.accent, 1.08)
                            : theme.accent
                    border.width: confirmButton.activeFocus ? 2 : 0
                    border.color: theme.brightForeground
                }

                contentItem: Label {
                    text: confirmButton.text
                    font.pixelSize: Math.max(12, theme.baseTextSize)
                    font.weight: Font.Medium
                    color: theme.accentForeground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
