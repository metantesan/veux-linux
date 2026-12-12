// SPDX-License-Identifier: BSD-2-Clause
#include <QQmlEngine>
#include <QQmlExtensionPlugin>

#include "fprintstatus.h"

class VeuxFingerprintPlugin : public QQmlExtensionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)

public:
    void registerTypes(const char *uri) override
    {
        qmlRegisterSingletonType<FprintStatus>(
            uri, 1, 0, "FingerprintStatus",
            [](QQmlEngine *, QJSEngine *) -> QObject * { return new FprintStatus; });
    }
};

#include "plugin.moc"
