#ifndef TESTIMONIAL_PLUGIN_H
#define TESTIMONIAL_PLUGIN_H

#include <QObject>
#include <QString>
#include <QtPlugin>

#include "TestimonialPluginInterface.h"
#include "LogosViewPluginBase.h"

class LogosAPI;
class TestimonialBackend;

class TestimonialPlugin : public QObject,
                              public TestimonialPluginInterface,
                              public TestimonialBackendViewPluginBase
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID TestimonialPluginInterface_iid FILE "../metadata.json")
    Q_INTERFACES(TestimonialPluginInterface)

public:
    explicit TestimonialPlugin(QObject* parent = nullptr);
    ~TestimonialPlugin() override;

    QString name() const override { return QStringLiteral("testimonial_ui"); }
    QString version() const override { return QStringLiteral("0.1.0-sandbox"); }

    Q_INVOKABLE void initLogos(LogosAPI* api);

private:
    TestimonialBackend* m_backend = nullptr;
};

#endif
