#include "editorhelper.h"

#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QTextCursor>
#include <QTextDocument>
#include <QVariantMap>

#include <algorithm>
#include <limits>

namespace {

constexpr int kIndentWidth = 2;

int clampPos(int pos, int maxLen) {
    return std::clamp(pos, 0, maxLen);
}

int lineStartOf(const QString &text, int pos) {
    if (pos <= 0) {
        return 0;
    }
    const int nl = text.lastIndexOf(QLatin1Char('\n'), pos - 1);
    return (nl < 0) ? 0 : nl + 1;
}

int lineEndOf(const QString &text, int pos) {
    const int nl = text.indexOf(QLatin1Char('\n'), pos);
    return (nl < 0) ? static_cast<int>(text.size()) : nl;
}

int removableIndentChars(const QString &line) {
    if (line.isEmpty()) {
        return 0;
    }
    if (line[0] == QLatin1Char('\t')) {
        return 1;
    }
    int spaces = 0;
    while (spaces < kIndentWidth && spaces < line.size() && line[spaces] == QLatin1Char(' ')) {
        ++spaces;
    }
    return spaces;
}

} // namespace

EditorHelper::EditResult EditorHelper::computeIndent(const QString &text,
                                                     int selStart,
                                                     int selEnd,
                                                     bool outdent) {
    const int len = static_cast<int>(text.size());
    const int start = clampPos(std::min(selStart, selEnd), len);
    const int end = clampPos(std::max(selStart, selEnd), len);

    // Collapsed cursor: indent inserts 2 spaces at caret; outdent removes leading indent on line.
    if (start == end) {
        if (!outdent) {
            return {true, start, start, QStringLiteral("  "), start + kIndentWidth, start + kIndentWidth};
        }
        const int ls = lineStartOf(text, start);
        const int le = lineEndOf(text, start);
        const int removeCount = removableIndentChars(text.mid(ls, le - ls));
        if (removeCount == 0) {
            return {false, start, end, {}, start, end};
        }
        const int newPos = std::max(ls, start - removeCount);
        return {true, ls, ls + removeCount, QString{}, newPos, newPos};
    }

    // Non-empty selection: indent or outdent every line covered by the selection.
    const bool endsOnNewline = (end > start && text[end - 1] == QLatin1Char('\n'));
    const int effectiveEnd = endsOnNewline ? (end - 1) : end;

    const int blockStart = lineStartOf(text, start);
    const int blockEnd = lineEndOf(text, effectiveEnd);
    const QString block = text.mid(blockStart, blockEnd - blockStart);
    const QStringList lines = block.split(QLatin1Char('\n'));

    QStringList updated;
    updated.reserve(lines.size());

    bool anyChanged = false;
    int firstLineDelta = 0;
    int lastLineDelta = 0;
    int totalDelta = 0;
    int origLineStart = blockStart;
    int lastLineOrigStart = blockStart;

    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines[i];
        lastLineOrigStart = origLineStart;
        int delta = 0;

        if (!outdent) {
            updated.append(QStringLiteral("  ") + line);
            delta = kIndentWidth;
            anyChanged = true;
        } else {
            const int removeCount = removableIndentChars(line);
            if (removeCount > 0) {
                updated.append(line.mid(removeCount));
                delta = -removeCount;
                anyChanged = true;
            } else {
                updated.append(line);
            }
        }

        if (i == 0) {
            firstLineDelta = delta;
        }
        lastLineDelta = delta;
        totalDelta += delta;
        origLineStart += static_cast<int>(line.size()) + 1;
    }

    if (!anyChanged) {
        return {false, start, end, {}, start, end};
    }

    const QString replacement = updated.join(QLatin1Char('\n'));
    const int newSelStart = (start == blockStart)
                                ? blockStart
                                : std::max(blockStart, start + firstLineDelta);

    int newSelEnd = 0;
    if (endsOnNewline) {
        newSelEnd = end + totalDelta;
    } else {
        const int lastLineNewStart = lastLineOrigStart + (totalDelta - lastLineDelta);
        const int offsetInLastLine = end - lastLineOrigStart;
        newSelEnd = lastLineNewStart + std::max(0, offsetInLastLine + lastLineDelta);
    }
    newSelEnd = std::max(newSelStart, newSelEnd);

    return {true, blockStart, blockEnd, replacement, newSelStart, newSelEnd};
}

EditorHelper::EditResult EditorHelper::computeEnter(const QString &text, int selStart, int selEnd) {
    const int len = static_cast<int>(text.size());
    const int start = clampPos(std::min(selStart, selEnd), len);
    const int end = clampPos(std::max(selStart, selEnd), len);

    const int ls = lineStartOf(text, start);
    const int le = lineEndOf(text, start);
    const QString line = text.mid(ls, le - ls);

    int indentLen = 0;
    while (indentLen < line.size() &&
           (line[indentLen] == QLatin1Char(' ') || line[indentLen] == QLatin1Char('\t'))) {
        ++indentLen;
    }
    const QString indent = line.left(indentLen);
    const int contentStart = ls + indentLen;

    // Caret-before-indent guard: never continue/delete markers or duplicate indent
    // when the caret sits inside leading whitespace.
    if (start < contentStart) {
        return {false, start, end, {}, start, end};
    }

    const QString rest = line.mid(indentLen);

    static const QRegularExpression kTaskRe(QStringLiteral(R"(^([-*+]) \[[ xX]\] )"));
    static const QRegularExpression kBulletRe(QStringLiteral(R"(^([-*+]) )"));
    static const QRegularExpression kOrderedRe(QStringLiteral(R"(^(\d+)\. )"));

    int markerLen = 0;
    QString nextMarker;

    if (const auto m = kTaskRe.match(rest); m.hasMatch()) {
        markerLen = static_cast<int>(m.capturedLength(0));
        nextMarker = m.captured(1) + QStringLiteral(" [ ] ");
    } else if (const auto m = kBulletRe.match(rest); m.hasMatch()) {
        markerLen = static_cast<int>(m.capturedLength(0));
        nextMarker = m.captured(1) + QLatin1Char(' ');
    } else if (const auto m = kOrderedRe.match(rest); m.hasMatch()) {
        markerLen = static_cast<int>(m.capturedLength(0));
        bool ok = false;
        const qint64 num = m.captured(1).toLongLong(&ok);
        qint64 nextNum = std::numeric_limits<qint64>::max();
        if (ok && num >= 0 && num < std::numeric_limits<qint64>::max()) {
            nextNum = num + 1;
        }
        nextMarker = QString::number(nextNum) + QStringLiteral(". ");
    }

    if (markerLen > 0) {
        // Caret-before-marker-end guard: do not continue or delete marker if caret
        // is inside the list marker itself.
        if (start < contentStart + markerLen) {
            return {false, start, end, {}, start, end};
        }

        const QString itemBody = rest.mid(markerLen);
        if (start == end && itemBody.trimmed().isEmpty()) {
            // Empty list item: exit list cleanly by removing the marker line.
            return {true, ls, le, QString{}, ls, ls};
        }

        const QString replacement = QLatin1Char('\n') + indent + nextMarker;
        const int caret = start + static_cast<int>(replacement.size());
        return {true, start, end, replacement, caret, caret};
    }

    if (indentLen > 0) {
        const QString replacement = QLatin1Char('\n') + indent;
        const int caret = start + static_cast<int>(replacement.size());
        return {true, start, end, replacement, caret, caret};
    }

    return {false, start, end, {}, start, end};
}

QVariantList EditorHelper::findMatches(const QString &text,
                                       const QString &query,
                                       bool caseSensitive) {
    QVariantList matches;
    if (text.isEmpty() || query.isEmpty()) {
        return matches;
    }

    const Qt::CaseSensitivity cs = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    const qsizetype qLen = query.size();
    qsizetype pos = 0;

    while (pos <= text.size() - qLen) {
        const qsizetype idx = text.indexOf(query, pos, cs);
        if (idx < 0) {
            break;
        }
        QVariantMap entry;
        entry.insert(QStringLiteral("start"), static_cast<int>(idx));
        entry.insert(QStringLiteral("end"), static_cast<int>(idx + qLen));
        matches.append(entry);
        pos = idx + qLen;
    }

    return matches;
}

QString EditorHelper::rawDocumentText(QQuickTextDocument *doc) {
    if (!doc || !doc->textDocument()) {
        return {};
    }
    QString raw = doc->textDocument()->toRawText();
    raw.replace(QChar(0x2029), QLatin1Char('\n'));
    return raw;
}

void EditorHelper::replaceDocumentUndoable(QQuickTextDocument *doc, const QString &newText) {
    if (!doc || !doc->textDocument()) {
        return;
    }
    QTextDocument *textDoc = doc->textDocument();
    QTextCursor cursor(textDoc);
    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    if (newText.isEmpty()) {
        cursor.removeSelectedText();
    } else {
        cursor.insertText(newText);
    }
    cursor.endEditBlock();
}

void EditorHelper::applyEditUndoable(QQuickTextDocument *doc,
                                     int from,
                                     int to,
                                     const QString &replacement) {
    if (!doc || !doc->textDocument()) {
        return;
    }
    QTextDocument *textDoc = doc->textDocument();
    const int maxPos = std::max(0, textDoc->characterCount() - 1);
    const int clampedFrom = clampPos(std::min(from, to), maxPos);
    const int clampedTo = clampPos(std::max(from, to), maxPos);

    QTextCursor cursor(textDoc);
    cursor.beginEditBlock();
    cursor.setPosition(clampedFrom);
    cursor.setPosition(clampedTo, QTextCursor::KeepAnchor);
    if (replacement.isEmpty()) {
        cursor.removeSelectedText();
    } else {
        cursor.insertText(replacement);
    }
    cursor.endEditBlock();
}

EditorHelper::EditResult EditorHelper::lineEdit(const QString &text, const QString &command, int start, int end) {
    start = clampPos(start, text.size());
    end = clampPos(end, text.size());
    const int first = lineStartOf(text, start);
    const int last = lineEndOf(text, end > start ? end - 1 : end);
    const QString block = text.mid(first, last - first);
    if (command == "duplicate") {
        const int offset = block.size() + 1;
        return {true, last, last, '\n' + block, start + offset, end + offset};
    }
    if (command == "up" && first > 0) {
        const int before = lineStartOf(text, first - 1);
        const int delta = first - before;
        return {true, before, last, block + '\n' + text.mid(before, delta - 1),
                start - delta, end - delta};
    }
    if (command == "down" && last < text.size()) {
        const int after = lineEndOf(text, last + 1);
        const int delta = after - last;
        return {true, first, after, text.mid(last + 1, delta - 1) + '\n' + block,
                start + delta, qMin(after, end + delta)};
    }
    if (command != "check")
        return {};

    static const QRegularExpression task(QStringLiteral(R"(^(\s*)([-*+] |\d+[.)] )?(\[[ xX]\] ?)?(.*)$)"));
    QStringList lines = block.split('\n');
    for (QString &line : lines) {
        const auto m = task.match(line);
        const QString marker = m.captured(2).isEmpty() ? QStringLiteral("- ") : m.captured(2);
        const bool checked = m.captured(3).contains('x', Qt::CaseInsensitive);
        const bool create = m.captured(3).isEmpty();
        line = m.captured(1) + marker + (checked || create ? "[ ] " : "[x] ") + m.captured(4);
    }
    const auto replacement = lines.join('\n');
    const int offset = replacement.size() - block.size();
    return {true, first, last, replacement, start == end ? start + offset : start, end + offset};
}
