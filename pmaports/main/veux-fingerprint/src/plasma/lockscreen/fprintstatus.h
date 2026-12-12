// SPDX-License-Identifier: BSD-2-Clause
#pragma once

#include <QObject>
#include <QString>

class QDBusInterface;

/*
 * Read-only fprintd status for the lock screen hint.
 *
 * This never claims the reader, starts verification, or reads templates. It
 * only listens to the device's VerifyStatus and PropertiesChanged signals and
 * turns them into short human-readable hints.
 */
class FprintStatus : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString hint READ hint NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY changed)

public:
    explicit FprintStatus(QObject *parent = nullptr);

    QString hint() const { return m_hint; }
    QString state() const { return m_state; }
    bool active() const { return m_active; }
    QString deviceName() const { return m_deviceName; }

Q_SIGNALS:
    void changed();

private:
    void init();
    void setHint(const QString &hint, const QString &state, bool active);

private Q_SLOTS:
    void onVerifyStatus(const QString &result, bool done);
    void onPropertiesChanged(const QString &interface, const QVariantMap &changedProperties,
                             const QStringList &invalidated);

private:
    QDBusInterface *m_device = nullptr;
    QString m_path;
    QString m_hint;
    QString m_state = QStringLiteral("unavailable");
    QString m_deviceName;
    bool m_active = false;
};
