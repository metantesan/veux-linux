// SPDX-License-Identifier: BSD-2-Clause
#include "veuxfingerprintkcm.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KPluginFactory>
#include <KSharedConfig>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QTimer>
#include <QVariantMap>

#include <pwd.h>
#include <unistd.h>

namespace {
constexpr auto kService = "net.reactivated.Fprint";
constexpr auto kManagerPath = "/net/reactivated/Fprint/Manager";
constexpr auto kManagerInterface = "net.reactivated.Fprint.Manager";
constexpr auto kDeviceInterface = "net.reactivated.Fprint.Device";

struct FeedbackPattern {
    double magnitude;
    unsigned int duration;
};
} // namespace

Q_DECLARE_METATYPE(FeedbackPattern)
Q_DECLARE_METATYPE(QList<FeedbackPattern>)

QDBusArgument &operator<<(QDBusArgument &argument, const FeedbackPattern &pattern)
{
    argument.beginStructure();
    argument << pattern.magnitude << pattern.duration;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, FeedbackPattern &pattern)
{
    argument.beginStructure();
    argument >> pattern.magnitude >> pattern.duration;
    argument.endStructure();
    return argument;
}

VeuxFingerprintKcm::VeuxFingerprintKcm(QObject *parent, const KPluginMetaData &data)
    : KQuickConfigModule(parent, data)
{
    m_timeout = new QTimer(this);
    m_timeout->setSingleShot(true);
    connect(m_timeout, &QTimer::timeout, this, &VeuxFingerprintKcm::cancel);

    setStatus(i18n("Fingerprint"),
              i18n("Checking the fingerprint reader…"),
              i18n("This page uses fprintd for enrollment and verification."),
              0);
    QTimer::singleShot(0, this, &VeuxFingerprintKcm::refresh);
}

QString VeuxFingerprintKcm::username() const
{
    QString name = qEnvironmentVariable("USER");
    if (name.isEmpty()) {
        if (const passwd *pw = getpwuid(getuid()))
            name = QString::fromLocal8Bit(pw->pw_name);
    }
    return name;
}

QString VeuxFingerprintKcm::fingerAlias(const QString &finger) const
{
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("veux-fingerprint-kcmrc")),
                       QStringLiteral("aliases"));
    return group.readEntry(username() + QLatin1Char(':') + finger, QString());
}

QString VeuxFingerprintKcm::fingerLabel(const QString &finger) const
{
    const QString alias = fingerAlias(finger);
    if (!alias.isEmpty())
        return alias;

    QString label = finger;
    label.replace(QLatin1Char('-'), QLatin1Char(' '));
    if (!label.isEmpty())
        label[0] = label.at(0).toUpper();
    return label;
}

void VeuxFingerprintKcm::setFingerAlias(const QString &finger, const QString &alias)
{
    if (finger.isEmpty())
        return;
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("veux-fingerprint-kcmrc")),
                       QStringLiteral("aliases"));
    const QString key = username() + QLatin1Char(':') + finger;
    const QString trimmed = alias.trimmed();
    if (trimmed.isEmpty())
        group.deleteEntry(key);
    else
        group.writeEntry(key, trimmed);
    group.sync();
    Q_EMIT changed();
}

void VeuxFingerprintKcm::deleteFinger(const QString &finger)
{
    if (m_busy || finger.isEmpty() || !openDevice())
        return;

    const QString label = fingerLabel(finger);
    const QDBusMessage claim = m_device->call(QStringLiteral("Claim"), username());
    if (claim.type() == QDBusMessage::ErrorMessage) {
        setStatus(i18n("Reader is busy"), i18n("Could not delete the fingerprint."),
                  claim.errorMessage(), 0);
        return;
    }
    const QDBusMessage reply = m_device->call(QStringLiteral("DeleteEnrolledFinger"), finger);
    releaseDevice();
    if (reply.type() == QDBusMessage::ErrorMessage) {
        setStatus(i18n("Could not delete fingerprint"), reply.errorMessage(), QString(), 0);
        return;
    }
    updateEnrolledFingers();
    setStatus(i18n("Fingerprint removed"),
              i18n("%1 was removed from fprintd.", label),
              i18n("The Linux password still works."), 0);
}

void VeuxFingerprintKcm::deleteAllFingers()
{
    if (m_busy || !openDevice())
        return;

    const QDBusMessage claim = m_device->call(QStringLiteral("Claim"), username());
    if (claim.type() == QDBusMessage::ErrorMessage) {
        setStatus(i18n("Reader is busy"), i18n("Could not delete the fingerprints."),
                  claim.errorMessage(), 0);
        return;
    }
    const QDBusMessage reply =
        m_device->call(QStringLiteral("DeleteEnrolledFingers"), username());
    releaseDevice();
    if (reply.type() == QDBusMessage::ErrorMessage) {
        setStatus(i18n("Could not delete fingerprints"), reply.errorMessage(), QString(), 0);
        return;
    }
    updateEnrolledFingers();
    setStatus(i18n("All fingerprints removed"),
              i18n("No fingerprints are enrolled for %1.", username()),
              i18n("The Linux password still works."), 0);
}

QString VeuxFingerprintKcm::activeFingerLabel() const
{
    return m_activeFinger.isEmpty() ? QString() : fingerLabel(m_activeFinger);
}

bool VeuxFingerprintKcm::openDevice()
{
    if (m_device && m_device->isValid())
        return true;

    closeDevice();

    QDBusInterface manager(QString::fromLatin1(kService), QString::fromLatin1(kManagerPath),
                           QString::fromLatin1(kManagerInterface),
                           QDBusConnection::systemBus(), this);
    if (!manager.isValid())
        return false;

    const QDBusReply<QDBusObjectPath> reply = manager.call(QStringLiteral("GetDefaultDevice"));
    if (!reply.isValid() || reply.value().path().isEmpty())
        return false;

    m_devicePath = reply.value().path();
    m_device = new QDBusInterface(QString::fromLatin1(kService), m_devicePath,
                                  QString::fromLatin1(kDeviceInterface),
                                  QDBusConnection::systemBus(), this);
    m_device->setInteractiveAuthorizationAllowed(true);
    if (!m_device->isValid()) {
        closeDevice();
        return false;
    }

    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(QString::fromLatin1(kService), m_devicePath,
                QString::fromLatin1(kDeviceInterface), QStringLiteral("EnrollStatus"),
                this, SLOT(onEnrollStatus(QString,bool)));
    bus.connect(QString::fromLatin1(kService), m_devicePath,
                QString::fromLatin1(kDeviceInterface), QStringLiteral("VerifyStatus"),
                this, SLOT(onVerifyStatus(QString,bool)));
    bus.connect(QString::fromLatin1(kService), m_devicePath,
                QString::fromLatin1(kDeviceInterface), QStringLiteral("PropertiesChanged"),
                this, SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));

    m_deviceAvailable = true;
    m_deviceName = m_device->property("name").toString();
    if (m_deviceName.isEmpty())
        m_deviceName = i18n("Fingerprint reader");
    m_enrollStages = qMax(1, m_device->property("num-enroll-stages").toInt());
    m_fingerPresent = m_device->property("finger-present").toBool();
    return true;
}

void VeuxFingerprintKcm::closeDevice()
{
    if (!m_devicePath.isEmpty()) {
        QDBusConnection bus = QDBusConnection::systemBus();
        bus.disconnect(QString::fromLatin1(kService), m_devicePath,
                       QString::fromLatin1(kDeviceInterface), QStringLiteral("EnrollStatus"),
                       this, SLOT(onEnrollStatus(QString,bool)));
        bus.disconnect(QString::fromLatin1(kService), m_devicePath,
                       QString::fromLatin1(kDeviceInterface), QStringLiteral("VerifyStatus"),
                       this, SLOT(onVerifyStatus(QString,bool)));
        bus.disconnect(QString::fromLatin1(kService), m_devicePath,
                       QString::fromLatin1(kDeviceInterface), QStringLiteral("PropertiesChanged"),
                       this, SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
    }
    delete m_device;
    m_device = nullptr;
    m_devicePath.clear();
    m_deviceAvailable = false;
}

void VeuxFingerprintKcm::callNoBlock(const QString &method, const QVariantList &args)
{
    if (!m_device || m_devicePath.isEmpty())
        return;
    QDBusMessage message = QDBusMessage::createMethodCall(
        QString::fromLatin1(kService), m_devicePath,
        QString::fromLatin1(kDeviceInterface), method);
    if (!args.isEmpty())
        message.setArguments(args);
    QDBusConnection::systemBus().send(message);
}

void VeuxFingerprintKcm::releaseDevice()
{
    callNoBlock(QStringLiteral("Release"));
}

void VeuxFingerprintKcm::updateEnrolledFingers()
{
    if (!m_device)
        return;
    const QDBusReply<QStringList> reply =
        m_device->call(QStringLiteral("ListEnrolledFingers"), username());
    m_enrolledFingers = reply.isValid() ? reply.value() : QStringList();
}

void VeuxFingerprintKcm::refresh()
{
    if (m_busy)
        return;

    if (!openDevice()) {
        m_deviceName.clear();
        m_enrolledFingers.clear();
        m_fingerPresent = false;
        setStatus(i18n("No fingerprint reader"),
                  i18n("Make sure fprintd is running and a supported reader is connected."),
                  i18n("This page uses the standard fprintd service."), 0);
        Q_EMIT changed();
        return;
    }

    m_deviceName = m_device->property("name").toString();
    if (m_deviceName.isEmpty())
        m_deviceName = i18n("Fingerprint reader");
    m_enrollStages = qMax(1, m_device->property("num-enroll-stages").toInt());
    m_fingerPresent = m_device->property("finger-present").toBool();
    updateEnrolledFingers();

    if (m_enrolledFingers.isEmpty()) {
        setStatus(i18n("Ready"),
                  i18n("Add a fingerprint to use fingerprint authentication."),
                  i18n("The fingerprint data is stored by fprintd, not by this page."), 0);
    } else {
        setStatus(i18n("Ready"),
                  i18n("Verify your fingerprint or add another one."),
                  i18n("Enrolled for %1: %2", username(), m_enrolledFingers.join(QStringLiteral(", "))),
                  0);
    }
    Q_EMIT changed();
}

void VeuxFingerprintKcm::enroll()
{
    if (m_busy)
        return;
    if (!openDevice()) {
        refresh();
        return;
    }
    updateEnrolledFingers();
    if (!m_enrolledFingers.isEmpty()) {
        setStatus(i18n("Fingerprint already enrolled"),
                  i18n("Delete the existing fingerprint before enrolling a new one."),
                  i18n("This reader supports one enrolled fingerprint per user; "
                       "starting enrollment would replace the working print."), 0);
        return;
    }

    m_activity = Activity::Enroll;
    m_busy = true;
    m_mode = QStringLiteral("enroll");
    m_timeout->start(300000);
    m_progress = 0;
    m_enrollPassed = 0;
    m_sawResult = false;
    m_activeFinger = QStringLiteral("right-index-finger");
    setStatus(i18n("Enrolling %1", activeFingerLabel()),
              i18n("Press and hold the fingerprint sensor. Lift and press again for each stage."),
              i18n("fprintd will store the new fingerprint for %1.", username()), 0);
    Q_EMIT changed();

    const QDBusMessage claim = m_device->call(QStringLiteral("Claim"), username());
    if (claim.type() == QDBusMessage::ErrorMessage) {
        finish(false, i18n("Reader is busy"), claim.errorMessage());
        return;
    }

    const QDBusMessage reply = m_device->call(QStringLiteral("EnrollStart"), m_activeFinger);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        releaseDevice();
        finish(false, i18n("Could not start enrollment"), reply.errorMessage());
        return;
    }
    buzz(80);
}

void VeuxFingerprintKcm::verify()
{
    if (m_busy)
        return;
    if (!openDevice()) {
        refresh();
        return;
    }

    updateEnrolledFingers();
    if (m_enrolledFingers.isEmpty()) {
        setStatus(i18n("No enrolled fingerprint"),
                  i18n("Add a fingerprint first."),
                  i18n("Use the add button to enroll a finger with fprintd."), 0);
        Q_EMIT changed();
        return;
    }

    m_activity = Activity::Verify;
    m_busy = true;
    m_mode = QStringLiteral("verify");
    m_timeout->start(45000);
    m_progress = 0;
    m_sawResult = false;
    m_activeFinger = m_enrolledFingers.first();
    setStatus(i18n("Verifying %1", activeFingerLabel()),
              i18n("Press the fingerprint sensor now."),
              i18n("The reader will indicate when it is ready."), 0);
    Q_EMIT changed();

    const QDBusMessage claim = m_device->call(QStringLiteral("Claim"), username());
    if (claim.type() == QDBusMessage::ErrorMessage) {
        finish(false, i18n("Reader is busy"), claim.errorMessage());
        return;
    }

    const QDBusMessage reply = m_device->call(QStringLiteral("VerifyStart"), m_activeFinger);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        releaseDevice();
        finish(false, i18n("Could not start verification"), reply.errorMessage());
        return;
    }
}

void VeuxFingerprintKcm::cancel()
{
    if (!m_busy)
        return;
    m_timeout->stop();
    if (m_activity == Activity::Enroll)
        callNoBlock(QStringLiteral("EnrollStop"));
    else if (m_activity == Activity::Verify)
        callNoBlock(QStringLiteral("VerifyStop"));
    releaseDevice();
    m_activity = Activity::Idle;
    m_busy = false;
    m_mode = QStringLiteral("idle");
    setStatus(i18n("Cancelled"),
              i18n("No fingerprint data was changed."),
              QString(), 0);
    Q_EMIT changed();
}

void VeuxFingerprintKcm::resetReader()
{
    m_timeout->stop();
    if (!openDevice()) {
        refresh();
        return;
    }
    callNoBlock(QStringLiteral("EnrollStop"));
    callNoBlock(QStringLiteral("VerifyStop"));
    releaseDevice();
    m_activity = Activity::Idle;
    m_busy = false;
    m_mode = QStringLiteral("idle");
    setStatus(i18n("Reader released"),
              i18n("If it is still claimed, close other fingerprint apps or restart fprintd."),
              i18n("A stale claim usually comes from a verify or enroll that never finished."), 0);
}

void VeuxFingerprintKcm::onEnrollStatus(const QString &result, bool done)
{
    if (m_activity != Activity::Enroll)
        return;

    if (result == QLatin1String("enroll-stage-passed")) {
        ++m_enrollPassed;
        const int percent = qBound(0, m_enrollPassed * 100 / qMax(1, m_enrollStages), 99);
        setStatus(i18n("Enrolling %1", activeFingerLabel()),
                  i18n("Stage accepted. Lift your finger and press again."),
                  i18n("%1 of %2 stages accepted.", m_enrollPassed, m_enrollStages), percent);
        buzz(60);
    } else if (result == QLatin1String("enroll-completed")) {
        finish(true, i18n("Fingerprint enrolled"),
               i18n("%1 is now enrolled for %2.", activeFingerLabel(), username()));
        buzz(360);
        return;
    } else if (result == QLatin1String("enroll-retry-scan")) {
        setStatus(i18n("Retry scan"),
                  i18n("Lift your finger, wait a moment, then press flat and hold."),
                  i18n("The scan quality was insufficient."));
    } else if (result == QLatin1String("enroll-finger-not-centered")) {
        setStatus(i18n("Adjust your finger"),
                  i18n("Press the flat pad of your finger on the side sensor."),
                  i18n("The finger was not centered."));
    } else if (result == QLatin1String("enroll-swipe-too-short")) {
        setStatus(i18n("Hold longer"),
                  i18n("Keep the finger on the sensor a little longer."),
                  QString());
    } else if (result == QLatin1String("enroll-data-full")) {
        finish(false, i18n("Fingerprint storage is full"),
               i18n("Remove an enrolled fingerprint before adding another one."));
        return;
    } else if (result == QLatin1String("enroll-already-in-use")) {
        finish(false, i18n("Reader is busy"),
               i18n("Another application is using the fingerprint reader."));
        return;
    } else if (result == QLatin1String("enroll-failed") || result == QLatin1String("enroll-unknown-error")) {
        finish(false, i18n("Enrollment failed"),
               i18n("The reader reported: %1", result));
        return;
    }

    if (done) {
        finish(false, i18n("Enrollment did not complete"),
               i18n("The reader stopped enrollment: %1", result));
    }
}

void VeuxFingerprintKcm::onVerifyStatus(const QString &result, bool done)
{
    if (m_activity != Activity::Verify)
        return;

    if (result == QLatin1String("verify-match")) {
        finish(true, i18n("Fingerprint matched"),
               i18n("%1 was verified for %2.", activeFingerLabel(), username()));
        buzz(360);
        return;
    }
    if (result == QLatin1String("verify-no-match")) {
        finish(false, i18n("Fingerprint did not match"),
               i18n("Try again with the enrolled finger."));
        buzz(120);
        return;
    }
    if (result == QLatin1String("verify-retry-scan")) {
        setStatus(i18n("Retry scan"),
                  i18n("Lift your finger, wait for the ready cue, then press flat and hold."),
                  i18n("The scan quality was insufficient."));
        return;
    }
    if (result == QLatin1String("verify-swipe-too-short")) {
        setStatus(i18n("Hold longer"),
                  i18n("Keep the finger on the sensor a little longer."),
                  QString());
        return;
    }
    if (result == QLatin1String("verify-finger-not-centered")) {
        setStatus(i18n("Adjust your finger"),
                  i18n("Press the flat pad of your finger on the side sensor."),
                  i18n("The finger was not centered."));
        return;
    }
    if (result == QLatin1String("verify-disconnected")) {
        finish(false, i18n("Reader disconnected"),
               i18n("The fingerprint reader stopped responding."));
        return;
    }
    if (result == QLatin1String("verify-unknown-error")) {
        finish(false, i18n("Verification failed"),
               i18n("The reader reported an unknown error."));
        return;
    }

    if (done) {
        finish(false, i18n("Verification did not complete"),
               i18n("The reader stopped verification: %1", result));
    }
}

void VeuxFingerprintKcm::onPropertiesChanged(const QString &interface,
                                             const QVariantMap &changedProperties,
                                             const QStringList &invalidated)
{
    Q_UNUSED(invalidated)
    if (interface != QLatin1String(kDeviceInterface))
        return;
    if (changedProperties.contains(QStringLiteral("finger-present"))) {
        m_fingerPresent = changedProperties.value(QStringLiteral("finger-present")).toBool();
        Q_EMIT changed();
    }
}

void VeuxFingerprintKcm::setStatus(const QString &status, const QString &instruction,
                                   const QString &detail, int progress)
{
    m_status = status;
    m_instruction = instruction;
    m_detail = detail;
    if (progress >= 0)
        m_progress = qBound(0, progress, 100);
    Q_EMIT changed();
}

void VeuxFingerprintKcm::finish(bool success, const QString &status, const QString &detail)
{
    m_timeout->stop();
    releaseDevice();
    m_activity = Activity::Idle;
    m_busy = false;
    m_mode = QStringLiteral("idle");
    m_progress = success ? 100 : 0;
    setStatus(status,
              success ? i18n("You can verify again or add another fingerprint.")
                      : i18n("Try again when the sensor is clean and your finger is dry."),
              detail, m_progress);
    QTimer::singleShot(600, this, [this] {
        if (!m_busy) {
            updateEnrolledFingers();
            Q_EMIT changed();
        }
    });
}

void VeuxFingerprintKcm::buzz(int milliseconds)
{
    if (milliseconds <= 0)
        return;

    // feedbackd's public haptic API, so the page does not depend on the
    // private veux helper binary or its installation path. Register the
    // pattern struct so QtDBus marshals the array as a(du) instead of using
    // a write-only QDBusArgument.
    static const int registered = [] {
        qDBusRegisterMetaType<FeedbackPattern>();
        qDBusRegisterMetaType<QList<FeedbackPattern>>();
        return 0;
    }();
    Q_UNUSED(registered)

    const QList<FeedbackPattern> pattern{
        {1.0, static_cast<unsigned int>(qBound(10, milliseconds, 2000))}};
    QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.sigxcpu.Feedback"),
        QStringLiteral("/org/sigxcpu/Feedback"),
        QStringLiteral("org.sigxcpu.Feedback.Haptic"),
        QStringLiteral("Vibrate"));
    message << QStringLiteral("veux-fingerprint-kcm") << QVariant::fromValue(pattern);
    QDBusConnection::sessionBus().send(message);
}

K_PLUGIN_CLASS_WITH_JSON(VeuxFingerprintKcm, "veuxfingerprintkcm.json")

#include "veuxfingerprintkcm.moc"
