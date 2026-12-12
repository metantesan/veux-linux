// SPDX-License-Identifier: BSD-2-Clause
#include "fprintstatus.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QTimer>
#include <QVariantMap>

namespace {
constexpr auto kService = "net.reactivated.Fprint";
constexpr auto kManagerPath = "/net/reactivated/Fprint/Manager";
constexpr auto kManagerInterface = "net.reactivated.Fprint.Manager";
constexpr auto kDeviceInterface = "net.reactivated.Fprint.Device";
} // namespace

FprintStatus::FprintStatus(QObject *parent)
    : QObject(parent)
{
    m_hint = QStringLiteral("Touch the fingerprint sensor");
    QTimer::singleShot(0, this, &FprintStatus::init);
}

void FprintStatus::init()
{
    QDBusInterface manager(QString::fromLatin1(kService), QString::fromLatin1(kManagerPath),
                           QString::fromLatin1(kManagerInterface),
                           QDBusConnection::systemBus(), this);
    if (!manager.isValid()) {
        setHint(QStringLiteral("Fingerprint service is unavailable"),
                QStringLiteral("unavailable"), false);
        return;
    }

    const QDBusReply<QDBusObjectPath> reply = manager.call(QStringLiteral("GetDefaultDevice"));
    if (!reply.isValid() || reply.value().path().isEmpty()) {
        setHint(QStringLiteral("No fingerprint reader"),
                QStringLiteral("unavailable"), false);
        return;
    }

    m_path = reply.value().path();
    m_device = new QDBusInterface(QString::fromLatin1(kService), m_path,
                                  QString::fromLatin1(kDeviceInterface),
                                  QDBusConnection::systemBus(), this);
    if (!m_device->isValid()) {
        setHint(QStringLiteral("Fingerprint reader is unavailable"),
                QStringLiteral("unavailable"), false);
        return;
    }

    m_deviceName = m_device->property("name").toString();
    if (m_deviceName.isEmpty())
        m_deviceName = QStringLiteral("fingerprint reader");

    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(QString::fromLatin1(kService), m_path,
                QString::fromLatin1(kDeviceInterface), QStringLiteral("VerifyStatus"),
                this, SLOT(onVerifyStatus(QString,bool)));
    bus.connect(QString::fromLatin1(kService), m_path,
                QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"),
                this, SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));

    if (m_device->property("finger-needed").toBool()) {
        setHint(QStringLiteral("Scanning… keep your finger still"),
                QStringLiteral("scanning"), true);
    } else {
        setHint(QStringLiteral("Touch the fingerprint sensor"),
                QStringLiteral("idle"), false);
    }
}

void FprintStatus::setHint(const QString &hint, const QString &state, bool active)
{
    if (m_hint == hint && m_state == state && m_active == active)
        return;
    m_hint = hint;
    m_state = state;
    m_active = active;
    Q_EMIT changed();
}

void FprintStatus::onVerifyStatus(const QString &result, bool done)
{
    Q_UNUSED(done)
    if (result == QLatin1String("verify-match")) {
        setHint(QStringLiteral("Fingerprint matched"), QStringLiteral("matched"), false);
    } else if (result == QLatin1String("verify-no-match")) {
        setHint(QStringLiteral("Not recognized — touch the sensor again"),
                QStringLiteral("failed"), false);
    } else if (result == QLatin1String("verify-retry-scan")) {
        setHint(QStringLiteral("Bad scan — touch the sensor again"),
                QStringLiteral("retry"), true);
    } else if (result == QLatin1String("verify-finger-not-centered")) {
        setHint(QStringLiteral("Center the fingertip on the sensor"),
                QStringLiteral("retry"), true);
    } else if (result == QLatin1String("verify-swipe-too-short")) {
        setHint(QStringLiteral("Hold the finger on the sensor a little longer"),
                QStringLiteral("retry"), true);
    } else if (result == QLatin1String("verify-disconnected")) {
        setHint(QStringLiteral("Fingerprint reader disconnected"),
                QStringLiteral("unavailable"), false);
    } else if (result == QLatin1String("verify-unknown-error")) {
        setHint(QStringLiteral("Fingerprint reader error"),
                QStringLiteral("unavailable"), false);
    }
}

void FprintStatus::onPropertiesChanged(const QString &interface,
                                       const QVariantMap &changedProperties,
                                       const QStringList &invalidated)
{
    Q_UNUSED(invalidated)
    if (interface != QLatin1String(kDeviceInterface))
        return;

    if (changedProperties.value(QStringLiteral("finger-needed")).toBool()) {
        setHint(QStringLiteral("Scanning… keep your finger still"),
                QStringLiteral("scanning"), true);
    } else if (changedProperties.value(QStringLiteral("finger-present")).toBool()) {
        setHint(QStringLiteral("Finger detected — hold still"),
                QStringLiteral("scanning"), true);
    }
}
