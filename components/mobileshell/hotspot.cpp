// SPDX-FileCopyrightText: 2026 DayDve <daydve@smbit.pro>
// SPDX-License-Identifier: GPL-2.0-or-later

#include "hotspot.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDebug>
#include <QPointer>
#include <QRandomGenerator>
#include <QSysInfo>
#include <QThreadPool>

using namespace Qt::StringLiterals;

using Settings = QMap<QString, QVariantMap>;

static const QString s_service = u"org.freedesktop.NetworkManager"_s;
static const QString s_root = u"/org/freedesktop/NetworkManager"_s;
static const QString s_settings = u"/org/freedesktop/NetworkManager/Settings"_s;
static const QString s_connection = u"org.freedesktop.NetworkManager.Settings.Connection"_s;
static const QString s_wireless = u"802-11-wireless"_s;
static const QString s_security = u"802-11-wireless-security"_s;

struct Profile {
    QString path;
    Settings settings;
};

static QDBusMessage call(const QString &path, const QString &interface, const QString &method, const QVariantList &arguments = {})
{
    QDBusMessage message = QDBusMessage::createMethodCall(s_service, path, interface, method);
    message.setArguments(arguments);
    const QDBusMessage reply = QDBusConnection::systemBus().call(message);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        qWarning() << "hotspot:" << method << path << reply.errorMessage();
    }
    return reply;
}

static QVariant property(const QString &path, const QString &interface, const QString &name)
{
    const QDBusMessage reply = call(path, u"org.freedesktop.DBus.Properties"_s, u"Get"_s, {interface, name});
    return reply.arguments().value(0).value<QDBusVariant>().variant();
}

static Settings settingsOf(const QString &path)
{
    const QDBusMessage reply = call(path, s_connection, u"GetSettings"_s);
    return qdbus_cast<Settings>(reply.arguments().value(0));
}

static bool isHotspot(const Settings &settings)
{
    return settings[s_wireless][u"mode"_s].toString() == "ap"_L1;
}

// Saves the profile with autoconnect as given and, with WPA, without WPA3
static void update(const Profile &profile, bool autoconnect)
{
    Settings settings = profile.settings;
    bool changed = false;

    // a missing key means on
    if (settings[u"connection"_s].value(u"autoconnect"_s, true).toBool() != autoconnect) {
        settings[u"connection"_s][u"autoconnect"_s] = autoconnect;
        changed = true;
    }
    if (settings.contains(s_security)) {
        QVariantMap &security = settings[s_security];
        if (security[u"key-mgmt"_s].toString() == "wpa-psk"_L1 && security[u"pmf"_s].toInt() != 1) {
            security[u"pmf"_s] = 1; // disabled: otherwise NetworkManager offers WPA3 as well
            changed = true;
        }
    }
    if (!changed) {
        return;
    }

    // What is saved replaces the whole profile, and the password is not part of the settings
    if (settings.contains(s_security)) {
        const QDBusMessage reply = call(profile.path, s_connection, u"GetSecrets"_s, {s_security});
        const QVariantMap secrets = qdbus_cast<Settings>(reply.arguments().value(0))[s_security];
        if (secrets[u"psk"_s].toString().isEmpty()) {
            qWarning() << "hotspot: no password given for" << profile.path << "- leaving the profile alone";
            return;
        }
        settings[s_security].insert(secrets);
    }
    call(profile.path, s_connection, u"Update"_s, {QVariant::fromValue(settings)});
}

static bool stopHotspots()
{
    const auto active = qdbus_cast<QList<QDBusObjectPath>>(property(s_root, s_service, u"ActiveConnections"_s));
    bool ok = true;
    for (const QDBusObjectPath &connection : active) {
        const QString interface = u"org.freedesktop.NetworkManager.Connection.Active"_s;
        if (property(connection.path(), interface, u"Type"_s).toString() != s_wireless) {
            continue;
        }
        const QString path = property(connection.path(), interface, u"Connection"_s).value<QDBusObjectPath>().path();
        const Profile profile{path, settingsOf(path)};
        if (!isHotspot(profile.settings)) {
            continue;
        }
        update(profile, false);
        const QDBusMessage reply = call(s_root, s_service, u"DeactivateConnection"_s, {QVariant::fromValue(connection)});
        ok = ok && reply.type() != QDBusMessage::ErrorMessage;
    }
    return ok;
}

// A new profile with the name and password from the hotspot settings page
static Settings newHotspot()
{
    auto config = KSharedConfig::openConfig(u"plasma-nm"_s, KConfig::SimpleConfig);
    KConfigGroup group = config->group(u"General"_s);
    QString name = group.readEntry("HotspotName", QString());
    QString password = group.readEntry("HotspotPassword", QString());
    if (name.isEmpty()) {
        name = QSysInfo::machineHostName() + "-hotspot"_L1;
        group.writeEntry("HotspotName", name);
    }
    if (password.size() < 8) {
        // no letters or digits that are easy to mix up
        const QLatin1StringView characters("abcdefghijkmnpqrstuvwxyz23456789");
        password.clear();
        for (int i = 0; i < 10; ++i) {
            password += characters[QRandomGenerator::system()->bounded(characters.size())];
        }
        group.writeEntry("HotspotPassword", password);
    }
    config->sync();

    return {
        {u"connection"_s, {{u"id"_s, name}, {u"type"_s, s_wireless}, {u"autoconnect"_s, true}, {u"autoconnect-priority"_s, 100}}},
        {s_wireless, {{u"ssid"_s, name.toUtf8()}, {u"mode"_s, u"ap"_s}, {u"band"_s, u"bg"_s}}},
        {s_security,
         {{u"key-mgmt"_s, u"wpa-psk"_s},
          {u"psk"_s, password},
          {u"proto"_s, QStringList{u"rsn"_s}},
          {u"pairwise"_s, QStringList{u"ccmp"_s}},
          {u"group"_s, QStringList{u"ccmp"_s}},
          {u"pmf"_s, 1}}},
        {u"ipv4"_s, {{u"method"_s, u"shared"_s}}},
        {u"ipv6"_s, {{u"method"_s, u"ignore"_s}}},
    };
}

static bool startHotspot()
{
    const QDBusMessage list = call(s_settings, u"org.freedesktop.NetworkManager.Settings"_s, u"ListConnections"_s);
    const auto paths = qdbus_cast<QList<QDBusObjectPath>>(list.arguments().value(0));
    if (list.type() == QDBusMessage::ErrorMessage) {
        return false;
    }

    Profile last;
    qulonglong lastUsed = 0;
    for (const QDBusObjectPath &path : paths) {
        const Profile profile{path.path(), settingsOf(path.path())};
        const qulonglong used = profile.settings[u"connection"_s][u"timestamp"_s].toULongLong();
        if (isHotspot(profile.settings) && (last.path.isEmpty() || used > lastUsed)) {
            last = profile;
            lastUsed = used;
        }
    }

    if (!property(s_root, s_service, u"WirelessEnabled"_s).toBool()) {
        call(s_root,
             u"org.freedesktop.DBus.Properties"_s,
             u"Set"_s,
             {s_service, u"WirelessEnabled"_s, QVariant::fromValue(QDBusVariant(true))});
    }

    const QVariant any = QVariant::fromValue(QDBusObjectPath(u"/"_s));
    QDBusMessage reply;
    if (last.path.isEmpty()) {
        const QDBusMessage added =
            call(s_settings, u"org.freedesktop.NetworkManager.Settings"_s, u"AddConnection"_s, {QVariant::fromValue(newHotspot())});
        if (added.type() == QDBusMessage::ErrorMessage) {
            return false;
        }
        last.path = added.arguments().value(0).value<QDBusObjectPath>().path();
    } else {
        update(last, true);
    }
    reply = call(s_root, s_service, u"ActivateConnection"_s, {QVariant::fromValue(QDBusObjectPath(last.path)), any, any});
    return reply.type() != QDBusMessage::ErrorMessage;
}

Hotspot::Hotspot(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<Settings>();
}

bool Hotspot::busy() const
{
    return m_busy;
}

void Hotspot::start()
{
    run(&startHotspot);
}

void Hotspot::stop()
{
    run(&stopHotspots);
}

void Hotspot::run(bool (*action)())
{
    if (m_busy) {
        return;
    }
    m_busy = true;
    Q_EMIT busyChanged();

    QPointer<Hotspot> self(this);
    QThreadPool::globalInstance()->start([self, action] {
        if (!action()) {
            qWarning() << "hotspot: not done";
        }
        QMetaObject::invokeMethod(
            qApp,
            [self] {
                if (self) {
                    self->m_busy = false;
                    Q_EMIT self->busyChanged();
                }
            },
            Qt::QueuedConnection);
    });
}

#include "moc_hotspot.cpp"
