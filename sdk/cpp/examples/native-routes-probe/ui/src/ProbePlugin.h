#ifndef PROBE_PLUGIN_H
#define PROBE_PLUGIN_H

#include <QObject>
#include <QString>
#include <QtPlugin>

#include "ProbePluginInterface.h"
#include "LogosViewPluginBase.h"

class LogosAPI;
class ProbeBackend;

class ProbePlugin : public QObject,
                    public ProbePluginInterface,
                    public ProbeBackendViewPluginBase
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID ProbePluginInterface_iid FILE "../metadata.json")
    Q_INTERFACES(ProbePluginInterface)

public:
    explicit ProbePlugin(QObject* parent = nullptr);
    ~ProbePlugin() override;

    QString name() const override { return QStringLiteral("native_routes_probe_ui"); }
    QString version() const override { return QStringLiteral("0.1.0-sandbox"); }

    Q_INVOKABLE void initLogos(LogosAPI* api);

private:
    ProbeBackend* m_backend = nullptr;
};

#endif
