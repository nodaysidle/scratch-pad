// Scratch Pad — fast, focused Omarchy 4.6 scratch pad that saves as you type.

#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "cli.h"
#include "notestore.h"
#include "portalfilepicker.h"
#include "singleinstance.h"
#include "theme.h"
#include "translator.h"

namespace {

bool shortcutMatches(const QObject *shortcut, const QKeySequence &key) {
    const QVariant seq = shortcut->property("sequence");
    if (seq.isValid() && !seq.toString().isEmpty() && QKeySequence(seq.toString()) == key)
        return true;

    const QVariant seqs = shortcut->property("sequences");
    if (seqs.isValid()) {
        const QVariantList list = seqs.toList();
        for (const QVariant &entry : list) {
            if (QKeySequence(entry.toString()) == key)
                return true;
        }
    }
    return false;
}

} // namespace

int main(int argc, char *argv[]) {
    if (const auto exitCode = Cli::maybeRun(argc, argv))
        return *exitCode;

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("scratch-pad"));
    app.setApplicationDisplayName(QStringLiteral("Scratch Pad"));
    app.setApplicationVersion(QStringLiteral("0.3.0"));

    // Matches the window to scratch-pad.desktop so the compositor (Wayland
    // app_id) and launcher resolve the installed icon.
    app.setDesktopFileName(QStringLiteral("scratch-pad"));
    QIcon fallbackIcon(QStringLiteral(":/icons/scratch-pad.svg"));
    if (fallbackIcon.isNull())
        fallbackIcon = QIcon(QStringLiteral(":/scratch-pad.svg"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("scratch-pad"), fallbackIcon));

    const QString initialFilePath = Cli::extractFileArgument(app.arguments());

    SingleInstance singleInstance;
    if (!SingleInstance::isDisabledByEnvironment()) {
        if (singleInstance.notifyExisting(initialFilePath))
            return 0;
        singleInstance.listen();
    }

    QQuickStyle::setStyle(QStringLiteral("Material"));

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    NoteStore store;
    PortalFilePicker picker;
    Backend backend(&store, &picker);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty(QStringLiteral("translator"), &translator);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    QObject::connect(&singleInstance, &SingleInstance::activationRequested, &app,
                     [&engine, &backend](const QString &filePath) {
                         if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
                             window->show();
                             window->raise();
                             window->requestActivate();
                         }
                         if (!filePath.isEmpty())
                             backend.openExternalPath(filePath);
                     });

    if (!initialFilePath.isEmpty()) {
        QTimer::singleShot(0, &app, [&backend, initialFilePath] {
            backend.openExternalPath(initialFilePath);
        });
    }

    // `omarchy agent look app` runs the app offscreen with these set: resize
    // when requested, activate Shortcuts listed in OMARCHY_LOOK_KEYS, grab the
    // settled window to OMARCHY_LOOK_SCREENSHOT, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split(QLatin1Char('x'));
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
            window && size.size() == 2) {
            window->resize(size[0].toInt(), size[1].toInt());
        }
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && shortcutMatches(shortcut, key)) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS")
                              ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS")
                              : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
