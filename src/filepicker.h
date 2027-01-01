#pragma once

#include <QObject>
#include <QString>

// Abstract file picker so production code talks to xdg-desktop-portal over
// D-Bus (routing through Omarchy's Folio chooser) while tests inject a fake.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    virtual void openTextFile() = 0;
    virtual void saveCopy() = 0;
    virtual void chooseFolder() = 0;

signals:
    void fileSelected(const QString &localPath);
    void cancelled();
    void failed(const QString &errorMessage);
};
