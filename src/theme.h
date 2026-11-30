#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QTimer>

// Follows the whole Omarchy palette live (colors.toml), not just the accent,
// so the editor's paper, ink, selection, and syntax colors all change with the
// desktop theme. Hyprland's window rounding is tracked as `radius`.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(QString background READ background NOTIFY changed)
    Q_PROPERTY(QString darkBackground READ darkBackground NOTIFY changed)
    Q_PROPERTY(QString darkerBackground READ darkerBackground NOTIFY changed)
    Q_PROPERTY(QString lighterBackground READ lighterBackground NOTIFY changed)
    Q_PROPERTY(QString foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QString brightForeground READ brightForeground NOTIFY changed)
    Q_PROPERTY(QString dimForeground READ dimForeground NOTIFY changed)
    Q_PROPERTY(QString selection READ selection NOTIFY changed)
    Q_PROPERTY(QString muted READ muted NOTIFY changed)
    Q_PROPERTY(QString red READ red NOTIFY changed)
    Q_PROPERTY(QString green READ green NOTIFY changed)
    Q_PROPERTY(QString yellow READ yellow NOTIFY changed)
    Q_PROPERTY(QString blue READ blue NOTIFY changed)
    Q_PROPERTY(QString magenta READ magenta NOTIFY changed)
    Q_PROPERTY(QString cyan READ cyan NOTIFY changed)
    Q_PROPERTY(QString orange READ orange NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QString accent() const { return color("accent"); }
    QString accentForeground() const;
    bool light() const { return m_light; }
    QString background() const { return color("background"); }
    QString darkBackground() const { return color("dark_background"); }
    QString darkerBackground() const { return color("darker_background"); }
    QString lighterBackground() const { return color("lighter_background"); }
    QString foreground() const { return color("foreground"); }
    QString brightForeground() const { return color("bright_foreground"); }
    QString dimForeground() const { return color("dark_foreground"); }
    QString selection() const { return color("selection"); }
    QString muted() const { return color("muted"); }
    QString red() const { return color("red"); }
    QString green() const { return color("green"); }
    QString yellow() const { return color("yellow"); }
    QString blue() const { return color("blue"); }
    QString magenta() const { return color("magenta"); }
    QString cyan() const { return color("cyan"); }
    QString orange() const { return color("orange"); }
    int radius() const { return m_radius; }

    // The named color, from the theme or derived from what it does define.
    QString color(const QString &name) const;

    static QHash<QString, QString> readColors(const QString &path, bool *light = nullptr);
    static QString readAccent(const QString &path);

signals:
    void changed();

private:
    void reload();
    void refreshRounding();

    QString m_directory;
    QHash<QString, QString> m_colors;
    bool m_light = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll, m_roundingTimeout;
};
