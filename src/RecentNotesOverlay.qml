import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: root
    objectName: "recentNotesOverlay"

    signal noteSelected(string fileName)
    signal overlayClosed()

    property bool openWhenReady: false
    property string filterText: ""
    readonly property bool hasInputFocus: filterInput.activeFocus

    function copyInput() {
        if (filterInput.selectedText.length > 0)
            filterInput.copy()
    }

    function pasteInput() {
        filterInput.paste()
    }

    readonly property var filteredNotes: backend.recentNotes
    function highlighted(value) {
        const query = filterText.trim()
        const at = query ? value.toLowerCase().indexOf(query.toLowerCase()) : -1
        function escape(text) {
            return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
        }
        if (at < 0)
            return escape(value)
        return escape(value.slice(0, at)) + "<b><u>" + escape(value.slice(at, at + query.length)) +
                "</u></b>" + escape(value.slice(at + query.length))
    }
    Timer {
        id: debounce
        interval: 110
        onTriggered: backend.searchNotes(root.filterText)
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(540, Overlay.overlay ? Math.max(300, Overlay.overlay.width - 36) : 540)
    height: Math.min(440, Overlay.overlay ? Math.max(168, Overlay.overlay.height - 36) : 440)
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

    onAboutToShow: filterInput.clear()
    onOpened: {
        notesList.currentIndex = root.filteredNotes.length > 0 ? 0 : -1
        filterInput.forceActiveFocus()
    }

    onClosed: {
        openWhenReady = false
        debounce.stop()
        backend.cancelSearch()
        root.overlayClosed()
    }

    onFilteredNotesChanged: {
        if (openWhenReady && !backend.searching && !debounce.running && opened) {
            openWhenReady = false
            if (filteredNotes.length > 0) {
                notesList.currentIndex = 0
                Qt.callLater(function() { if (root.opened) root.openCurrentNote() })
            }
        }
        if (filteredNotes.length === 0) {
            notesList.currentIndex = -1
        } else if (notesList.currentIndex < 0 || notesList.currentIndex >= filteredNotes.length) {
            notesList.currentIndex = 0
        }
    }

    function openCurrentNote() {
        if (debounce.running || backend.searching) {
            openWhenReady = true
            return
        }
        if (filteredNotes.length === 0 || notesList.currentIndex < 0 || notesList.currentIndex >= filteredNotes.length)
            return
        let chosen = filteredNotes[notesList.currentIndex].fileName
        root.close()
        root.noteSelected(chosen)
    }

    contentItem: ColumnLayout {
        spacing: 0
        LayoutMirroring.enabled: translator.rtl
        LayoutMirroring.childrenInherit: true

        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Escape
                || ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_P)) {
                root.close()
                event.accepted = true
            }
        }

        // Top search bar.
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 46

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 12
                spacing: 8

                Label {
                    text: qsTr("Recent Notes")
                    color: theme.accent
                    font.pixelSize: Math.max(12, theme.baseTextSize)
                    font.bold: true
                }

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30

                    Label {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: filterInput.text.length === 0
                        text: qsTr("Search all notes…")
                        color: theme.muted
                        font.pixelSize: Math.max(12, theme.baseTextSize)
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }

                    TextInput {
                        id: filterInput
                        objectName: "recentFilterInput"
                        anchors.fill: parent
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.foreground
                        selectionColor: theme.selection
                        selectedTextColor: theme.selectionForeground
                        font.pixelSize: Math.max(12, theme.baseTextSize)
                        selectByMouse: true
                        clip: true

                        Accessible.name: qsTr("Search all notes")
                        onTextChanged: {
                            root.openWhenReady = false
                            root.filterText = text
                            if (root.opened)
                                debounce.restart()
                        }

                        Keys.onUpPressed: function(event) {
                            if (notesList.count > 0) {
                                notesList.currentIndex = (notesList.currentIndex - 1 + notesList.count) % notesList.count
                                notesList.positionViewAtIndex(notesList.currentIndex, ListView.Contain)
                            }
                            event.accepted = true
                        }

                        Keys.onDownPressed: function(event) {
                            if (notesList.count > 0) {
                                notesList.currentIndex = (notesList.currentIndex + 1) % notesList.count
                                notesList.positionViewAtIndex(notesList.currentIndex, ListView.Contain)
                            }
                            event.accepted = true
                        }

                        Keys.onReturnPressed: function(event) {
                            root.openCurrentNote()
                            event.accepted = true
                        }

                        Keys.onEnterPressed: function(event) {
                            root.openCurrentNote()
                            event.accepted = true
                        }

                        Keys.onEscapePressed: function(event) {
                            root.close()
                            event.accepted = true
                        }

                        Keys.onPressed: function(event) {
                            if (event.key === Qt.Key_B && (event.modifiers & Qt.ControlModifier)
                                && notesList.currentIndex >= 0 && !debounce.running) {
                                backend.togglePin(root.filteredNotes[notesList.currentIndex].fileName)
                                event.accepted = true
                                return
                            }
                            let cleanMods = event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier | Qt.AltModifier | Qt.MetaModifier)
                            if (cleanMods === Qt.MetaModifier && event.key === Qt.Key_C) {
                                root.copyInput()
                                event.accepted = true
                                return
                            }
                            if (cleanMods === Qt.MetaModifier && event.key === Qt.Key_V) {
                                root.pasteInput()
                                event.accepted = true
                                return
                            }
                            if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_P) {
                                root.close()
                                event.accepted = true
                            }
                        }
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

        // Notes list + empty state.
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: notesList
                objectName: "recentNotesList"
                anchors.fill: parent
                anchors.margins: 8
                clip: true
                spacing: 4
                visible: !debounce.running
                model: root.filteredNotes
                highlightMoveDuration: 0
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                delegate: Rectangle {
                    id: rowDelegate
                    required property int index
                    required property var modelData

                    readonly property bool selected: ListView.isCurrentItem
                    width: ListView.view ? ListView.view.width : 0
                    height: Math.max(62, theme.baseTextSize * 4 + 15)
                    radius: theme.smallRadius
                    color: selected
                        ? theme.selection
                        : rowMouse.containsMouse
                            ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.35)
                            : "transparent"

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 42
                        anchors.topMargin: 6
                        anchors.bottomMargin: 6
                        spacing: 2

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                Layout.fillWidth: true
                                textFormat: Text.StyledText
                                text: root.highlighted(rowDelegate.modelData.title || rowDelegate.modelData.fileName)
                                color: rowDelegate.selected ? theme.selectionForeground : theme.foreground
                                font.pixelSize: Math.max(12, theme.baseTextSize)
                                font.bold: true
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }

                            Label {
                                text: rowDelegate.modelData.dateLabel || ""
                                color: rowDelegate.selected
                                    ? Qt.rgba(theme.selectionForeground.r, theme.selectionForeground.g, theme.selectionForeground.b, 0.8)
                                    : theme.muted
                                font.pixelSize: Math.max(10, theme.baseTextSize - 1)
                                maximumLineCount: 1
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: (rowDelegate.modelData.snippet || "") !== ""
                            textFormat: Text.StyledText
                            text: root.highlighted(rowDelegate.modelData.snippet || "")
                            color: rowDelegate.selected
                                ? Qt.rgba(theme.selectionForeground.r, theme.selectionForeground.g, theme.selectionForeground.b, 0.85)
                                : theme.darkForeground
                            font.pixelSize: Math.max(11, theme.baseTextSize - 1)
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }

                        Label {
                            Layout.fillWidth: true
                            textFormat: Text.StyledText
                            text: root.highlighted(rowDelegate.modelData.fileName || "")
                            color: rowDelegate.selected
                                ? Qt.rgba(theme.selectionForeground.r, theme.selectionForeground.g, theme.selectionForeground.b, 0.72)
                                : theme.muted
                            font.family: theme.monoFamily
                            font.pixelSize: Math.max(10, theme.baseTextSize - 2)
                            elide: Text.ElideMiddle
                            maximumLineCount: 1
                        }
                    }

                    Accessible.role: Accessible.ListItem
                    Accessible.name: modelData.title + " " + modelData.snippet
                    Accessible.selected: selected
                    Accessible.onPressAction: {
                        notesList.currentIndex = rowDelegate.index
                        root.openCurrentNote()
                    }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            notesList.currentIndex = rowDelegate.index
                            root.openCurrentNote()
                        }
                    }
                    ToolButton {
                        id: pinButton
                        objectName: "pinButton"
                        anchors.right: parent.right
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        width: 32
                        height: 32
                        padding: 0
                        focusPolicy: Qt.NoFocus
                        Accessible.name: rowDelegate.modelData.pinned ? qsTr("Unpin") : qsTr("Pin")
                        ToolTip.visible: hovered
                        ToolTip.text: Accessible.name + " (Ctrl+B)"
                        onClicked: backend.togglePin(rowDelegate.modelData.fileName)
                        contentItem: Label {
                            text: rowDelegate.modelData.pinned ? "★" : "☆"
                            font.pixelSize: 18
                            color: rowDelegate.modelData.pinned || pinButton.hovered ? theme.accent : theme.darkForeground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            Label {
                objectName: "recentEmptyLabel"
                anchors.centerIn: parent
                width: parent.width - 40
                visible: debounce.running || notesList.count === 0
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: theme.muted
                font.pixelSize: Math.max(12, theme.baseTextSize)
                textFormat: Text.PlainText
                text: debounce.running || backend.searching ? qsTr("Searching…")
                    : root.filterText ? qsTr("No matching notes") : qsTr("No saved notes in %1 yet").arg(backend.notesFolder)
            }
        }

        // Bottom hint strip.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 28
            color: theme.darkBackground
            radius: theme.radius

            // Square off top corners of the footer inside rounded popup.
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: Math.max(1, theme.radius)
                color: theme.darkBackground
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: theme.selection
            }

            Label {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                verticalAlignment: Text.AlignVCenter
                text: qsTr("↑↓ Navigate · Enter Open · Ctrl+B Pin · Esc Close")
                color: theme.muted
                font.pixelSize: Math.max(10, theme.baseTextSize - 1)
                elide: Text.ElideRight
                maximumLineCount: 1
            }
        }
    }
}
