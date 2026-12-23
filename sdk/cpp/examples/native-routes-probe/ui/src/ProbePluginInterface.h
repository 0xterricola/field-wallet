#ifndef PROBE_PLUGIN_INTERFACE_H
#define PROBE_PLUGIN_INTERFACE_H

#include <QtPlugin>

#include "interface.h"

class ProbePluginInterface : public PluginInterface
{
public:
    virtual ~ProbePluginInterface() = default;
};

#define ProbePluginInterface_iid "org.logos.NativeRoutesProbePluginInterface"
Q_DECLARE_INTERFACE(ProbePluginInterface, ProbePluginInterface_iid)

#endif
