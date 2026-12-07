#include "portalfilepicker.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>
#include <QUrl>

static const char *kService = "org.freedesktop.portal.Desktop";
static const char *kRequest = "org.freedesktop.portal.Request";

void PortalFilePicker::pick(Mode mode, const QString &title, const QString &folder, const QString &name) {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emit failed(tr("no session bus"));
        return;
    }

    // The portal answers on a request path derived from our bus name and a
    // token we choose, so listen on it before asking, or a fast answer is lost.
    const QString token = QStringLiteral("scratch%1").arg(++m_counter);
    m_request = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2")
                    .arg(bus.baseService().mid(1).replace('.', '_'), token);
    bus.connect(kService, m_request, kRequest, "Response", this, SLOT(onResponse(uint, QVariantMap)));

    QVariantMap options{{"handle_token", token}, {"modal", true}};
    if (!folder.isEmpty())
        options.insert("current_folder", QFile::encodeName(folder) + '\0');
    if (mode == Save && !name.isEmpty())
        options.insert("current_name", name);

    auto message = QDBusMessage::createMethodCall(kService, "/org/freedesktop/portal/desktop",
                                                  "org.freedesktop.portal.FileChooser",
                                                  mode == Open ? "OpenFile" : "SaveFile");
    message << QString() << title << options;

    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        w->deleteLater();
        if (reply.isError()) {
            forget();
            emit failed(reply.error().message());
        }
    });
}

void PortalFilePicker::forget() {
    if (m_request.isEmpty())
        return;
    QDBusConnection::sessionBus().disconnect(kService, m_request, kRequest, "Response", this,
                                             SLOT(onResponse(uint, QVariantMap)));
    m_request.clear();
}

void PortalFilePicker::onResponse(uint response, const QVariantMap &results) {
    forget();
    if (response != 0) {
        emit canceled();
        return;
    }
    const QStringList uris = qdbus_cast<QStringList>(results.value("uris"));
    if (uris.isEmpty() || QUrl(uris.first()).toLocalFile().isEmpty())
        emit canceled();
    else
        emit picked(QUrl(uris.first()).toLocalFile());
}
