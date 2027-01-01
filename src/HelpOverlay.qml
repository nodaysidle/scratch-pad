import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: root
    objectName: "helpOverlay"

    signal overlayClosed()

    anchors.centerIn: Overlay.overlay
    width: Math.min(540, Overlay.overlay ? Math.max(300, Overlay.overlay.width - 32) : 540)
    height: Math.min(480, Overlay.overlay ? Math.max(168, Overlay.overlay.height - 32) : 480)
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle {
        color: Qt.rgba(theme.darkerBackground.r, theme.darkerBackground.g, theme.darkerBackground.b, 0.65)
    }

    background: Rectangle {
        color: theme.lighterBackground
        border.width: 1
        border.color: theme.selection
        radius: theme.radius
    }

    onOpened: { scroll.contentY = 0; helpContent.forceActiveFocus() }
    onClosed: root.overlayClosed()

    contentItem: ColumnLayout {
        id: helpContent
        spacing: 0
        focus: true
        LayoutMirroring.enabled: translator.rtl
        LayoutMirroring.childrenInherit: true

        Keys.onPressed: function(event) {
            const bottom = Math.max(0, scroll.contentHeight - scroll.height)
            const steps = {}
            steps[Qt.Key_Up] = -32
            steps[Qt.Key_Down] = 32
            steps[Qt.Key_PageUp] = -scroll.height * 0.85
            steps[Qt.Key_PageDown] = scroll.height * 0.85
            steps[Qt.Key_Home] = -bottom
            steps[Qt.Key_End] = bottom
            if (event.key in steps) {
                scroll.contentY = Math.min(bottom, Math.max(0, scroll.contentY + steps[event.key]))
                event.accepted = true
                return
            }
            if (event.key === Qt.Key_Escape
                || event.key === Qt.Key_F1
                || ((event.modifiers & Qt.ControlModifier)
                    && (event.key === Qt.Key_Question || event.key === Qt.Key_Slash))) {
                root.close()
                event.accepted = true
            }
        }

        // Header bar.
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 42

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 10
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Keyboard Shortcuts")
                    color: theme.brightForeground
                    font.pixelSize: Math.max(13, theme.baseTextSize + 1)
                    font.bold: true
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Button {
                    id: closeHelpButton
                    Accessible.name: qsTr("Close help")
                    objectName: "closeHelpButton"
                    Layout.preferredWidth: 26
                    Layout.preferredHeight: 26
                    padding: 0
                    topInset: 0
                    bottomInset: 0
                    focusPolicy: Qt.NoFocus
                    Material.roundedScale: theme.smallRadius
                    text: "×"
                    onClicked: root.close()

                    background: Rectangle {
                        radius: theme.smallRadius
                        color: closeHelpButton.down
                            ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.85)
                            : closeHelpButton.hovered
                                ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.5)
                                : "transparent"
                    }

                    contentItem: Label {
                        text: closeHelpButton.text
                        font.pixelSize: Math.max(14, theme.baseTextSize + 2)
                        color: closeHelpButton.hovered ? theme.foreground : theme.muted
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: theme.selection
            }
        }

        // Scrollable shortcut table so it remains readable even in a 360x200 tile.
        Flickable {
            id: scroll
            objectName: "helpScroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: shortcutList.implicitHeight + 24
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AlwaysOn }

            ColumnLayout {
                id: shortcutList
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 8

                Repeater {
                    model: [
                        { keys: "Ctrl+S", action: qsTr("Save note now") },
                        { keys: "Ctrl+Shift+S", action: qsTr("Copy saved file path") },
                        { keys: "Ctrl+N", action: qsTr("New fresh note") },
                        { keys: "Ctrl+P", action: qsTr("Open recent notes") },
                        { keys: "Ctrl+O", action: qsTr("Open text file") },
                        { keys: "Ctrl+Shift+O", action: qsTr("Import as a new note") },
                        { keys: "Ctrl+Alt+O", action: qsTr("Replace contents from file") },
                        { keys: "Ctrl+Alt+S", action: qsTr("Save a copy") },
                        { keys: "Ctrl+Shift+E", action: qsTr("Open containing folder") },
                        { keys: "Ctrl+Shift+D", action: qsTr("Choose notes folder") },
                        { keys: "Ctrl+Alt+D", action: qsTr("Restore default folder") },
                        { keys: "Ctrl+Shift+F", action: qsTr("Toggle focus mode") },
                        { keys: "Ctrl+Return", action: qsTr("Toggle checkbox") },
                        { keys: "Ctrl+T", action: qsTr("Insert date and time") },
                        { keys: "Ctrl+D", action: qsTr("Duplicate line or selection") },
                        { keys: "Alt+↑ / ↓", action: qsTr("Move lines") },
                        { keys: "Ctrl+B", action: qsTr("Pin or unpin in Recent Notes") },
                        { keys: "Alt+C", action: qsTr("Match case") },
                        { keys: "F3 / Shift+F3", action: qsTr("Next or previous match in find") },
                        { keys: "Ctrl+Z / Ctrl+Shift+Z", action: qsTr("Undo or redo") },
                        { keys: "PgUp / PgDn", action: qsTr("Scroll shortcuts") },
                        { keys: "Ctrl+F", action: qsTr("Find in note") },
                        { keys: "Enter / Shift+Enter", action: qsTr("Next or previous match in find") },
                        { keys: "Super+C / Ctrl+C", action: qsTr("Copy selection or entire note") },
                        { keys: "Super+V / Ctrl+V", action: qsTr("Paste from clipboard") },
                        { keys: "Ctrl+Shift+C", action: qsTr("Copy entire note") },
                        { keys: "Tab / Shift+Tab", action: qsTr("Indent or outdent lines") },
                        { keys: "Ctrl+= / - / 0", action: qsTr("Zoom text in, out, or reset") },
                        { keys: "Ctrl+,", action: qsTr("Editor font") },
                        { keys: "F6", action: qsTr("Switch focus between editor and status bar") },
                        { keys: "F1 / Ctrl+?", action: qsTr("Show or hide keyboard shortcuts") },
                        { keys: "Ctrl+Q / Ctrl+W", action: qsTr("Save and close window") },
                        { keys: "Esc", action: qsTr("Close overlay, find bar, or error banner") }
                    ]

                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 16

                        Label {
                            Layout.preferredWidth: Math.min(
                                Math.round(root.width * 0.44),
                                Math.max(180, Math.round(theme.baseTextSize * 13.5))
                            )
                            Layout.alignment: Qt.AlignTop
                            text: modelData.keys
                            color: theme.accent
                            font.family: theme.monoFamily
                            font.pixelSize: Math.max(11, theme.baseTextSize)
                            font.bold: true
                            wrapMode: Text.Wrap
                        }

                        Label {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            text: modelData.action
                            color: theme.foreground
                            font.pixelSize: Math.max(11, theme.baseTextSize)
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
