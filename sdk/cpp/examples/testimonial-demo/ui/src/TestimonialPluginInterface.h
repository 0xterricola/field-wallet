#ifndef TESTIMONIAL_PLUGIN_INTERFACE_H
#define TESTIMONIAL_PLUGIN_INTERFACE_H

#include <QtPlugin>

#include "interface.h"

class TestimonialPluginInterface : public PluginInterface
{
public:
    virtual ~TestimonialPluginInterface() = default;
};

#define TestimonialPluginInterface_iid "org.logos.TestimonialPluginInterface"
Q_DECLARE_INTERFACE(TestimonialPluginInterface, TestimonialPluginInterface_iid)

#endif
