#include "backend.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <QVariantMap>

namespace {
// Linux evdev code to USB HID usage, for testing without matrix support.
int hidUsage(int evdev) {
    static const int table[] = {
        0, 0x29, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x2D, 0x2E, 0x2A, 0x2B,
        0x14, 0x1A, 0x08, 0x15, 0x17, 0x1C, 0x18, 0x0C, 0x12, 0x13, 0x2F, 0x30, 0x28, 0xE0, 0x04, 0x16,
        0x07, 0x09, 0x0A, 0x0B, 0x0D, 0x0E, 0x0F, 0x33, 0x34, 0x35, 0xE1, 0x31, 0x1D, 0x1B, 0x06, 0x19,
        0x05, 0x11, 0x10, 0x36, 0x37, 0x38, 0xE5, 0x55, 0xE2, 0x2C, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E,
        0x3F, 0x40, 0x41, 0x42, 0x43, 0x53, 0x47, 0x5F, 0x60, 0x61, 0x56, 0x5C, 0x5D, 0x5E, 0x57, 0x59,
        0x5A, 0x5B, 0x62, 0x63, 0, 0, 0x64, 0x44, 0x45, 0, 0, 0, 0, 0, 0, 0,
        0x58, 0xE4, 0x54, 0x46, 0xE6, 0, 0x4A, 0x52, 0x4B, 0x50, 0x4F, 0x4D, 0x51, 0x4E, 0x49, 0x4C,
        0, 0xA8, 0xAA, 0xA9, 0, 0, 0, 0x48, 0, 0, 0, 0, 0, 0xE3, 0xE7, 0x65};
    // Launchers, browser and screen brightness keys.
    static const QHash<int, int> extra{{140, 0xB2}, {144, 0xB3}, {155, 0xB1}, {158, 0xB6}, {159, 0xB7},
                                       {172, 0xB5}, {173, 0xB9}, {217, 0xB4}, {224, 0xBE}, {225, 0xBD}};
    if (extra.contains(evdev))
        return extra.value(evdev);
    if (evdev >= 163 && evdev <= 166) { // next, play, previous, stop
        const int media[] = {0xAB, 0xAE, 0xAC, 0xAD};
        return media[evdev - 163];
    }
    if (evdev >= 183 && evdev <= 194)
        return 0x68 + evdev - 183; // F13 to F24
    return evdev >= 0 && evdev < int(std::size(table)) ? table[evdev] : 0;
}

QJsonArray toJson(const QVector<QVector<quint16>> &layers) {
    QJsonArray out;
    for (const auto &layer : layers) {
        QJsonArray codes;
        for (quint16 code : layer)
            codes.append(code);
        out.append(codes);
    }
    return out;
}
}

Backend::Backend(const QString &configDirectory, Finder find, Opener open, QObject *parent)
    : QObject(parent), m_config(configDirectory), m_find(std::move(find)), m_open(std::move(open)) {
    connect(&m_watch, &QTimer::timeout, this, &Backend::refresh);
    m_watch.start(1500);
    m_poll.setInterval(20);
    connect(&m_poll, &QTimer::timeout, this, &Backend::pollMatrix);
}

QVector<Definition> Backend::definitions() const {
    QVector<Definition> out;
    const QDir directory(m_config + "/definitions");
    for (const auto &name : directory.entryList({"*.json"}, QDir::Files, QDir::Name)) {
        QFile file(directory.filePath(name));
        Definition d;
        QString error;
        if (file.open(QIODevice::ReadOnly) && Definition::parse(file.readAll(), &d, &error))
            out.push_back(d);
    }
    return out;
}

void Backend::refresh() {
    if (m_sender)
        return;
    if (m_transport) {
        int version = 0;
        if (!Via(m_transport.get()).protocolVersion(&version))
            disconnectKeyboard(tr("The keyboard stopped answering."));
        return;
    }
    const auto devices = m_find();
    if (devices.isEmpty()) {
        setStatus(tr("No VIA keyboard found. Plug it in with its USB cable and set it to USB mode; "
                     "wireless receivers do not carry VIA."));
        return;
    }
    const auto known = definitions();
    for (const auto &device : devices)
        for (const auto &definition : known)
            if (definition.vendorId == device.vendorId && definition.productId == device.productId) {
                load(device, definition);
                return;
            }
    setStatus(tr("Found a VIA keyboard (%1:%2) with no layout. Drop its VIA JSON file on this window.")
                  .arg(devices[0].vendorId, 4, 16, QChar('0'))
                  .arg(devices[0].productId, 4, 16, QChar('0')));
}

bool Backend::load(const HidDevice &device, const Definition &definition) {
    QString error;
    auto transport = m_open(device, &error);
    if (!transport) {
        setStatus(error);
        return false;
    }
    Via via(transport.get());
    int protocol = 0, layers = 0;
    if (!via.protocolVersion(&protocol) || !via.layerCount(&layers) || layers < 1 || layers > 16) {
        setStatus(tr("The keyboard did not answer VIA. Close any other configurator and replug it."));
        return false;
    }
    if (!Keycodes::supported(protocol)) {
        setStatus(tr("VIA protocol %1 is not supported.").arg(protocol));
        return false;
    }

    int encoders = 0;
    for (const auto &key : definition.keys)
        encoders = qMax(encoders, key.encoder + 1);
    Keymap keymap;
    keymap.keys.resize(layers);
    keymap.encoders.resize(layers);
    for (int layer = 0; layer < layers; ++layer) {
        if (!via.keymap(layer, definition.rows, definition.cols, &keymap.keys[layer])) {
            setStatus(tr("Could not read the keymap."));
            return false;
        }
        keymap.encoders[layer].resize(encoders * 2);
        for (int slot = 0; slot < encoders * 2; ++slot)
            if (!via.encoder(layer, slot / 2, slot % 2, &keymap.encoders[layer][slot])) {
                setStatus(tr("Could not read the knob's keys."));
                return false;
            }
    }

    m_transport = std::move(transport);
    m_device = device;
    m_definition = definition;
    m_protocol = protocol;
    m_definition.describeKnownBoard();
    m_codes = Keycodes(protocol, m_definition.custom);
    m_keymap = keymap;
    m_layer = 0;
    m_undo.clear();
    m_redo.clear();
    resetTest();
    backup();
    setStatus({});
    publishKeys(); // first: the picker wants the layer names
    emit connectionChanged();
    if (m_testing)
        setTesting(true);
    return true;
}

// Saves the keymap as found, so there is always a way back.
void Backend::backup() const {
    const QJsonObject object{{"vendorId", m_device.vendorId}, {"productId", m_device.productId},
                             {"protocol", m_protocol}, {"keys", toJson(m_keymap.keys)},
                             {"encoders", toJson(m_keymap.encoders)}};
    const QByteArray data = QJsonDocument(object).toJson(QJsonDocument::Compact);
    QDir directory(m_config + "/backups");
    directory.mkpath(".");
    const QString prefix = QString("%1-%2-").arg(m_device.vendorId, 4, 16, QChar('0'))
                               .arg(m_device.productId, 4, 16, QChar('0'));
    const auto old = directory.entryList({prefix + "*.json"}, QDir::Files, QDir::Name);
    if (!old.isEmpty()) {
        QFile latest(directory.filePath(old.last()));
        if (latest.open(QIODevice::ReadOnly) && latest.readAll() == data)
            return;
    }
    QSaveFile file(directory.filePath(prefix + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmsszzz") + ".json"));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(data);
        file.commit();
    }
}

bool Backend::restore(const QString &path, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = tr("Cannot read %1").arg(path);
        return false;
    }
    const auto object = QJsonDocument::fromJson(file.readAll()).object();
    const auto keys = object.value("keys").toArray(), encoders = object.value("encoders").toArray();
    bool matches = m_transport && object.value("vendorId").toInt() == m_device.vendorId
        && object.value("productId").toInt() == m_device.productId
        && object.value("protocol").toInt() == m_protocol
        && keys.size() == m_keymap.keys.size() && encoders.size() == keys.size();
    for (int l = 0; matches && l < keys.size(); ++l)
        matches = keys[l].toArray().size() == m_keymap.keys[l].size()
            && encoders[l].toArray().size() == m_keymap.encoders[l].size();
    if (!matches) {
        *error = m_transport ? tr("That backup is from a different keyboard or firmware.") : m_status;
        return false;
    }
    for (int l = 0; l < keys.size(); ++l)
        for (bool encoder : {false, true}) {
            const auto wanted = (encoder ? encoders : keys)[l].toArray();
            for (int slot = 0; slot < wanted.size(); ++slot) {
                const quint16 now = (encoder ? m_keymap.encoders : m_keymap.keys)[l][slot];
                const quint16 code = quint16(wanted[slot].toInt());
                if (now != code && !write({l, slot, encoder, now, code}, code)) {
                    *error = m_status;
                    return false;
                }
            }
        }
    return true;
}

QVariantList Backend::keys() const {
    QVariantList out;
    if (m_keymap.keys.isEmpty())
        return out;
    // Testing shows what is printed on the keys, so always the base layer.
    const int layer = m_testing ? 0 : m_layer;
    // A transparent key falls through to the base layer this one is held from.
    int under = 0;
    const QString hold = QString("MO(%1)").arg(layer);
    for (int l = 0; l < layer; ++l)
        for (const auto &key : m_definition.keys)
            if (m_codes.name(m_keymap.keys[l][key.row * m_definition.cols + key.col]) == hold)
                under = l;
    for (const auto &key : m_definition.keys) {
        const int at = key.row * m_definition.cols + key.col;
        quint16 code = m_keymap.keys[layer][at];
        const bool ghost = layer > 0 && code == 1;
        const QString desc = m_codes.describe(code);
        if (ghost)
            code = m_keymap.keys[under][at];
        QVariantMap map{{"x", key.x}, {"y", key.y}, {"w", key.w}, {"h", key.h}, {"r", key.r},
                        {"rx", key.rx}, {"ry", key.ry}, {"label", m_codes.label(code)},
                        {"name", m_codes.name(m_keymap.keys[layer][at])}, {"encoder", key.encoder},
                        {"desc", desc}, {"ghost", ghost}};
        if (key.encoder >= 0) {
            const quint16 ccw = m_keymap.encoders[layer][key.encoder * 2];
            const quint16 cw = m_keymap.encoders[layer][key.encoder * 2 + 1];
            map.insert("ccw", m_codes.label(ccw));
            map.insert("ccwName", m_codes.name(ccw));
            map.insert("cw", m_codes.label(cw));
            map.insert("cwName", m_codes.name(cw));
        }
        out << map;
    }
    return out;
}

namespace {
// The plain usage a keycode sends when tapped, with any modifiers sent with it.
int sent(const QString &name, QStringList *with) {
    static const Keycodes plain;
    QString inner = name;
    static const QRegularExpression tap("^(?:LT|MT)\\([^,]+,(.+)\\)$");
    static const QRegularExpression held("^([LR](?:CTL|SFT|ALT|GUI))\\((.+)\\)$");
    if (const auto match = tap.match(inner); match.hasMatch())
        inner = match.captured(1);
    for (auto match = held.match(inner); match.hasMatch(); match = held.match(inner)) {
        with->append(match.captured(1));
        inner = match.captured(2);
    }
    const auto code = plain.parse(inner);
    return code && *code > 1 && *code <= 0xFF ? *code : 0;
}
}

QHash<int, QVector<std::pair<QString, int>>> Backend::layerPaths() const {
    QHash<int, QVector<std::pair<QString, int>>> paths{{0, {}}};
    static const QRegularExpression action("^(MO|TT|TG|TO|OSL|LT)\\((\\d+)");
    QList<int> queue{0};
    // Breadth first, so each layer gets its shortest way in.
    for (int i = 0; i < queue.size(); ++i) {
        const int layer = queue[i];
        for (int k = 0; k < m_definition.keys.size(); ++k) {
            const auto &key = m_definition.keys[k];
            const auto match = action.match(m_codes.name(m_keymap.keys[layer][key.row * m_definition.cols + key.col]));
            const int target = match.captured(2).toInt();
            if (!match.hasMatch() || paths.contains(target) || target >= layerCount())
                continue;
            const QString fn = match.captured(1);
            const QString verb = fn == "MO" || fn == "LT" || fn == "TT" ? tr("hold") : tr("tap");
            auto path = paths.value(layer);
            path.push_back({verb, k});
            paths.insert(target, path);
            queue.push_back(target);
        }
    }
    return paths;
}

// "Base", "Fn", and for a second default layer (Mac mode) "Mac", "Mac Fn".
QStringList Backend::nameLayers() const {
    static const QRegularExpression momentary("^(?:MO|LT)\\((\\d+)");
    QStringList names(layerCount());
    auto code = [this](int layer, int k) {
        return m_keymap.keys[layer][m_definition.keys[k].row * m_definition.cols + m_definition.keys[k].col];
    };
    auto targets = [&](int layer) {
        QList<int> out;
        for (int k = 0; k < m_definition.keys.size(); ++k) {
            const auto match = momentary.match(m_codes.name(code(layer, k)));
            const int target = match.captured(1).toInt();
            if (match.hasMatch() && target > 0 && target < layerCount() && target != layer)
                out << target;
        }
        return out;
    };
    // Mac layouts swap Alt and Super next to the space bar.
    auto swapsAltSuper = [&](int layer) {
        for (int k = 0; k < m_definition.keys.size(); ++k)
            if (code(0, k) == 0xE3 && code(layer, k) == 0xE2)
                return true;
        return false;
    };
    names[0] = tr("Base");
    auto nameFrom = [&](int base, const QString &prefix) {
        for (int target : targets(base))
            if (names[target].isEmpty())
                names[target] = names.contains(prefix + tr("Fn")) ? prefix + tr("Fn %1").arg(target)
                                                                  : prefix + tr("Fn");
    };
    nameFrom(0, {});
    for (int layer = 1; layer < layerCount(); ++layer)
        if (names[layer].isEmpty() && !targets(layer).isEmpty()) {
            const QString base = swapsAltSuper(layer) ? tr("Mac") : tr("Base %1").arg(layer);
            names[layer] = base;
            nameFrom(layer, base + " ");
        }
    for (int layer = 0; layer < layerCount(); ++layer)
        if (names[layer].isEmpty())
            names[layer] = tr("Layer %1").arg(layer);
    return names;
}

// QML hears a signal before any C++ connection does, so what it reads has to be
// worked out before the signal goes, not in response to it.
void Backend::publishKeys() {
    updateDerived();
    emit keysChanged();
}

void Backend::updateDerived() {
    m_ways.clear();
    m_typable.clear();
    m_specials.clear();
    m_layerNames.clear();
    if (!m_transport || m_keymap.keys.isEmpty())
        return;
    m_codes.setLayerNames({});
    m_layerNames = nameLayers();
    m_codes.setLayerNames(m_layerNames);

    const auto paths = layerPaths();
    // What a key is called in a recipe: what it does on the base layer.
    auto cap = [this](int index) {
        const auto &key = m_definition.keys[index];
        return m_codes.label(m_keymap.keys[0][key.row * m_definition.cols + key.col]).replace('\n', ' ');
    };
    QSet<int> usages;
    for (int layer = 0; layer < layerCount(); ++layer) {
        if (!paths.contains(layer))
            continue;
        QStringList steps;
        QVariantList lead;
        for (const auto &[verb, index] : paths.value(layer)) {
            steps << verb + " " + cap(index);
            lead << index;
        }
        for (int k = 0; k < m_definition.keys.size(); ++k) {
            const auto &key = m_definition.keys[k];
            struct Binding { quint16 code; QString how; bool turn; };
            QVector<Binding> bindings{{m_keymap.keys[layer][key.row * m_definition.cols + key.col],
                                       tr("press %1").arg(cap(k)), false}};
            if (key.encoder >= 0) {
                bindings.push_back({m_keymap.encoders[layer][key.encoder * 2], tr("turn the knob left"), true});
                bindings.push_back({m_keymap.encoders[layer][key.encoder * 2 + 1], tr("turn the knob right"), true});
            }
            for (const auto &binding : bindings) {
                if (binding.code <= 1)
                    continue;
                QStringList with;
                const int usage = sent(m_codes.name(binding.code), &with);
                usages.insert(usage);
                m_ways.push_back({binding.code, usage, with, (steps + QStringList{binding.how}).join(", "),
                                  lead + QVariantList{k}, binding.turn});
            }
        }
    }
    m_typable = QVariantList(usages.begin(), usages.end());

    // Every function of the keyboard that is not an ordinary key: its own
    // custom ones and lighting whether bound or not, plus whatever else is.
    static const QSet<int> ordinary = [] {
        QSet<int> out{0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAE};
        for (int u = 0x04; u <= 0x63; ++u) out.insert(u);
        for (int u = 0xE0; u <= 0xE7; ++u) out.insert(u);
        out.insert(0x65);
        return out;
    }();
    QVector<quint16> codes;
    auto add = [&](quint16 code) {
        QStringList with;
        const int usage = sent(m_codes.name(code), &with);
        const bool plain = with.isEmpty() && ordinary.contains(usage);
        const bool layerKey = m_codes.name(code).startsWith("MO(");
        if (!plain && !layerKey && !codes.contains(code))
            codes.push_back(code);
    };
    for (const auto &way : std::as_const(m_ways))
        add(way.code);
    for (const auto &group : m_codes.palette(layerCount())) {
        const auto map = group.toMap();
        if (map.value("title") == tr("Keyboard") || map.value("title") == tr("Lighting"))
            for (const auto &key : map.value("keys").toList())
                add(quint16(key.toMap().value("code").toInt()));
    }
    QVariantList unbound;
    for (quint16 code : std::as_const(codes)) {
        QStringList how;
        QVariantList route;
        int usage = 0;
        bool turn = false;
        for (const auto &way : std::as_const(m_ways))
            if (way.code == code) {
                if (how.isEmpty()) {
                    route = way.keys;
                    turn = way.turn;
                    usage = way.usage;
                }
                if (how.size() < 2 && !how.contains(way.text))
                    how << way.text;
            }
        const QVariantMap entry{{"code", code}, {"title", m_codes.describe(code)}, {"keys", route},
                                {"turn", turn}, {"usage", usage},
                                {"how", how.isEmpty() ? tr("not on any key") : how.join(tr("  or  "))}};
        (how.isEmpty() ? unbound : m_specials) << entry;
    }
    m_specials << unbound;
}

QVariantList Backend::recipes(int usage) const {
    QVector<const Way *> found;
    for (const auto &way : m_ways)
        if (way.usage == usage)
            found << &way;
    // Ways that send nothing extra come first.
    std::stable_sort(found.begin(), found.end(),
                     [](const Way *a, const Way *b) { return a->with.size() < b->with.size(); });
    QVariantList out;
    for (const Way *way : found) {
        QString text = way->text;
        if (!way->with.isEmpty())
            text += tr("   (also sends %1)").arg(way->with.join(" + "));
        out << QVariantMap{{"text", text}, {"keys", way->keys}};
    }
    return out;
}

QVariantList Backend::palette() const {
    return m_transport ? m_codes.palette(layerCount()) : QVariantList();
}

void Backend::setLayer(int layer) {
    if (layer < 0 || layer >= layerCount() || layer == m_layer)
        return;
    m_layer = layer;
    publishKeys();
}

bool Backend::write(const Change &change, quint16 code) {
    if (!m_transport)
        return false;
    Via via(m_transport.get());
    const bool ok = change.encoder
        ? via.setEncoder(change.layer, change.slot / 2, change.slot % 2, code)
        : via.setKey(change.layer, change.slot / m_definition.cols, change.slot % m_definition.cols, code);
    if (!ok) {
        disconnectKeyboard(tr("The keyboard did not keep that change."));
        return false;
    }
    (change.encoder ? m_keymap.encoders : m_keymap.keys)[change.layer][change.slot] = code;
    publishKeys();
    return true;
}

bool Backend::assign(int index, int part, int code) {
    if (!m_transport || m_sender || m_testing || index < 0 || index >= m_definition.keys.size())
        return false;
    const auto &key = m_definition.keys[index];
    if (part < 0 || part > 2 || (part && key.encoder < 0) || code < 0 || code > 0xFFFF)
        return false;
    const bool encoder = part != 0;
    const int slot = encoder ? key.encoder * 2 + part - 1 : key.row * m_definition.cols + key.col;
    Change change{m_layer, slot, encoder, (encoder ? m_keymap.encoders : m_keymap.keys)[m_layer][slot], quint16(code)};
    if (change.before == change.after)
        return true;
    if (!write(change, change.after))
        return false;
    m_undo.push_back(change);
    m_redo.clear();
    publishKeys();
    return true;
}

bool Backend::assignText(int index, int part, const QString &text) {
    const auto code = m_codes.parse(text);
    return code && assign(index, part, *code);
}

void Backend::undo() {
    if (m_sender || m_testing || m_undo.isEmpty())
        return;
    const Change change = m_undo.last();
    m_layer = change.layer;
    if (!write(change, change.before))
        return;
    m_undo.removeLast();
    m_redo.push_back(change);
    publishKeys();
}

void Backend::redo() {
    if (m_sender || m_testing || m_redo.isEmpty())
        return;
    const Change change = m_redo.last();
    m_layer = change.layer;
    if (!write(change, change.after))
        return;
    m_redo.removeLast();
    m_undo.push_back(change);
    publishKeys();
}

bool Backend::importDefinition(const QString &path) {
    if (m_sender)
        return false;
    const QUrl url(path);
    QFile file(url.isLocalFile() ? url.toLocalFile() : path);
    Definition d;
    QString error = tr("Cannot read %1").arg(file.fileName());
    if (!file.open(QIODevice::ReadOnly)) {
        setStatus(error);
        return false;
    }
    const QByteArray data = file.readAll();
    if (!Definition::parse(data, &d, &error)) {
        setStatus(error);
        return false;
    }
    QDir().mkpath(m_config + "/definitions");
    QSaveFile copy(QString("%1/definitions/%2-%3.json").arg(m_config)
                       .arg(d.vendorId, 4, 16, QChar('0')).arg(d.productId, 4, 16, QChar('0')));
    if (!copy.open(QIODevice::WriteOnly) || copy.write(data) != data.size() || !copy.commit()) {
        setStatus(tr("Could not save the layout."));
        return false;
    }
    disconnectKeyboard({});
    refresh();
    return true;
}

void Backend::setTesting(bool testing) {
    if (m_sender)
        return;
    m_testing = testing;
    m_matrixTest = false;
    m_poll.stop();
    resetTest();
    if (testing && m_transport) {
        // Matrix state shows every switch, Fn included. Not every firmware has it.
        QVector<bool> state;
        m_matrixTest = Via(m_transport.get()).matrix(m_protocol, m_definition.rows, m_definition.cols, &state);
        if (m_matrixTest)
            m_poll.start();
    }
    publishKeys();
    emit testingChanged();
}

void Backend::resetTest() {
    m_pressed.fill(false, m_definition.keys.size());
    m_seen = m_pressed;
    m_typed.clear();
    m_typedSeen.clear();
    m_lastEvent.clear();
    emit pressedChanged();
}

void Backend::pollMatrix() {
    QVector<bool> state;
    if (!m_transport || !Via(m_transport.get()).matrix(m_protocol, m_definition.rows, m_definition.cols, &state)) {
        disconnectKeyboard(tr("The keyboard stopped answering."));
        return;
    }
    bool changed = false;
    for (int i = 0; i < m_definition.keys.size(); ++i) {
        const bool down = state[m_definition.keys[i].row * m_definition.cols + m_definition.keys[i].col];
        if (down != m_pressed[i]) {
            m_pressed[i] = down;
            m_seen[i] = m_seen[i] || down;
            changed = true;
        }
    }
    if (changed)
        emit pressedChanged();
}

void Backend::keyEvent(int scanCode, const QString &keyName, bool down) {
    if (!m_testing)
        return;
    if (down)
        m_lastEvent = tr("%1  (scan code %2)").arg(keyName).arg(scanCode);
    const int usage = hidUsage(scanCode - 8);
    if (usage && down) {
        m_typed.insert(usage);
        m_typedSeen.insert(usage);
    } else {
        m_typed.remove(usage);
    }
    if (!m_matrixTest && !m_keymap.keys.isEmpty()) {
        for (int i = 0; usage && i < m_definition.keys.size(); ++i) {
            const auto &key = m_definition.keys[i];
            if (m_keymap.keys[0][key.row * m_definition.cols + key.col] == usage) {
                m_pressed[i] = down;
                m_seen[i] = m_seen[i] || down;
            }
        }
    }
    emit pressedChanged();
}

void Backend::releaseAll() {
    m_typed.clear();
    if (!m_matrixTest)
        m_pressed.fill(false);
    emit pressedChanged();
}

void Backend::disconnectKeyboard(const QString &status) {
    m_poll.stop();
    m_matrixTest = false;
    m_transport.reset();
    m_keymap = {};
    m_definition = {};
    m_undo.clear();
    m_redo.clear();
    resetTest();
    setStatus(status);
    emit connectionChanged();
    publishKeys();
    emit testingChanged();
}

void Backend::setStatus(const QString &status) {
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

QVariantList Backend::pressed() const {
    return QVariantList(m_pressed.begin(), m_pressed.end());
}

QVariantList Backend::seen() const {
    return QVariantList(m_seen.begin(), m_seen.end());
}

Backend::~Backend() {
    m_cancel = true;
    if (m_sender)
        m_sender->wait();
}

bool Backend::hasScreen() const {
    return m_transport && m_device.vendorId == 0x28E9 && m_device.productId == 0x30AF;
}

void Backend::send(const QVector<screen::Step> &steps, const QString &done) {
    m_screenStatus.clear();
    m_progress = 0;
    emit progressChanged();
    m_cancel = false;
    Transport *transport = m_transport.get();
    m_sender.reset(QThread::create([this, transport, steps, done] {
        bool ok = true;
        int shown = -1;
        for (int i = 0; ok && i < steps.size() && !m_cancel; ++i) {
            QByteArray reply;
            ok = transport->exchange(steps[i].report, &reply) && !reply.isEmpty() && reply[0] == steps[i].report[0];
            if (ok && steps[i].pauseMs)
                QThread::msleep(steps[i].pauseMs);
            const int percent = int(100LL * (i + 1) / steps.size());
            if (percent != shown) {
                shown = percent;
                QMetaObject::invokeMethod(this, [this, percent] {
                    m_progress = percent / 100.0;
                    emit progressChanged();
                });
            }
        }
        QMetaObject::invokeMethod(this, [this, ok, done] {
            m_sender->wait();
            m_sender.reset();
            m_screenStatus = ok ? done : tr("The keyboard stopped answering part way. Send it again.");
            emit sendingChanged();
        });
    }));
    emit sendingChanged();
    m_sender->start();
}

void Backend::sendImage(const QString &path, const QString &target, bool crop) {
    if (!hasScreen() || m_sender || m_testing)
        return;
    const QUrl url(path);
    const screen::Slot slot = target == "home" ? screen::homeStrip : target == "boot" ? screen::boot : screen::gifPage;
    const bool still = target == "picture";
    QVector<QByteArray> frames;
    int fps = 10;
    QString error;
    if (!screen::loadFrames(url.isLocalFile() ? url.toLocalFile() : path, still ? 160 : slot.height,
                            still ? 1 : slot.frames, crop, &frames, &fps, &error)) {
        m_screenStatus = error;
        emit sendingChanged();
        return;
    }
    QVector<screen::Step> steps = still ? screen::pictureSteps(frames.first())
                                        : screen::gifSteps(frames, slot.mode, fps);
    if (target == "gif")
        steps += screen::showSteps(screen::Gif);
    else if (target == "home")
        steps += screen::showSteps(screen::Home);
    send(steps, tr("Sent. Check the keyboard's screen."));
}

void Backend::showPage(const QString &page) {
    if (hasScreen() && !m_sender && !m_testing)
        send(screen::showSteps(page == "gif" ? screen::Gif : page == "picture" ? screen::Picture : screen::Home), {});
}

void Backend::syncClock() {
    if (hasScreen() && !m_sender && !m_testing)
        send(screen::clockSteps(QDateTime::currentDateTime()), tr("Clock set."));
}
