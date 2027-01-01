import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "findBar"

    signal searchRequested(string query, bool caseSensitive)
    signal matchActivated(int start, int end)
    signal closed(bool focusMatch, int start, int end)

    property bool caseSensitive: false
    property var matches: []
    property int currentIndex: -1
    readonly property string query: findInput.text
    readonly property int matchCount: matches ? matches.length : 0
    readonly property bool noMatchError: query !== "" && matchCount === 0
    readonly property int barFontSize: Math.max(12, Math.min(14, theme.baseTextSize))
    readonly property bool hasInputFocus: findInput.activeFocus

    function focusInput() {
        findInput.forceActiveFocus()
    }

    function copyInput() {
        if (findInput.selectedText.length > 0)
            findInput.copy()
    }

    function pasteInput() {
        findInput.paste()
    }

    function openWithQuery(initialQuery) {
        visible = true
        let changed = false
        if (initialQuery !== undefined && initialQuery !== null && initialQuery !== "") {
            if (findInput.text !== initialQuery) {
                findInput.text = initialQuery
                changed = true
            }
        }
        findInput.forceActiveFocus()
        findInput.selectAll()
        if (!changed) {
            root.searchRequested(findInput.text, root.caseSensitive)
        }
    }

    function setMatches(newMatches, preferredPos, activateMatch) {
        matches = newMatches || []
        if (matches.length === 0) {
            currentIndex = -1
            return
        }
        let targetIdx = 0
        if (preferredPos !== undefined && preferredPos >= 0) {
            for (let i = 0; i < matches.length; ++i) {
                if (matches[i].start >= preferredPos) {
                    targetIdx = i
                    break
                }
            }
        }
        currentIndex = targetIdx
        if (activateMatch) {
            let m = matches[currentIndex]
            root.matchActivated(m.start, m.end)
        }
    }

    function stepNext() {
        if (matchCount === 0)
            return
        currentIndex = (currentIndex + 1) % matchCount
        let m = matches[currentIndex]
        root.matchActivated(m.start, m.end)
    }

    function stepPrevious() {
        if (matchCount === 0)
            return
        currentIndex = (currentIndex - 1 + matchCount) % matchCount
        let m = matches[currentIndex]
        root.matchActivated(m.start, m.end)
    }

    function closeAndFocusMatch() {
        if (!visible)
            return
        let hasActive = currentIndex >= 0 && currentIndex < matchCount
        let startPos = hasActive ? matches[currentIndex].start : -1
        let endPos = hasActive ? matches[currentIndex].end : -1
        visible = false
        root.closed(hasActive, startPos, endPos)
    }

    function toggleCaseSensitive() {
        caseSensitive = !caseSensitive
        root.searchRequested(findInput.text, caseSensitive)
        findInput.forceActiveFocus()
    }

    implicitHeight: 36
    height: 36
    color: theme.darkBackground

    // 1px top border: accent normally, red when query is non-empty with 0 matches.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: root.noMatchError ? theme.red : theme.accent
    }

    Shortcut {
        sequence: "Alt+C"
        enabled: root.visible
        onActivated: root.toggleCaseSensitive()
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 8
        anchors.topMargin: 1
        spacing: 6

        // Compact single-line search box keeping focus smoothly inside FindBar.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 26
            Layout.alignment: Qt.AlignVCenter
            radius: theme.smallRadius
            color: theme.background
            border.width: 1
            border.color: root.noMatchError
                ? theme.red
                : findInput.activeFocus
                    ? theme.accent
                    : theme.selection

            Label {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                visible: findInput.text.length === 0
                text: qsTr("Find in note")
                color: theme.muted
                font.pixelSize: root.barFontSize
                elide: Text.ElideRight
                maximumLineCount: 1
            }

            TextInput {
                id: findInput
                Accessible.name: qsTr("Find in note")
                objectName: "findInput"
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                verticalAlignment: TextInput.AlignVCenter
                color: theme.foreground
                selectionColor: theme.selection
                selectedTextColor: theme.selectionForeground
                font.family: theme.monoFamily
                font.pixelSize: root.barFontSize
                selectByMouse: true
                clip: true

                onTextChanged: root.searchRequested(text, root.caseSensitive)

                Keys.onReturnPressed: function(event) {
                    if (event.modifiers & Qt.ControlModifier) {
                        root.closeAndFocusMatch()
                    } else if (event.modifiers & Qt.ShiftModifier) {
                        root.stepPrevious()
                    } else {
                        root.stepNext()
                    }
                    event.accepted = true
                }

                Keys.onEnterPressed: function(event) {
                    if (event.modifiers & Qt.ControlModifier) {
                        root.closeAndFocusMatch()
                    } else if (event.modifiers & Qt.ShiftModifier) {
                        root.stepPrevious()
                    } else {
                        root.stepNext()
                    }
                    event.accepted = true
                }

                Keys.onEscapePressed: function(event) {
                    root.closeAndFocusMatch()
                    event.accepted = true
                }

                Keys.onPressed: function(event) {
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
                }
            }
        }

        // Match counter.
        Label {
            id: findCounter
            objectName: "findCounter"
            Layout.alignment: Qt.AlignVCenter
            Layout.minimumWidth: root.query === "" ? 0 : 70
            visible: root.query !== ""
            text: root.matchCount === 0
                ? qsTr("No matches")
                : qsTr("%1 of %2").arg((root.currentIndex + 1).toLocaleString(Qt.locale(), "f", 0)).arg(root.matchCount.toLocaleString(Qt.locale(), "f", 0))
            color: root.noMatchError ? theme.red : theme.muted
            font.pixelSize: Math.max(11, root.barFontSize - 1)
            horizontalAlignment: Text.AlignRight
            maximumLineCount: 1
        }

        // [Aa] Case-sensitive toggle (Alt+C).
        Button {
            id: caseToggleButton
            Accessible.name: qsTr("Match case")
            objectName: "caseToggleButton"
            Layout.preferredWidth: 30
            Layout.preferredHeight: 26
            Layout.alignment: Qt.AlignVCenter
            padding: 0
            topInset: 0
            bottomInset: 0
            checkable: true
            checked: root.caseSensitive
            focusPolicy: Qt.NoFocus
            Material.roundedScale: theme.smallRadius
            text: "Aa"
            hoverEnabled: true
            ToolTip.visible: hovered
            ToolTip.delay: 500
            ToolTip.text: qsTr("Match case (Alt+C)")
            onClicked: root.toggleCaseSensitive()

            background: Rectangle {
                radius: theme.smallRadius
                color: root.caseSensitive
                    ? theme.accent
                    : caseToggleButton.hovered
                        ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.55)
                        : "transparent"
                border.width: 1
                border.color: root.caseSensitive
                    ? theme.accent
                    : Qt.rgba(theme.muted.r, theme.muted.g, theme.muted.b, 0.4)
            }

            contentItem: Label {
                text: caseToggleButton.text
                font.family: theme.monoFamily
                font.pixelSize: Math.max(11, root.barFontSize - 1)
                font.weight: root.caseSensitive ? Font.Bold : Font.Normal
                color: root.caseSensitive ? theme.accentForeground : theme.foreground
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }

        // Previous match button (Shift+Enter).
        Button {
            id: findPrevButton
            Accessible.name: qsTr("Previous match")
            objectName: "findPrevButton"
            enabled: root.matchCount > 0
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            Layout.alignment: Qt.AlignVCenter
            padding: 0
            topInset: 0
            bottomInset: 0
            focusPolicy: Qt.NoFocus
            Material.roundedScale: theme.smallRadius
            text: "↑"
            hoverEnabled: true
            ToolTip.visible: hovered
            ToolTip.delay: 500
            ToolTip.text: qsTr("Previous match (Shift+Enter)")
            onClicked: {
                root.stepPrevious()
                findInput.forceActiveFocus()
            }

            background: Rectangle {
                radius: theme.smallRadius
                color: !findPrevButton.enabled
                    ? "transparent"
                    : findPrevButton.down
                        ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.85)
                        : findPrevButton.hovered
                            ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.5)
                            : "transparent"
            }

            contentItem: Label {
                text: findPrevButton.text
                font.pixelSize: root.barFontSize
                color: findPrevButton.enabled
                    ? theme.foreground
                    : Qt.rgba(theme.muted.r, theme.muted.g, theme.muted.b, 0.4)
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }

        // Next match button (Enter).
        Button {
            id: findNextButton
            Accessible.name: qsTr("Next match")
            objectName: "findNextButton"
            enabled: root.matchCount > 0
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            Layout.alignment: Qt.AlignVCenter
            padding: 0
            topInset: 0
            bottomInset: 0
            focusPolicy: Qt.NoFocus
            Material.roundedScale: theme.smallRadius
            text: "↓"
            hoverEnabled: true
            ToolTip.visible: hovered
            ToolTip.delay: 500
            ToolTip.text: qsTr("Next match (Enter)")
            onClicked: {
                root.stepNext()
                findInput.forceActiveFocus()
            }

            background: Rectangle {
                radius: theme.smallRadius
                color: !findNextButton.enabled
                    ? "transparent"
                    : findNextButton.down
                        ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.85)
                        : findNextButton.hovered
                            ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.5)
                            : "transparent"
            }

            contentItem: Label {
                text: findNextButton.text
                font.pixelSize: root.barFontSize
                color: findNextButton.enabled
                    ? theme.foreground
                    : Qt.rgba(theme.muted.r, theme.muted.g, theme.muted.b, 0.4)
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }

        // Close find bar button (Esc).
        Button {
            id: findCloseButton
            Accessible.name: qsTr("Close find")
            objectName: "findCloseButton"
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            Layout.alignment: Qt.AlignVCenter
            padding: 0
            topInset: 0
            bottomInset: 0
            focusPolicy: Qt.NoFocus
            Material.roundedScale: theme.smallRadius
            text: "×"
            hoverEnabled: true
            ToolTip.visible: hovered
            ToolTip.delay: 500
            ToolTip.text: qsTr("Close find (Esc)")
            onClicked: root.closeAndFocusMatch()

            background: Rectangle {
                radius: theme.smallRadius
                color: findCloseButton.down
                    ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.85)
                    : findCloseButton.hovered
                        ? Qt.rgba(theme.selection.r, theme.selection.g, theme.selection.b, 0.5)
                        : "transparent"
            }

            contentItem: Label {
                text: findCloseButton.text
                font.pixelSize: root.barFontSize + 2
                color: findCloseButton.hovered ? theme.foreground : theme.muted
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
