#pragma once

#include "keycodes.h"

#include <QByteArray>
#include <QVector>

struct Key {
    int row = 0, col = 0;
    double x = 0, y = 0, w = 1, h = 1, r = 0, rx = 0, ry = 0;
    int encoder = -1;
};

// A VIA keyboard definition: the same JSON usevia.app asks for.
struct Definition {
    QString name;
    int vendorId = 0, productId = 0, rows = 0, cols = 0;
    QVector<Key> keys;
    QVector<CustomKeycode> custom;

    static bool parse(const QByteArray &json, Definition *out, QString *error);
    // Readable names for boards whose layout files are terse.
    void describeKnownBoard();
};
