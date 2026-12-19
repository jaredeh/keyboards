#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>
#include <memory>

// One request, one reply. Abstract so tests can stand in a fake keyboard.
class Transport {
public:
    virtual ~Transport() = default;
    virtual bool exchange(const QByteArray &request, QByteArray *reply) = 0;
};

struct HidDevice {
    QString path;
    int vendorId = 0;
    int productId = 0;
    int reportSize = 32;
};

// Every hidraw node whose report descriptor declares VIA's raw HID usage.
QVector<HidDevice> findViaDevices();
// Report size of the VIA interface described, or 0 if this is not one.
int viaReportSize(const QByteArray &descriptor);
std::unique_ptr<Transport> openHidRaw(const HidDevice &device, QString *error);

// The VIA protocol. Calls return false when the keyboard does not answer or
// says it does not handle the command.
class Via {
public:
    explicit Via(Transport *transport) : m_transport(transport) {}

    bool protocolVersion(int *version);
    bool layerCount(int *count);
    bool keymap(int layer, int rows, int cols, QVector<quint16> *codes);
    bool setKey(int layer, int row, int col, quint16 code);
    bool encoder(int layer, int id, bool clockwise, quint16 *code);
    bool setEncoder(int layer, int id, bool clockwise, quint16 code);
    bool matrix(int protocol, int rows, int cols, QVector<bool> *pressed);

private:
    bool command(const QByteArray &request, QByteArray *reply);
    Transport *m_transport;
};
