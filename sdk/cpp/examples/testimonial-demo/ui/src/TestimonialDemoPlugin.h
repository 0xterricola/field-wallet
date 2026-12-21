#ifndef TESTIMONIAL_DEMO_PLUGIN_H
#define TESTIMONIAL_DEMO_PLUGIN_H

#include <QObject>
#include <QString>
#include <QtPlugin>

#include "TestimonialDemoPluginInterface.h"
#include "LogosViewPluginBase.h"

class LogosAPI;
class TestimonialDemoBackend;

class TestimonialDemoPlugin : public QObject,
                              public TestimonialDemoPluginInterface,
                              public TestimonialDemoBackendViewPluginBase
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID TestimonialDemoPluginInterface_iid FILE "../metadata.json")
    Q_INTERFACES(TestimonialDemoPluginInterface)

public:
    explicit TestimonialDemoPlugin(QObject* parent = nullptr);
    ~TestimonialDemoPlugin() override;

    QString name() const override { return QStringLiteral("testimonial_demo_ui"); }
    QString version() const override { return QStringLiteral("0.1.0-sandbox"); }

    Q_INVOKABLE void initLogos(LogosAPI* api);

private:
    TestimonialDemoBackend* m_backend = nullptr;
};

#endif
