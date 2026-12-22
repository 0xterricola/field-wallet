#include "TestimonialPlugin.h"
#include "TestimonialBackend.h"

TestimonialPlugin::TestimonialPlugin(QObject* parent) : QObject(parent) {}

TestimonialPlugin::~TestimonialPlugin() = default;

void TestimonialPlugin::initLogos(LogosAPI* api)
{
    if (m_backend)
        return;
    m_backend = new TestimonialBackend(api, this);
    setBackend(m_backend);
}
