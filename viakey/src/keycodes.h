#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <optional>

struct CustomKeycode {
    QString shortName;
    QString title;
};

// Translates between VIA keycode numbers and names. QMK renumbered most of the
// non-basic codes between VIA protocols, so this is built for one of them.
class Keycodes {
public:
    explicit Keycodes(int protocol = 12, const QVector<CustomKeycode> &custom = {});

    static bool supported(int protocol) { return protocol >= 9 && protocol <= 13; }

    QString name(quint16 code) const;   // canonical, parseable: MO(1), LCTL(KC_C)
    QString label(quint16 code) const;  // short, for a key cap
    QString describe(quint16 code) const; // a plain sentence
    void setLayerNames(const QStringList &names) { m_layerNames = names; }
    std::optional<quint16> parse(const QString &text) const;
    // [{title, keys: [{code, label, name}]}] for the picker.
    QVariantList palette(int layers) const;

private:
    struct Named { quint16 code; QString name, label, description; };
    QString layerName(int layer) const;
    void add(int code, const QString &name, const QString &label, int group);
    const Named *find(quint16 code) const;

    QVector<Named> m_named;
    QHash<QString, quint16> m_byName;
    QVector<QVector<quint16>> m_groups;
    QStringList m_titles;
    QStringList m_layerNames;
    int m_customBase = 0;
    bool m_old; // protocols 9 and 10
    int m_modTap, m_to, m_momentary, m_default, m_toggle, m_oneShot, m_tapToggle;
};
