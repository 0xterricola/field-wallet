#include "TestimonialDemoPlugin.h"
#include "TestimonialDemoBackend.h"

TestimonialDemoPlugin::TestimonialDemoPlugin(QObject* parent) : QObject(parent) {}

TestimonialDemoPlugin::~TestimonialDemoPlugin() = default;

void TestimonialDemoPlugin::initLogos(LogosAPI* api)
{
    if (m_backend)
        return;
    m_backend = new TestimonialDemoBackend(api, this);
    setBackend(m_backend);
}
