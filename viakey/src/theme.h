#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QTimer>

class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(QString font READ font NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QColor surface READ surface NOTIFY changed)   // keys and buttons
    Q_PROPERTY(QColor hover READ hover NOTIFY changed)
    Q_PROPERTY(QColor border READ border NOTIFY changed)
    Q_PROPERTY(QColor dim READ dim NOTIFY changed)           // secondary text
    Q_PROPERTY(QColor faint READ faint NOTIFY changed)       // unavailable
    Q_PROPERTY(QColor warning READ warning NOTIFY changed)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QString accent() const { return m_accent; }
    QString accentForeground() const;
    int radius() const { return m_radius; }

    static QString readAccent(const QString &path);
    static QHash<QString, QString> readColors(const QString &path);

    bool light() const { return m_colors.value("mode") == "light"; }
    QString font() const { return m_font; }
    QColor background() const { return color("background", "#101014"); }
    QColor foreground() const { return color("foreground", "#e8e8ea"); }
    QColor surface() const { return mix(0.08); }
    QColor hover() const { return mix(0.16); }
    QColor border() const { return mix(0.22); }
    QColor dim() const { return mix(0.65); }
    QColor faint() const { return mix(0.4); }
    QColor warning() const { return color("red", "#ff6b6b"); }

signals:
    void changed();

private:
    void reload();
    QColor color(const QString &key, const char *fallback) const;
    // Foreground laid over the background, so it works for light themes too.
    QColor mix(double amount) const;

    QHash<QString, QString> m_colors;
    QString m_font = "monospace";
    QString m_fontConfig;
    void refreshRounding();

    QString m_directory;
    QString m_accent = "#FFD60A";
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll, m_roundingTimeout;
};
