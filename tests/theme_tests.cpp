#include "theme.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

namespace {

bool writeFile(const QString &path, const QByteArray &content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return f.write(content) == content.size();
}

} // namespace

class ThemeTests : public QObject {
    Q_OBJECT

private slots:
    void colorsTomlParsingFormats() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString path = dir.filePath(QStringLiteral("colors.toml"));
        QVERIFY(writeFile(path,
            "# Leading comment\n"
            "background = \"#1a1b26\" # double quoted + trailing comment\n"
            "foreground = '#c0caf5'   # single quoted\n"
            "accent = #7aa2f7         # bare value\n"
            "red = \"#f7768e\"\n"
            "green = '#9ece6a'\n"
            "blue = #2ac3de\n"
            "invalid_hex = \"#12345\"\n"
            "not_a_pair\n"));

        const Theme::Palette p = Theme::readThemeColors(path);
        QCOMPARE(p.colors.value(QStringLiteral("background")), QColor(QStringLiteral("#1a1b26")));
        QCOMPARE(p.colors.value(QStringLiteral("foreground")), QColor(QStringLiteral("#c0caf5")));
        QCOMPARE(p.colors.value(QStringLiteral("accent")), QColor(QStringLiteral("#7aa2f7")));
        QCOMPARE(p.colors.value(QStringLiteral("red")), QColor(QStringLiteral("#f7768e")));
        QCOMPARE(p.colors.value(QStringLiteral("green")), QColor(QStringLiteral("#9ece6a")));
        QCOMPARE(p.colors.value(QStringLiteral("blue")), QColor(QStringLiteral("#2ac3de")));
        QVERIFY(!p.colors.contains(QStringLiteral("invalid_hex")));
        QCOMPARE(p.light, false);
    }

    void legacyAliasesAndThemeType() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString path = dir.filePath(QStringLiteral("colors.toml"));
        QVERIFY(writeFile(path,
            "bg = \"#111214\"\n"
            "color0 = \"#222222\"\n"
            "color7 = \"#e0e0e0\"\n"
            "color1 = \"#ee3344\"\n"
            "color8 = \"#555666\"\n"
            "selection_background = \"#334455\"\n"
            "theme_type = \"light\" # legacy mode key\n"));

        const Theme::Palette p = Theme::readThemeColors(path);
        QCOMPARE(p.colors.value(QStringLiteral("background")), QColor(QStringLiteral("#111214")));
        QCOMPARE(p.colors.value(QStringLiteral("foreground")), QColor(QStringLiteral("#e0e0e0")));
        QCOMPARE(p.colors.value(QStringLiteral("red")), QColor(QStringLiteral("#ee3344")));
        QCOMPARE(p.colors.value(QStringLiteral("muted")), QColor(QStringLiteral("#555666")));
        QCOMPARE(p.colors.value(QStringLiteral("selection")), QColor(QStringLiteral("#334455")));
        QCOMPARE(p.light, true);

        // Verify color0 and fg fallback when primary keys are absent.
        const QString path2 = dir.filePath(QStringLiteral("colors2.toml"));
        QVERIFY(writeFile(path2,
            "color0 = \"#101010\"\n"
            "fg = \"#efefef\"\n"
            "color8 = \"#444444\"\n"));
        const Theme::Palette p2 = Theme::readThemeColors(path2);
        QCOMPARE(p2.colors.value(QStringLiteral("background")), QColor(QStringLiteral("#101010")));
        QCOMPARE(p2.colors.value(QStringLiteral("foreground")), QColor(QStringLiteral("#efefef")));
        QCOMPARE(p2.colors.value(QStringLiteral("selection")), QColor(QStringLiteral("#444444")));
    }

    void selectionAndAccentForegroundContrast() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // Case 1: bright accent (#FFD60A, lum > 0.179) -> black; bright selection without
        // selection_foreground + white foreground (low contrast) -> black.
        const QString current1 = dir.filePath(QStringLiteral("c1"));
        QVERIFY(writeFile(current1 + QStringLiteral("/theme/colors.toml"),
            "background = \"#101010\"\n"
            "foreground = \"#ffffff\"\n"
            "accent = \"#FFD60A\"\n"
            "selection = \"#f0f0f0\"\n"));
        Theme t1(current1);
        QCOMPARE(t1.accentForeground(), QColor(QStringLiteral("black")));
        QCOMPARE(t1.selectionForeground(), QColor(QStringLiteral("black")));

        // Case 2: dark accent (#1e3a8a, lum <= 0.179) -> white; dark selection + high-contrast
        // foreground preserves foreground.
        const QString current2 = dir.filePath(QStringLiteral("c2"));
        QVERIFY(writeFile(current2 + QStringLiteral("/theme/colors.toml"),
            "background = \"#101010\"\n"
            "foreground = \"#e6e6e9\"\n"
            "accent = \"#1e3a8a\"\n"
            "selection = \"#202028\"\n"));
        Theme t2(current2);
        QCOMPARE(t2.accentForeground(), QColor(QStringLiteral("white")));
        QCOMPARE(t2.selectionForeground(), QColor(QStringLiteral("#e6e6e9")));

        // Case 3: dark selection + low-contrast dark foreground -> white fallback.
        const QString current3 = dir.filePath(QStringLiteral("c3"));
        QVERIFY(writeFile(current3 + QStringLiteral("/theme/colors.toml"),
            "background = \"#101010\"\n"
            "foreground = \"#222222\"\n"
            "selection = \"#181818\"\n"));
        Theme t3(current3);
        QCOMPARE(t3.selectionForeground(), QColor(QStringLiteral("white")));

        // Case 4: explicit selection_foreground is respected verbatim.
        const QString current4 = dir.filePath(QStringLiteral("c4"));
        QVERIFY(writeFile(current4 + QStringLiteral("/theme/colors.toml"),
            "background = \"#101010\"\n"
            "foreground = \"#e6e6e9\"\n"
            "selection = \"#303040\"\n"
            "selection_foreground = \"#abcdef\"\n"));
        Theme t4(current4);
        QCOMPARE(t4.selectionForeground(), QColor(QStringLiteral("#abcdef")));
    }

    void lightModeSiblingAndLuminanceFallback() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // Sibling light.mode triggers light = true even with dark background if mode absent.
        const QString d1 = dir.filePath(QStringLiteral("sibling"));
        QVERIFY(writeFile(d1 + QStringLiteral("/colors.toml"),
            "background = \"#1a1a1a\"\n"
            "foreground = \"#eeeeee\"\n"));
        QVERIFY(writeFile(d1 + QStringLiteral("/light.mode"), ""));
        QCOMPARE(Theme::readThemeColors(d1 + QStringLiteral("/colors.toml")).light, true);

        // Explicit mode = "dark" overrides sibling light.mode.
        QVERIFY(writeFile(d1 + QStringLiteral("/colors.toml"),
            "background = \"#ffffff\"\n"
            "mode = \"dark\"\n"));
        QCOMPARE(Theme::readThemeColors(d1 + QStringLiteral("/colors.toml")).light, false);

        // Luminance fallback: r+g+b > 382 -> light; <= 382 -> dark.
        const QString pLight = dir.filePath(QStringLiteral("lum_light.toml"));
        QVERIFY(writeFile(pLight, "background = \"#808080\"\n")); // 128*3 = 384 > 382
        QCOMPARE(Theme::readThemeColors(pLight).light, true);

        const QString pBoundary = dir.filePath(QStringLiteral("lum_dark.toml"));
        QVERIFY(writeFile(pBoundary, "background = \"#7f7f80\"\n")); // 127+127+128 = 382 (not > 382)
        QCOMPARE(Theme::readThemeColors(pBoundary).light, false);
    }

    void nonOmarchyDarkFallback() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        Theme theme(dir.filePath(QStringLiteral("nonexistent/current")));
        QCOMPARE(theme.background(), QColor(QStringLiteral("#0e0e10")));
        QCOMPARE(theme.foreground(), QColor(QStringLiteral("#e6e6e9")));
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#FFD60A")));
        QCOMPARE(theme.accentForeground(), QColor(QStringLiteral("black")));
        QCOMPARE(theme.light(), false);
        QCOMPARE(theme.baseTextSize(), 12);
        QCOMPARE(theme.editorFontSize(), 12);
        QVERIFY(!theme.monoFamily().isEmpty());
    }

    void liveWatcherAtomicSwap() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString currentDir = dir.filePath(QStringLiteral("current"));
        const QString themeDir = currentDir + QStringLiteral("/theme");
        QVERIFY(writeFile(themeDir + QStringLiteral("/colors.toml"),
            "background = \"#101010\"\n"
            "foreground = \"#eeeeee\"\n"
            "accent = \"#ff0000\"\n"));

        Theme theme(currentDir);
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#ff0000")));

        // Atomic swap: stage next-theme, remove theme, rename next-theme -> theme.
        const QString nextDir = currentDir + QStringLiteral("/next-theme");
        QVERIFY(writeFile(nextDir + QStringLiteral("/colors.toml"),
            "background = \"#101010\"\n"
            "foreground = \"#eeeeee\"\n"
            "accent = \"#00ff00\"\n"));
        QVERIFY(QDir(themeDir).removeRecursively());
        QVERIFY(QDir().rename(nextDir, themeDir));

        QTRY_COMPARE_WITH_TIMEOUT(theme.accent(), QColor(QStringLiteral("#00ff00")), 3000);

        // Second swap verifies watcher re-armed cleanly after first swap.
        QVERIFY(writeFile(nextDir + QStringLiteral("/colors.toml"),
            "background = \"#101010\"\n"
            "foreground = \"#eeeeee\"\n"
            "accent = \"#0000ff\"\n"));
        QVERIFY(QDir(themeDir).removeRecursively());
        QVERIFY(QDir().rename(nextDir, themeDir));

        QTRY_COMPARE_WITH_TIMEOUT(theme.accent(), QColor(QStringLiteral("#0000ff")), 3000);
    }

    void liveWatcherCreatedAfterStart() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString currentDir = dir.filePath(QStringLiteral("state/current"));
        Theme theme(currentDir);
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#FFD60A")));

        // Create missing ancestor + current/theme/colors.toml after Theme started.
        const QString colorsPath = currentDir + QStringLiteral("/theme/colors.toml");
        QVERIFY(writeFile(colorsPath,
            "background = \"#111111\"\n"
            "foreground = \"#f0f0f0\"\n"
            "accent = \"#123456\"\n"));

        QTRY_COMPARE_WITH_TIMEOUT(theme.accent(), QColor(QStringLiteral("#123456")), 3000);

        // Subsequent edit confirms watcher re-armed on the newly created files.
        QVERIFY(writeFile(colorsPath,
            "background = \"#111111\"\n"
            "foreground = \"#f0f0f0\"\n"
            "accent = \"#654321\"\n"));

        QTRY_COMPARE_WITH_TIMEOUT(theme.accent(), QColor(QStringLiteral("#654321")), 3000);
    }

    void shellBaseSizeAndZoomClamping() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString shellToml = dir.filePath(QStringLiteral("shell.toml"));
        QVERIFY(writeFile(shellToml,
            "[other]\n"
            "base-size = 99\n"
            "\n"
            "[font]\n"
            "base-size = 15 # user preference\n"));

        QCOMPARE(Theme::readShellBaseSize(shellToml), 15);
        QCOMPARE(Theme::readShellBaseSize(dir.filePath(QStringLiteral("missing.toml"))), -1);

        Theme theme(dir.filePath(QStringLiteral("current")), shellToml);
        QCOMPARE(theme.baseTextSize(), 15);
        QCOMPARE(theme.zoomDelta(), 0);
        QCOMPARE(theme.editorFontSize(), 15);

        for (int i = 0; i < 20; ++i)
            theme.zoomIn();
        QCOMPARE(theme.zoomDelta(), 12);
        QCOMPARE(theme.editorFontSize(), 27);

        theme.zoomReset();
        QCOMPARE(theme.zoomDelta(), 0);
        QCOMPARE(theme.editorFontSize(), 15);

        for (int i = 0; i < 10; ++i)
            theme.zoomOut();
        QCOMPARE(theme.zoomDelta(), -4);
        QCOMPARE(theme.editorFontSize(), 11);

        // Also test editorFontSize lower clamp (9) with small base-size.
        QVERIFY(writeFile(shellToml, "[font]\nbase-size = 10\n"));
        QTRY_COMPARE_WITH_TIMEOUT(theme.baseTextSize(), 10, 3000);
        // base 10 + zoomDelta -4 = 6 -> clamped to 9
        QCOMPARE(theme.editorFontSize(), 9);
    }

    void hyprlandRoundingLiveUpdate() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString valueFile = dir.filePath(QStringLiteral("rounding.txt"));
        QVERIFY(writeFile(valueFile, "10\n"));

        const QString fakeHyprctl = dir.filePath(QStringLiteral("fake-hyprctl.sh"));
        const QByteArray script =
            "#!/bin/sh\n"
            "val=$(cat \"" + valueFile.toUtf8() + "\")\n"
            "printf '{\"option\":\"decoration:rounding\",\"int\":%s,\"set\":true}\\n' \"$val\"\n";
        QVERIFY(writeFile(fakeHyprctl, script));
        QFile::setPermissions(fakeHyprctl,
            QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

        const QString sockPath = dir.filePath(QStringLiteral("socket2.sock"));
        QLocalServer server;
        QVERIFY2(server.listen(sockPath), qPrintable(server.errorString()));

        QLocalSocket *client = nullptr;
        QObject::connect(&server, &QLocalServer::newConnection, &server, [&]() {
            client = server.nextPendingConnection();
        });

        Theme theme(dir.filePath(QStringLiteral("current")), {}, nullptr, fakeHyprctl, sockPath);

        QTRY_VERIFY_WITH_TIMEOUT(client != nullptr, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(theme.radius(), 10, 3000);
        QCOMPARE(theme.smallRadius(), 4);

        // Update rounding to 2 and trigger Hyprland configreloaded>> event.
        QVERIFY(writeFile(valueFile, "2\n"));
        client->write("configreloaded>>\n");
        client->flush();

        QTRY_COMPARE_WITH_TIMEOUT(theme.radius(), 2, 3000);
        QCOMPARE(theme.smallRadius(), 2);

        // Update rounding to 0.
        QVERIFY(writeFile(valueFile, "0\n"));
        client->write("configreloaded>>\n");
        client->flush();

        QTRY_COMPARE_WITH_TIMEOUT(theme.radius(), 0, 3000);
        QCOMPARE(theme.smallRadius(), 0);
    }
};

QTEST_MAIN(ThemeTests)
#include "theme_tests.moc"
