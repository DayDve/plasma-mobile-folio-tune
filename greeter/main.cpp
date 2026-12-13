// SPDX-FileCopyrightText: 2026 DayDve <daydve@smbit.pro>
// SPDX-License-Identifier: GPL-2.0-or-later

#include "greetdclient.h"

#include <KConfigGroup>
#include <KDesktopFile>
#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

static const QString s_lockScreen = u"/usr/share/plasma/shells/org.kde.plasma.mobileshell/contents/lockscreen"_s;

static void mark(const char *name)
{
    const QString state = qEnvironmentVariable("GREETER_STATE");
    if (!state.isEmpty()) {
        QFile file(state + u'/' + QLatin1StringView(name));
        if (!file.open(QIODevice::WriteOnly)) {
            qWarning() << "cannot write" << file.fileName();
        }
    }
}

// An image of the wallpaper: the lock screen's own one, or the default
static QUrl wallpaper(const QString &settings)
{
    QString path;
    if (!settings.isEmpty()) {
        const KConfig config(settings + u"/kscreenlockerrc"_s, KConfig::SimpleConfig);
        const QString image =
            config.group(u"Greeter"_s).group(u"Wallpaper"_s).group(u"org.kde.image"_s).group(u"General"_s).readEntry("Image", QString());
        path = QUrl(image).isLocalFile() ? QUrl(image).toLocalFile() : image;
    }
    if (path.isEmpty() || !QFileInfo(path).isReadable()) {
        path = u"/usr/share/wallpapers/Next"_s;
    }
    if (QFileInfo(path).isDir()) {
        // sizes in the names: the one closest to the proportions of a phone
        const QDir images(path + u"/contents/images"_s);
        QString best;
        double bestRatio = 0;
        const auto names = images.entryList(QDir::Files);
        for (const QString &name : names) {
            const QStringList size = name.section(u'.', 0, 0).split(u'x');
            const double ratio = size.size() == 2 && size[0].toInt() > 0 ? size[1].toDouble() / size[0].toDouble() : 0;
            if (best.isEmpty() || ratio > bestRatio) {
                best = name;
                bestRatio = ratio;
            }
        }
        path = best.isEmpty() ? QString() : images.filePath(best);
    }
    return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
}

int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--cancel") == 0) {
        QCoreApplication app(argc, argv);
        GreetdClient::cancelPending();
        return 0;
    }

    const QString user = qEnvironmentVariable("GREETER_USER");
    const QString settings = qEnvironmentVariable("GREETER_SETTINGS");

    QGuiApplication app(argc, argv);
    app.setApplicationName(u"plasma-mobile-greeter"_s);
    app.setDesktopFileName(u"plasma-mobile-greeter"_s);
    KLocalizedString::setApplicationDomain("plasma_shell_org.kde.plasma.phone");

    const QString name = qEnvironmentVariable("GREETER_SESSION", u"plasma-mobile"_s);
    const QString desktopFile = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"wayland-sessions/%1.desktop"_s.arg(name));
    if (user.isEmpty() || desktopFile.isEmpty()) {
        qCritical() << "no user or no session" << user << name;
        return 1;
    }
    const KDesktopFile session(desktopFile);
    QStringList command = QProcess::splitCommand(session.desktopGroup().readEntry("Exec"));
    // greetd hands the session the VT as stdout and stderr: whatever the session prints
    // before its compositor starts ends up on screen as console text. Send it to the journal.
    const QString systemdCat = QStandardPaths::findExecutable(u"systemd-cat"_s);
    if (!systemdCat.isEmpty()) {
        command = QStringList{systemdCat, u"--identifier=plasma-mobile-session"_s} + command;
    }
    const QStringList environment{
        u"XDG_SESSION_TYPE=wayland"_s,
        u"XDG_SESSION_DESKTOP="_s + name,
        u"XDG_CURRENT_DESKTOP="_s + session.desktopGroup().readEntry("DesktopNames").replace(u';', u':'),
        u"DESKTOP_SESSION="_s + name,
        u"GDMSESSION="_s + name,
    };

    GreetdClient client(user, command, environment);
    QObject::connect(&client, &GreetdClient::sessionStarted, &app, [] {
        mark("started");
        QCoreApplication::exit(0);
    });

    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);
    engine.rootContext()->setContextProperty(u"greetd"_s, &client);
    engine.rootContext()->setContextProperty(u"lockScreenDir"_s, QUrl::fromLocalFile(s_lockScreen));
    engine.rootContext()->setContextProperty(u"wallpaperImage"_s, wallpaper(settings));
    engine.load(QUrl(u"qrc:/Greeter.qml"_s));

    auto window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window) {
        return 1;
    }
    QObject::connect(window, &QQuickWindow::frameSwapped, &app, [] { mark("ready"); }, Qt::SingleShotConnection);
    return app.exec();
}
