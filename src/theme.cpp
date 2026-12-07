// Theme watching follows Omacut (MIT, David Heinemeier Hansson).
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

Theme::Theme(const QString &directory, const QString &hyprctl, QObject *parent)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory),
      m_followsSystemFont(directory.isEmpty()) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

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

Palette Theme::parse(const QString &toml) {
    Palette p;
    static const QRegularExpression line(R"re(^\s*([a-z_]+)\s*=\s*["'](#[0-9a-fA-F]{6})["'])re",
                                         QRegularExpression::MultilineOption);
    static const QRegularExpression mode(R"re(^\s*mode\s*=\s*["']light["'])re", QRegularExpression::MultilineOption);
    p.dark = !mode.match(toml).hasMatch();

    const QHash<QString, QColor *> keys{
        {"background", &p.background}, {"dark_background", &p.darkBackground},
        {"darker_background", &p.darkerBackground}, {"lighter_background", &p.lighterBackground},
        {"foreground", &p.foreground}, {"dark_foreground", &p.darkForeground},
        {"bright_foreground", &p.brightForeground}, {"muted", &p.muted}, {"accent", &p.accent},
        {"selection", &p.selection}, {"red", &p.red}};
    for (auto it = line.globalMatch(toml); it.hasNext();) {
        const auto match = it.next();
        if (QColor *target = keys.value(match.captured(1), nullptr))
            *target = QColor(match.captured(2));
    }
    return p;
}

void Theme::reload() {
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
    if (m_followsSystemFont)
        candidates << QDir::homePath() + "/.config/fontconfig" << QDir::homePath() + "/.config/fontconfig/fonts.conf";
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);

    bool different = false;
    QFile colors(m_directory + "/theme/colors.toml");
    const Palette palette = parse(colors.open(QIODevice::ReadOnly) ? QString::fromUtf8(colors.readAll()) : QString());
    const auto same = [](const Palette &a, const Palette &b) {
        return a.dark == b.dark && a.background == b.background && a.darkBackground == b.darkBackground
               && a.darkerBackground == b.darkerBackground && a.lighterBackground == b.lighterBackground
               && a.foreground == b.foreground && a.darkForeground == b.darkForeground
               && a.brightForeground == b.brightForeground && a.muted == b.muted && a.accent == b.accent
               && a.selection == b.selection && a.red == b.red;
    };
    if (!same(palette, m_palette)) {
        m_palette = palette;
        different = true;
    }

    // fontconfig is where Omarchy keeps the monospace choice.
    if (m_followsSystemFont) {
        QProcess fc;
        fc.start("fc-match", {"monospace", "-f", "%{family}\\n"});
        if (fc.waitForFinished(500)) {
            const QString family = QString::fromUtf8(fc.readAllStandardOutput()).section('\n', 0, 0).section(',', 0, 0).trimmed();
            if (!family.isEmpty() && family != m_font) {
                m_font = family;
                different = true;
            }
        }
    }

    refreshRounding();
    if (different)
        emit changed();
}
