#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>

// The AL80 screen's protocol, sent over the same raw HID interface as VIA.
// Ported from tools/al80_screen.py in techno1731/yunzii-al80-unlocked (MIT).
namespace screen {

struct Step {
    QByteArray report;
    int pauseMs = 0; // the module needs time after some reports
};

enum Page { Home = 0x0B, Picture = 0x0D, Gif = 0x0F };

struct Slot {
    int mode, height, frames; // the module's number, panel rows, frame limit
};
constexpr int width = 96;
constexpr Slot boot{0, 160, 64}, gifPage{1, 160, 160}, homeStrip{2, 64, 42};

quint16 crc16(const QByteArray &data);
QVector<Step> pictureSteps(const QByteArray &pixels);
QVector<Step> gifSteps(const QVector<QByteArray> &frames, int mode, int fps);
QVector<Step> showSteps(Page page);
QVector<Step> clockSteps(const QDateTime &now);

// Frames of an image or animation as big-endian RGB565, fitted to the panel.
bool loadFrames(const QString &path, int height, int limit, bool crop,
                QVector<QByteArray> *frames, int *fps, QString *error);

}
