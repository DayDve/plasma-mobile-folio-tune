// SPDX-FileCopyrightText: 2026 DayDve <daydve@smbit.pro>
// SPDX-License-Identifier: GPL-2.0-or-later

#include "greetdclient.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>

#include <cstring>

using namespace Qt::StringLiterals;

static QByteArray frame(const QJsonObject &message)
{
    const QByteArray json = QJsonDocument(message).toJson(QJsonDocument::Compact);
    const quint32 length = json.size();
    QByteArray data(reinterpret_cast<const char *>(&length), sizeof(length));
    return data + json;
}

GreetdClient::GreetdClient(const QString &user, const QStringList &command, const QStringList &environment, QObject *parent)
    : QObject(parent)
    , m_user(user)
    , m_command(command)
    , m_environment(environment)
{
    connect(&m_socket, &QLocalSocket::readyRead, this, &GreetdClient::read);
    connect(&m_socket, &QLocalSocket::errorOccurred, this, [this] {
        if (m_step == Step::Idle) {
            return;
        }
        m_wrong = false;
        m_error = m_socket.errorString();
        finish();
    });
    m_socket.connectToServer(qEnvironmentVariable("GREETD_SOCK"));
}

bool GreetdClient::busy() const
{
    return m_step != Step::Idle;
}

void GreetdClient::setStep(Step step)
{
    const bool wasBusy = busy();
    m_step = step;
    if (busy() != wasBusy) {
        Q_EMIT busyChanged();
    }
}

void GreetdClient::login(const QString &password)
{
    if (busy()) {
        return;
    }
    m_password = password;
    m_passwordSent = false;
    m_wrong = false;
    m_error.clear();
    m_buffer.clear();
    setStep(Step::Authenticating);
    if (m_socket.state() == QLocalSocket::UnconnectedState) {
        m_socket.connectToServer(qEnvironmentVariable("GREETD_SOCK"));
        if (!busy()) { // already reported
            return;
        }
    }
    send({{u"type"_s, u"create_session"_s}, {u"username"_s, m_user}});
}

void GreetdClient::send(const QJsonObject &message)
{
    m_socket.write(frame(message));
}

void GreetdClient::read()
{
    m_buffer += m_socket.readAll();
    quint32 length;
    while (m_buffer.size() >= qsizetype(sizeof(length))) {
        std::memcpy(&length, m_buffer.constData(), sizeof(length));
        if (m_buffer.size() < qsizetype(sizeof(length) + length)) {
            return;
        }
        const QByteArray json = m_buffer.mid(sizeof(length), length);
        m_buffer.remove(0, sizeof(length) + length);
        handle(QJsonDocument::fromJson(json).object());
    }
}

void GreetdClient::handle(const QJsonObject &message)
{
    const QString type = message[u"type"_s].toString();

    switch (m_step) {
    case Step::Idle:
        return;
    case Step::Cancelling:
        finish();
        return;
    case Step::Starting:
        if (type == "success"_L1) {
            Q_EMIT sessionStarted();
        } else {
            m_error = message[u"description"_s].toString();
            cancel();
        }
        return;
    case Step::Authenticating:
        break;
    }

    if (type == "success"_L1) {
        m_password.clear();
        setStep(Step::Starting);
        send({{u"type"_s, u"start_session"_s},
              {u"cmd"_s, QJsonArray::fromStringList(m_command)},
              {u"env"_s, QJsonArray::fromStringList(m_environment)}});
    } else if (type == "auth_message"_L1) {
        const QString kind = message[u"auth_message_type"_s].toString();
        if (kind == "info"_L1 || kind == "error"_L1) {
            qInfo() << "PAM:" << message[u"auth_message"_s].toString();
            send({{u"type"_s, u"post_auth_message_response"_s}});
        } else if (kind == "secret"_L1 && !m_passwordSent) {
            m_passwordSent = true;
            send({{u"type"_s, u"post_auth_message_response"_s}, {u"response"_s, m_password}});
        } else {
            // a second question, for instance for a new password: nothing to answer it with here
            m_error = message[u"auth_message"_s].toString();
            cancel();
        }
    } else {
        if (message[u"error_type"_s].toString() == "auth_error"_L1) {
            m_wrong = true;
        } else {
            m_error = message[u"description"_s].toString();
        }
        cancel();
    }
}

void GreetdClient::cancel()
{
    setStep(Step::Cancelling);
    send({{u"type"_s, u"cancel_session"_s}});
}

void GreetdClient::finish()
{
    m_password.clear();
    setStep(Step::Idle);
    if (m_wrong) {
        Q_EMIT wrongPassword();
    } else {
        qWarning() << "login failed:" << m_error;
        Q_EMIT failed(m_error);
    }
}

void GreetdClient::cancelPending()
{
    QLocalSocket socket;
    socket.connectToServer(qEnvironmentVariable("GREETD_SOCK"));
    if (socket.waitForConnected(2000)) {
        socket.write(frame({{u"type"_s, u"cancel_session"_s}}));
        socket.waitForBytesWritten(2000);
        socket.waitForReadyRead(2000);
    }
}
