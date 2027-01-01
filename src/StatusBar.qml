import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "statusBar"
    signal findRequested()
    signal openRequested()
    signal saveRequested()
    signal fontRequested()
    signal helpRequested()
    signal copyPathRequested()
    signal recentRequested()

    readonly property bool compact: width < 500 || theme.baseTextSize > 16
    readonly property int barFontSize: Math.max(12, Math.min(16, theme.baseTextSize))
    readonly property bool hasFocusWithin: actions.activeFocus || fileNameButton.activeFocus || recentButton.activeFocus
    function focusFirstControl() { findButton.forceActiveFocus() }

    implicitHeight: Math.max(32, barFontSize + 20)
    color: theme.darkBackground

    component Action: Basic.Button {
        id: button
        property string hint: ""
        property string symbol: ""
        readonly property bool iconOnly: root.compact && symbol !== "" && theme.hasIcon(symbol)
        Layout.preferredHeight: root.height - 4
        Layout.preferredWidth: root.compact ? 31 : Math.max(32, implicitWidth)
        horizontalPadding: root.compact ? 1 : 8
        verticalPadding: 0
        hoverEnabled: true
        font.pixelSize: root.barFontSize
        palette.buttonText: activeFocus || hovered ? theme.foreground : theme.darkForeground
        opacity: enabled ? 1 : 0.48
        display: iconOnly ? Basic.AbstractButton.IconOnly : Basic.AbstractButton.TextOnly
        icon.name: iconOnly ? symbol : ""
        icon.width: 16
        icon.height: 16
        icon.color: palette.buttonText
        Accessible.name: hint
        ToolTip.visible: hovered || visualFocus
        ToolTip.delay: 500
        ToolTip.text: hint
        background: Rectangle {
            color: button.down || button.hovered ? theme.selection : "transparent"
            radius: theme.smallRadius
            border.width: button.activeFocus ? 1 : 0
            border.color: theme.accent
        }
    }

    Rectangle {
        width: parent.width
        height: 1
        color: Qt.rgba(theme.muted.r, theme.muted.g, theme.muted.b, 0.25)
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: root.compact ? 7 : 12
        anchors.rightMargin: 5
        spacing: 5

        Rectangle {
            objectName: "stateDot"
            implicitWidth: 8
            implicitHeight: 8
            radius: 4
            color: backend.dirty ? theme.accent : backend.saveState === "saved" ? theme.green : "transparent"
            border.width: backend.saveState === "fresh" ? 1 : 0
            border.color: theme.darkForeground
        }
        Basic.Label {
            objectName: "statusLabel"
            text: backend.dirty ? qsTr("Unsaved") : backend.saveState === "saved" ? qsTr("Saved") : qsTr("Fresh")
            color: backend.dirty ? theme.foreground : theme.darkForeground
            font.pixelSize: root.barFontSize
            Layout.maximumWidth: root.compact ? 82 : implicitWidth
            elide: Text.ElideRight
            ToolTip.visible: statusHover.hovered
            ToolTip.text: qsTr("Saves after 10 seconds, on focus loss and on close")
            HoverHandler { id: statusHover }
        }

        // Only this region may shrink. A toast must never displace a control.
        Item {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.fillHeight: true
            clip: true
            Action {
                id: recentButton
                objectName: "recentButton"
                visible: backend.hasNotes && backend.saveState === "fresh" && !backend.external && !toast.visible
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(parent.width, implicitWidth)
                height: root.height - 4
                text: root.compact ? qsTr("Recent") : qsTr("Recent") + "  Ctrl+P"
                hint: qsTr("Open recent notes")
                onClicked: root.recentRequested()
            }
            Action {
                id: fileNameButton
                objectName: "fileNameButton"
                visible: backend.currentFileName !== "" && !toast.visible
                anchors.verticalCenter: parent.verticalCenter
                height: root.height - 4
                width: Math.min(parent.width, label.implicitWidth + 10)
                horizontalPadding: 4
                hint: qsTr("Copy path: %1").arg(backend.currentFilePath)
                onClicked: root.copyPathRequested()
                contentItem: Basic.Label {
                    id: label
                    text: (backend.external && !root.compact ? qsTr("File") + " · " : "") +
                          (root.compact && !backend.external ? backend.currentFileName.replace(/^\d{2}-\d{2}-\d{4}-/, "") : backend.currentFileName)
                    textFormat: Text.PlainText
                    font.family: theme.monoFamily
                    font.pixelSize: root.barFontSize - 1
                    color: fileNameButton.hovered || fileNameButton.activeFocus ? theme.foreground : theme.darkForeground
                    elide: Text.ElideMiddle
                    verticalAlignment: Text.AlignVCenter
                }
            }
            Basic.Label {
                id: toast
                objectName: "toastLabel"
                anchors.fill: parent
                visible: backend.toastMessage !== ""
                text: backend.toastMessage
                textFormat: Text.PlainText
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
                color: theme.accent
                font.pixelSize: root.barFontSize
            }
        }
        FocusScope {
            id: actions
            implicitWidth: buttons.implicitWidth
            implicitHeight: buttons.implicitHeight
            RowLayout {
                id: buttons
                spacing: 1
                Action {
                    id: findButton
                    objectName: "findButton"
                    symbol: "edit-find"
                    text: root.compact ? "^F" : qsTr("Find")
                    hint: qsTr("Find in note (Ctrl+F)")
                    KeyNavigation.right: openButton
                    onClicked: root.findRequested()
                }
                Action {
                    id: openButton
                    objectName: "openButton"
                    symbol: "document-open"
                    text: root.compact ? "^O" : qsTr("Open")
                    hint: qsTr("Open text file (Ctrl+O)")
                    KeyNavigation.right: saveButton.enabled ? saveButton : fontButton
                    onClicked: root.openRequested()
                }
                Action {
                    id: saveButton
                    objectName: "saveButton"
                    symbol: "document-save"
                    enabled: backend.dirty
                    text: root.compact ? "^S" : qsTr("Save")
                    hint: qsTr("Save note now (Ctrl+S)")
                    KeyNavigation.right: fontButton
                    onClicked: root.saveRequested()
                }
                Action {
                    id: fontButton
                    objectName: "fontButton"
                    text: "Aa"
                    hint: qsTr("Editor font (Ctrl+,)")
                    KeyNavigation.left: saveButton.enabled ? saveButton : openButton
                    KeyNavigation.right: helpButton
                    onClicked: root.fontRequested()
                }
                Action {
                    id: helpButton
                    objectName: "helpButton"
                    text: "?"
                    hint: qsTr("Keyboard shortcuts (F1)")
                    onClicked: root.helpRequested()
                }
            }
        }
    }
}
