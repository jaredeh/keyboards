#pragma once

#include "via.h"

#include <QSet>

// A 2x3 keyboard with one knob that answers VIA.
class FakeKeyboard : public Transport {
public:
    int protocol = 12;
    bool hasMatrix = true, forgetsWrites = false;
    QVector<quint16> keys = QVector<quint16>(2 * 2 * 3, 0);
    QVector<quint16> knob = QVector<quint16>(2 * 2, 0);
    QSet<int> down; // row * 3 + col
    QVector<QByteArray> screenReports;

    bool exchange(const QByteArray &q, QByteArray *reply) override {
        QByteArray r = q.leftJustified(32, 0);
        auto byte = [&](int i) { return int(quint8(r[i])); };
        auto put = [&](int at, quint16 v) { r[at] = char(v >> 8); r[at + 1] = char(v & 0xFF); };
        const int slot = byte(1) * 6 + byte(2) * 3 + byte(3);
        switch (byte(0)) {
        case 0x40: case 0x41: case 0x42: screenReports.push_back(q); break;
        case 0x01: put(1, protocol); break;
        case 0x11: r[1] = 2; break;
        case 0x12:
            for (int i = 0; i < byte(3); i += 2)
                put(4 + i, keys[(byte(1) << 8 | byte(2)) / 2 + i / 2]);
            break;
        case 0x04: put(4, keys[slot]); break;
        case 0x05: if (!forgetsWrites) keys[slot] = byte(4) << 8 | byte(5); break;
        case 0x14: put(4, knob[byte(1) * 2 + byte(3)]); break;
        case 0x15: knob[byte(1) * 2 + byte(3)] = byte(4) << 8 | byte(5); break;
        case 0x02:
            if (!hasMatrix) { r[0] = char(0xFF); break; }
            for (int row = 0; row < 2; ++row) {
                int bits = 0;
                for (int col = 0; col < 3; ++col)
                    bits |= int(down.contains(row * 3 + col)) << col;
                r[(protocol >= 12 ? 3 : 2) + row] = char(bits);
            }
            break;
        default: r[0] = char(0xFF);
        }
        *reply = r;
        return true;
    }
};
