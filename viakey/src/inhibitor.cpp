#include "inhibitor.h"

#include <QGuiApplication>
#include <QWindow>
#include <qpa/qplatformnativeinterface.h>
#include <cstring>
#include <wayland-client.h>

#include "shortcuts-inhibit-client.h"

namespace {
void global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t) {
    if (std::strcmp(interface, zwp_keyboard_shortcuts_inhibit_manager_v1_interface.name) == 0)
        *static_cast<zwp_keyboard_shortcuts_inhibit_manager_v1 **>(data) =
            static_cast<zwp_keyboard_shortcuts_inhibit_manager_v1 *>(
                wl_registry_bind(registry, name, &zwp_keyboard_shortcuts_inhibit_manager_v1_interface, 1));
}
void globalRemove(void *, wl_registry *, uint32_t) {}
const wl_registry_listener registryListener{global, globalRemove};

const zwp_keyboard_shortcuts_inhibitor_v1_listener inhibitorListener{
    [](void *data, zwp_keyboard_shortcuts_inhibitor_v1 *) { static_cast<Inhibitor *>(data)->setActive(true); },
    [](void *data, zwp_keyboard_shortcuts_inhibitor_v1 *) { static_cast<Inhibitor *>(data)->setActive(false); }};
}

Inhibitor::Inhibitor(QObject *parent) : QObject(parent) {
    auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wayland)
        return;
    // A queue of our own, so the roundtrip does not dispatch Qt's events.
    wl_event_queue *queue = wl_display_create_queue(wayland->display());
    auto *display = static_cast<wl_display *>(wl_proxy_create_wrapper(wayland->display()));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(display), queue);
    wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registryListener, &m_manager);
    wl_display_roundtrip_queue(wayland->display(), queue);
    if (m_manager)
        wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(m_manager), nullptr);
    wl_registry_destroy(registry);
    wl_proxy_wrapper_destroy(display);
    wl_event_queue_destroy(queue);
}

Inhibitor::~Inhibitor() {
    // Qt closes the display, and with it these, when the application goes.
}

void Inhibitor::setWanted(QWindow *window, bool wanted) {
    if (!wanted) {
        if (m_inhibitor)
            zwp_keyboard_shortcuts_inhibitor_v1_destroy(m_inhibitor);
        m_inhibitor = nullptr;
        setActive(false);
        return;
    }
    auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (m_inhibitor || !m_manager || !wayland || !window)
        return;
    auto *surface = static_cast<wl_surface *>(
        QGuiApplication::platformNativeInterface()->nativeResourceForWindow("surface", window));
    if (!surface || !wayland->seat())
        return;
    m_inhibitor = zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(m_manager, surface, wayland->seat());
    zwp_keyboard_shortcuts_inhibitor_v1_add_listener(m_inhibitor, &inhibitorListener, this);
}

void Inhibitor::setActive(bool active) {
    if (active == m_active)
        return;
    m_active = active;
    emit changed();
}
