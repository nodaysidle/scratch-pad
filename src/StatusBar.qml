import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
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

    readonly property bool compact: width < 480
    readonly property int barFontSize: Math.max(11, Math.min(13, theme.baseTextSize))
    readonly property bool hasFocusWithin: fileNameButton.activeFocus
        || findButton.activeFocus
        || openButton.activeFocus
        || saveButton.activeFocus
        || fontButton.activeFocus
        || helpButton.activeFocus

    function focusFirstControl() {
        findButton.forceActiveFocus()
    }

    implicitHeight: 32
    height: 32
    color: theme.darkBackground

    TextMetrics {
        id: fileNameMetrics
        font.family: theme.monoFamily
        font.pixelSize: Math.max(11, root.barFontSize - 1)
        text: backend.currentFileName
    }

    // 1px top hairline matching Omarchy muted/selection divider.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: Qt.rgba(theme.muted.r, theme.muted.g, theme.muted.b, 0.25)
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 8
        anchors.topMargin: 1
        spacing: 8

        // Left: save state indicator + filename + transient toast.
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 6

            // Crisp vector state dot: hollow muted for fresh, solid accent for unsaved, solid green for saved.
            Rectangle {
                id: stateDot
                objectName: "stateDot"
                Layout.alignment: Qt.AlignVCenter
                implicitWidth: 8
                implicitHeight: 8
                radius: 4
                color: backend.saveState === "unsaved"
                    ? theme.accent
                    : backend.saveState === "saved"
                        ? theme.green
                        : "transparent"
                border.width: backend.saveState === "fresh" ? 1.5 : 0
                border.color: theme.darkForeground
            }

            Label {
                id: statusLabel
                objectName: "statusLabel"
                Layout.alignment: Qt.AlignVCenter
                text: backend.saveState === "unsaved"
                    ? qsTr("Unsaved")
                    : backend.saveState === "saved"
                        ? qsTr("Saved")
                        : qsTr("Fresh")
                color: backend.saveState === "unsaved"
                    ? theme.foreground
                    : theme.darkForeground
                font.pixelSize: root.barFontSize
                font.weight: backend.saveState === "unsaved" ? Font.Medium : Font.Normal
                maximumLineCount: 1
            }

            Label {
                visible: backend.saveState === "saved" && backend.currentFileName !== ""
                Layout.alignment: Qt.AlignVCenter
                text: "·"
                color: theme.darkForeground
                font.pixelSize: root.barFontSize
                maximumLineCount: 1
            }

            Button {
                id: fileNameButton
                objectName: "fileNameButton"
                visible: backend.saveState === "saved" && backend.currentFileName !== ""
                readonly property int idealWidth: Math.min(360, Math.ceil(fileNameMetrics.advanceWidth) + 12)
                Layout.alignment: Qt.AlignVCenter
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: idealWidth
                Layout.maximumWidth: idealWidth
                implicitHeight: 24
                leftPadding: 4
                rightPadding: 4
                topPadding: 0
                bottomPadding: 0
                topInset: 0
                bottomInset: 0
                flat: true
                Material.roundedScale: theme.smallRadius
                text: backend.currentFileName
                hoverEnabled: true
                ToolTip.visible: hovered && backend.currentFilePath !== ""
                ToolTip.delay: 500
                ToolTip.text: qsTr("Copy path: %1").arg(backend.currentFilePath)
                onClicked: root.copyPathRequested()

                background: Rectangle {
                    radius: theme.smallRadius
                    color: fileNameButton.down
                        ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.85)
                        : fileNameButton.hovered
                            ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.45)
                            : "transparent"
                    border.width: fileNameButton.activeFocus ? 1 : 0
                    border.color: theme.accent
                }

                contentItem: Label {
                    text: fileNameButton.text
                    font.family: theme.monoFamily
                    font.pixelSize: Math.max(11, root.barFontSize - 1)
                    color: fileNameButton.hovered || fileNameButton.activeFocus
                        ? theme.foreground
                        : theme.darkForeground
                    elide: Text.ElideMiddle
                    maximumLineCount: 1
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignLeft
                }
            }

            Label {
                id: toastLabel
                objectName: "toastLabel"
                visible: backend.toastMessage !== ""
                Layout.alignment: Qt.AlignVCenter
                Layout.fillWidth: !(backend.saveState === "saved" && backend.currentFileName !== "")
                Layout.maximumWidth: 220
                text: backend.toastMessage
                color: theme.accent
                font.pixelSize: root.barFontSize
                elide: Text.ElideRight
                maximumLineCount: 1
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredWidth: 0
            }
        }

        // Right: fixed-width minimal ghost action buttons (zero hover layout jitter).
        RowLayout {
            Layout.alignment: Qt.AlignVCenter
            spacing: 2

            Button {
                id: findButton
                objectName: "findButton"
                Layout.preferredWidth: root.compact ? 36 : 48
                Layout.preferredHeight: 24
                padding: 0
                topInset: 0
                bottomInset: 0
                flat: true
                Material.roundedScale: theme.smallRadius
                text: root.compact ? "^F" : qsTr("Find")
                hoverEnabled: true
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: qsTr("Find in note (Ctrl+F)")
                KeyNavigation.right: openButton
                onClicked: root.findRequested()

                background: Rectangle {
                    radius: theme.smallRadius
                    color: findButton.down
                        ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.85)
                        : findButton.hovered
                            ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.45)
                            : "transparent"
                    border.width: findButton.activeFocus ? 1 : 0
                    border.color: theme.accent
                }

                contentItem: Label {
                    text: findButton.text
                    font.family: root.compact ? theme.monoFamily : findButton.font.family
                    font.pixelSize: root.barFontSize
                    color: findButton.hovered || findButton.activeFocus ? theme.foreground : theme.darkForeground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    maximumLineCount: 1
                }
            }

            Button {
                id: openButton
                objectName: "openButton"
                Layout.preferredWidth: root.compact ? 36 : 48
                Layout.preferredHeight: 24
                padding: 0
                topInset: 0
                bottomInset: 0
                flat: true
                Material.roundedScale: theme.smallRadius
                text: root.compact ? "^O" : qsTr("Open")
                hoverEnabled: true
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: qsTr("Open text file (Ctrl+O)")
                KeyNavigation.left: findButton
                KeyNavigation.right: saveButton.enabled ? saveButton : fontButton
                onClicked: root.openRequested()

                background: Rectangle {
                    radius: theme.smallRadius
                    color: openButton.down
                        ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.85)
                        : openButton.hovered
                            ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.45)
                            : "transparent"
                    border.width: openButton.activeFocus ? 1 : 0
                    border.color: theme.accent
                }

                contentItem: Label {
                    text: openButton.text
                    font.family: root.compact ? theme.monoFamily : openButton.font.family
                    font.pixelSize: root.barFontSize
                    color: openButton.hovered || openButton.activeFocus ? theme.foreground : theme.darkForeground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    maximumLineCount: 1
                }
            }

            Button {
                id: saveButton
                objectName: "saveButton"
                enabled: backend.dirty
                Layout.preferredWidth: root.compact ? 36 : 48
                Layout.preferredHeight: 24
                padding: 0
                topInset: 0
                bottomInset: 0
                flat: true
                Material.roundedScale: theme.smallRadius
                text: root.compact ? "^S" : qsTr("Save")
                hoverEnabled: true
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: qsTr("Save note now (Ctrl+S)")
                KeyNavigation.left: openButton
                KeyNavigation.right: fontButton
                onClicked: root.saveRequested()

                background: Rectangle {
                    radius: theme.smallRadius
                    color: !saveButton.enabled
                        ? "transparent"
                        : saveButton.down
                            ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.85)
                            : saveButton.hovered
                                ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.45)
                                : "transparent"
                    border.width: saveButton.activeFocus ? 1 : 0
                    border.color: theme.accent
                }

                contentItem: Label {
                    text: saveButton.text
                    font.family: root.compact ? theme.monoFamily : saveButton.font.family
                    font.pixelSize: root.barFontSize
                    color: !saveButton.enabled
                        ? Qt.rgba(theme.darkForeground.r, theme.darkForeground.g, theme.darkForeground.b, 0.45)
                        : saveButton.hovered || saveButton.activeFocus
                            ? theme.accent
                            : theme.foreground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    maximumLineCount: 1
                }
            }

            component BarAction: Button {
                id: actionButton
                Layout.preferredWidth: 28
                Layout.preferredHeight: 24
                padding: 0
                topInset: 0
                bottomInset: 0
                flat: true
                Material.roundedScale: theme.smallRadius
                hoverEnabled: true
                ToolTip.visible: hovered
                ToolTip.delay: 500

                background: Rectangle {
                    radius: theme.smallRadius
                    color: actionButton.down
                        ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.85)
                        : actionButton.hovered
                            ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.45)
                            : "transparent"
                    border.width: actionButton.activeFocus ? 1 : 0
                    border.color: theme.accent
                }

                contentItem: Label {
                    text: actionButton.text
                    font.family: theme.monoFamily
                    font.pixelSize: root.barFontSize
                    font.weight: Font.Medium
                    color: actionButton.hovered || actionButton.activeFocus ? theme.foreground : theme.darkForeground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    maximumLineCount: 1
                }
            }

            BarAction {
                id: fontButton
                objectName: "fontButton"
                text: "Aa"
                Accessible.name: qsTr("Editor font")
                ToolTip.text: qsTr("Editor font (Ctrl+,)")
                KeyNavigation.left: saveButton.enabled ? saveButton : openButton
                KeyNavigation.right: helpButton
                onClicked: root.fontRequested()
            }

            BarAction {
                id: helpButton
                objectName: "helpButton"
                text: "?"
                ToolTip.text: qsTr("Keyboard shortcuts (F1)")
                KeyNavigation.left: fontButton
                onClicked: root.helpRequested()
            }
        }
    }
}
