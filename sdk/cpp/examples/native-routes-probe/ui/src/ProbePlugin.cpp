#include "ProbePlugin.h"
#include "ProbeBackend.h"

ProbePlugin::ProbePlugin(QObject* parent) : QObject(parent) {}

ProbePlugin::~ProbePlugin() = default;

void ProbePlugin::initLogos(LogosAPI* api)
{
    if (m_backend)
        return;
    m_backend = new ProbeBackend(api, this);
    setBackend(m_backend);
}
