#ifndef TESTIMONIAL_DEMO_PLUGIN_INTERFACE_H
#define TESTIMONIAL_DEMO_PLUGIN_INTERFACE_H

#include <QtPlugin>

#include "interface.h"

class TestimonialDemoPluginInterface : public PluginInterface
{
public:
    virtual ~TestimonialDemoPluginInterface() = default;
};

#define TestimonialDemoPluginInterface_iid "org.logos.TestimonialDemoPluginInterface"
Q_DECLARE_INTERFACE(TestimonialDemoPluginInterface, TestimonialDemoPluginInterface_iid)

#endif
