#include "filepicker.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusObjectPath>
#include <QUuid>

void FilePicker::pickImage() {
    auto bus = QDBusConnection::sessionBus();
    const QString token = "viakey" + QUuid::createUuid().toString(QUuid::Id128);
    // The reply arrives on a path known in advance, so listen before asking.
    const QString sender = bus.baseService().mid(1).replace('.', '_');
    const QString path = "/org/freedesktop/portal/desktop/request/" + sender + "/" + token;
    bus.connect("org.freedesktop.portal.Desktop", path, "org.freedesktop.portal.Request", "Response",
                this, SLOT(response(uint,QVariantMap)));
    auto call = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                               "org.freedesktop.portal.FileChooser", "OpenFile");
    call << QString() << tr("Choose a picture or GIF") << QVariantMap{{"handle_token", token}};
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (reply.isError())
            emit failed(tr("No file chooser: %1. Drop a file on the window instead.").arg(reply.error().message()));
        watcher->deleteLater();
    });
}

void FilePicker::response(uint code, const QVariantMap &results) {
    const QStringList uris = results.value("uris").toStringList();
    if (code == 0 && !uris.isEmpty())
        emit picked(uris.first());
}
