import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: root
    objectName: "fontPopup"
    parent: Overlay.overlay
    width: Math.min(344, parent.width - 16)
    height: Math.min(302, parent.height - 48)
    x: translator.rtl ? 8 : parent.width - width - 8
    y: parent.height - height - 40
    padding: 8
    modal: true
    dim: false
    focus: true
    closePolicy: Popup.CloseOnPressOutside

    readonly property int uiSize: Math.max(12, Math.min(14, theme.baseTextSize))
    property bool cancelled: false
    function cancelPreview() {
        cancelled = true
        close()
    }
    property var families: []
    readonly property var matches: {
        const query = search.text.trim().toLowerCase()
        return query ? families.filter(name => name.toLowerCase().includes(query)) : families
    }

    function copyInput() {
        if (search.activeFocus)
            search.copy()
        else if (sizeBox.activeFocus)
            sizeBox.input.copy()
    }

    function pasteInput() {
        if (search.activeFocus)
            search.paste()
        else if (sizeBox.activeFocus)
            sizeBox.input.paste()
    }

    function showCurrentFont() {
        search.clear()
        fonts.currentIndex = Math.max(0, families.indexOf(theme.editorFontFamily))
        fonts.positionViewAtIndex(fonts.currentIndex, fonts.height < 90 ? ListView.Beginning : ListView.Center)
        search.forceActiveFocus()
    }

    onAboutToShow: {
        // The system fixed font can be a generic alias absent from Qt's list.
        cancelled = false
        theme.beginFontPreview()
        families = theme.fontChoices(monoOnly.checked)
    }
    onOpened: showCurrentFont()
    onAboutToHide: theme.endFontPreview(!cancelled)

    background: Rectangle {
        color: theme.lighterBackground
        border.color: theme.selection
        radius: theme.radius
    }

    contentItem: ColumnLayout {
        spacing: 6
        LayoutMirroring.enabled: translator.rtl
        LayoutMirroring.childrenInherit: true

        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Escape) {
                root.cancelPreview()
                event.accepted = true
            } else if (event.key === Qt.Key_Comma && (event.modifiers & Qt.ControlModifier)) {
                root.close()
                event.accepted = true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Basic.TextField {
                id: search
                objectName: "fontSearch"
                Accessible.name: qsTr("Search fonts…")
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: 32
                leftPadding: 9
                rightPadding: 9
                font.pixelSize: root.uiSize
                placeholderText: qsTr("Search fonts…")
                placeholderTextColor: theme.darkForeground
                color: theme.foreground
                selectionColor: theme.selection
                selectedTextColor: theme.selectionForeground
                background: Rectangle {
                    radius: theme.smallRadius
                    color: theme.background
                    border.color: search.activeFocus ? theme.accent : theme.selection
                }
                Keys.onDownPressed: fonts.incrementCurrentIndex()
                Keys.onUpPressed: fonts.decrementCurrentIndex()
                onAccepted: {
                    if (fonts.currentIndex >= 0) {
                        theme.setEditorFontFamily(root.matches[fonts.currentIndex])
                        root.close()
                    }
                }
            }

            Basic.Button {
                id: monoOnly
                objectName: "monoOnly"
                checkable: true
                text: qsTr("Mono")
                Accessible.name: qsTr("Monospace only")
                ToolTip.visible: hovered
                ToolTip.text: Accessible.name
                Layout.preferredHeight: 32
                palette.buttonText: checked ? theme.accentForeground : theme.foreground
                background: Rectangle {
                    color: monoOnly.checked ? theme.accent : theme.darkBackground
                    radius: theme.smallRadius
                    border.width: monoOnly.activeFocus ? 1 : 0
                    border.color: theme.accent
                }
                onToggled: {
                    root.families = theme.fontChoices(checked)
                    search.forceActiveFocus()
                }
            }
        }

        ListView {
            id: fonts
            objectName: "fontList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.matches
            onModelChanged: currentIndex = count ? 0 : -1
            highlightMoveDuration: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: ItemDelegate {
                id: row
                required property int index
                required property string modelData
                readonly property bool chosen: modelData === theme.editorFontFamily
                width: ListView.view.width
                height: 30
                text: modelData === theme.monoFamily ? qsTr("System · %1").arg(modelData) : modelData
                horizontalPadding: 10
                verticalPadding: 0
                focusPolicy: Qt.NoFocus
                highlighted: ListView.isCurrentItem
                onClicked: {
                    fonts.currentIndex = index
                    theme.setEditorFontFamily(modelData)
                }

                background: Rectangle {
                    radius: theme.smallRadius
                    color: row.highlighted ? theme.selection
                        : row.hovered ? theme.darkBackground : "transparent"
                }
                contentItem: RowLayout {
                    Label {
                        Layout.fillWidth: true
                        text: row.text
                        elide: Text.ElideRight
                        font.pixelSize: root.uiSize
                        font.bold: row.chosen
                        color: row.highlighted ? theme.selectionForeground : theme.foreground
                    }
                    Label {
                        text: "Aa 0O 1l"
                        font.family: row.modelData
                        font.pixelSize: root.uiSize + 2
                        color: row.highlighted ? theme.selectionForeground : theme.darkForeground
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                visible: fonts.count === 0
                text: qsTr("No matching fonts")
                font.pixelSize: root.uiSize
                color: theme.darkForeground
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Label {
                text: qsTr("Size (px)")
                color: theme.darkForeground
                font.pixelSize: root.uiSize
            }

            SpinBox {
                id: sizeBox
                objectName: "fontSize"
                readonly property TextInput input: contentItem as TextInput
                Accessible.name: qsTr("Size (px)")
                Layout.preferredWidth: 104
                Layout.preferredHeight: 32
                verticalPadding: 0
                font.pixelSize: root.uiSize
                from: 9
                to: 32
                value: theme.editorFontSize
                editable: true
                onValueModified: theme.setEditorFontSize(value)
                background: Rectangle {
                    color: theme.background
                    border.color: sizeBox.activeFocus ? theme.accent : theme.selection
                    radius: theme.smallRadius
                }
            }

            Item { Layout.fillWidth: true }

            component ActionButton: Basic.Button {
                id: button
                Layout.preferredHeight: 32
                horizontalPadding: 10
                font.pixelSize: root.uiSize
                palette.buttonText: theme.foreground
                palette.brightText: theme.accentForeground
                background: Rectangle {
                    radius: theme.smallRadius
                    color: button.highlighted ? theme.accent
                        : button.hovered || button.down ? theme.selection : "transparent"
                    border.color: button.visualFocus ? theme.foreground : "transparent"
                }
            }

            ActionButton {
                objectName: "resetFontButton"
                text: qsTr("Reset")
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: qsTr("Use Omarchy defaults")
                onClicked: {
                    monoOnly.checked = false
                    root.families = theme.fontChoices(false)
                    theme.resetEditorFont()
                    root.showCurrentFont()
                }
            }

            ActionButton {
                objectName: "doneFontButton"
                text: qsTr("Done")
                highlighted: true
                onClicked: root.close()
            }
        }
    }
}
