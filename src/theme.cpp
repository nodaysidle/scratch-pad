#include <QIcon>
// Theme watching follows Omacut and Plain (MIT, David Heinemeier Hansson).
#include "theme.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace {

// Without Omarchy: a dark surface and Omarchy's fallback yellow.
const QHash<QString, QColor> &fallbackColors() {
    static const QHash<QString, QColor> colors{
        {QStringLiteral("accent"), QColor(QStringLiteral("#FFD60A"))},
        {QStringLiteral("background"), QColor(QStringLiteral("#0e0e10"))},
        {QStringLiteral("dark_background"), QColor(QStringLiteral("#0a0a0c"))},
        {QStringLiteral("darker_background"), QColor(QStringLiteral("#060608"))},
        {QStringLiteral("lighter_background"), QColor(QStringLiteral("#18181c"))},
        {QStringLiteral("foreground"), QColor(QStringLiteral("#e6e6e9"))},
        {QStringLiteral("dark_foreground"), QColor(QStringLiteral("#a0a0aa"))},
        {QStringLiteral("bright_foreground"), QColor(QStringLiteral("#f5f5f7"))},
        {QStringLiteral("selection"), QColor(QStringLiteral("#3a3a40"))},
        {QStringLiteral("muted"), QColor(QStringLiteral("#5c5c66"))},
        {QStringLiteral("red"), QColor(QStringLiteral("#f7768e"))},
        {QStringLiteral("green"), QColor(QStringLiteral("#9ece6a"))},
        {QStringLiteral("yellow"), QColor(QStringLiteral("#e0af68"))},
        {QStringLiteral("orange"), QColor(QStringLiteral("#ff9e64"))},
        {QStringLiteral("blue"), QColor(QStringLiteral("#7aa2f7"))},
        {QStringLiteral("magenta"), QColor(QStringLiteral("#bb9af7"))},
        {QStringLiteral("cyan"), QColor(QStringLiteral("#7dcfff"))},
    };
    return colors;
}

// Older and hand-made themes name some colors differently. Each key takes the
// first of its other names the theme has, in the order omarchy-theme-color
// tries them.
const QList<QStringList> &aliases() {
    static const QList<QStringList> list{
        {QStringLiteral("background"), QStringLiteral("bg"), QStringLiteral("color0")},
        {QStringLiteral("foreground"), QStringLiteral("fg"), QStringLiteral("color7")},
        {QStringLiteral("red"), QStringLiteral("color1")},
        {QStringLiteral("green"), QStringLiteral("color2")},
        {QStringLiteral("yellow"), QStringLiteral("color3")},
        {QStringLiteral("blue"), QStringLiteral("color4")},
        {QStringLiteral("magenta"), QStringLiteral("color5"), QStringLiteral("purple")},
        {QStringLiteral("cyan"), QStringLiteral("color6")},
        {QStringLiteral("muted"), QStringLiteral("color8"), QStringLiteral("dark_foreground")},
        {QStringLiteral("selection"), QStringLiteral("selection_background"), QStringLiteral("color8"), QStringLiteral("background")},
        {QStringLiteral("orange"), QStringLiteral("yellow")},
    };
    return list;
}

double luminance(const QColor &c) {
    auto linear = [](double v) {
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
}

double contrastRatio(const QColor &a, const QColor &b) {
    const double la = luminance(a);
    const double lb = luminance(b);
    const double lighter = std::max(la, lb);
    const double darker = std::min(la, lb);
    return (lighter + 0.05) / (darker + 0.05);
}

QColor blendColors(const QColor &base, const QColor &mix, double factor) {
    const double inv = 1.0 - factor;
    return QColor::fromRgbF(
        static_cast<float>(base.redF() * inv + mix.redF() * factor),
        static_cast<float>(base.greenF() * inv + mix.greenF() * factor),
        static_cast<float>(base.blueF() * inv + mix.blueF() * factor));
}

QString resolveMonoFamily() {
    const QString family = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    return family.isEmpty() ? QStringLiteral("monospace") : family;
}

void collectWatchTargets(const QString &targetPath, QStringList &out) {
    if (targetPath.isEmpty())
        return;
    QString ancestor = targetPath;
    while (!QFileInfo::exists(ancestor) && ancestor != QLatin1String("/") && !ancestor.isEmpty())
        ancestor = QFileInfo(ancestor).absolutePath();
    if (!ancestor.isEmpty()) {
        out << ancestor;
        const QString parent = QFileInfo(ancestor).absolutePath();
        if (!parent.isEmpty())
            out << parent;
    }
    out << targetPath;
}

} // namespace

Theme::Theme(const QString &currentDir,
             const QString &shellConfigPath,
             QObject *parent,
             const QString &hyprctl,
             const QString &hyprlandEvents)
    : QObject(parent),
      m_currentDir(currentDir.isEmpty()
                       ? QDir::homePath() + QStringLiteral("/.local/state/omarchy/current")
                       : currentDir),
      m_legacyCurrentDir(currentDir.isEmpty()
                             ? QDir::homePath() + QStringLiteral("/.config/omarchy/current")
                             : QString()),
      m_shellConfigPath(!shellConfigPath.isEmpty()
                            ? shellConfigPath
                            : (currentDir.isEmpty()
                                   ? QDir::homePath() + QStringLiteral("/.config/omarchy/shell.toml")
                                   : QString())),
      m_monoFamily(resolveMonoFamily()),
      m_settings(QSettings::IniFormat, QSettings::UserScope,
                 QCoreApplication::applicationName(), QStringLiteral("settings")) {
    m_settings.beginGroup(QStringLiteral("editor"));
    const QString family = m_settings.value(QStringLiteral("family")).toString();
    if (!family.isEmpty() && QFontDatabase::hasFamily(family))
        m_editorFamily = family;
    const int size = m_settings.value(QStringLiteral("pixelSize")).toInt();
    if (size >= 9 && size <= 32)
        m_editorSize = size;

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Corners follow Hyprland's effective rounding, which themes and personal
    // overrides can both set, so ask hyprctl rather than reading its config.
    const bool hyprland = currentDir.isEmpty() && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE");
    m_hyprctl = !hyprctl.isEmpty()
                    ? hyprctl
                    : (hyprland ? QStandardPaths::findExecutable(QStringLiteral("hyprctl")) : QString());
    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value(QStringLiteral("int"));
        if (code == 0 && status == QProcess::NormalExit && value.isDouble() && value.toInt(-1) >= 0
            && value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
        if (m_roundingAgain) {
            m_roundingAgain = false;
            refreshRounding();
        }
    });

    // Hyprland announces a reload on its event socket once new values are in
    // effect, so ask again then rather than polling.
    const QString events = !hyprlandEvents.isEmpty()
                               ? hyprlandEvents
                               : (hyprland
                                      ? qEnvironmentVariable("XDG_RUNTIME_DIR") + QStringLiteral("/hypr/")
                                            + qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE")
                                            + QStringLiteral("/.socket2.sock")
                                      : QString());
    connect(&m_events, &QLocalSocket::readyRead, this, [this] {
        while (m_events.canReadLine()) {
            if (m_events.readLine().startsWith("configreloaded>>"))
                refreshRounding();
        }
    });
    connect(&m_events, &QLocalSocket::connected, this, [this] {
        m_reconnect.setInterval(1000);
        refreshRounding();
    });

    m_reconnect.setSingleShot(true);
    m_reconnect.setInterval(1000);
    connect(&m_events, &QLocalSocket::disconnected, &m_reconnect, qOverload<>(&QTimer::start));
    connect(&m_events, &QLocalSocket::errorOccurred, &m_reconnect, qOverload<>(&QTimer::start));
    connect(&m_reconnect, &QTimer::timeout, this, [this, events] {
        m_reconnect.setInterval(std::min(m_reconnect.interval() * 2, 60000));
        m_events.abort();
        m_events.connectToServer(events, QIODevice::ReadOnly);
    });
    if (!events.isEmpty())
        m_events.connectToServer(events, QIODevice::ReadOnly);

    refreshRounding();
    reload();
}

Theme::~Theme() {
    // Prevent reconnect or follow-up queries while members are torn down.
    m_events.disconnect();
    m_roundingProcess.disconnect();
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding() {
    if (m_hyprctl.isEmpty())
        return;
    // A query still running may have read the value from before the reload.
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingAgain = true;
        return;
    }
    m_roundingProcess.start(m_hyprctl, {QStringLiteral("-j"), QStringLiteral("getoption"), QStringLiteral("decoration:rounding")});
    m_roundingTimeout.start();
}

// Every `key = "#rrggbb"` in a colors.toml, single/double quoted or bare,
// with or without a trailing comment, plus mode / light.mode / luminance fallback.
Theme::Palette Theme::readThemeColors(const QString &path) {
    Palette palette;
    if (path.isEmpty())
        return palette;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return palette;

    static const QRegularExpression entry(
        QStringLiteral("^\\s*([a-z0-9_]+)\\s*=\\s*([\"']?)(#[0-9a-fA-F]{6}|light|dark)\\2\\s*(#.*)?$"));
    QHash<QString, QString> modes;
    while (!file.atEnd()) {
        const auto match = entry.match(QString::fromUtf8(file.readLine()).trimmed());
        if (!match.hasMatch())
            continue;
        const QString key = match.captured(1);
        const QString value = match.captured(3);
        if (value.startsWith(QLatin1Char('#')))
            palette.colors.insert(key, QColor(value));
        else
            modes.insert(key, value);
    }

    for (const QStringList &names : aliases()) {
        for (const QString &name : names.mid(1)) {
            if (!palette.colors.contains(names.first()) && palette.colors.contains(name))
                palette.colors.insert(names.first(), palette.colors.value(name));
        }
    }

    QString mode = modes.value(QStringLiteral("mode"), modes.value(QStringLiteral("theme_type")));
    if (mode.isEmpty() && QFileInfo::exists(QFileInfo(path).absolutePath() + QStringLiteral("/light.mode")))
        mode = QStringLiteral("light");
    if (mode.isEmpty() && palette.colors.contains(QStringLiteral("background"))) {
        const QColor bg = palette.colors.value(QStringLiteral("background"));
        mode = (bg.red() + bg.green() + bg.blue() > 382) ? QStringLiteral("light") : QStringLiteral("dark");
    }
    palette.light = (mode == QLatin1String("light"));
    return palette;
}

int Theme::readShellBaseSize(const QString &path) {
    if (path.isEmpty())
        return -1;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return -1;

    static const QRegularExpression sectionRe(QStringLiteral("^\\s*\\[([^\\]]+)\\]\\s*(#.*)?$"));
    static const QRegularExpression baseSizeRe(
        QStringLiteral("^\\s*base[-_]size\\s*=\\s*[\"']?([0-9]+)(?:\\.[0-9]+)?[\"']?\\s*(#.*)?$"));

    bool inFontSection = false;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (const auto sec = sectionRe.match(line); sec.hasMatch()) {
            inFontSection = (sec.captured(1).trimmed() == QLatin1String("font"));
            continue;
        }
        if (inFontSection) {
            if (const auto match = baseSizeRe.match(line); match.hasMatch()) {
                bool ok = false;
                const int parsed = match.captured(1).toInt(&ok);
                if (ok && parsed > 0)
                    return parsed;
            }
        }
    }
    return -1;
}

QColor Theme::color(const QString &key) const {
    if (const auto it = m_colors.constFind(key); it != m_colors.constEnd())
        return *it;
    return fallbackColors().value(key, fallbackColors().value(QStringLiteral("foreground")));
}

QColor Theme::darkBackground() const {
    if (const auto it = m_colors.constFind(QStringLiteral("dark_background")); it != m_colors.constEnd())
        return *it;
    if (m_colors.contains(QStringLiteral("background")))
        return blendColors(background(), QColor(QStringLiteral("#000000")), m_light ? 0.04 : 0.25);
    return fallbackColors().value(QStringLiteral("dark_background"));
}

QColor Theme::darkerBackground() const {
    if (const auto it = m_colors.constFind(QStringLiteral("darker_background")); it != m_colors.constEnd())
        return *it;
    if (m_colors.contains(QStringLiteral("background")))
        return blendColors(background(), QColor(QStringLiteral("#000000")), m_light ? 0.08 : 0.45);
    return fallbackColors().value(QStringLiteral("darker_background"));
}

QColor Theme::lighterBackground() const {
    if (const auto it = m_colors.constFind(QStringLiteral("lighter_background")); it != m_colors.constEnd())
        return *it;
    if (m_colors.contains(QStringLiteral("background"))) {
        return m_light ? blendColors(background(), QColor(QStringLiteral("#ffffff")), 0.50)
                       : blendColors(background(), foreground(), 0.06);
    }
    return fallbackColors().value(QStringLiteral("lighter_background"));
}

QColor Theme::darkForeground() const {
    if (const auto it = m_colors.constFind(QStringLiteral("dark_foreground")); it != m_colors.constEnd())
        return *it;
    if (m_colors.contains(QStringLiteral("muted")))
        return m_colors.value(QStringLiteral("muted"));
    if (m_colors.contains(QStringLiteral("foreground")))
        return blendColors(foreground(), background(), 0.30);
    return fallbackColors().value(QStringLiteral("dark_foreground"));
}

QColor Theme::brightForeground() const {
    if (const auto it = m_colors.constFind(QStringLiteral("bright_foreground")); it != m_colors.constEnd())
        return *it;
    if (m_colors.contains(QStringLiteral("foreground")))
        return m_colors.value(QStringLiteral("foreground"));
    return fallbackColors().value(QStringLiteral("bright_foreground"));
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QColor Theme::accentForeground() const {
    return luminance(accent()) > 0.179 ? QColor(QStringLiteral("black")) : QColor(QStringLiteral("white"));
}

// Uses theme's selection_foreground if present; otherwise preserves foreground
// when WCAG AA contrast holds, falling back to black/white on selection.
QColor Theme::selectionForeground() const {
    if (const auto it = m_colors.constFind(QStringLiteral("selection_foreground")); it != m_colors.constEnd())
        return *it;
    const QColor sel = selection();
    const QColor fg = foreground();
    if (contrastRatio(sel, fg) >= 4.5)
        return fg;
    return luminance(sel) > 0.179 ? QColor(QStringLiteral("black")) : QColor(QStringLiteral("white"));
}

QVariantMap Theme::colors() const {
    QVariantMap result;
    for (auto it = fallbackColors().constBegin(); it != fallbackColors().constEnd(); ++it)
        result.insert(it.key(), it.value());
    for (auto it = m_colors.constBegin(); it != m_colors.constEnd(); ++it)
        result.insert(it.key(), it.value());
    result.insert(QStringLiteral("dark_background"), darkBackground());
    result.insert(QStringLiteral("darker_background"), darkerBackground());
    result.insert(QStringLiteral("lighter_background"), lighterBackground());
    result.insert(QStringLiteral("dark_foreground"), darkForeground());
    result.insert(QStringLiteral("bright_foreground"), brightForeground());
    result.insert(QStringLiteral("selection_foreground"), selectionForeground());
    return result;
}

void Theme::setEditorFontFamily(const QString &family) {
    if (family == m_monoFamily) {
        m_editorFamily.clear();
        m_settings.remove(QStringLiteral("family"));
    } else if (QFontDatabase::hasFamily(family)) {
        m_editorFamily = family;
        m_settings.setValue(QStringLiteral("family"), family);
    } else {
        return;
    }
    emit changed();
}

void Theme::setEditorFontSize(int pixels) {
    if (pixels < 9 || pixels > 32)
        return;
    m_editorSize = pixels;
    m_zoomDelta = 0;
    m_settings.setValue(QStringLiteral("pixelSize"), pixels);
    emit changed();
}

void Theme::resetEditorFont() {
    m_editorFamily.clear();
    m_editorSize = 0;
    m_zoomDelta = 0;
    m_settings.remove(QStringLiteral("family"));
    m_settings.remove(QStringLiteral("pixelSize"));
    emit changed();
}

void Theme::zoomIn() {
    if (editorFontSize() == 32)
        return;
    const int next = qMin(12, m_zoomDelta + 1);
    if (next != m_zoomDelta) {
        m_zoomDelta = next;
        emit changed();
    }
}

void Theme::zoomOut() {
    if (editorFontSize() == 9)
        return;
    const int next = qMax(-4, m_zoomDelta - 1);
    if (next != m_zoomDelta) {
        m_zoomDelta = next;
        emit changed();
    }
}

void Theme::zoomReset() {
    if (m_zoomDelta != 0) {
        m_zoomDelta = 0;
        emit changed();
    }
}

QString Theme::resolveCurrentDir() const {
    if (QFileInfo::exists(m_currentDir + QStringLiteral("/theme/colors.toml")))
        return m_currentDir;
    if (!m_legacyCurrentDir.isEmpty()
        && QFileInfo::exists(m_legacyCurrentDir + QStringLiteral("/theme/colors.toml"))) {
        return m_legacyCurrentDir;
    }
    return m_currentDir;
}

void Theme::reload() {
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    // A theme switch replaces symlinks and files, so watch the parents and
    // nearest existing ancestors too, re-arming on every change.
    const QString effectiveDir = resolveCurrentDir();
    QStringList candidates;
    collectWatchTargets(m_currentDir, candidates);
    candidates << m_currentDir + QStringLiteral("/theme")
               << m_currentDir + QStringLiteral("/theme/colors.toml")
               << m_currentDir + QStringLiteral("/theme/shell.toml");
    if (!m_legacyCurrentDir.isEmpty()) {
        collectWatchTargets(m_legacyCurrentDir, candidates);
        candidates << m_legacyCurrentDir + QStringLiteral("/theme")
                   << m_legacyCurrentDir + QStringLiteral("/theme/colors.toml")
                   << m_legacyCurrentDir + QStringLiteral("/theme/shell.toml");
    }
    collectWatchTargets(m_shellConfigPath, candidates);
    candidates.removeDuplicates();
    for (const QString &path : candidates) {
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);
    }

    const Palette palette = readThemeColors(effectiveDir + QStringLiteral("/theme/colors.toml"));
    const bool nextLight = palette.colors.isEmpty() ? false : palette.light;

    int parsedBase = readShellBaseSize(m_shellConfigPath);
    if (parsedBase < 0)
        parsedBase = readShellBaseSize(effectiveDir + QStringLiteral("/theme/shell.toml"));
    const int nextBaseSize = qBound(9, parsedBase > 0 ? parsedBase : 12, 20);
    const QString nextMono = resolveMonoFamily();

    if (palette.colors != m_colors || nextLight != m_light
        || nextBaseSize != m_baseTextSize || nextMono != m_monoFamily) {
        m_colors = palette.colors;
        m_light = nextLight;
        m_baseTextSize = nextBaseSize;
        m_monoFamily = nextMono;
        emit changed();
    }
}

QStringList Theme::fontChoices(bool fixedOnly) const {
    QStringList all = QFontDatabase::families();
    QStringList choices{m_monoFamily};
    auto append = [&](const QString &name) {
        if (name != m_monoFamily && (!fixedOnly || QFontDatabase::isFixedPitch(name)))
            choices.append(name);
    };
    for (const auto &name : m_settings.value("recent").toStringList())
        if (all.removeOne(name))
            append(name);
    for (const auto &name : all)
        append(name);
    return choices;
}

void Theme::beginFontPreview() {
    m_previewFamily = m_editorFamily;
    m_previewSize = m_editorSize;
    m_previewZoom = m_zoomDelta;
}

void Theme::endFontPreview(bool accept) {
    if (!accept) {
        resetEditorFont();
        if (!m_previewFamily.isEmpty())
            setEditorFontFamily(m_previewFamily);
        if (m_previewSize)
            setEditorFontSize(m_previewSize);
        m_zoomDelta = m_previewZoom;
        emit changed();
    } else if (!m_editorFamily.isEmpty()) {
        auto recent = m_settings.value("recent").toStringList();
        recent.removeAll(m_editorFamily);
        recent.prepend(m_editorFamily);
        m_settings.setValue("recent", recent.mid(0, 4));
    }
}
bool Theme::hasIcon(const QString &name) const { return QIcon::hasThemeIcon(name); }
