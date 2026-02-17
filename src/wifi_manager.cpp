#include "wifi_manager.h"
#include "config_manager.h"
#include <WiFi.h>

static bool wifi_initialized = false;
static unsigned long last_connect_attempt_ms = 0;
static bool connection_in_progress = false;

void wifi_manager_init() {
    WiFi.mode(WIFI_STA);
    wifi_initialized = true;
    Serial.println("[WiFi] Manager initialized");
}

bool wifi_manager_connect() {
    if (!wifi_initialized) {
        wifi_manager_init();
    }

    if (WiFi.status() == WL_CONNECTED) {
        return true;
    }

    // Don't spam connection attempts
    unsigned long now = millis();
    if (connection_in_progress && (now - last_connect_attempt_ms < (unsigned long)g_config.wifiConnectTimeoutMs)) {
        return false;
    }

    Serial.printf("[WiFi] Connecting to %s...\n", g_config.wifiSsid);
    WiFi.begin(g_config.wifiSsid, g_config.wifiPassword);

    connection_in_progress = true;
    last_connect_attempt_ms = now;

    return false;
}

bool wifi_manager_is_connected() {
    return WiFi.status() == WL_CONNECTED;
}

void wifi_manager_update() {
    if (!wifi_initialized) {
        return;
    }

    unsigned long now = millis();

    if (WiFi.status() == WL_CONNECTED) {
        if (connection_in_progress) {
            Serial.printf("[WiFi] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
            connection_in_progress = false;
        }
        return;
    }

    // Connection in progress, check timeout
    if (connection_in_progress) {
        if (now - last_connect_attempt_ms >= (unsigned long)g_config.wifiConnectTimeoutMs) {
            Serial.println("[WiFi] Connection timeout");
            connection_in_progress = false;
        }
        return;
    }

    // Disconnected, retry after interval
    if (now - last_connect_attempt_ms >= (unsigned long)g_config.wifiRetryIntervalMs) {
        wifi_manager_connect();
    }
}

const char* wifi_manager_get_status() {
    switch (WiFi.status()) {
        case WL_CONNECTED:
            return "Connected";
        case WL_NO_SSID_AVAIL:
            return "SSID not found";
        case WL_CONNECT_FAILED:
            return "Connect failed";
        case WL_CONNECTION_LOST:
            return "Connection lost";
        case WL_DISCONNECTED:
            return "Disconnected";
        default:
            return "Connecting...";
    }
}
