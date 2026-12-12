// SPDX-FileCopyrightText: 2026 DayDve <daydve@smbit.pro>
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QObject>
#include <qqmlregistration.h>

/**
 * Turns the Wi-Fi hotspot on and off.
 *
 * PlasmaNM.Handler only stops a hotspot it has created itself, and creates one with
 * WPA2/WPA3 mixed mode, which clients cannot join on some Wi-Fi chips. This works with
 * whatever hotspot NetworkManager has:
 *  - stop() ends every active one, no matter who started it;
 *  - start() brings up the saved one used last, or creates one, always with plain WPA2.
 *
 * The choice survives a reboot: the hotspot that was on comes up again, one that was
 * turned off does not.
 *
 * Both return at once, the calls to NetworkManager are made in another thread.
 */
class Hotspot : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    explicit Hotspot(QObject *parent = nullptr);

    bool busy() const;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

Q_SIGNALS:
    void busyChanged();

private:
    void run(bool (*action)());

    bool m_busy = false;
};
