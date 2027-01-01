import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    objectName: "mainWindow"
    width: 875
    height: 600
    minimumWidth: 360
    minimumHeight: 200
    visible: true
    title: qsTr("Scratch Pad")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    property bool focusMode: false
    readonly property bool canEdit: !confirmDialog.visible && !helpOverlay.visible &&
                                    !fontPopup.visible && !recentNotesOverlay.visible
    function editLines(command) {
        const edit = backend.lineEdit(command, editor.selectionStart, editor.selectionEnd)
        if (edit.changed) {
            backend.applyEditUndoable(editor.textDocument, edit.from, edit.to, edit.replacement)
            editor.select(edit.selStart, edit.selEnd)
        }
    }

    property bool forceClose: false
    property bool suppressTextEdit: false
    property string confirmMode: ""
    property string pendingReplaceContent: ""

    function focusEditor() {
        editor.forceActiveFocus()
    }

    function handleCopy() {
        if (fontPopup.visible) {
            fontPopup.copyInput()
            return
        }
        if (confirmDialog.opened || helpOverlay.opened)
            return
        if (recentNotesOverlay.opened) {
            if (recentNotesOverlay.hasInputFocus)
                recentNotesOverlay.copyInput()
            return
        }
        if (findBar.hasInputFocus) {
            findBar.copyInput()
            return
        }
        if (editor.activeFocus && editor.selectedText.length > 0) {
            editor.copy()
        } else {
            backend.copyAll(backend.rawText(editor.textDocument))
        }
    }

    function handlePaste() {
        if (fontPopup.visible) {
            fontPopup.pasteInput()
            return
        }
        if (confirmDialog.opened || helpOverlay.opened)
            return
        if (recentNotesOverlay.opened) {
            if (recentNotesOverlay.hasInputFocus)
                recentNotesOverlay.pasteInput()
            return
        }
        if (findBar.hasInputFocus) {
            findBar.pasteInput()
            return
        }
        if (!editor.activeFocus)
            focusEditor()
        editor.paste()
    }

    function revealEditorPosition(pos) {
        let clamped = Math.max(0, Math.min(pos, editor.length))
        let rect = editor.positionToRectangle(clamped)
        let viewTop = editorFlickable.contentY
        let viewBottom = viewTop + editorFlickable.height
        let margin = 48
        if (rect.y < viewTop + margin) {
            editorFlickable.contentY = Math.max(0, rect.y - margin)
        } else if (rect.y + rect.height > viewBottom - margin) {
            let maxY = Math.max(0, editorFlickable.contentHeight - editorFlickable.height)
            editorFlickable.contentY = Math.min(maxY, rect.y + rect.height - editorFlickable.height + margin)
        }
    }

    function updateFindMatches(query, caseSensitive, preferredPos, activateMatch) {
        if (!query || query === "") {
            findBar.setMatches([], -1, false)
            return
        }
        let raw = backend.rawText(editor.textDocument)
        let found = backend.findMatches(raw, query, caseSensitive)
        findBar.setMatches(found, preferredPos, activateMatch)
    }

    function openFindBar() {
        if (confirmDialog.opened)
            return
        fontPopup.close()
        if (helpOverlay.opened)
            helpOverlay.close()
        if (recentNotesOverlay.opened)
            recentNotesOverlay.close()
        let selected = editor.selectedText
        let initial = (selected.length > 0 && selected.indexOf("\n") === -1 && selected.indexOf("\r") === -1)
            ? selected
            : ""
        findBar.openWithQuery(initial)
    }

    function toggleRecentNotes() {
        if (confirmDialog.opened)
            return
        fontPopup.close()
        if (recentNotesOverlay.opened) {
            recentNotesOverlay.close()
            return
        }
        if (helpOverlay.opened)
            helpOverlay.close()
        backend.refreshRecentNotes()
        recentNotesOverlay.open()
    }

    function toggleHelpOverlay() {
        if (confirmDialog.opened)
            return
        fontPopup.close()
        if (helpOverlay.opened) {
            helpOverlay.close()
            return
        }
        if (recentNotesOverlay.opened)
            recentNotesOverlay.close()
        helpOverlay.open()
    }

    function toggleFontPopup() {
        if (confirmDialog.visible || helpOverlay.visible || recentNotesOverlay.visible)
            return
        if (fontPopup.visible)
            fontPopup.close()
        else
            fontPopup.open()
    }

    function toggleFocusRegion() {
        if (confirmDialog.opened || helpOverlay.opened || recentNotesOverlay.opened || fontPopup.visible)
            return
        if (findBar.visible) {
            if (editor.activeFocus) {
                findBar.focusInput()
            } else {
                focusEditor()
            }
            return
        }
        if (statusBar.hasFocusWithin) {
            focusEditor()
        } else {
            statusBar.focusFirstControl()
        }
    }

    function handleEscape() {
        if (confirmDialog.opened) {
            confirmDialog.cancelAndClose()
            return
        }
        if (fontPopup.visible) {
            fontPopup.cancelPreview()
            return
        }
        if (helpOverlay.opened) {
            helpOverlay.close()
            return
        }
        if (recentNotesOverlay.opened) {
            recentNotesOverlay.close()
            return
        }
        if (findBar.visible) {
            findBar.closeAndFocusMatch()
            return
        }
        if (focusMode) {
            focusMode = false
            return
        }
        if (backend.errorMessage !== "" && !backend.conflict) {
            backend.dismissError()
            focusEditor()
            return
        }
        focusEditor()
    }

    function openCloseConfirmDialog() {
        confirmMode = "close"
        confirmDialog.openPrompt(
            qsTr("Close without saving?"),
            qsTr("Couldn't save your note. Close anyway?"),
            qsTr("Close anyway"),
            qsTr("Keep editing")
        )
    }

    Component.onCompleted: {
        focusEditor()
    }

    onActiveChanged: {
        if (!active && backend.dirty && !backend.autosavePaused) {
            backend.saveNow()
        }
    }

    onClosing: function(close) {
        if (confirmDialog.visible && !forceClose) {
            close.accepted = false
            return
        }
        if (backend.dirty && !forceClose) {
            if (!backend.saveNow()) {
                close.accepted = false
                openCloseConfirmDialog()
            }
        }
    }

    Connections {
        target: backend

        function onLeavingNote() {
            backend.rememberPosition(editor.cursorPosition, editorFlickable.contentY)
        }

        function onResetEditorRequested(text) {
            win.suppressTextEdit = true
            editor.text = text
            editor.cursorPosition = 0
            editorFlickable.contentY = 0
            win.suppressTextEdit = false
            if (findBar.visible) {
                win.updateFindMatches(findBar.query, findBar.caseSensitive, 0, false)
            }
            win.focusEditor()
        }

        function onLoadExistingNoteRequested(text) {
            win.suppressTextEdit = true
            editor.text = text
            const last = backend.position()
            editor.cursorPosition = Math.min(editor.length, last.cursor || 0)
            editorFlickable.contentY = Math.max(0, Math.min(last.scroll || 0,
                                                editorFlickable.contentHeight - editorFlickable.height))
            win.suppressTextEdit = false
            if (findBar.visible) {
                win.updateFindMatches(findBar.query, findBar.caseSensitive, 0, false)
            }
            win.focusEditor()
        }

        function onReplaceEditorRequested(text) {
            win.suppressTextEdit = true
            backend.replaceUndoable(editor.textDocument, text)
            editor.cursorPosition = 0
            editorFlickable.contentY = 0
            win.suppressTextEdit = false
            if (findBar.visible) {
                win.updateFindMatches(findBar.query, findBar.caseSensitive, 0, false)
            }
            win.focusEditor()
        }

        function onConfirmReplaceRequested(fileName, content) {
            win.confirmMode = "replace"
            win.pendingReplaceContent = content
            confirmDialog.openPrompt(
                qsTr("Replace current note?"),
                qsTr("Overwrite %1 with the contents of %2?").arg(backend.currentFileName || qsTr("this draft")).arg(fileName),
                qsTr("Overwrite"),
                qsTr("Cancel")
            )
        }
    }

    // Window-scoped keyboard shortcuts (zero bare single-letter shortcuts;
    // Meta+C/V support direct Cmd+C/V alongside Omarchy Super+C/V -> Ctrl+C/V and Ctrl/Shift+Insert).
    Shortcut { sequence: "Ctrl+Shift+O"; enabled: win.canEdit; onActivated: backend.requestImport() }
    Shortcut { sequence: "Ctrl+Alt+O"; enabled: win.canEdit; onActivated: backend.requestReplacement() }
    Shortcut { sequence: "Ctrl+Alt+S"; enabled: win.canEdit; onActivated: backend.requestCopy() }
    Shortcut { sequence: "Ctrl+Shift+D"; enabled: win.canEdit; onActivated: backend.requestFolder() }
    Shortcut { sequence: "Ctrl+Alt+D"; enabled: win.canEdit; onActivated: backend.resetFolder() }
    Shortcut { sequence: "Ctrl+Shift+E"; enabled: win.canEdit; onActivated: backend.showFolder() }
    Shortcut { sequence: "Ctrl+Shift+F"; enabled: win.canEdit; onActivated: { win.focusMode = !win.focusMode; win.focusEditor() } }
    Shortcut { sequence: "Ctrl+D"; enabled: editor.activeFocus; onActivated: win.editLines("duplicate") }
    Shortcut { sequences: ["Ctrl+Return", "Ctrl+Enter"]; enabled: editor.activeFocus; onActivated: win.editLines("check") }
    Shortcut { sequence: "Alt+Up"; enabled: editor.activeFocus; onActivated: win.editLines("up") }
    Shortcut { sequence: "Alt+Down"; enabled: editor.activeFocus; onActivated: win.editLines("down") }
    Shortcut {
        sequence: "Ctrl+T"
        enabled: editor.activeFocus
        onActivated: {
            const offset = editor.selectionStart
            const stamp = backend.timestamp()
            backend.applyEditUndoable(editor.textDocument, offset, editor.selectionEnd, stamp)
            editor.cursorPosition = offset + stamp.length
        }
    }
    Shortcut { sequence: "F3"; enabled: win.canEdit; onActivated: findBar.visible ? findBar.stepNext() : win.openFindBar() }
    Shortcut { sequence: "Shift+F3"; enabled: win.canEdit; onActivated: findBar.visible ? findBar.stepPrevious() : win.openFindBar() }
    Shortcut { sequence: "Ctrl+S"; enabled: win.canEdit; onActivated: backend.saveNow() }
    Shortcut { sequence: "Ctrl+Shift+S"; enabled: win.canEdit; onActivated: backend.copyCurrentFilePath() }
    Shortcut { sequence: "Ctrl+N"; enabled: win.canEdit; onActivated: backend.newNote() }
    Shortcut { sequence: "Ctrl+P"; onActivated: win.toggleRecentNotes() }
    Shortcut { sequence: "Ctrl+O"; enabled: win.canEdit; onActivated: backend.requestOpenExternal() }
    Shortcut { sequence: "Ctrl+F"; onActivated: win.openFindBar() }
    Shortcut { sequence: "Ctrl+C"; onActivated: win.handleCopy() }
    Shortcut { sequence: "Ctrl+Insert"; onActivated: win.handleCopy() }
    Shortcut { sequence: "Meta+C"; onActivated: win.handleCopy() }
    Shortcut { sequence: "Ctrl+V"; onActivated: win.handlePaste() }
    Shortcut { sequence: "Shift+Insert"; onActivated: win.handlePaste() }
    Shortcut { sequence: "Meta+V"; onActivated: win.handlePaste() }
    Shortcut { sequence: "Ctrl+Shift+C"; onActivated: backend.copyAll(backend.rawText(editor.textDocument)) }
    Shortcut { sequence: "Ctrl+="; onActivated: theme.zoomIn() }
    Shortcut { sequence: "Ctrl++"; onActivated: theme.zoomIn() }
    Shortcut { sequence: "Ctrl+-"; onActivated: theme.zoomOut() }
    Shortcut { sequence: "Ctrl+0"; onActivated: theme.zoomReset() }
    Shortcut { sequence: "Ctrl+,"; onActivated: win.toggleFontPopup() }
    Shortcut { sequence: "F1"; onActivated: win.toggleHelpOverlay() }
    Shortcut { sequence: "Ctrl+?"; onActivated: win.toggleHelpOverlay() }
    Shortcut { sequence: "Ctrl+Shift+/"; onActivated: win.toggleHelpOverlay() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
    Shortcut { sequence: "F6"; onActivated: win.toggleFocusRegion() }
    Shortcut { sequence: "Esc"; onActivated: win.handleEscape() }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: translator.rtl
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            ErrorBanner {
                id: errorBanner
                Layout.fillWidth: true
                onResolveRequested: function(overwrite) {
                    win.confirmMode = overwrite ? "overwrite" : "reload"
                    confirmDialog.openPrompt(qsTr("File changed on disk"),
                        overwrite ? qsTr("Overwrite the changes in %1?").arg(backend.currentFileName)
                                  : qsTr("Discard your edits and reload %1?").arg(backend.currentFileName),
                        overwrite ? qsTr("Overwrite") : qsTr("Reload"), qsTr("Cancel"))
                }
                onRetryClicked: {
                    backend.retryLastAction()
                    win.focusEditor()
                }
                onDismissClicked: {
                    backend.dismissError()
                    win.focusEditor()
                }
            }

            Flickable {
                id: editorFlickable
                objectName: "editorFlickable"
                Layout.topMargin: Math.min(12, Math.round(win.height * 0.035))
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                flickableDirection: Flickable.VerticalFlick
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }

                TextArea.flickable: TextArea {
                    id: editor
                    objectName: "editor"
                    Accessible.name: qsTr("Note")
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    font.family: theme.editorFontFamily
                    font.pixelSize: theme.editorFontSize
                    color: theme.foreground
                    selectionColor: theme.selection
                    selectedTextColor: theme.selectionForeground
                    padding: 16
                    leftPadding: 20
                    rightPadding: 20
                    background: null
                    selectByMouse: true
                    activeFocusOnTab: false
                    persistentSelection: findBar.visible
                    tabStopDistance: font.pixelSize * 2

                    // Paint only visible matches. Document formatting and undo stay untouched.
                    Repeater {
                        model: {
                            if (!findBar.visible || !findBar.matchCount)
                                return []
                            const y = editorFlickable.contentY
                            const first = editor.positionAt(0, y)
                            const last = editor.positionAt(editor.width, y + editorFlickable.height)
                            let visible = []
                            const matches = findBar.matches
                            for (let i = 0; i < matches.length && visible.length < 400; ++i) {
                                if (matches[i].start > last)
                                    break
                                if (matches[i].end >= first)
                                    visible.push(i)
                            }
                            return visible
                        }
                        delegate: Rectangle {
                            required property int modelData
                            readonly property var match: findBar.matches[modelData]
                            readonly property rect from: editor.positionToRectangle(match ? match.start : 0)
                            readonly property rect to: editor.positionToRectangle(match ? match.end : 0)
                            x: Math.min(from.x, to.x)
                            y: from.y + from.height - height
                            width: from.y === to.y ? Math.abs(to.x - from.x) : 0
                            height: modelData === findBar.currentIndex ? 2 : 1
                            color: theme.accent
                            opacity: modelData === findBar.currentIndex ? 1 : 0.6
                        }
                    }

                    onTextChanged: {
                        if (win.suppressTextEdit)
                            return
                        backend.onTextEdited(backend.rawText(editor.textDocument))
                        if (findBar.visible) {
                            win.updateFindMatches(findBar.query, findBar.caseSensitive, editor.cursorPosition, false)
                        }
                    }

                    Keys.onPressed: function(event) {
                        let cleanMods = event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier | Qt.AltModifier | Qt.MetaModifier)
                        if ((cleanMods === Qt.ControlModifier && (event.key === Qt.Key_C || event.key === Qt.Key_Insert))
                            || (cleanMods === Qt.MetaModifier && event.key === Qt.Key_C)) {
                            win.handleCopy()
                            event.accepted = true
                            return
                        }
                        if ((cleanMods === Qt.ControlModifier && event.key === Qt.Key_V)
                            || (cleanMods === Qt.ShiftModifier && event.key === Qt.Key_Insert)
                            || (cleanMods === Qt.MetaModifier && event.key === Qt.Key_V)) {
                            win.handlePaste()
                            event.accepted = true
                            return
                        }
                        let disallowed = Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier
                        if ((event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab)
                            && (event.modifiers & disallowed) === 0) {
                            let outdent = (event.key === Qt.Key_Backtab)
                                || ((event.modifiers & Qt.ShiftModifier) !== 0)
                            let raw = backend.rawText(editor.textDocument)
                            let res = backend.indentEdit(raw, editor.selectionStart, editor.selectionEnd, outdent)
                            if (res && res.changed) {
                                backend.applyEditUndoable(editor.textDocument, res.from, res.to, res.replacement)
                                editor.select(res.selStart, res.selEnd)
                            }
                            event.accepted = true
                            return
                        }
                        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                            && (event.modifiers & (disallowed | Qt.ShiftModifier)) === 0) {
                            let raw = backend.rawText(editor.textDocument)
                            let res = backend.enterEdit(raw, editor.selectionStart, editor.selectionEnd)
                            if (res && res.changed) {
                                backend.applyEditUndoable(editor.textDocument, res.from, res.to, res.replacement)
                                editor.select(res.selStart, res.selEnd)
                                event.accepted = true
                                return
                            }
                        }
                    }
                }
            }

            StatusBar {
                id: statusBar
                Layout.fillWidth: true
                visible: !findBar.visible && !win.focusMode
                onRecentRequested: win.toggleRecentNotes()
                onFindRequested: win.openFindBar()
                onOpenRequested: {
                    backend.requestOpenExternal()
                    win.focusEditor()
                }
                onSaveRequested: {
                    backend.saveNow()
                    win.focusEditor()
                }
                onFontRequested: win.toggleFontPopup()
                onHelpRequested: win.toggleHelpOverlay()
                onCopyPathRequested: {
                    backend.copyCurrentFilePath()
                    win.focusEditor()
                }
            }

            FindBar {
                id: findBar
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                visible: false
                onSearchRequested: function(query, caseSensitive) {
                    win.updateFindMatches(query, caseSensitive, editor.selectionStart, true)
                }
                onMatchActivated: function(start, end) {
                    editor.select(start, end)
                    win.revealEditorPosition(start)
                }
                onClosed: function(focusMatch, start, end) {
                    win.focusEditor()
                    if (focusMatch && start >= 0 && end >= start) {
                        editor.select(start, end)
                        win.revealEditorPosition(start)
                    }
                }
            }
        }
    }

    RecentNotesOverlay {
        id: recentNotesOverlay
        onNoteSelected: function(fileName) {
            backend.openRecentNote(fileName)
            win.focusEditor()
        }
        onOverlayClosed: win.focusEditor()
    }

    FontPopup {
        id: fontPopup
        onClosed: win.focusEditor()
    }

    HelpOverlay {
        id: helpOverlay
        onOverlayClosed: win.focusEditor()
    }

    ConfirmDialog {
        id: confirmDialog
        onConfirmed: {
            if (win.confirmMode === "close") {
                win.forceClose = true
                win.close()
            } else if (win.confirmMode === "reload") {
                backend.reloadConflict()
                win.focusEditor()
            } else if (win.confirmMode === "overwrite") {
                backend.overwriteConflict()
                win.focusEditor()
            } else if (win.confirmMode === "replace") {
                let content = win.pendingReplaceContent
                win.pendingReplaceContent = ""
                win.confirmMode = ""
                backend.confirmExternalReplace(content)
                win.focusEditor()
            }
        }
        onCancelled: {
            win.pendingReplaceContent = ""
            win.confirmMode = ""
            win.focusEditor()
        }
    }
}
