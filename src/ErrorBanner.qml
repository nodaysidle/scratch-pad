import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "errorBanner"
    signal retryClicked()
    signal dismissClicked()
    signal resolveRequested(bool overwrite)
    visible: backend.errorMessage !== ""
    implicitHeight: visible ? content.implicitHeight + 12 : 0
    color: Qt.rgba(theme.red.r, theme.red.g, theme.red.b, 0.12)

    component Action: Basic.Button {
        id: button
        font.pixelSize: Math.max(12, Math.min(15, theme.baseTextSize))
        horizontalPadding: 7
        implicitHeight: 28
        palette.buttonText: theme.foreground
        background: Rectangle {
            color: button.hovered ? theme.selection : theme.darkBackground
            border.width: 1
            border.color: button.activeFocus ? theme.accent : theme.muted
            radius: theme.smallRadius
        }
    }
    ColumnLayout {
        id: content
        width: parent.width - 24
        x: 12
        y: 6
        spacing: 4
        Basic.Label {
            objectName: "errorMessage"
            Layout.fillWidth: true
            text: backend.errorMessage
            textFormat: Text.PlainText
            color: theme.foreground
            font.pixelSize: Math.max(12, theme.baseTextSize)
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            Accessible.role: Accessible.AlertMessage
            ToolTip.visible: hover.hovered
            ToolTip.text: text
            HoverHandler { id: hover }
        }
        Flow {
            Layout.fillWidth: true
            Layout.preferredHeight: implicitHeight
            spacing: 4
            Action {
                objectName: "retryButton"
                visible: backend.hasRetry && !backend.conflict
                text: qsTr("Retry")
                onClicked: root.retryClicked()
            }
            Action {
                visible: backend.dirty && !backend.conflict
                text: qsTr("Copy note")
                onClicked: backend.copyDraft()
            }
            Action {
                visible: backend.dirty
                text: qsTr("Save a copy")
                onClicked: backend.requestCopy()
            }
            Action {
                visible: backend.conflict
                text: qsTr("Reload")
                onClicked: root.resolveRequested(false)
            }
            Action {
                visible: backend.conflict
                text: qsTr("Overwrite")
                onClicked: root.resolveRequested(true)
            }
            Action {
                objectName: "dismissButton"
                visible: !backend.conflict
                text: qsTr("Dismiss")
                onClicked: root.dismissClicked()
            }
        }
    }
}
