QT += core gui testlib
CONFIG += c++17 testcase
TARGET = viakey_tests
TEMPLATE = app
INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/via.h ../src/keycodes.h ../src/definition.h ../src/screen.h ../src/theme.h fake.h
SOURCES += viakey_tests.cpp ../src/backend.cpp ../src/via.cpp ../src/keycodes.cpp ../src/definition.cpp ../src/screen.cpp ../src/theme.cpp
