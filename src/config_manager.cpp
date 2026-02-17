#include <LittleFS.h>
#include <ArduinoJson.h>
#include "config_manager.h"

AppConfig g_config;

static Conversion parse_conversion(const char* str) {
    if (strcmp(str, "ms_to_knots") == 0) return CONV_MS_TO_KNOTS;
    if (strcmp(str, "rad_to_deg") == 0)  return CONV_RAD_TO_DEG;
    return CONV_NONE;
}

static ZoneTemplate parse_template(const char* str) {
    if (strcmp(str, "dual-value") == 0) return TEMPLATE_DUAL_VALUE;
    return TEMPLATE_SINGLE_VALUE;
}

static ZonePosition parse_position(const char* str) {
    if (strcmp(str, "top-right") == 0)    return POS_TOP_RIGHT;
    if (strcmp(str, "bottom-left") == 0)  return POS_BOTTOM_LEFT;
    if (strcmp(str, "bottom-right") == 0) return POS_BOTTOM_RIGHT;
    return POS_TOP_LEFT;
}

bool config_load() {
    if (!LittleFS.begin(false)) {
        Serial.println("[Config] LittleFS mount failed");
        return false;
    }

    File file = LittleFS.open("/config.json", "r");
    if (!file) {
        Serial.println("[Config] Failed to open /config.json");
        return false;
    }

    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, file);
    file.close();

    if (error) {
        Serial.printf("[Config] JSON parse error: %s\n", error.c_str());
        return false;
    }

    // WiFi
    strlcpy(g_config.wifiSsid, doc["wifi"]["ssid"] | "", sizeof(g_config.wifiSsid));
    strlcpy(g_config.wifiPassword, doc["wifi"]["password"] | "", sizeof(g_config.wifiPassword));
    g_config.wifiConnectTimeoutMs = doc["wifi"]["connectTimeoutMs"] | 10000;
    g_config.wifiRetryIntervalMs = doc["wifi"]["retryIntervalMs"] | 30000;

    // SignalK
    strlcpy(g_config.signalkHost, doc["signalk"]["host"] | "", sizeof(g_config.signalkHost));
    g_config.signalkPort = doc["signalk"]["port"] | 3000;

    // Display
    g_config.displayUpdateIntervalMs = doc["display"]["updateIntervalMs"] | 1000;
    g_config.dataStaleThresholdMs = doc["display"]["staleThresholdMs"] | 60000;

    // OTA
    strlcpy(g_config.otaHostname, doc["ota"]["hostname"] | "waveshare-rlcd", sizeof(g_config.otaHostname));

    // Zones
    g_config.zoneCount = 0;
    JsonArray zones = doc["zones"].as<JsonArray>();
    for (JsonObject zone : zones) {
        if (g_config.zoneCount >= MAX_ZONES) break;

        ZoneConfig& zc = g_config.zones[g_config.zoneCount];
        zc.position = parse_position(zone["position"] | "top-left");
        strlcpy(zc.title, zone["title"] | "", sizeof(zc.title));
        zc.templateType = parse_template(zone["template"] | "single-value");

        zc.pathCount = 0;
        JsonArray paths = zone["paths"].as<JsonArray>();
        for (JsonObject path : paths) {
            if (zc.pathCount >= MAX_PATHS_PER_ZONE) break;

            PathConfig& pc = zc.paths[zc.pathCount];
            strlcpy(pc.signalkPath, path["signalkPath"] | "", sizeof(pc.signalkPath));
            strlcpy(pc.unit, path["unit"] | "", sizeof(pc.unit));
            pc.conversion = parse_conversion(path["conversion"] | "none");
            pc.data = {0.0f, 0, false};
            zc.pathCount++;
        }

        g_config.zoneCount++;
    }

    Serial.printf("[Config] Loaded: WiFi=%s, SignalK=%s:%d, OTA=%s, %d zones\n",
                  g_config.wifiSsid, g_config.signalkHost, g_config.signalkPort,
                  g_config.otaHostname, g_config.zoneCount);

    for (int z = 0; z < g_config.zoneCount; z++) {
        ZoneConfig& zc = g_config.zones[z];
        Serial.printf("[Config]   Zone %d: %s (%d paths)\n", z, zc.title, zc.pathCount);
        for (int p = 0; p < zc.pathCount; p++) {
            Serial.printf("[Config]     Path: %s [%s]\n",
                          zc.paths[p].signalkPath, zc.paths[p].unit);
        }
    }

    return true;
}
