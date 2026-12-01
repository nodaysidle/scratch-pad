#include "editorhelper.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickTextDocument>
#include <QTextDocument>
#include <QtTest>

namespace {

QString applyResult(const QString &text, const EditorHelper::EditResult &r) {
    if (!r.changed)
        return text;
    return text.left(r.from) + r.replacement + text.mid(r.to);
}

} // namespace

class EditorHelperTests : public QObject {
    Q_OBJECT

private slots:
    void computeIndentCollapsedAndSelection() {
        // Collapsed cursor indent inserts 2 spaces at caret.
        {
            const QString t = QStringLiteral("hello");
            const auto r = EditorHelper::computeIndent(t, 2, 2, false);
            QVERIFY(r.changed);
            QCOMPARE(applyResult(t, r), QStringLiteral("he  llo"));
            QCOMPARE(r.selStart, 4);
            QCOMPARE(r.selEnd, 4);
        }

        // Collapsed cursor outdent removes 2 spaces and clamps cursor.
        {
            const QString t = QStringLiteral("  hello");
            const auto r = EditorHelper::computeIndent(t, 4, 4, true);
            QVERIFY(r.changed);
            QCOMPARE(applyResult(t, r), QStringLiteral("hello"));
            QCOMPARE(r.selStart, 2);
            QCOMPARE(r.selEnd, 2);
        }

        // Collapsed cursor outdent with no leading whitespace is a no-op.
        {
            const QString t = QStringLiteral("hello");
            const auto r = EditorHelper::computeIndent(t, 3, 3, true);
            QVERIFY(!r.changed);
        }

        // Whitespace-only line outdent.
        {
            const QString t = QStringLiteral("  ");
            const auto r = EditorHelper::computeIndent(t, 2, 2, true);
            QVERIFY(r.changed);
            QCOMPARE(applyResult(t, r), QString{});
            QCOMPARE(r.selStart, 0);
            QCOMPARE(r.selEnd, 0);
        }

        // Single-line selection indent & outdent.
        {
            const QString t = QStringLiteral("alpha\nbeta");
            const auto ind = EditorHelper::computeIndent(t, 0, 5, false);
            QVERIFY(ind.changed);
            QCOMPARE(applyResult(t, ind), QStringLiteral("  alpha\nbeta"));
            QCOMPARE(ind.selStart, 0);
            QCOMPARE(ind.selEnd, 7);

            const auto out = EditorHelper::computeIndent(applyResult(t, ind), ind.selStart, ind.selEnd, true);
            QVERIFY(out.changed);
            QCOMPARE(applyResult(applyResult(t, ind), out), t);
            QCOMPARE(out.selStart, 0);
            QCOMPARE(out.selEnd, 5);
        }

        // Multi-line selection indent & outdent including mixed/whitespace-only lines.
        {
            const QString t = QStringLiteral("one\n  \n  two\nthree");
            const auto ind = EditorHelper::computeIndent(t, 1, 12, false);
            QVERIFY(ind.changed);
            const QString indented = applyResult(t, ind);
            QCOMPARE(indented, QStringLiteral("  one\n    \n    two\nthree"));
            QCOMPARE(ind.selStart, 3);
            QCOMPARE(ind.selEnd, 18);

            const auto out = EditorHelper::computeIndent(indented, ind.selStart, ind.selEnd, true);
            QVERIFY(out.changed);
            QCOMPARE(applyResult(indented, out), t);
            QCOMPARE(out.selStart, 1);
            QCOMPARE(out.selEnd, 12);
        }
    }

    void computeEnterMarkersAndGuards() {
        // Bullet lists: -, *, +
        for (const QString &marker : {QStringLiteral("- "), QStringLiteral("* "), QStringLiteral("+ ")}) {
            const QString t = marker + QStringLiteral("item");
            const auto r = EditorHelper::computeEnter(t, t.size(), t.size());
            QVERIFY(r.changed);
            QCOMPARE(applyResult(t, r), t + QStringLiteral("\n") + marker);
            QCOMPARE(r.selStart, applyResult(t, r).size());
            QCOMPARE(r.selEnd, r.selStart);
        }

        // Ordered list increment.
        {
            const QString t = QStringLiteral("  1. first");
            const auto r = EditorHelper::computeEnter(t, t.size(), t.size());
            QVERIFY(r.changed);
            QCOMPARE(applyResult(t, r), QStringLiteral("  1. first\n  2. "));
        }

        // Huge-number overflow safety (qint64 max and beyond).
        {
            const QString maxStr = QStringLiteral("9223372036854775807. huge");
            const auto r1 = EditorHelper::computeEnter(maxStr, maxStr.size(), maxStr.size());
            QVERIFY(r1.changed);
            QCOMPARE(applyResult(maxStr, r1),
                     QStringLiteral("9223372036854775807. huge\n9223372036854775807. "));

            const QString overflowStr = QStringLiteral("9999999999999999999999999999. huge");
            const auto r2 = EditorHelper::computeEnter(overflowStr, overflowStr.size(), overflowStr.size());
            QVERIFY(r2.changed);
            QVERIFY(!r2.replacement.contains(QLatin1Char('-')));
            QCOMPARE(r2.replacement, QStringLiteral("\n9223372036854775807. "));
        }

        // Task list continuation (- [ ] and - [x] both continue as - [ ] ).
        {
            const QString t1 = QStringLiteral("- [ ] todo");
            const auto r1 = EditorHelper::computeEnter(t1, t1.size(), t1.size());
            QVERIFY(r1.changed);
            QCOMPARE(applyResult(t1, r1), QStringLiteral("- [ ] todo\n- [ ] "));

            const QString t2 = QStringLiteral("  - [x] done");
            const auto r2 = EditorHelper::computeEnter(t2, t2.size(), t2.size());
            QVERIFY(r2.changed);
            QCOMPARE(applyResult(t2, r2), QStringLiteral("  - [x] done\n  - [ ] "));
        }

        // caretBeforeIndent guard: caret inside leading whitespace does nothing.
        {
            const QString t = QStringLiteral("    - item");
            QVERIFY(!EditorHelper::computeEnter(t, 0, 0).changed);
            QVERIFY(!EditorHelper::computeEnter(t, 2, 2).changed);
            QVERIFY(!EditorHelper::computeEnter(t, 3, 3).changed);
        }

        // Caret-before-marker-end guard: caret inside marker does nothing.
        {
            const QString t = QStringLiteral("  - [ ] item");
            // indent is 2, marker "- [ ] " is length 6 (indices 2..7), body starts at 8.
            for (int pos = 2; pos < 8; ++pos) {
                QVERIFY2(!EditorHelper::computeEnter(t, pos, pos).changed,
                         qPrintable(QStringLiteral("Expected no-op at pos %1").arg(pos)));
            }
            QVERIFY(EditorHelper::computeEnter(t, 8, 8).changed);
        }

        // Empty marker exits list by clearing the line.
        {
            const QString t = QStringLiteral("first\n  - ");
            const auto r = EditorHelper::computeEnter(t, t.size(), t.size());
            QVERIFY(r.changed);
            QCOMPARE(applyResult(t, r), QStringLiteral("first\n"));
            QCOMPARE(r.selStart, 6);
            QCOMPARE(r.selEnd, 6);
        }
        {
            const QString t = QStringLiteral("- [ ] ");
            const auto r = EditorHelper::computeEnter(t, t.size(), t.size());
            QVERIFY(r.changed);
            QCOMPARE(applyResult(t, r), QString{});
            QCOMPARE(r.selStart, 0);
            QCOMPARE(r.selEnd, 0);
        }
    }

    void findMatchesCaseRepeatedAndUnicode() {
        QVERIFY(EditorHelper::findMatches(QString{}, QStringLiteral("a"), false).isEmpty());
        QVERIFY(EditorHelper::findMatches(QStringLiteral("abc"), QString{}, false).isEmpty());

        // Case-insensitive vs case-sensitive.
        const QString text = QStringLiteral("Alpha alpha ALPHA");
        const QVariantList ci = EditorHelper::findMatches(text, QStringLiteral("alpha"), false);
        QCOMPARE(ci.size(), 3);
        QCOMPARE(ci[0].toMap().value(QStringLiteral("start")).toInt(), 0);
        QCOMPARE(ci[0].toMap().value(QStringLiteral("end")).toInt(), 5);
        QCOMPARE(ci[1].toMap().value(QStringLiteral("start")).toInt(), 6);
        QCOMPARE(ci[1].toMap().value(QStringLiteral("end")).toInt(), 11);
        QCOMPARE(ci[2].toMap().value(QStringLiteral("start")).toInt(), 12);
        QCOMPARE(ci[2].toMap().value(QStringLiteral("end")).toInt(), 17);

        const QVariantList cs = EditorHelper::findMatches(text, QStringLiteral("alpha"), true);
        QCOMPARE(cs.size(), 1);
        QCOMPARE(cs[0].toMap().value(QStringLiteral("start")).toInt(), 6);
        QCOMPARE(cs[0].toMap().value(QStringLiteral("end")).toInt(), 11);

        // Non-overlapping repeated matches ("aaaa" with "aa" -> [0,2], [2,4]).
        const QVariantList rep = EditorHelper::findMatches(QStringLiteral("aaaa"), QStringLiteral("aa"), false);
        QCOMPARE(rep.size(), 2);
        QCOMPARE(rep[0].toMap().value(QStringLiteral("start")).toInt(), 0);
        QCOMPARE(rep[0].toMap().value(QStringLiteral("end")).toInt(), 2);
        QCOMPARE(rep[1].toMap().value(QStringLiteral("start")).toInt(), 2);
        QCOMPARE(rep[1].toMap().value(QStringLiteral("end")).toInt(), 4);

        // Unicode surrogate pairs: UTF-16 code unit indices.
        const QString uni = QString::fromUtf8("😀 foo 😀 foo");
        // "😀" = 2 UTF-16 units, " " = 1 -> first "foo" at [3, 6], second "foo" at [10, 13].
        const QVariantList uMatches = EditorHelper::findMatches(uni, QStringLiteral("foo"), true);
        QCOMPARE(uMatches.size(), 2);
        QCOMPARE(uMatches[0].toMap().value(QStringLiteral("start")).toInt(), 3);
        QCOMPARE(uMatches[0].toMap().value(QStringLiteral("end")).toInt(), 6);
        QCOMPARE(uMatches[1].toMap().value(QStringLiteral("start")).toInt(), 10);
        QCOMPARE(uMatches[1].toMap().value(QStringLiteral("end")).toInt(), 13);
    }

    void quickTextDocumentRawAndUndoableEdits() {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nTextEdit {}\n", QUrl());
        std::unique_ptr<QObject> obj(component.create());
        QVERIFY2(obj != nullptr, qPrintable(component.errorString()));

        auto *quickDoc = obj->property("textDocument").value<QQuickTextDocument *>();
        QVERIFY(quickDoc != nullptr);
        QTextDocument *textDoc = quickDoc->textDocument();
        QVERIFY(textDoc != nullptr);

        // rawDocumentText preserves NBSP (U+00A0) and converts U+2029 paragraph separator to '\n'.
        const QString nbspMulti = QStringLiteral("a") + QChar(0x00A0) + QStringLiteral("b\nc");
        textDoc->setPlainText(nbspMulti);
        QCOMPARE(EditorHelper::rawDocumentText(quickDoc), nbspMulti);

        // replaceDocumentUndoable with non-empty text + single-step undo.
        EditorHelper::replaceDocumentUndoable(quickDoc, QStringLiteral("replaced content"));
        QCOMPARE(EditorHelper::rawDocumentText(quickDoc), QStringLiteral("replaced content"));
        textDoc->undo();
        QCOMPARE(EditorHelper::rawDocumentText(quickDoc), nbspMulti);

        // replaceDocumentUndoable with empty replacement + single-step undo.
        EditorHelper::replaceDocumentUndoable(quickDoc, QString{});
        QCOMPARE(EditorHelper::rawDocumentText(quickDoc), QString{});
        textDoc->undo();
        QCOMPARE(EditorHelper::rawDocumentText(quickDoc), nbspMulti);

        // applyEditUndoable with text insertion + single-step undo.
        EditorHelper::applyEditUndoable(quickDoc, 0, 3, QStringLiteral("XY"));
        QCOMPARE(EditorHelper::rawDocumentText(quickDoc), QStringLiteral("XY\nc"));
        textDoc->undo();
        QCOMPARE(EditorHelper::rawDocumentText(quickDoc), nbspMulti);

        // applyEditUndoable with empty replacement (deletion) + single-step undo.
        EditorHelper::applyEditUndoable(quickDoc, 0, 3, QString{});
        QCOMPARE(EditorHelper::rawDocumentText(quickDoc), QStringLiteral("\nc"));
        textDoc->undo();
        QCOMPARE(EditorHelper::rawDocumentText(quickDoc), nbspMulti);
    }
};

QTEST_MAIN(EditorHelperTests)
#include "editorhelper_tests.moc"
