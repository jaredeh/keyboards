#pragma once

#include "definition.h"
#include "screen.h"
#include "via.h"

#include <QObject>
#include <QHash>
#include <QSet>
#include <QThread>
#include <QTimer>
#include <QVariantList>
#include <atomic>
#include <functional>

// The keymap held in the keyboard: [layer][row * cols + col] and
// [layer][encoder * 2 + clockwise].
struct Keymap {
    QVector<QVector<quint16>> keys, encoders;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY connectionChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString name READ name NOTIFY connectionChanged)
    Q_PROPERTY(int layerCount READ layerCount NOTIFY connectionChanged)
    Q_PROPERTY(int layer READ layer WRITE setLayer NOTIFY keysChanged)
    Q_PROPERTY(QVariantList keys READ keys NOTIFY keysChanged)
    Q_PROPERTY(QVariantList palette READ palette NOTIFY connectionChanged)
    Q_PROPERTY(bool testing READ testing WRITE setTesting NOTIFY testingChanged)
    Q_PROPERTY(bool matrixTest READ matrixTest NOTIFY testingChanged)
    Q_PROPERTY(QVariantList pressed READ pressed NOTIFY pressedChanged)
    Q_PROPERTY(QVariantList seen READ seen NOTIFY pressedChanged)
    Q_PROPERTY(QString lastEvent READ lastEvent NOTIFY pressedChanged)
    // By USB HID usage: what the computer received, and what this keymap can send.
    Q_PROPERTY(QVariantList typed READ typed NOTIFY pressedChanged)
    Q_PROPERTY(QVariantList typedSeen READ typedSeen NOTIFY pressedChanged)
    Q_PROPERTY(QVariantList typable READ typable NOTIFY keysChanged)
    Q_PROPERTY(QStringList layerNames READ layerNames NOTIFY keysChanged)
    // Functions a full-size board has no key for, and how to reach each.
    Q_PROPERTY(QVariantList specials READ specials NOTIFY keysChanged)
    Q_PROPERTY(bool hasScreen READ hasScreen NOTIFY connectionChanged)
    Q_PROPERTY(bool sending READ sending NOTIFY sendingChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString screenStatus READ screenStatus NOTIFY sendingChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY keysChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY keysChanged)

public:
    using Finder = std::function<QVector<HidDevice>()>;
    using Opener = std::function<std::unique_ptr<Transport>(const HidDevice &, QString *)>;

    // configDirectory holds definitions/ and backups/.
    explicit Backend(const QString &configDirectory, Finder find = findViaDevices,
                     Opener open = openHidRaw, QObject *parent = nullptr);

    bool connected() const { return bool(m_transport); }
    QString status() const { return m_status; }
    QString name() const { return m_definition.name; }
    int layerCount() const { return m_keymap.keys.size(); }
    int layer() const { return m_layer; }
    QVariantList keys() const;
    QVariantList palette() const;
    bool testing() const { return m_testing; }
    bool matrixTest() const { return m_matrixTest; }
    QVariantList pressed() const;
    QVariantList seen() const;
    QString lastEvent() const { return m_lastEvent; }
    QVariantList typed() const { return QVariantList(m_typed.begin(), m_typed.end()); }
    QVariantList typedSeen() const { return QVariantList(m_typedSeen.begin(), m_typedSeen.end()); }
    QVariantList typable() const { return m_typable; }
    QStringList layerNames() const { return m_layerNames; }
    QVariantList specials() const { return m_specials; }
    // Every way to send a usage: [{text, keys: [definition key indices]}].
    Q_INVOKABLE QVariantList recipes(int usage) const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    ~Backend() override;

    bool hasScreen() const;
    bool sending() const { return bool(m_sender); }
    double progress() const { return m_progress; }
    QString screenStatus() const { return m_screenStatus; }
    // target: "home", "gif", "boot" or "picture". crop fills the panel.
    Q_INVOKABLE void sendImage(const QString &path, const QString &target, bool crop);
    Q_INVOKABLE void showPage(const QString &page); // "home", "gif" or "picture"
    Q_INVOKABLE void syncClock();

    void setLayer(int layer);
    void setTesting(bool testing);

    // part: 0 the key itself, 1 encoder counter-clockwise, 2 clockwise.
    Q_INVOKABLE bool assign(int index, int part, int code);
    Q_INVOKABLE bool assignText(int index, int part, const QString &text);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE bool importDefinition(const QString &path);
    Q_INVOKABLE void resetTest();

    // Writes back every entry of a backup that differs from the keyboard.
    bool restore(const QString &path, QString *error);

    // A key event seen by the window while testing; scanCode is XKB's.
    void keyEvent(int scanCode, const QString &keyName, bool down);
    void releaseAll();

    void refresh();

signals:
    void connectionChanged();
    void statusChanged();
    void keysChanged();
    void testingChanged();
    void pressedChanged();
    void sendingChanged();
    void progressChanged();

private:
    struct Change { int layer, slot; bool encoder; quint16 before, after; };
    // One reachable binding: what it is and which keys get there.
    struct Way { quint16 code; int usage; QStringList with; QString text; QVariantList keys; bool turn; };

    bool load(const HidDevice &device, const Definition &definition);
    bool write(const Change &change, quint16 code);
    void disconnectKeyboard(const QString &status);
    void setStatus(const QString &status);
    void pollMatrix();
    void updateDerived();
    void publishKeys();
    void send(const QVector<screen::Step> &steps, const QString &done);
    QStringList nameLayers() const;
    void backup() const;
    // For each layer that can be reached from layer 0, the keys that get there.
    QHash<int, QVector<std::pair<QString, int>>> layerPaths() const;
    QVector<Definition> definitions() const;

    QString m_config;
    Finder m_find;
    Opener m_open;
    std::unique_ptr<Transport> m_transport;
    HidDevice m_device;
    Definition m_definition;
    Keycodes m_codes;
    Keymap m_keymap;
    int m_protocol = 0, m_layer = 0;
    QString m_status, m_lastEvent;
    bool m_testing = false, m_matrixTest = false;
    QVector<bool> m_pressed, m_seen; // one per definition key
    QSet<int> m_typed, m_typedSeen;  // HID usages
    // Worked out once per keymap change.
    QStringList m_layerNames;
    QVector<Way> m_ways;
    QVariantList m_typable, m_specials;
    QVector<Change> m_undo, m_redo;
    QTimer m_watch, m_poll;
    // While a screen upload runs, its thread has the transport to itself.
    std::unique_ptr<QThread> m_sender;
    std::atomic_bool m_cancel = false;
    double m_progress = 0;
    QString m_screenStatus;
};
