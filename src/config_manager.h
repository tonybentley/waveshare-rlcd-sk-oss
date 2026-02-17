#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <Arduino.h>
#include "marine_data.h"

#define MAX_ZONES 4
#define MAX_PATHS_PER_ZONE 2

enum ZoneTemplate {
    TEMPLATE_SINGLE_VALUE,
    TEMPLATE_DUAL_VALUE
};

enum ZonePosition {
    POS_TOP_LEFT,
    POS_TOP_RIGHT,
    POS_BOTTOM_LEFT,
    POS_BOTTOM_RIGHT
};

struct PathConfig {
    char signalkPath[64];
    char unit[8];
    Conversion conversion;
    DataPoint data;
};

struct ZoneConfig {
    ZonePosition position;
    char title[16];
    ZoneTemplate templateType;
    PathConfig paths[MAX_PATHS_PER_ZONE];
    int pathCount;
};

struct AppConfig {
    char wifiSsid[32];
    char wifiPassword[64];
    int wifiConnectTimeoutMs;
    int wifiRetryIntervalMs;

    char signalkHost[64];
    int signalkPort;

    int displayUpdateIntervalMs;
    int dataStaleThresholdMs;

    char otaHostname[32];

    ZoneConfig zones[MAX_ZONES];
    int zoneCount;
};

extern AppConfig g_config;

bool config_load();

#endif // CONFIG_MANAGER_H
