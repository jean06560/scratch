#pragma once

#include <QObject>

// Asks the user for a file. The real one is the desktop portal; tests use a
// fake that answers immediately.
class FilePicker : public QObject {
    Q_OBJECT

public:
    enum Mode { Open, Save };
    using QObject::QObject;

    virtual void pick(Mode mode, const QString &title, const QString &folder, const QString &name) = 0;

signals:
    void picked(const QString &path);
    void canceled();
    void failed(const QString &error);
};
