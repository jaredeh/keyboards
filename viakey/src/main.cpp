// viakey — remap and test a VIA keyboard without a browser.

#include <QGuiApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <cstdio>

#include "backend.h"
#include "filepicker.h"
#include "inhibitor.h"
#include "theme.h"

namespace {
// While testing, the window's keys belong to the test, not to the app.
class KeyWatcher : public QObject {
public:
    explicit KeyWatcher(Backend *backend) : m_backend(backend) {}

    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::FocusOut)
            m_backend->releaseAll();
        const bool press = event->type() == QEvent::KeyPress;
        if (!m_backend->testing() || (!press && event->type() != QEvent::KeyRelease))
            return QObject::eventFilter(watched, event);
        const auto *key = static_cast<QKeyEvent *>(event);
        if (!key->isAutoRepeat()) {
            QString name = QKeySequence(key->key()).toString(QKeySequence::NativeText);
            m_backend->keyEvent(int(key->nativeScanCode()), name, press);
        }
        return true;
    }

private:
    Backend *m_backend;
};

int fail(const QString &message) {
    std::fprintf(stderr, "viakey: %s\n", qPrintable(message));
    return 1;
}
}

int main(int argc, char *argv[]) {
    const bool command = argc > 1 && (qstrcmp(argv[1], "import") == 0 || qstrcmp(argv[1], "restore") == 0);
    if (command)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("viakey");
    app.setApplicationVersion("0.1.0");
    app.setDesktopFileName("viakey");
    app.setWindowIcon(QIcon::fromTheme("viakey"));

    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/viakey";
    Backend backend(config);

    if (command) {
        if (argc != 3)
            return fail("usage: viakey import <via.json> | viakey restore <backup.json>");
        const QString path = QString::fromLocal8Bit(argv[2]);
        if (qstrcmp(argv[1], "import") == 0)
            return backend.importDefinition(path) ? 0 : fail(backend.status());
        backend.refresh();
        QString error;
        return backend.restore(path, &error) ? 0 : fail(error);
    }

    QQuickStyle::setStyle("Material");
    Theme theme;
    Inhibitor inhibitor; // before the engine, so QML never outlives it
    FilePicker picker;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("inhibitor", &inhibitor);
    engine.rootContext()->setContextProperty("filePicker", &picker);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    KeyWatcher watcher(&backend);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    window->installEventFilter(&watcher);
    // Shortcuts are held back only while testing.
    QObject::connect(&backend, &Backend::testingChanged, &inhibitor,
                     [&] { inhibitor.setWanted(window, backend.testing()); });
    backend.refresh();
    return app.exec();
}
