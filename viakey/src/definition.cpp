#include "definition.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>

bool Definition::parse(const QByteArray &json, Definition *out, QString *error) {
    QJsonParseError parsed;
    const auto root = QJsonDocument::fromJson(json, &parsed).object();
    Definition d;
    d.name = root.value("name").toString();
    d.vendorId = root.value("vendorId").toString().toInt(nullptr, 16);
    d.productId = root.value("productId").toString().toInt(nullptr, 16);
    d.rows = root.value("matrix").toObject().value("rows").toInt();
    d.cols = root.value("matrix").toObject().value("cols").toInt();
    const auto layout = root.value("layouts").toObject().value("keymap").toArray();
    if (parsed.error != QJsonParseError::NoError || !d.vendorId || d.rows < 1 || d.rows > 32
        || d.cols < 1 || d.cols > 32 || layout.isEmpty()) {
        *error = QObject::tr("Not a VIA keyboard definition");
        return false;
    }

    // Keyboard-layout-editor format: objects adjust the keys that follow them.
    double x = 0, y = 0, w = 1, h = 1, r = 0, rx = 0, ry = 0;
    bool decal = false;
    for (const auto &line : layout) {
        if (!line.isArray())
            continue;
        for (const auto &item : line.toArray()) {
            if (item.isObject()) {
                const auto o = item.toObject();
                if (o.contains("r"))
                    r = o.value("r").toDouble();
                if (o.contains("rx") || o.contains("ry")) {
                    rx = o.value("rx").toDouble(rx);
                    ry = o.value("ry").toDouble(ry);
                    x = rx;
                    y = ry;
                }
                x += o.value("x").toDouble();
                y += o.value("y").toDouble();
                w = o.value("w").toDouble(w);
                h = o.value("h").toDouble(h);
                decal = o.value("d").toBool(decal);
                continue;
            }
            const auto legends = item.toString().split('\n');
            const auto position = legends.value(0).split(',');
            // Legend 3 is "group,choice" for layout options; show the default.
            const bool shown = legends.value(3).isEmpty() || legends.value(3).section(',', 1).toInt() == 0;
            if (!decal && shown && position.size() == 2) {
                Key key{position[0].toInt(), position[1].toInt(), x, y, w, h, r, rx, ry, -1};
                for (const auto &legend : legends)
                    if (legend.startsWith('e') && legend.size() > 1)
                        key.encoder = legend.mid(1).toInt();
                if (key.row >= 0 && key.row < d.rows && key.col >= 0 && key.col < d.cols)
                    d.keys.push_back(key);
            }
            x += w;
            w = h = 1;
            decal = false;
        }
        y += 1;
        x = rx;
    }

    for (const auto &value : root.value("customKeycodes").toArray()) {
        const auto o = value.toObject();
        d.custom.push_back({o.value("shortName").toString(), o.value("title").toString()});
    }
    if (d.keys.isEmpty()) {
        *error = QObject::tr("The definition has no keys");
        return false;
    }
    *out = d;
    return true;
}

void Definition::describeKnownBoard() {
    // YUNZII AL80, factory firmware.
    if (vendorId != 0x28E9 || productId != 0x30AF)
        return;
    struct Known { int index; const char *label, *title; };
    static const Known known[] = {
        {0, "USB", "Switch to the USB cable"}, {1, "BT 1", "Bluetooth device 1"},
        {2, "BT 2", "Bluetooth device 2"}, {3, "BT 3", "Bluetooth device 3"},
        {4, "2.4G", "Use or pair the 2.4 GHz dongle"},
        {5, "Battery", "Show the battery level on the number keys"},
        {6, "Reset", "Factory reset the keyboard"}, {7, "Win lock", "Turn the Super key off or on"},
        {8, "Win mode", "Switch the keyboard to Windows / Linux mode"},
        {9, "Mac mode", "Switch the keyboard to Mac mode"}, {10, "Light ⏻", "Backlight on or off"},
        {17, "Bar +", "Side light bar brighter"}, {18, "Bar −", "Side light bar dimmer"},
        {22, "LCD home", "Screen: show the home page"}, {23, "LCD pic", "Screen: show the picture"},
        {24, "LCD GIF", "Screen: show the GIF"}, {25, "LCD ⏻", "Screen on or off"}};
    // The firmware has one the layout file stops short of.
    if (custom.size() < 26)
        custom.resize(26);
    for (int i = 0; i < custom.size(); ++i)
        if (custom[i].title.startsWith("Custom Function"))
            custom[i] = {QObject::tr("Custom %1").arg(i),
                         QObject::tr("Unknown keyboard function %1: nobody has documented it").arg(i)};
    for (const auto &k : known)
        if (k.index < custom.size())
            custom[k.index] = {QString::fromUtf8(k.label), QObject::tr(k.title)};
}
