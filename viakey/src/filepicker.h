#pragma once

#include <QObject>

// Asks xdg-desktop-portal for an image file.
class FilePicker : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    Q_INVOKABLE void pickImage();

signals:
    void picked(const QString &url);
    void failed(const QString &message);

private slots:
    void response(uint code, const QVariantMap &results);
};
