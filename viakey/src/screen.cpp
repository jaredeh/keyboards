#include "screen.h"

#include <QImage>
#include <QImageReader>
#include <QObject>
#include <QPainter>

namespace screen {
namespace {
constexpr int chunk = 56, bank = 1024;
enum Op { Announce = 0x40, Data = 0x41, Finish = 0x42 };

// One 64-byte report: op, offset, length, checksum, zero, payload.
QByteArray report(int op, const QByteArray &payload = {}, int offset = 0, int length = -1) {
    QByteArray out(64, 0);
    out[0] = char(op);
    out[1] = char(offset & 0xFF);
    out[2] = char(offset >> 8);
    out[3] = char(length < 0 ? payload.size() : length);
    int sum = 0;
    for (int i = 0; i < 4; ++i)
        sum += quint8(out[i]);
    for (char byte : payload)
        sum += quint8(byte);
    out[4] = char(sum & 0xFF);
    out[5] = char((sum >> 8) & 0xFF);
    out.replace(7, payload.size(), payload);
    return out;
}

QByteArray bytes(std::initializer_list<int> values) {
    QByteArray out;
    for (int v : values)
        out.append(char(v));
    return out;
}

// A packet for the display module: magic, type, length, CRC over those, data.
QByteArray command(int type, const QByteArray &data = {}, int declared = -1) {
    const int length = declared < 0 ? data.size() : declared;
    const QByteArray head = bytes({type, length >> 8, length & 0xFF});
    const quint16 crc = crc16(head);
    return bytes({0xA5, 0x5A}) + head + bytes({crc >> 8, crc & 0xFF}) + data;
}

QByteArray finishReport() { return report(Finish, {}, 0, 0x38); }

QVector<Step> dataSteps(const QByteArray &blob) {
    QVector<Step> out;
    for (int at = 0; at < blob.size(); at += chunk)
        out.push_back({report(Data, blob.mid(at, chunk), at), 0});
    return out;
}
}

quint16 crc16(const QByteArray &data) {
    quint16 crc = 0xFFFF;
    for (char byte : data) {
        crc ^= quint8(byte);
        for (int i = 0; i < 8; ++i)
            crc = crc & 1 ? (crc >> 1) ^ 0xA001 : crc >> 1;
    }
    return crc;
}

QVector<Step> pictureSteps(const QByteArray &pixels) {
    QVector<Step> steps{{report(Announce, command(0x10, bytes({0x01}))), 300},
                        {report(Data, command(0x0C, {}, pixels.size())), 30}};
    steps += dataSteps(pixels);
    steps.push_back({finishReport(), 30});
    return steps;
}

QVector<Step> gifSteps(const QVector<QByteArray> &frames, int mode, int fps) {
    QVector<Step> steps{{report(Announce, command(0x12, bytes({mode, 0}))), 30},
                        {report(Data, command(0x13, bytes({mode, 0}))), 30}};
    for (int i = 0; i < frames.size(); ++i) {
        // The module writes its flash on the first and every 16th frame.
        steps.push_back({report(Data, command(0x10, bytes({0x02, mode, i}))), i % 16 ? 30 : 3000});
        steps.push_back({report(Data, command(0x11, {}, frames[i].size())), 0});
        for (int base = 0; base < frames[i].size(); base += bank) {
            steps += dataSteps(frames[i].mid(base, bank));
            steps.last().pauseMs = 30;
        }
    }
    steps.push_back({report(Data, command(0x12, bytes({mode, int(frames.size())}))), 30});
    steps.push_back({report(Data, command(0x13, bytes({mode, fps}))), 30});
    steps.push_back({finishReport(), 30});
    return steps;
}

QVector<Step> showSteps(Page page) {
    return {{report(Announce, command(page)), 30}, {finishReport(), 30}};
}

QVector<Step> clockSteps(const QDateTime &now) {
    const QDate date = now.date();
    const QTime time = now.time();
    const std::pair<int, QByteArray> parts[] = {
        {0x09, bytes({time.hour(), time.minute(), time.second()})},
        {0x0A, bytes({date.year() % 100, date.dayOfWeek(), date.month(), date.day()})}};
    QVector<Step> steps;
    for (int repeat = 0; repeat < 3; ++repeat) // as the vendor app does
        for (const auto &[type, values] : parts)
            steps += {{report(Announce, command(type, {}, values.size())), 60},
                      {report(Data, values), 60}, {finishReport(), 60}};
    return steps;
}

bool loadFrames(const QString &path, int height, int limit, bool crop,
                QVector<QByteArray> *frames, int *fps, QString *error) {
    QImageReader reader(path);
    reader.setDecideFormatFromContent(true);
    QVector<QImage> images;
    int total = 0;
    while (images.size() < 2000) {
        const QImage image = reader.read();
        if (image.isNull())
            break;
        const int delay = reader.supportsAnimation() ? reader.nextImageDelay() : 0;
        total += delay;
        QImage canvas(width, height, QImage::Format_RGB888);
        canvas.fill(Qt::black);
        const QImage fitted = image.scaled(canvas.size(), crop ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio,
                                           Qt::SmoothTransformation);
        QPainter painter(&canvas);
        painter.drawImage((width - fitted.width()) / 2, (height - fitted.height()) / 2, fitted);
        painter.end();
        images.push_back(canvas);
        if (!reader.supportsAnimation())
            break;
    }
    if (images.isEmpty()) {
        *error = QObject::tr("Cannot read that image: %1").arg(reader.errorString());
        return false;
    }
    // Too many frames: drop them evenly and slow down to match.
    const int count = qMin(limit, int(images.size()));
    const double meanMs = total > 0 ? double(total) / count : 100;
    *fps = qBound(1, qRound(1000 / meanMs), 60);
    frames->clear();
    for (int f = 0; f < count; ++f) {
        const QImage &image = images[count > 1 ? qRound(double(f) * (images.size() - 1) / (count - 1)) : 0];
        QByteArray pixels;
        pixels.reserve(width * height * 2);
        for (int y = 0; y < height; ++y) {
            const uchar *line = image.constScanLine(y);
            for (int x = 0; x < width; ++x) {
                const int value = (line[x * 3] >> 3) << 11 | (line[x * 3 + 1] >> 2) << 5 | line[x * 3 + 2] >> 3;
                pixels.append(char(value >> 8));
                pixels.append(char(value & 0xFF));
            }
        }
        frames->push_back(pixels);
    }
    return true;
}
}
