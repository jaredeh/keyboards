#include "via.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QRegularExpression>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace {
class HidRaw : public Transport {
public:
    HidRaw(int fd, int size) : m_fd(fd), m_size(size) {}
    ~HidRaw() override { ::close(m_fd); }

    bool exchange(const QByteArray &request, QByteArray *reply) override {
        QByteArray buffer(m_size, 0);
        // Drop anything stale, such as reports the keyboard sent on its own.
        while (::read(m_fd, buffer.data(), buffer.size()) > 0) {}

        QByteArray out = request.leftJustified(m_size, 0, true);
        out.prepend('\0'); // hidraw wants the report number first; VIA has none
        if (::write(m_fd, out.constData(), out.size()) != out.size())
            return false;

        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 500) {
            pollfd wait{m_fd, POLLIN, 0};
            if (::poll(&wait, 1, 500 - int(timer.elapsed())) <= 0 || !(wait.revents & POLLIN))
                return false;
            const auto count = ::read(m_fd, buffer.data(), buffer.size());
            if (count <= 0)
                return false;
            // The reply echoes the command, or 0xFF for "unhandled".
            if (buffer[0] == request[0] || quint8(buffer[0]) == 0xFF) {
                *reply = buffer.left(count);
                return true;
            }
        }
        return false;
    }

private:
    int m_fd;
    int m_size;
};

QByteArray bytes(std::initializer_list<int> values) {
    QByteArray out;
    for (int v : values)
        out.append(char(v));
    return out;
}

quint16 word(const QByteArray &data, int at) {
    return quint16(quint8(data[at]) << 8 | quint8(data[at + 1]));
}
}

// Looks for usage page 0xFF60, usage 0x61, then the report count that follows.
int viaReportSize(const QByteArray &descriptor) {
    const int start = descriptor.indexOf(QByteArray::fromHex("0660ff0961"));
    if (start < 0)
        return 0;
    const int count = descriptor.indexOf(char(0x95), start + 5);
    return count < 0 || count + 1 >= descriptor.size() ? 32 : quint8(descriptor[count + 1]);
}

QVector<HidDevice> findViaDevices() {
    QVector<HidDevice> found;
    const QDir sys("/sys/class/hidraw");
    for (const auto &name : sys.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile descriptor(sys.filePath(name + "/device/report_descriptor"));
        QFile uevent(sys.filePath(name + "/device/uevent"));
        if (!descriptor.open(QIODevice::ReadOnly) || !uevent.open(QIODevice::ReadOnly))
            continue;
        const int size = viaReportSize(descriptor.readAll());
        if (!size)
            continue;
        static const QRegularExpression id("HID_ID=[0-9A-F]+:([0-9A-F]+):([0-9A-F]+)");
        const auto match = id.match(QString::fromUtf8(uevent.readAll()));
        if (match.hasMatch())
            found.push_back({"/dev/" + name, match.captured(1).toInt(nullptr, 16),
                             match.captured(2).toInt(nullptr, 16), size});
    }
    return found;
}

std::unique_ptr<Transport> openHidRaw(const HidDevice &device, QString *error) {
    const int fd = ::open(QFile::encodeName(device.path).constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        *error = errno == EACCES
            ? QObject::tr("No permission to open %1. Install the package (bin/install) for its udev rule, then replug the keyboard.").arg(device.path)
            : QObject::tr("Cannot open %1: %2").arg(device.path, QString::fromLocal8Bit(std::strerror(errno)));
        return nullptr;
    }
    return std::make_unique<HidRaw>(fd, device.reportSize);
}

bool Via::command(const QByteArray &request, QByteArray *reply) {
    if (!m_transport->exchange(request, reply) || reply->size() < 32 || reply->at(0) != request[0])
        return false;
    return true;
}

bool Via::protocolVersion(int *version) {
    QByteArray reply;
    if (!command(bytes({0x01}), &reply))
        return false;
    *version = word(reply, 1);
    return true;
}

bool Via::layerCount(int *count) {
    QByteArray reply;
    if (!command(bytes({0x11}), &reply))
        return false;
    *count = quint8(reply[1]);
    return true;
}

bool Via::keymap(int layer, int rows, int cols, QVector<quint16> *codes) {
    const int keys = rows * cols;
    codes->clear();
    // 28 bytes, 14 keycodes, is the most one report carries.
    for (int done = 0; done < keys; done += 14) {
        const int offset = (layer * keys + done) * 2, size = qMin(14, keys - done) * 2;
        QByteArray reply;
        if (!command(bytes({0x12, offset >> 8, offset & 0xFF, size}), &reply))
            return false;
        for (int i = 0; i < size; i += 2)
            codes->push_back(word(reply, 4 + i));
    }
    return true;
}

bool Via::setKey(int layer, int row, int col, quint16 code) {
    QByteArray reply;
    if (!command(bytes({0x05, layer, row, col, code >> 8, code & 0xFF}), &reply))
        return false;
    // Read it back: a keyboard can acknowledge a write it did not keep.
    return command(bytes({0x04, layer, row, col}), &reply) && word(reply, 4) == code;
}

bool Via::encoder(int layer, int id, bool clockwise, quint16 *code) {
    QByteArray reply;
    if (!command(bytes({0x14, layer, id, clockwise}), &reply))
        return false;
    *code = word(reply, 4);
    return true;
}

bool Via::setEncoder(int layer, int id, bool clockwise, quint16 code) {
    QByteArray reply;
    quint16 now = 0;
    return command(bytes({0x15, layer, id, clockwise, code >> 8, code & 0xFF}), &reply)
        && encoder(layer, id, clockwise, &now) && now == code;
}

bool Via::matrix(int protocol, int rows, int cols, QVector<bool> *pressed) {
    const int perRow = (cols + 7) / 8, rowsPerQuery = 28 / perRow;
    pressed->fill(false, rows * cols);
    for (int first = 0; first < rows; first += rowsPerQuery) {
        // Protocol 12 added a row offset to the request.
        const bool offsets = protocol >= 12;
        if (first && !offsets)
            return false;
        QByteArray reply;
        const QByteArray request = offsets ? bytes({0x02, 0x03, first}) : bytes({0x02, 0x03});
        if (!command(request, &reply))
            return false;
        int at = request.size();
        for (int row = first; row < qMin(rows, first + rowsPerQuery); ++row, at += perRow)
            for (int col = 0; col < cols; ++col) // big-endian: column 0 is in the last byte
                (*pressed)[row * cols + col] = quint8(reply[at + perRow - 1 - col / 8]) >> (col % 8) & 1;
    }
    return true;
}
