QT += core gui gui-private qml quick quickcontrols2 dbus
CONFIG += c++17 release
TARGET = viakey
TEMPLATE = app

HEADERS += src/backend.h src/via.h src/keycodes.h src/definition.h src/theme.h src/inhibitor.h src/screen.h src/filepicker.h
SOURCES += src/main.cpp src/backend.cpp src/via.cpp src/keycodes.cpp src/definition.cpp src/theme.cpp src/inhibitor.cpp src/screen.cpp src/filepicker.cpp
RESOURCES += src/resources.qrc

include(wayland.pri)
