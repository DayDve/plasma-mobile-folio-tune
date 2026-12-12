// SPDX-FileCopyrightText: 2026 DayDve <daydve@smbit.pro>
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QStringList>

/**
 * One login attempt after another over greetd's socket: every message is a 32 bit length
 * in host byte order followed by JSON.
 *
 * The password is only sent as the answer to a secret prompt of PAM.
 */
class GreetdClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    GreetdClient(const QString &user, const QStringList &command, const QStringList &environment, QObject *parent = nullptr);

    bool busy() const;

    Q_INVOKABLE void login(const QString &password);

    // drops whatever a greeter that went away left half done
    static void cancelPending();

Q_SIGNALS:
    void busyChanged();
    void wrongPassword();
    // greetd or PAM could not do it, the password may well be right
    void failed(const QString &message);
    void sessionStarted();

private:
    enum class Step {
        Idle,
        Authenticating,
        Starting,
        Cancelling,
    };

    void send(const QJsonObject &message);
    void read();
    void handle(const QJsonObject &message);
    void cancel();
    void finish();
    void setStep(Step step);

    const QString m_user;
    const QStringList m_command;
    const QStringList m_environment;

    QLocalSocket m_socket;
    QByteArray m_buffer;
    QString m_password;
    bool m_passwordSent = false;
    Step m_step = Step::Idle;
    // what to tell once the cancelled attempt is out of the way
    bool m_wrong = false;
    QString m_error;
};
