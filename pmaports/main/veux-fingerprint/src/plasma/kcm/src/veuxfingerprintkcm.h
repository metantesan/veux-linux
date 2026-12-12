// SPDX-License-Identifier: BSD-2-Clause
#pragma once

#include <KQuickConfigModule>
#include <KPluginMetaData>

#include <QStringList>
#include <QVariantList>

class QDBusInterface;
class QTimer;

/*
 * Plasma fingerprint page backed by fprintd.
 *
 * Enrollment and verification use the standard org.freedesktop.fprintd D-Bus
 * API, so the page works with any fprintd device/driver. The veux-specific
 * sensor work lives below fprintd in the libfprint TOD driver.
 */
class VeuxFingerprintKcm : public KQuickConfigModule
{
    Q_OBJECT

    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(QString statusText READ statusText NOTIFY changed)
    Q_PROPERTY(QString instruction READ instruction NOTIFY changed)
    Q_PROPERTY(QString detail READ detail NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)
    Q_PROPERTY(bool deviceAvailable READ deviceAvailable NOTIFY changed)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY changed)
    Q_PROPERTY(QString username READ username NOTIFY changed)
    Q_PROPERTY(QStringList enrolledFingers READ enrolledFingers NOTIFY changed)
    Q_PROPERTY(QString activeFinger READ activeFinger NOTIFY changed)
    Q_PROPERTY(QString activeFingerLabel READ activeFingerLabel NOTIFY changed)
    Q_PROPERTY(int enrollStages READ enrollStages NOTIFY changed)
    Q_PROPERTY(bool fingerPresent READ fingerPresent NOTIFY changed)

public:
    explicit VeuxFingerprintKcm(QObject *parent, const KPluginMetaData &data);

    bool busy() const { return m_busy; }
    QString mode() const { return m_mode; }
    QString statusText() const { return m_status; }
    QString instruction() const { return m_instruction; }
    QString detail() const { return m_detail; }
    int progress() const { return m_progress; }
    bool deviceAvailable() const { return m_deviceAvailable; }
    QString deviceName() const { return m_deviceName; }
    QString username() const;
    QStringList enrolledFingers() const { return m_enrolledFingers; }
    QString activeFinger() const { return m_activeFinger; }
    QString activeFingerLabel() const;
    int enrollStages() const { return m_enrollStages; }
    bool fingerPresent() const { return m_fingerPresent; }

    Q_INVOKABLE void enroll();
    Q_INVOKABLE void verify();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void buzz(int milliseconds);
    Q_INVOKABLE QString fingerLabel(const QString &finger) const;
    Q_INVOKABLE QString fingerAlias(const QString &finger) const;
    Q_INVOKABLE void setFingerAlias(const QString &finger, const QString &alias);
    Q_INVOKABLE void deleteFinger(const QString &finger);
    Q_INVOKABLE void deleteAllFingers();
    Q_INVOKABLE void resetReader();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void onEnrollStatus(const QString &result, bool done);
    void onVerifyStatus(const QString &result, bool done);
    void onPropertiesChanged(const QString &interface, const QVariantMap &changedProperties,
                             const QStringList &invalidated);

private:
    enum class Activity { Idle, Enroll, Verify };

    bool openDevice();
    void closeDevice();
    void callNoBlock(const QString &method, const QVariantList &args = {});
    void releaseDevice();
    void updateEnrolledFingers();
    void setStatus(const QString &status, const QString &instruction,
                   const QString &detail, int progress = -1);
    void finish(bool success, const QString &status, const QString &detail);

    Activity m_activity = Activity::Idle;
    bool m_busy = false;
    QString m_mode = QStringLiteral("idle");
    QString m_status;
    QString m_instruction;
    QString m_detail;
    int m_progress = 0;
    bool m_deviceAvailable = false;
    QString m_deviceName;
    QString m_devicePath;
    QStringList m_enrolledFingers;
    QString m_activeFinger;
    int m_enrollStages = 20;
    bool m_fingerPresent = false;
    int m_enrollPassed = 0;
    bool m_sawResult = false;

    QDBusInterface *m_device = nullptr;
    QTimer *m_timeout = nullptr;
};
