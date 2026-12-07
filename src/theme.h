#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QTimer>

// The Omarchy colors this app paints with, from the current theme's colors.toml.
struct Palette {
    bool dark = true;
    QColor background{"#121214"}, darkBackground{"#0c0c0e"}, darkerBackground{"#09090b"},
        lighterBackground{"#1b1b1f"}, foreground{"#d4d4d8"}, darkForeground{"#8e8e96"},
        brightForeground{"#fafafa"}, muted{"#6b6b73"}, accent{"#FFD60A"}, selection{"#34343c"},
        red{"#e5534b"};
};

// Follows the Omarchy theme, the system monospace font, and Hyprland's window
// rounding, live, so the app looks like the rest of the desktop.
class Theme : public QObject {
    Q_OBJECT

public:
    explicit Theme(const QString &currentDirectory = {}, const QString &hyprctl = {}, QObject *parent = nullptr);
    ~Theme() override;

    const Palette &palette() const { return m_palette; }
    int radius() const { return m_radius; }
    QString fontFamily() const { return m_font; }

    // Rounding only changes with a theme or config reload, so it is asked for
    // then and when the window gains focus, never on a timer.
    void refreshRounding();

    static Palette parse(const QString &toml);

signals:
    void changed();

private:
    void reload();

    QString m_directory;
    Palette m_palette;
    QString m_font = "monospace";
    bool m_followsSystemFont = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce, m_roundingTimeout;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
};
