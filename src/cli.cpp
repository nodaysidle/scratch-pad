#include "cli.h"
#include "notestore.h"

#include <QDate>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringDecoder>
#include <cstdio>
#include <unistd.h>

namespace {

constexpr auto kVersion = "0.5.0";

void writeOut(const QByteArray &data) {
    if (!data.isEmpty())
        std::fwrite(data.constData(), 1, static_cast<size_t>(data.size()), stdout);
    std::fflush(stdout);
}

void writeErr(const QString &message) {
    const QByteArray bytes = (message + QLatin1Char('\n')).toUtf8();
    std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stderr);
    std::fflush(stderr);
}

void printHelp() {
    const QByteArray help =
        "Scratch Pad " "0.5.0" "\n"
        "\n"
        "Usage:\n"
        "  scratch-pad [file]                 Open the scratch pad (or load a file)\n"
        "  scratch-pad list [--json]          List notes in the selected notes folder\n"
        "  scratch-pad read <name>            Print a saved note to stdout\n"
        "  scratch-pad new [--stdin] [--json] [text...]\n"
        "                                     Create a new note in the selected notes folder\n"
        "  scratch-pad --version              Print version and exit\n"
        "  scratch-pad --help                 Show this help and exit\n";
    writeOut(help);
}

int runList(const QStringList &args) {
    bool asJson = false;
    for (const QString &arg : args) {
        if (arg == QLatin1String("--json")) {
            asJson = true;
        } else {
            writeErr(QStringLiteral("Unknown option for list: %1").arg(arg));
            return 1;
        }
    }

    NoteStore store;
    const QList<NoteStore::RecentNote> notes = store.listRecentNotes();
    if (asJson) {
        QJsonArray arr;
        for (const auto &note : notes) {
            QJsonObject obj;
            obj.insert(QStringLiteral("fileName"), note.fileName);
            obj.insert(QStringLiteral("filePath"), note.filePath);
            obj.insert(QStringLiteral("title"), note.title);
            obj.insert(QStringLiteral("snippet"), note.snippet);
            obj.insert(QStringLiteral("modifiedMs"), note.modifiedMs);
            arr.append(obj);
        }
        writeOut(QJsonDocument(arr).toJson(QJsonDocument::Compact) + "\n");
        return 0;
    }

    QByteArray out;
    for (const auto &note : notes) {
        out.append(note.fileName.toUtf8());
        if (!note.title.isEmpty()) {
            out.append('\t');
            out.append(note.title.toUtf8());
        }
        out.append('\n');
    }
    writeOut(out);
    return 0;
}

int runRead(const QStringList &args) {
    if (args.size() != 1) {
        writeErr(QStringLiteral("Usage: scratch-pad read <name>"));
        return 1;
    }

    NoteStore store;
    const NoteStore::ReadResult res = store.readNoteFile(args.constFirst());
    if (!res.ok) {
        writeErr(res.error.isEmpty() ? QStringLiteral("Failed to read note.") : res.error);
        return 1;
    }
    writeOut(res.text.toUtf8());
    return 0;
}

int runNew(const QStringList &args) {
    bool readStdin = false;
    bool asJson = false;
    QStringList positional;

    for (const QString &arg : args) {
        if (arg == QLatin1String("--stdin")) {
            readStdin = true;
        } else if (arg == QLatin1String("--json")) {
            asJson = true;
        } else if (arg.startsWith(QLatin1Char('-'))) {
            writeErr(QStringLiteral("Unknown option for new: %1").arg(arg));
            return 1;
        } else {
            positional.append(arg);
        }
    }

    QString text;
    if (readStdin || (positional.isEmpty() && !isatty(STDIN_FILENO))) {
        QFile input;
        if (!input.open(stdin, QIODevice::ReadOnly)) {
            writeErr(QStringLiteral("Failed to read standard input."));
            return 1;
        }
        const QByteArray raw = input.readAll();
        QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
        text = decoder.decode(raw);
        if (decoder.hasError()) {
            writeErr(QStringLiteral("Input is not valid UTF-8."));
            return 1;
        }
    } else if (!positional.isEmpty()) {
        text = positional.join(QLatin1Char(' '));
    }

    if (text.isEmpty()) {
        writeErr(QStringLiteral("Note text is empty. Pass text or pipe with --stdin."));
        return 1;
    }

    NoteStore store;
    const NoteStore::SaveResult res = store.saveNote(text, QString(), QDate::currentDate());
    if (!res.ok) {
        writeErr(res.error.isEmpty() ? QStringLiteral("Failed to save note.") : res.error);
        return 1;
    }

    if (asJson) {
        QJsonObject obj;
        obj.insert(QStringLiteral("fileName"), res.fileName);
        obj.insert(QStringLiteral("filePath"), res.filePath);
        writeOut(QJsonDocument(obj).toJson(QJsonDocument::Compact) + "\n");
    } else {
        writeOut((res.filePath + QLatin1Char('\n')).toUtf8());
    }
    return 0;
}

} // namespace

namespace Cli {

std::optional<int> maybeRun(int argc, char *argv[]) {
    if (argc < 2)
        return std::nullopt;

    const QString cmd = QString::fromLocal8Bit(argv[1]);
    if (cmd == QLatin1String("-h") || cmd == QLatin1String("--help")) {
        printHelp();
        return 0;
    }
    if (cmd == QLatin1String("-v") || cmd == QLatin1String("--version")) {
        writeOut(QByteArray("scratch-pad ") + kVersion + "\n");
        return 0;
    }

    QStringList rest;
    for (int i = 2; i < argc; ++i)
        rest.append(QString::fromLocal8Bit(argv[i]));

    if (cmd == QLatin1String("list"))
        return runList(rest);
    if (cmd == QLatin1String("read"))
        return runRead(rest);
    if (cmd == QLatin1String("new"))
        return runNew(rest);

    return std::nullopt;
}

QString extractFileArgument(const QStringList &arguments) {
    bool afterSeparator = false;
    for (int i = 1; i < arguments.size(); ++i) {
        const QString &arg = arguments.at(i);
        if (!afterSeparator && arg == QLatin1String("--")) {
            afterSeparator = true;
            continue;
        }
        if (!afterSeparator && arg.startsWith(QLatin1Char('-')))
            continue;
        if (!arg.isEmpty())
            return QFileInfo(arg).absoluteFilePath();
    }
    return {};
}

} // namespace Cli
