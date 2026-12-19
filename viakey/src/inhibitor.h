#pragma once

#include <QObject>

class QWindow;
struct wl_registry;
struct zwp_keyboard_shortcuts_inhibit_manager_v1;
struct zwp_keyboard_shortcuts_inhibitor_v1;

// Asks the compositor to hand its own shortcuts (Print Screen, Super+...) to
// this window while it has focus, so the key test sees every key.
class Inhibitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)

public:
    explicit Inhibitor(QObject *parent = nullptr);
    ~Inhibitor() override;

    bool active() const { return m_active; }
    void setWanted(QWindow *window, bool wanted);
    void setActive(bool active);

signals:
    void changed();

private:
    zwp_keyboard_shortcuts_inhibit_manager_v1 *m_manager = nullptr;
    zwp_keyboard_shortcuts_inhibitor_v1 *m_inhibitor = nullptr;
    bool m_active = false;
};
