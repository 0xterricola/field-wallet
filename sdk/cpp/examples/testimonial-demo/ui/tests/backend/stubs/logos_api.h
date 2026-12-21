#pragma once
#include <QObject>
// Test-only transport replacement: no host, module or network.
class LogosAPI : public QObject {
public:
    LogosAPI(const char*, QObject* parent) : QObject(parent) {}
};
