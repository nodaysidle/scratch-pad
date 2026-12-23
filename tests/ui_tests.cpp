#include "backend.h"
#include "filepicker.h"
#include "notestore.h"
#include "theme.h"
#include "translator.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

namespace {

QStringList g_qmlMessages;
QtMessageHandler g_prevHandler = nullptr;

void testMessageHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg) {
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
        if (msg.contains(QStringLiteral("qrc:/"))
            || msg.contains(QStringLiteral("TypeError"))
            || msg.contains(QStringLiteral("ReferenceError"))
            || msg.contains(QStringLiteral("Binding loop"))
            || msg.contains(QStringLiteral("Unable to assign"))
            || (ctx.file && QByteArray(ctx.file).contains("qrc:/"))) {
            g_qmlMessages.append(msg);
        }
    }
    if (g_prevHandler)
        g_prevHandler(type, ctx, msg);
}

void typeText(QWindow *window, const QString &text) {
    for (const QChar ch : text) {
        if (ch == QLatin1Char('\n')) {
            QTest::keyClick(window, Qt::Key_Return);
        } else {
            QTest::keyClick(window, ch.toLatin1());
        }
    }
}

class FakeFilePicker : public FilePicker {
    Q_OBJECT
public:
    using FilePicker::FilePicker;

    int openCalls = 0;
    QString nextPath;

    void openTextFile() override {
        ++openCalls;
        if (!nextPath.isEmpty()) {
            const QString p = nextPath;
            nextPath.clear();
            emit fileSelected(p);
        }
    }
};

struct UiHarness {
    QTemporaryDir tmpDir;
    std::unique_ptr<Translator> translator;
    std::unique_ptr<Theme> theme;
    std::unique_ptr<NoteStore> store;
    std::unique_ptr<FakeFilePicker> picker;
    std::unique_ptr<Backend> backend;
    std::unique_ptr<QQmlApplicationEngine> engine;
    QQuickWindow *window = nullptr;

    bool init() {
        if (!tmpDir.isValid())
            return false;

        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmpDir.path());
        translator = std::make_unique<Translator>(tmpDir.filePath(QStringLiteral("omarchy/language")));
        theme = std::make_unique<Theme>(tmpDir.filePath(QStringLiteral("omarchy/current")));
        store = std::make_unique<NoteStore>(tmpDir.filePath(QStringLiteral("SCRATCHPAD")));
        picker = std::make_unique<FakeFilePicker>();
        backend = std::make_unique<Backend>(store.get(), picker.get());

        engine = std::make_unique<QQmlApplicationEngine>();
        engine->rootContext()->setContextProperty(QStringLiteral("translator"), translator.get());
        engine->rootContext()->setContextProperty(QStringLiteral("theme"), theme.get());
        engine->rootContext()->setContextProperty(QStringLiteral("backend"), backend.get());
        engine->load(QUrl(QStringLiteral("qrc:/Main.qml")));

        if (engine->rootObjects().isEmpty())
            return false;

        window = qobject_cast<QQuickWindow *>(engine->rootObjects().constFirst());
        if (!window)
            return false;

        window->show();
        window->requestActivate();
        QCoreApplication::processEvents();
        return QTest::qWaitForWindowExposed(window, 3000);
    }

    QObject *findObj(const QString &name) const {
        return window ? window->findChild<QObject *>(name) : nullptr;
    }

    QQuickItem *findItem(const QString &name) const {
        return window ? window->findChild<QQuickItem *>(name) : nullptr;
    }
};

} // namespace

class UiTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QQuickStyle::setStyle(QStringLiteral("Material"));
        g_prevHandler = qInstallMessageHandler(testMessageHandler);
    }

    void cleanupTestCase() {
        qInstallMessageHandler(g_prevHandler);
    }

    void init() {
        g_qmlMessages.clear();
    }

    void cleanup() {
        QVERIFY2(g_qmlMessages.isEmpty(),
                 qPrintable(QStringLiteral("Unexpected QML warnings/errors:\n")
                            + g_qmlMessages.join(QLatin1Char('\n'))));
    }

    void typingUndoAndSaveNow() {
        UiHarness h;
        QVERIFY(h.init());

        QQuickItem *editor = h.findItem(QStringLiteral("editor"));
        QVERIFY(editor != nullptr);
        QCOMPARE(h.backend->dirty(), false);
        QCOMPARE(h.backend->saveState(), QStringLiteral("fresh"));

        // Type into editor -> dirty becomes true, saveState becomes "unsaved".
        editor->forceActiveFocus();
        QTRY_VERIFY(editor->hasActiveFocus());
        typeText(h.window, QStringLiteral("Scratch note"));
        QTRY_COMPARE(h.backend->dirty(), true);
        QCOMPARE(h.backend->saveState(), QStringLiteral("unsaved"));

        // Undo back to empty clears dirty and returns saveState to "fresh".
        QTest::keyClick(h.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(editor->property("text").toString(), QString{});
        QCOMPARE(h.backend->dirty(), false);
        QCOMPARE(h.backend->saveState(), QStringLiteral("fresh"));

        // Type again and saveNow() -> file created in temp SCRATCHPAD, saveState = "saved".
        typeText(h.window, QStringLiteral("Project Alpha\nDetails"));
        QTRY_COMPARE(h.backend->dirty(), true);

        QVERIFY(h.backend->saveNow());
        QCOMPARE(h.backend->dirty(), false);
        QCOMPARE(h.backend->saveState(), QStringLiteral("saved"));
        QVERIFY(h.backend->currentFileName().endsWith(QStringLiteral("-project-alpha.md")));
        QVERIFY(QFileInfo::exists(h.backend->currentFilePath()));
        QVERIFY(h.backend->currentFilePath().startsWith(h.store->scratchDir()));
    }

    void editorFontPreferences() {
        UiHarness h;
        QVERIFY(h.init());
        h.window->resize(360, 200);
        auto *editor = h.findItem("editor");
        auto *button = h.findItem("fontButton");
        auto *search = h.findItem("fontSearch");
        auto *list = h.findItem("fontList");
        auto *size = h.findItem("fontSize");
        auto *reset = h.findItem("resetFontButton");
        auto *done = h.findItem("doneFontButton");
        QVERIFY(editor && button && search && list && size && reset && done);
        auto click = [&](QQuickItem *item) {
            QTest::mouseClick(h.window, Qt::LeftButton, Qt::NoModifier,
                              item->mapToScene(item->boundingRect().center()).toPoint());
        };
        const QString mono = h.theme->monoFamily();
        const auto font = [editor] { return editor->property("font").value<QFont>(); };
        QCOMPARE(font().family(), mono);
        const int base = h.theme->baseTextSize();
        typeText(h.window, QStringLiteral("unchanged"));
        QVERIFY(h.backend->saveNow());
        QTRY_VERIFY(button->mapToScene(button->boundingRect().center()).x() < h.window->width());
        click(button);
        QTRY_VERIFY(search->hasActiveFocus());
        typeText(h.window, QStringLiteral("no-such-font-xyz"));
        QTRY_COMPARE(list->property("count").toInt(), 0);
        QTest::keyClick(h.window, Qt::Key_A, Qt::ControlModifier);

        // Search a real installed family, including proportional fonts.
        QString family;
        for (const QString &name : QFontDatabase::families()) {
            if (name != mono && !QFontDatabase::isFixedPitch(name)) {
                family = name;
                break;
            }
        }
        QVERIFY(!family.isEmpty());
        QGuiApplication::clipboard()->setText(family);
        QTest::keyClick(h.window, Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(search->property("text").toString(), family);
        QTest::keyClick(h.window, Qt::Key_Return);
        QTRY_VERIFY(editor->hasActiveFocus());
        QCOMPARE(font().family(), family);
        QCOMPARE(h.theme->monoFamily(), mono);
        QCOMPARE(font().pixelSize(), base);

        QTest::keyClick(h.window, Qt::Key_Comma, Qt::ControlModifier);
        QTRY_VERIFY(search->hasActiveFocus());
        size->forceActiveFocus();
        QTest::keyClick(h.window, Qt::Key_Up);
        QTRY_COMPARE(font().pixelSize(), base + 1);
        QTest::keyClick(h.window, Qt::Key_Escape);
        QTRY_VERIFY(editor->hasActiveFocus());
        QVERIFY(!h.backend->dirty());
        QCOMPARE(editor->property("text").toString(), QStringLiteral("unchanged"));
        QTest::keyClick(h.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(editor->property("text").toString(), QString());

        QTest::keyClick(h.window, Qt::Key_Equal, Qt::ControlModifier);
        QCOMPARE(font().pixelSize(), base + 2);
        Theme restored(h.tmpDir.path());
        QCOMPARE(restored.editorFontFamily(), family);
        QCOMPARE(restored.editorFontSize(), base + 1);
        QTest::keyClick(h.window, Qt::Key_0, Qt::ControlModifier);
        QCOMPARE(font().pixelSize(), base + 1);

        QTest::keyClick(h.window, Qt::Key_Comma, Qt::ControlModifier);
        QTRY_VERIFY(search->hasActiveFocus());
        click(reset);
        QTRY_COMPARE(font().family(), mono);
        QCOMPARE(font().pixelSize(), base);
        Theme defaults(h.tmpDir.path());
        QCOMPARE(defaults.editorFontFamily(), mono);
        QCOMPARE(defaults.editorFontSize(), base);

        click(size);
        QTest::keyClick(h.window, Qt::Key_A, Qt::ControlModifier);
        typeText(h.window, QStringLiteral("24"));
        click(done);
        QTRY_VERIFY(editor->hasActiveFocus());
        QCOMPARE(font().pixelSize(), 24);
    }

    void findBarNonFocusStealingAndCommitOnEscape() {
        UiHarness h;
        QVERIFY(h.init());

        QQuickItem *editor = h.findItem(QStringLiteral("editor"));
        QQuickItem *findBar = h.findItem(QStringLiteral("findBar"));
        QQuickItem *findInput = h.findItem(QStringLiteral("findInput"));
        QVERIFY(editor && findBar && findInput);

        editor->forceActiveFocus();
        typeText(h.window, QStringLiteral("needle one needle two needle three"));
        QTRY_COMPARE(h.backend->dirty(), true);
        editor->setProperty("cursorPosition", 0);

        // Open Find bar via Ctrl+F.
        QTest::keyClick(h.window, Qt::Key_F, Qt::ControlModifier);
        QTRY_COMPARE(findBar->isVisible(), true);
        QTRY_VERIFY(findInput->hasActiveFocus());

        // Type query; matches found while findInput retains focus.
        typeText(h.window, QStringLiteral("needle"));
        QTRY_COMPARE(findBar->property("matchCount").toInt(), 3);
        QCOMPARE(findBar->property("currentIndex").toInt(), 0);
        QVERIFY(findInput->hasActiveFocus());

        // Press Enter -> advances to match 1 without stealing focus from findInput.
        QTest::keyClick(h.window, Qt::Key_Return);
        QTRY_COMPARE(findBar->property("currentIndex").toInt(), 1);
        QVERIFY(findInput->hasActiveFocus());
        QCOMPARE(editor->property("selectedText").toString(), QStringLiteral("needle"));
        const int secondStart = editor->property("selectionStart").toInt();
        QCOMPARE(secondStart, 11);

        // Press Esc -> closes find bar and commits match selection & focus to editor.
        QTest::keyClick(h.window, Qt::Key_Escape);
        QTRY_COMPARE(findBar->isVisible(), false);
        QTRY_VERIFY(editor->hasActiveFocus());
        QCOMPARE(editor->property("selectionStart").toInt(), 11);
        QCOMPARE(editor->property("selectionEnd").toInt(), 17);
        QCOMPARE(editor->property("selectedText").toString(), QStringLiteral("needle"));
    }

    void helpOverlayF1Toggle() {
        UiHarness h;
        QVERIFY(h.init());

        QQuickItem *editor = h.findItem(QStringLiteral("editor"));
        QObject *helpOverlay = h.findObj(QStringLiteral("helpOverlay"));
        QVERIFY(editor && helpOverlay);
        QCOMPARE(helpOverlay->property("opened").toBool(), false);

        QTest::keyClick(h.window, Qt::Key_F1);
        QTRY_COMPARE(helpOverlay->property("opened").toBool(), true);

        QTest::keyClick(h.window, Qt::Key_F1);
        QTRY_COMPARE(helpOverlay->property("opened").toBool(), false);
        QTRY_VERIFY(editor->hasActiveFocus());
    }

    void recentNotesOverlayReopensInPlaceWithoutCollision() {
        UiHarness h;
        QVERIFY(h.init());

        // Seed an existing saved note in temp SCRATCHPAD.
        const auto seeded = h.store->saveNote(QStringLiteral("Existing Note\nOriginal line"), QString{});
        QVERIFY(seeded.ok);

        QQuickItem *editor = h.findItem(QStringLiteral("editor"));
        QObject *recentOverlay = h.findObj(QStringLiteral("recentNotesOverlay"));
        QQuickItem *filterInput = h.findItem(QStringLiteral("recentFilterInput"));
        QVERIFY(editor && recentOverlay && filterInput);

        // Open Recent Notes via Ctrl+P.
        QTest::keyClick(h.window, Qt::Key_P, Qt::ControlModifier);
        QTRY_COMPARE(recentOverlay->property("opened").toBool(), true);
        QTRY_VERIFY(filterInput->hasActiveFocus());
        QCOMPARE(h.backend->recentNotes().size(), 1);

        // Press Enter to open the highlighted note.
        QTest::keyClick(h.window, Qt::Key_Return);
        QTRY_COMPARE(recentOverlay->property("opened").toBool(), false);
        QCOMPARE(h.backend->currentFileName(), seeded.fileName);
        QCOMPARE(editor->property("text").toString(), QStringLiteral("Existing Note\nOriginal line"));
        QCOMPARE(h.backend->dirty(), false);

        // Edit body and save -> must overwrite in-place without creating -2.md.
        QTRY_VERIFY(editor->hasActiveFocus());
        editor->setProperty("cursorPosition", editor->property("length").toInt());
        typeText(h.window, QStringLiteral("\nAppended"));
        QTRY_COMPARE(h.backend->dirty(), true);
        QVERIFY(h.backend->saveNow());

        QCOMPARE(h.backend->currentFileName(), seeded.fileName);
        const QStringList files = QDir(h.store->scratchDir()).entryList({QStringLiteral("*.md")}, QDir::Files);
        QCOMPARE(files, QStringList{seeded.fileName});
    }

    void externalFileOpenTriggersConfirmDialogAndPausesAutosave() {
        UiHarness h;
        QVERIFY(h.init());

        // Write an external file outside SCRATCHPAD.
        const QString extPath = h.tmpDir.filePath(QStringLiteral("external.txt"));
        {
            QFile f(extPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write("Imported External Title\nBody from outside");
        }

        QQuickItem *editor = h.findItem(QStringLiteral("editor"));
        QObject *confirmDialog = h.findObj(QStringLiteral("confirmDialog"));
        QVERIFY(editor && confirmDialog);

        // Put non-empty text in editor so external open requires confirmation.
        editor->forceActiveFocus();
        typeText(h.window, QStringLiteral("Current Draft"));
        QTRY_COMPARE(h.backend->dirty(), true);
        QCOMPARE(h.backend->autosavePaused(), false);

        // Trigger external open via fake FilePicker (Ctrl+O).
        h.picker->nextPath = extPath;
        QTest::keyClick(h.window, Qt::Key_O, Qt::ControlModifier);

        QTRY_COMPARE(h.picker->openCalls, 1);
        QTRY_COMPARE(confirmDialog->property("opened").toBool(), true);
        QCOMPARE(h.backend->autosavePaused(), true);

        // Cancel restores autosavePaused = false immediately and preserves current text.
        QTest::keyClick(h.window, Qt::Key_Escape);
        QTRY_COMPARE(confirmDialog->property("opened").toBool(), false);
        QCOMPARE(h.backend->autosavePaused(), false);
        QCOMPARE(editor->property("text").toString(), QStringLiteral("Current Draft"));
        QTRY_COMPARE(confirmDialog->property("visible").toBool(), false);
        QTRY_VERIFY(editor->hasActiveFocus());

        // Open again and accept -> replaces editor content (undoable!) and unpauses autosave.
        h.picker->nextPath = extPath;
        QTest::keyClick(h.window, Qt::Key_O, Qt::ControlModifier);
        QTRY_COMPARE(h.picker->openCalls, 2);
        QTRY_COMPARE(confirmDialog->property("opened").toBool(), true);
        QCOMPARE(h.backend->autosavePaused(), true);

        QMetaObject::invokeMethod(confirmDialog, "acceptAndClose");
        QTRY_COMPARE(confirmDialog->property("opened").toBool(), false);
        QCOMPARE(h.backend->autosavePaused(), false);
        QCOMPARE(editor->property("text").toString(), QStringLiteral("Imported External Title\nBody from outside"));
        QCOMPARE(h.backend->saveState(), QStringLiteral("saved"));

        // Ctrl+Z restores the previous draft.
        QTRY_VERIFY(editor->hasActiveFocus());
        QTest::keyClick(h.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(editor->property("text").toString(), QStringLiteral("Current Draft"));
    }

    void copyShortcutsWholeNoteAndSelection() {
        UiHarness h;
        QVERIFY(h.init());

        QClipboard *clipboard = QGuiApplication::clipboard();
        QVERIFY(clipboard != nullptr);

        QQuickItem *editor = h.findItem(QStringLiteral("editor"));
        QVERIFY(editor != nullptr);
        editor->forceActiveFocus();
        QTRY_VERIFY(editor->hasActiveFocus());

        // Empty editor: Ctrl+C shows "Nothing to copy" toast.
        clipboard->setText(QStringLiteral("sentinel"));
        QTest::keyClick(h.window, Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(h.backend->toastMessage(), QStringLiteral("Nothing to copy"));
        QCOMPARE(clipboard->text(), QStringLiteral("sentinel"));

        typeText(h.window, QStringLiteral("Alpha beta gamma"));
        QTRY_COMPARE(editor->property("text").toString(), QStringLiteral("Alpha beta gamma"));

        // No selection: Ctrl+C, Ctrl+Insert, and Meta+C all copy the whole note.
        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("Alpha beta gamma"));
        QCOMPARE(h.backend->toastMessage(), QStringLiteral("Copied"));

        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_Insert, Qt::ControlModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("Alpha beta gamma"));
        QCOMPARE(h.backend->toastMessage(), QStringLiteral("Copied"));

        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_C, Qt::MetaModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("Alpha beta gamma"));
        QCOMPARE(h.backend->toastMessage(), QStringLiteral("Copied"));

        // With selection ("beta"): Ctrl+C, Ctrl+Insert, and Meta+C copy only the selection.
        QMetaObject::invokeMethod(editor, "select", Q_ARG(int, 6), Q_ARG(int, 10));
        QCOMPARE(editor->property("selectedText").toString(), QStringLiteral("beta"));

        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("beta"));

        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_Insert, Qt::ControlModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("beta"));

        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_C, Qt::MetaModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("beta"));

        // Ctrl+Shift+C still copies the entire note even when text is selected.
        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("Alpha beta gamma"));

        // Focus moved to status bar (F6): Ctrl+Insert and Meta+C still copy whole note.
        QTest::keyClick(h.window, Qt::Key_F6);
        QTRY_VERIFY(!editor->hasActiveFocus());

        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_Insert, Qt::ControlModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("Alpha beta gamma"));

        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_C, Qt::MetaModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("Alpha beta gamma"));
    }

    void pasteShortcutsSingleInsertWithoutDoublePaste() {
        UiHarness h;
        QVERIFY(h.init());

        QClipboard *clipboard = QGuiApplication::clipboard();
        QVERIFY(clipboard != nullptr);

        QQuickItem *editor = h.findItem(QStringLiteral("editor"));
        QVERIFY(editor != nullptr);
        editor->forceActiveFocus();
        QTRY_VERIFY(editor->hasActiveFocus());

        clipboard->setText(QStringLiteral("One"));
        QTest::keyClick(h.window, Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(editor->property("text").toString(), QStringLiteral("One"));
        QCOMPARE(h.backend->dirty(), true);

        clipboard->setText(QStringLiteral(" Two"));
        QTest::keyClick(h.window, Qt::Key_Insert, Qt::ShiftModifier);
        QTRY_COMPARE(editor->property("text").toString(), QStringLiteral("One Two"));

        clipboard->setText(QStringLiteral(" Three"));
        QTest::keyClick(h.window, Qt::Key_V, Qt::MetaModifier);
        QTRY_COMPARE(editor->property("text").toString(), QStringLiteral("One Two Three"));

        // Undo removes the last paste cleanly.
        QTest::keyClick(h.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(editor->property("text").toString(), QStringLiteral("One Two"));

        // Focus on status bar (F6): paste focuses editor and inserts once.
        QTest::keyClick(h.window, Qt::Key_F6);
        QTRY_VERIFY(!editor->hasActiveFocus());
        clipboard->setText(QStringLiteral(" Four"));
        QTest::keyClick(h.window, Qt::Key_V, Qt::MetaModifier);
        QTRY_VERIFY(editor->hasActiveFocus());
        QTRY_COMPARE(editor->property("text").toString(), QStringLiteral("One Two Four"));
    }

    void findBarAndRecentNotesClipboardStayScopedToInput() {
        UiHarness h;
        QVERIFY(h.init());

        QClipboard *clipboard = QGuiApplication::clipboard();
        QVERIFY(clipboard != nullptr);

        QQuickItem *editor = h.findItem(QStringLiteral("editor"));
        QQuickItem *findBar = h.findItem(QStringLiteral("findBar"));
        QQuickItem *findInput = h.findItem(QStringLiteral("findInput"));
        QObject *recentOverlay = h.findObj(QStringLiteral("recentNotesOverlay"));
        QQuickItem *filterInput = h.findItem(QStringLiteral("recentFilterInput"));
        QVERIFY(editor && findBar && findInput && recentOverlay && filterInput);

        editor->forceActiveFocus();
        typeText(h.window, QStringLiteral("Editor note content"));
        QTRY_COMPARE(editor->property("text").toString(), QStringLiteral("Editor note content"));

        // Open FindBar and test Ctrl+V, Shift+Insert, Meta+V, Ctrl+C, Meta+C in findInput.
        QTest::keyClick(h.window, Qt::Key_F, Qt::ControlModifier);
        QTRY_COMPARE(findBar->isVisible(), true);
        QTRY_VERIFY(findInput->hasActiveFocus());

        clipboard->setText(QStringLiteral("note"));
        QTest::keyClick(h.window, Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(findInput->property("text").toString(), QStringLiteral("note"));
        QCOMPARE(editor->property("text").toString(), QStringLiteral("Editor note content"));

        clipboard->setText(QStringLiteral("2"));
        QTest::keyClick(h.window, Qt::Key_V, Qt::MetaModifier);
        QTRY_COMPARE(findInput->property("text").toString(), QStringLiteral("note2"));
        QCOMPARE(editor->property("text").toString(), QStringLiteral("Editor note content"));

        // Select "note2" in findInput and copy with Ctrl+C and Meta+C.
        QMetaObject::invokeMethod(findInput, "selectAll");
        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("note2"));

        clipboard->clear();
        QTest::keyClick(h.window, Qt::Key_C, Qt::MetaModifier);
        QTRY_COMPARE(clipboard->text(), QStringLiteral("note2"));

        // With empty selection in findInput, Ctrl+C must NOT hijack and copy the whole note.
        QMetaObject::invokeMethod(findInput, "deselect");
        clipboard->setText(QStringLiteral("keep-me"));
        QTest::keyClick(h.window, Qt::Key_C, Qt::ControlModifier);
        QCoreApplication::processEvents();
        QCOMPARE(clipboard->text(), QStringLiteral("keep-me"));

        // Close FindBar, open RecentNotesOverlay, and verify Meta+V pastes into filterInput only.
        QTest::keyClick(h.window, Qt::Key_Escape);
        QTRY_COMPARE(findBar->isVisible(), false);

        QTest::keyClick(h.window, Qt::Key_P, Qt::ControlModifier);
        QTRY_COMPARE(recentOverlay->property("opened").toBool(), true);
        QTRY_VERIFY(filterInput->hasActiveFocus());

        clipboard->setText(QStringLiteral("proj"));
        QTest::keyClick(h.window, Qt::Key_V, Qt::MetaModifier);
        QTRY_COMPARE(filterInput->property("text").toString(), QStringLiteral("proj"));
        QCOMPARE(editor->property("text").toString(), QStringLiteral("Editor note content"));
    }

    void openFilePathInPlaceEditingAndScratchpadReturn() {
        UiHarness h;
        QVERIFY(h.init());

        QQuickItem *editor = h.findItem(QStringLiteral("editor"));
        QObject *confirmDialog = h.findObj(QStringLiteral("confirmDialog"));
        QVERIFY(editor && confirmDialog);

        // 1. Existing external file opens cleanly and saves back in-place without writing to SCRATCHPAD.
        const QString extDir = h.tmpDir.filePath(QStringLiteral("notes"));
        QVERIFY(QDir().mkpath(extDir));
        const QString existingExt = QDir(extDir).filePath(QStringLiteral("2026-12-01-meeting.md"));
        {
            QFile f(existingExt);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write("# Meeting Notes\nInitial line");
        }

        h.backend->openFilePath(existingExt);
        QCOMPARE(confirmDialog->property("opened").toBool(), false);
        QCOMPARE(h.backend->currentFileName(), QStringLiteral("2026-12-01-meeting.md"));
        QCOMPARE(h.backend->currentFilePath(), existingExt);
        QCOMPARE(h.backend->saveState(), QStringLiteral("saved"));
        QCOMPARE(h.backend->dirty(), false);
        QCOMPARE(editor->property("text").toString(), QStringLiteral("# Meeting Notes\nInitial line"));

        editor->forceActiveFocus();
        QTRY_VERIFY(editor->hasActiveFocus());
        editor->setProperty("cursorPosition", editor->property("length").toInt());
        typeText(h.window, QStringLiteral("\nSecond line"));
        QTRY_COMPARE(h.backend->dirty(), true);
        QCOMPARE(h.backend->saveState(), QStringLiteral("unsaved"));
        QVERIFY(h.backend->saveNow());

        QCOMPARE(h.backend->dirty(), false);
        QCOMPARE(h.backend->saveState(), QStringLiteral("saved"));
        QCOMPARE(h.backend->currentFileName(), QStringLiteral("2026-12-01-meeting.md"));
        QCOMPARE(h.backend->currentFilePath(), existingExt);
        QCOMPARE(h.backend->toastMessage(), QStringLiteral("Saved 2026-12-01-meeting.md"));
        {
            QFile f(existingExt);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(f.readAll(), QByteArray("# Meeting Notes\nInitial line\nSecond line"));
        }
        QVERIFY(!QFileInfo::exists(h.store->scratchDir()));

        // 2. Non-existent path opens empty ("fresh") without error and creates exact file on save.
        const QString dailyPath = h.tmpDir.filePath(QStringLiteral("daily-notes/2026-12-01.md"));
        h.backend->openFilePath(dailyPath);
        QCOMPARE(confirmDialog->property("opened").toBool(), false);
        QCOMPARE(h.backend->errorMessage(), QString{});
        QCOMPARE(h.backend->currentFileName(), QStringLiteral("2026-12-01.md"));
        QCOMPARE(h.backend->currentFilePath(), dailyPath);
        QCOMPARE(h.backend->saveState(), QStringLiteral("fresh"));
        QCOMPARE(h.backend->dirty(), false);
        QCOMPARE(editor->property("text").toString(), QString{});

        // Saving untouched brand-new non-existent file does not create it on disk.
        QVERIFY(h.backend->saveNow());
        QVERIFY(!QFileInfo::exists(dailyPath));

        editor->forceActiveFocus();
        QTRY_VERIFY(editor->hasActiveFocus());
        typeText(h.window, QStringLiteral("# Daily\nShipped"));
        QTRY_COMPARE(h.backend->dirty(), true);
        QVERIFY(h.backend->saveNow());

        QCOMPARE(h.backend->saveState(), QStringLiteral("saved"));
        QVERIFY(QFileInfo::exists(dailyPath));
        {
            QFile f(dailyPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(f.readAll(), QByteArray("# Daily\nShipped"));
        }
        QVERIFY(!QFileInfo::exists(h.store->scratchDir()));

        // 3. newNote() returns cleanly to SCRATCHPAD mode.
        h.backend->newNote();
        QCOMPARE(h.backend->currentFileName(), QString{});
        QCOMPARE(h.backend->currentFilePath(), QString{});
        QCOMPARE(h.backend->saveState(), QStringLiteral("fresh"));
        QCOMPARE(editor->property("text").toString(), QString{});

        // 4. Opening external file while a dirty scratch note is active auto-saves the scratch note
        // first and switches without showing confirmDialog.
        editor->forceActiveFocus();
        QTRY_VERIFY(editor->hasActiveFocus());
        typeText(h.window, QStringLiteral("Dirty Scratch Draft\nSaved before switch"));
        QTRY_COMPARE(h.backend->dirty(), true);

        h.backend->openFilePath(existingExt);
        QCOMPARE(confirmDialog->property("opened").toBool(), false);
        QCOMPARE(h.backend->currentFilePath(), existingExt);
        QCOMPARE(editor->property("text").toString(), QStringLiteral("# Meeting Notes\nInitial line\nSecond line"));

        const QStringList scratchFiles = QDir(h.store->scratchDir()).entryList({QStringLiteral("*.md")}, QDir::Files);
        QCOMPARE(scratchFiles.size(), 1);
        QVERIFY(scratchFiles.constFirst().endsWith(QStringLiteral("-dirty-scratch-draft.md")));

        // 5. Opening a file already inside SCRATCHPAD via openFilePath delegates to in-place scratchpad mode.
        const QString scratchNotePath = QDir(h.store->scratchDir()).filePath(scratchFiles.constFirst());
        h.backend->openFilePath(scratchNotePath);
        QCOMPARE(h.backend->currentFileName(), scratchFiles.constFirst());
        QCOMPARE(h.backend->currentFilePath(), scratchNotePath);
        QCOMPARE(h.backend->saveState(), QStringLiteral("saved"));
        editor->forceActiveFocus();
        QTRY_VERIFY(editor->hasActiveFocus());
        editor->setProperty("cursorPosition", editor->property("length").toInt());
        typeText(h.window, QStringLiteral("\nMore"));
        QTRY_COMPARE(h.backend->dirty(), true);
        QVERIFY(h.backend->saveNow());
        QCOMPARE(QDir(h.store->scratchDir()).entryList({QStringLiteral("*.md")}, QDir::Files), scratchFiles);
    }
};

QTEST_MAIN(UiTests)
#include "ui_tests.moc"
