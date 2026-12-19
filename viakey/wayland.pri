# Client code for the shortcuts-inhibit protocol, generated into the build directory.
INHIBIT_XML = /usr/share/wayland-protocols/unstable/keyboard-shortcuts-inhibit/keyboard-shortcuts-inhibit-unstable-v1.xml
!system(wayland-scanner client-header $$INHIBIT_XML $$shell_quote($$OUT_PWD/shortcuts-inhibit-client.h)): error("wayland-scanner failed")
!system(wayland-scanner private-code $$INHIBIT_XML $$shell_quote($$OUT_PWD/shortcuts-inhibit.c)): error("wayland-scanner failed")
INCLUDEPATH += $$OUT_PWD
SOURCES += $$OUT_PWD/shortcuts-inhibit.c
LIBS += -lwayland-client
