#include "keycodes.h"

#include <QObject>
#include <QRegularExpression>
#include <QVariantMap>

namespace {
enum Group { Basic, Modifiers, Navigation, Media, Lighting, Custom };
const char *mods[] = {"LCTL", "LSFT", "LALT", "LGUI", "RCTL", "RSFT", "RALT", "RGUI"};
const char *modNames[] = {"Ctrl", "Shift", "Alt", "Super", "RCtrl", "RShift", "RAlt", "RSuper"};

// "LGUI(KC_TAB)" reads as "Super+Tab".
const char *friendlyMod(const QString &mod) {
    for (int i = 0; i < 8; ++i)
        if (mod == mods[i])
            return modNames[i];
    return "";
}
}

void Keycodes::add(int code, const QString &name, const QString &label, int group) {
    m_named.push_back({quint16(code), name, label, {}});
    m_byName.insert(name, quint16(code));
    if (group >= 0)
        m_groups[group].push_back(quint16(code));
}

Keycodes::Keycodes(int protocol, const QVector<CustomKeycode> &custom) : m_old(protocol <= 10) {
    m_titles = {QObject::tr("Basic"), QObject::tr("Modifiers"), QObject::tr("Navigation"),
                QObject::tr("Media & mouse"), QObject::tr("Lighting"), QObject::tr("Keyboard")};
    m_groups.resize(m_titles.size());

    m_modTap = m_old ? 0x6000 : 0x2000;
    m_to = m_old ? 0x5000 : 0x5200;
    m_momentary = m_old ? 0x5100 : 0x5220;
    m_default = m_old ? 0x5200 : 0x5240;
    m_toggle = m_old ? 0x5300 : 0x5260;
    m_oneShot = m_old ? 0x5400 : 0x5280;
    m_tapToggle = m_old ? 0x5800 : 0x52C0;

    add(0x00, "KC_NO", "∅", Basic);
    add(0x01, "KC_TRNS", "▽", Basic);
    add(0x29, "KC_ESC", "Esc", Basic);
    for (int i = 0; i < 26; ++i)
        add(0x04 + i, QString("KC_") + QChar('A' + i), QString(QChar('A' + i)), Basic);
    for (int i = 0; i < 10; ++i)
        add(0x1E + i, QString("KC_%1").arg((i + 1) % 10), QString::number((i + 1) % 10), Basic);

    struct Row { int code; const char *name; const char *label; Group group; };
    static const Row rows[] = {
        {0x28,"KC_ENT","Enter",Basic},{0x2A,"KC_BSPC","Bksp",Basic},{0x2B,"KC_TAB","Tab",Basic},
        {0x2C,"KC_SPC","Space",Basic},{0x2D,"KC_MINS","-",Basic},{0x2E,"KC_EQL","=",Basic},
        {0x2F,"KC_LBRC","[",Basic},{0x30,"KC_RBRC","]",Basic},{0x31,"KC_BSLS","\\",Basic},
        {0x32,"KC_NUHS","ISO #",Basic},{0x33,"KC_SCLN",";",Basic},{0x34,"KC_QUOT","'",Basic},
        {0x35,"KC_GRV","`",Basic},{0x36,"KC_COMM",",",Basic},{0x37,"KC_DOT",".",Basic},
        {0x38,"KC_SLSH","/",Basic},{0x39,"KC_CAPS","Caps",Basic},{0x64,"KC_NUBS","ISO \\",Basic},
        {0x46,"KC_PSCR","PrtSc",Navigation},{0x47,"KC_SCRL","ScrLk",Navigation},{0x48,"KC_PAUS","Pause",Navigation},
        {0x49,"KC_INS","Ins",Navigation},{0x4A,"KC_HOME","Home",Navigation},{0x4B,"KC_PGUP","PgUp",Navigation},
        {0x4C,"KC_DEL","Del",Navigation},{0x4D,"KC_END","End",Navigation},{0x4E,"KC_PGDN","PgDn",Navigation},
        {0x4F,"KC_RGHT","→",Navigation},{0x50,"KC_LEFT","←",Navigation},{0x51,"KC_DOWN","↓",Navigation},
        {0x52,"KC_UP","↑",Navigation},{0x65,"KC_APP","Menu",Navigation},{0x53,"KC_NUM","NumLk",Navigation},
        {0x54,"KC_PSLS","Num /",Navigation},{0x55,"KC_PAST","Num *",Navigation},{0x56,"KC_PMNS","Num -",Navigation},
        {0x57,"KC_PPLS","Num +",Navigation},{0x58,"KC_PENT","Num ⏎",Navigation},{0x63,"KC_PDOT","Num .",Navigation},
        {0xA8,"KC_MUTE","Mute",Media},{0xA9,"KC_VOLU","Vol +",Media},{0xAA,"KC_VOLD","Vol −",Media},
        {0xAE,"KC_MPLY","Play",Media},{0xAB,"KC_MNXT","Next",Media},{0xAC,"KC_MPRV","Prev",Media},
        {0xAD,"KC_MSTP","Stop",Media},{0xBD,"KC_BRIU","Bright +",Media},{0xBE,"KC_BRID","Bright −",Media},
        {0xB2,"KC_CALC","Calc",Media},{0xB1,"KC_MAIL","Mail",Media},{0xB3,"KC_MYCM","Files",Media},
        {0xA6,"KC_SLEP","Sleep",Media},{0xB4,"KC_WSCH","Search",Media},{0xB5,"KC_WHOM","Web home",Media},
        {0xB6,"KC_WBAK","Web back",Media},{0xB7,"KC_WFWD","Web fwd",Media},{0xB8,"KC_WSTP","Web stop",Media},
        {0xB9,"KC_WREF","Refresh",Media},{0xBA,"KC_WFAV","Favourites",Media},{0xBB,"KC_MFFD","Fast fwd",Media},
        {0xBC,"KC_MRWD","Rewind",Media},
    };
    for (const auto &r : rows)
        add(r.code, r.name, QString::fromUtf8(r.label), r.group);
    for (int i = 0; i < 12; ++i)
        add(0x3A + i, QString("KC_F%1").arg(i + 1), QString("F%1").arg(i + 1), Navigation);
    for (int i = 0; i < 12; ++i)
        add(0x68 + i, QString("KC_F%1").arg(i + 13), QString("F%1").arg(i + 13), Navigation);
    for (int i = 0; i < 10; ++i)
        add(0x59 + i, QString("KC_P%1").arg((i + 1) % 10), QString("Num %1").arg((i + 1) % 10), Navigation);
    for (int i = 0; i < 8; ++i)
        add(0xE0 + i, QString("KC_") + mods[i], modNames[i], Modifiers);

    const int mouse = m_old ? 0xF0 : 0xCD;
    // Old firmware numbers the mouse buttons and wheel differently after these.
    add(mouse, "KC_MS_UP", "Ms ↑", Media);
    add(mouse + 1, "KC_MS_DOWN", "Ms ↓", Media);
    add(mouse + 2, "KC_MS_LEFT", "Ms ←", Media);
    add(mouse + 3, "KC_MS_RIGHT", "Ms →", Media);
    for (int i = 0; i < 5; ++i)
        add(mouse + 4 + i, QString("KC_MS_BTN%1").arg(i + 1), QString("Btn %1").arg(i + 1), Media);

    const int rgb = m_old ? 0x5CC2 : 0x7820;
    static const char *lights[][2] = {{"RGB_TOG","RGB ⏻"},{"RGB_MOD","Effect +"},{"RGB_RMOD","Effect −"},
        {"RGB_HUI","Colour +"},{"RGB_HUD","Colour −"},{"RGB_SAI","Vivid +"},{"RGB_SAD","Vivid −"},
        {"RGB_VAI","Light +"},{"RGB_VAD","Light −"},{"RGB_SPI","Speed +"},{"RGB_SPD","Speed −"}};
    const QStringList lightText{QObject::tr("Key lights on or off"), QObject::tr("Next lighting effect"),
        QObject::tr("Previous lighting effect"), QObject::tr("Shift the lighting colour forward"),
        QObject::tr("Shift the lighting colour back"), QObject::tr("More colourful lighting"),
        QObject::tr("Paler lighting"), QObject::tr("Key lights brighter"), QObject::tr("Key lights dimmer"),
        QObject::tr("Faster lighting effect"), QObject::tr("Slower lighting effect")};
    for (int i = 0; i < 11; ++i) {
        // The old range has no speed keys at these positions.
        if (m_old && i >= 9)
            break;
        add(rgb + i, lights[i][0], QString::fromUtf8(lights[i][1]), Lighting);
        m_named.last().description = lightText[i];
    }
    add(m_old ? 0x5C00 : 0x7C00, "QK_BOOT", "Boot", -1);

    const int customBase = protocol <= 10 ? 0x5F80 : protocol == 11 ? 0x7F00 : 0x7E00;
    m_customBase = customBase;
    for (int i = 0; i < custom.size(); ++i) {
        add(customBase + i, QString("CUSTOM(%1)").arg(i), custom[i].shortName.trimmed(), Custom);
        m_named.last().description = custom[i].title;
    }
}

const Keycodes::Named *Keycodes::find(quint16 code) const {
    for (const auto &n : m_named)
        if (n.code == code)
            return &n;
    return nullptr;
}

QString Keycodes::name(quint16 code) const {
    if (const auto *n = find(code))
        return n->name;
    // The keyboard's own functions that the layout file does not list.
    if (code >= m_customBase && code <= m_customBase + 0x3F)
        return QString("CUSTOM(%1)").arg(code - m_customBase);
    const int layer = code & 0x1F;
    const std::pair<int, const char *> layers[] = {{m_momentary, "MO"}, {m_toggle, "TG"}, {m_to, "TO"},
        {m_default, "DF"}, {m_oneShot, "OSL"}, {m_tapToggle, "TT"}};
    for (const auto &[base, fn] : layers)
        if ((code & ~0x1F) == base)
            return QString("%1(%2)").arg(fn).arg(layer);
    if (code >= 0x4000 && code <= 0x4FFF && find(code & 0xFF))
        return QString("LT(%1,%2)").arg((code >> 8) & 0xF).arg(find(code & 0xFF)->name);
    // Held modifiers: bits 8-11 pick Ctrl/Shift/Alt/Super, bit 12 the right side.
    const bool tap = code >= m_modTap && code <= m_modTap + 0x1FFF;
    if ((tap || (code >= 0x0100 && code <= 0x1FFF)) && find(code & 0xFF)) {
        const int bits = (code >> 8) & 0x1F, side = bits & 0x10 ? 4 : 0;
        QStringList held;
        for (int i = 0; i < 4; ++i)
            if (bits & (1 << i))
                held << mods[i + side];
        if (!held.isEmpty()) {
            QString out = find(code & 0xFF)->name;
            if (tap)
                return QString("MT(%1,%2)").arg("MOD_" + held.join("|MOD_"), out);
            for (int i = held.size() - 1; i >= 0; --i)
                out = held[i] + "(" + out + ")";
            return out;
        }
    }
    return QString("0x%1").arg(code, 4, 16, QChar('0'));
}

QString Keycodes::layerName(int layer) const {
    return layer < m_layerNames.size() ? m_layerNames[layer] : QObject::tr("layer %1").arg(layer);
}

QString Keycodes::label(quint16 code) const {
    if (const auto *n = find(code))
        return n->label;
    if (code >= m_customBase && code <= m_customBase + 0x3F)
        return QObject::tr("Custom %1").arg(code - m_customBase);
    const QString text = name(code);
    static const QRegularExpression call("^([A-Z]+)\\(([^,]+)(?:,(.+))?\\)$");
    const auto match = call.match(text);
    if (!match.hasMatch())
        return text;
    const QString fn = match.captured(1), first = match.captured(2), second = match.captured(3);
    auto key = [this](const QString &n) { return m_byName.contains(n) ? label(m_byName.value(n)) : n; };
    if (fn == "MO") return layerName(first.toInt());
    if (fn == "TG") return QObject::tr("Toggle %1").arg(layerName(first.toInt()));
    if (fn == "TO") return QObject::tr("Go %1").arg(layerName(first.toInt()));
    if (fn == "TT") return QObject::tr("Tap-toggle %1").arg(layerName(first.toInt()));
    if (fn == "OSL") return QObject::tr("Once %1").arg(layerName(first.toInt()));
    if (fn == "DF") return QObject::tr("Default %1").arg(layerName(first.toInt()));
    if (fn == "LT") return key(second) + "\n" + layerName(first.toInt());
    if (fn == "MT") {
        QStringList held;
        for (QString mod : first.split('|'))
            held << friendlyMod(mod.remove("MOD_"));
        return key(second) + "\n" + held.join("+");
    }
    // Modifiers wrapped round a key, possibly several deep.
    const auto inner = parse(first);
    return inner ? QString(friendlyMod(fn)) + "+" + label(*inner) : text;
}

QString Keycodes::describe(quint16 code) const {
    if (code == 0)
        return QObject::tr("Does nothing");
    if (code == 1)
        return QObject::tr("Same as the layer underneath");
    const auto *n = find(code);
    if (n && !n->description.isEmpty())
        return n->description;
    if (code >= m_customBase && code <= m_customBase + 0x3F && !n)
        return QObject::tr("Unknown keyboard function %1: the layout file does not list it").arg(code - m_customBase);
    const QString text = name(code);
    if (text.startsWith("MO("))
        return QObject::tr("Hold for %1").arg(label(code));
    if (text.startsWith("LT(") || text.startsWith("MT("))
        return QObject::tr("Tap for %1, hold for %2").arg(label(code).section('\n', 0, 0), label(code).section('\n', 1));
    return label(code);
}

std::optional<quint16> Keycodes::parse(const QString &input) const {
    QString text = input.trimmed().toUpper().remove(' ');
    for (const QString &name : {text, "KC_" + text})
        if (const auto it = m_byName.constFind(name); it != m_byName.constEnd())
            return *it;
    bool ok = false;
    if (text.startsWith("0X")) {
        const uint value = text.mid(2).toUInt(&ok, 16);
        return ok && value <= 0xFFFF ? std::optional<quint16>(value) : std::nullopt;
    }
    static const QRegularExpression call("^([A-Z]+)\\((.+)\\)$");
    const auto match = call.match(text);
    if (!match.hasMatch())
        return std::nullopt;
    const QString fn = match.captured(1), args = match.captured(2);

    const std::pair<const char *, int> layers[] = {{"MO", m_momentary}, {"TG", m_toggle}, {"TO", m_to},
        {"DF", m_default}, {"OSL", m_oneShot}, {"TT", m_tapToggle}};
    for (const auto &[layerFn, base] : layers)
        if (fn == layerFn) {
            const int layer = args.toInt(&ok);
            return ok && layer >= 0 && layer < 16 ? std::optional<quint16>(base + layer) : std::nullopt;
        }

    if (fn == "LT" || fn == "MT") {
        const QString first = args.section(',', 0, 0), second = args.section(',', 1);
        const auto key = parse(second);
        if (!key || *key > 0xFF)
            return std::nullopt;
        if (fn == "LT") {
            const int layer = first.toInt(&ok);
            return ok && layer >= 0 && layer < 16 ? std::optional<quint16>(0x4000 | layer << 8 | *key) : std::nullopt;
        }
        int bits = 0;
        for (QString mod : first.split('|')) {
            mod.remove("MOD_");
            int i = 0;
            while (i < 8 && mod != mods[i])
                ++i;
            if (i == 8)
                return std::nullopt;
            bits |= (1 << (i % 4)) | (i >= 4 ? 0x10 : 0);
        }
        return quint16(m_modTap | bits << 8 | *key);
    }

    for (int i = 0; i < 8; ++i)
        if (fn == mods[i]) {
            const auto inner = parse(args);
            if (!inner || *inner > 0x1FFF || *inner < 0x04)
                return std::nullopt;
            return quint16(*inner | (1 << (i % 4) | (i >= 4 ? 0x10 : 0)) << 8);
        }
    return std::nullopt;
}

QVariantList Keycodes::palette(int layers) const {
    auto entry = [this](quint16 code) {
        return QVariantMap{{"code", code}, {"label", label(code)},
                           {"name", describe(code) + "  ·  " + name(code)}};
    };
    QVariantList out;
    for (int g = 0; g < m_groups.size(); ++g) {
        QVariantList keys;
        for (quint16 code : m_groups[g])
            keys << entry(code);
        if (!keys.isEmpty())
            out << QVariantMap{{"title", m_titles[g]}, {"keys", keys}};
    }
    QVariantList keys;
    for (int base : {m_momentary, m_toggle, m_to, m_oneShot, m_tapToggle, m_default})
        for (int layer = 0; layer < layers; ++layer)
            keys << entry(quint16(base + layer));
    out.insert(3, QVariantMap{{"title", QObject::tr("Layers")}, {"keys", keys}});
    return out;
}
