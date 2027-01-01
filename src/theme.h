#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QSettings>
#include <QString>
#include <QTimer>
#include <QVariantMap>

// Follows the Omarchy 4.6 theme live: full palette, light/dark mode, readable
// contrast colors, shell.toml base text size with session zoom, system
// monospace family, and Hyprland's window rounding via hyprctl + .socket2.sock.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor darkBackground READ darkBackground NOTIFY changed)
    Q_PROPERTY(QColor darkerBackground READ darkerBackground NOTIFY changed)
    Q_PROPERTY(QColor lighterBackground READ lighterBackground NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QColor darkForeground READ darkForeground NOTIFY changed)
    Q_PROPERTY(QColor brightForeground READ brightForeground NOTIFY changed)
    Q_PROPERTY(QColor muted READ muted NOTIFY changed)
    Q_PROPERTY(QColor selection READ selection NOTIFY changed)
    Q_PROPERTY(QColor selectionForeground READ selectionForeground NOTIFY changed)
    Q_PROPERTY(QColor red READ red NOTIFY changed)
    Q_PROPERTY(QColor green READ green NOTIFY changed)
    Q_PROPERTY(QColor yellow READ yellow NOTIFY changed)
    Q_PROPERTY(QColor blue READ blue NOTIFY changed)
    Q_PROPERTY(QColor magenta READ magenta NOTIFY changed)
    Q_PROPERTY(QColor cyan READ cyan NOTIFY changed)
    Q_PROPERTY(QColor orange READ orange NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(int smallRadius READ smallRadius NOTIFY changed)
    Q_PROPERTY(int baseTextSize READ baseTextSize NOTIFY changed)
    Q_PROPERTY(int zoomDelta READ zoomDelta NOTIFY changed)
    Q_PROPERTY(QString editorFontFamily READ editorFontFamily NOTIFY changed)
    Q_PROPERTY(int editorFontSize READ editorFontSize NOTIFY changed)
    Q_PROPERTY(QString monoFamily READ monoFamily NOTIFY changed)

public:
    explicit Theme(const QString &currentDir = {},
                   const QString &shellConfigPath = {},
                   QObject *parent = nullptr,
                   const QString &hyprctl = {},
                   const QString &hyprlandEvents = {});
    ~Theme() override;

    QColor accent() const { return color(QStringLiteral("accent")); }
    QColor accentForeground() const;
    QColor background() const { return color(QStringLiteral("background")); }
    QColor darkBackground() const;
    QColor darkerBackground() const;
    QColor lighterBackground() const;
    QColor foreground() const { return color(QStringLiteral("foreground")); }
    QColor darkForeground() const;
    QColor brightForeground() const;
    QColor muted() const { return color(QStringLiteral("muted")); }
    QColor selection() const { return color(QStringLiteral("selection")); }
    QColor selectionForeground() const;
    QColor red() const { return color(QStringLiteral("red")); }
    QColor green() const { return color(QStringLiteral("green")); }
    QColor yellow() const { return color(QStringLiteral("yellow")); }
    QColor blue() const { return color(QStringLiteral("blue")); }
    QColor magenta() const { return color(QStringLiteral("magenta")); }
    QColor cyan() const { return color(QStringLiteral("cyan")); }
    QColor orange() const { return color(QStringLiteral("orange")); }
    QVariantMap colors() const;
    bool light() const { return m_light; }
    int radius() const { return m_radius; }
    int smallRadius() const { return qMin(4, m_radius); }
    int baseTextSize() const { return m_baseTextSize; }
    int zoomDelta() const { return m_zoomDelta; }
    QString editorFontFamily() const { return m_editorFamily.isEmpty() ? m_monoFamily : m_editorFamily; }
    int editorFontSize() const {
        const int base = m_editorSize ? m_editorSize : m_baseTextSize;
        return qBound(9, base + m_zoomDelta, 32);
    }
    QString monoFamily() const { return m_monoFamily; }

    Q_INVOKABLE bool hasIcon(const QString &name) const;
    Q_INVOKABLE QStringList fontChoices(bool fixedOnly) const;
    Q_INVOKABLE void beginFontPreview();
    Q_INVOKABLE void endFontPreview(bool accept);
    Q_INVOKABLE void setEditorFontFamily(const QString &family);
    Q_INVOKABLE void setEditorFontSize(int pixels);
    Q_INVOKABLE void resetEditorFont();
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void zoomReset();

    struct Palette {
        QHash<QString, QColor> colors;
        bool light = false;
    };
    static Palette readThemeColors(const QString &path);
    static int readShellBaseSize(const QString &path);

signals:
    void changed();

private:
    QColor color(const QString &key) const;
    QString resolveCurrentDir() const;
    void reload();
    void refreshRounding();

    QString m_currentDir;
    QString m_legacyCurrentDir;
    QString m_shellConfigPath;
    QHash<QString, QColor> m_colors;
    bool m_light = false;
    int m_baseTextSize = 12;
    int m_zoomDelta = 0;
    QString m_monoFamily;
    QSettings m_settings;
    QString m_previewFamily;
    int m_previewSize = 0, m_previewZoom = 0;
    QString m_editorFamily;
    int m_editorSize = 0;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    bool m_roundingAgain = false;
    QProcess m_roundingProcess;
    QTimer m_roundingTimeout;
    QLocalSocket m_events;
    QTimer m_reconnect;
};
