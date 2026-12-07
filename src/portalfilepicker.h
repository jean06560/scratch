#pragma once

#include "filepicker.h"

#include <QVariantMap>

// File dialogs through xdg-desktop-portal, so they look like the rest of the
// desktop and need no Qt dialog code. Follows Omacut's picker (MIT, David
// Heinemeier Hansson).
class PortalFilePicker : public FilePicker {
    Q_OBJECT

public:
    using FilePicker::FilePicker;
    void pick(Mode mode, const QString &title, const QString &folder, const QString &name) override;

private slots:
    void onResponse(uint response, const QVariantMap &results);

private:
    void forget();

    QString m_request;
    int m_counter = 0;
};
