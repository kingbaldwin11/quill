// Theme watching follows Omacut (MIT, David Heinemeier Hansson).
#include "theme.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPalette>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <cmath>

namespace {
// Used when Omarchy isn't there, or a theme leaves a color out: a neutral
// dark palette with Omarchy's default yellow accent.
const QHash<QString, QString> &fallbackDark() {
    static const QHash<QString, QString> colors{
        {"accent", "#FFD60A"},          {"background", "#121212"},      {"dark_background", "#0e0e0e"},
        {"darker_background", "#0a0a0a"}, {"lighter_background", "#1e1e1e"}, {"foreground", "#d4d4d4"},
        {"bright_foreground", "#f0f0f0"}, {"dark_foreground", "#7a7a7a"}, {"selection", "#333333"},
        {"muted", "#555555"},           {"red", "#f7768e"},             {"green", "#9ece6a"},
        {"yellow", "#e0af68"},          {"blue", "#7aa2f7"},            {"magenta", "#bb9af7"},
        {"cyan", "#7dcfff"},            {"orange", "#ff9e64"},
    };
    return colors;
}

const QHash<QString, QString> &fallbackLight() {
    static const QHash<QString, QString> colors{
        {"accent", "#b08800"},          {"background", "#fafafa"},      {"dark_background", "#f0f0f0"},
        {"darker_background", "#e6e6e6"}, {"lighter_background", "#ffffff"}, {"foreground", "#2a2a2a"},
        {"bright_foreground", "#000000"}, {"dark_foreground", "#777777"}, {"selection", "#d8d8d8"},
        {"muted", "#bbbbbb"},           {"red", "#c4314b"},             {"green", "#3d7a26"},
        {"yellow", "#8f6b00"},          {"blue", "#2e5fd0"},            {"magenta", "#8a3fb8"},
        {"cyan", "#1b7f8c"},            {"orange", "#c25d1b"},
    };
    return colors;
}

QString mix(const QString &a, const QString &b, double t) {
    const QColor x(a), y(b);
    return QColor::fromRgbF(x.redF() + (y.redF() - x.redF()) * t, x.greenF() + (y.greenF() - x.greenF()) * t,
                            x.blueF() + (y.blueF() - x.blueF()) * t)
        .name();
}
} // namespace

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprctl)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Corners follow Hyprland's effective rounding, which themes and personal
    // overrides can both set, so ask hyprctl rather than reading its config.
    // Without Hyprland the corners stay sharp, like Omarchy's default.
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl
              : directory.isEmpty() && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")
                  ? QStandardPaths::findExecutable("hyprctl") : QString();
    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value("int");
        if (code != 0 || status != QProcess::NormalExit || !value.isDouble() || value.toInt(-1) < 0)
            return;
        if (value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
    });
    m_roundingPoll.setInterval(1000);
    connect(&m_roundingPoll, &QTimer::timeout, this, &Theme::refreshRounding);
    if (!m_hyprctl.isEmpty())
        m_roundingPoll.start();
    reload();
}

Theme::~Theme() {
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding() {
    if (m_hyprctl.isEmpty() || m_roundingProcess.state() != QProcess::NotRunning)
        return;
    m_roundingProcess.start(m_hyprctl, {"-j", "getoption", "decoration:rounding"});
    m_roundingTimeout.start();
}

// Every `name = "#rrggbb"` line, plus `mode = "light"`. Omarchy's colors.toml
// is flat, so a line-based read is all it takes.
QHash<QString, QString> Theme::readColors(const QString &path, bool *light) {
    QHash<QString, QString> colors;
    if (light)
        *light = false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return colors;
    const QString text = QString::fromUtf8(file.readAll());
    static const QRegularExpression color(R"re(^\s*([a-z_]+)\s*=\s*["'](#[0-9a-fA-F]{6})["'])re",
                                          QRegularExpression::MultilineOption);
    for (auto it = color.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        colors.insert(match.captured(1), match.captured(2).toLower());
    }
    static const QRegularExpression mode(R"re(^\s*mode\s*=\s*["']light["'])re", QRegularExpression::MultilineOption);
    if (light)
        *light = mode.match(text).hasMatch();
    return colors;
}

QString Theme::readAccent(const QString &path) {
    return readColors(path).value("accent", "#FFD60A");
}

QString Theme::color(const QString &name) const {
    if (m_colors.contains(name))
        return m_colors.value(name);
    // Older themes only define the basics; derive the rest from them so the
    // editor still looks like the theme rather than the fallback.
    const auto &fallback = m_light ? fallbackLight() : fallbackDark();
    const QString bg = m_colors.value("background", fallback.value("background"));
    const QString fg = m_colors.value("foreground", fallback.value("foreground"));
    if (name == "dark_background")
        return mix(bg, m_light ? "#000000" : "#000000", 0.15);
    if (name == "darker_background")
        return mix(bg, "#000000", 0.3);
    if (name == "lighter_background")
        return mix(bg, m_light ? "#000000" : "#ffffff", 0.06);
    if (name == "selection")
        return mix(bg, m_colors.value("accent", fg), 0.25);
    if (name == "muted")
        return mix(bg, fg, 0.35);
    if (name == "dark_foreground")
        return mix(bg, fg, 0.55);
    if (name == "bright_foreground")
        return mix(fg, m_light ? "#000000" : "#ffffff", 0.3);
    if (name == "accent" && m_colors.contains("blue"))
        return m_colors.value("blue");
    return fallback.value(name, fg);
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QString Theme::accentForeground() const {
    const QColor c(accent());
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    const double luminance = .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
    return luminance > .179 ? "black" : "white";
}

void Theme::reload() {
    refreshRounding();
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    // A theme switch replaces symlinks and files, so watch the parents too and
    // re-arm after every change. Watching the nearest existing ancestor means
    // installing Omarchy later works without restarting the app.
    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_directory,
                           m_directory + "/theme", m_directory + "/theme/colors.toml"};
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);

    bool light = false;
    const auto colors = readColors(m_directory + "/theme/colors.toml", &light);
    // The light flag can also come from a light.mode marker file, which some
    // themes use instead of the mode key.
    light = light || QFileInfo::exists(m_directory + "/theme/light.mode");
    if (colors != m_colors || light != m_light) {
        m_colors = colors;
        m_light = light;
        // Rich text draws links in the application palette's link color.
        if (qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
            QPalette palette = QGuiApplication::palette();
            palette.setColor(QPalette::Link, QColor(blue()));
            palette.setColor(QPalette::LinkVisited, QColor(magenta()));
            QGuiApplication::setPalette(palette);
        }
        emit changed();
    }
}
