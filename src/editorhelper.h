#pragma once

#include <QString>
#include <QVariantList>

class QQuickTextDocument;

class EditorHelper {
public:
    struct EditResult {
        bool changed = false;
        int from = 0;
        int to = 0;
        QString replacement;
        int selStart = 0;
        int selEnd = 0;
    };

    static EditResult lineEdit(const QString &text, const QString &command, int start, int end);
    static EditResult computeIndent(const QString &text, int selStart, int selEnd, bool outdent);
    static EditResult computeEnter(const QString &text, int selStart, int selEnd);
    static QVariantList findMatches(const QString &text, const QString &query, bool caseSensitive);

    static QString rawDocumentText(QQuickTextDocument *doc);
    static void replaceDocumentUndoable(QQuickTextDocument *doc, const QString &newText);
    static void applyEditUndoable(QQuickTextDocument *doc, int from, int to, const QString &replacement);
};
