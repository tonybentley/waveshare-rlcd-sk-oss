#include "signalk_client.h"
#include "config_manager.h"
#include <ArduinoWebsockets.h>
#include <ArduinoJson.h>

using namespace websockets;

static WebsocketsClient ws_client;
static bool client_initialized = false;
static bool client_connected = false;
static bool subscription_sent = false;
static unsigned long last_connect_attempt_ms = 0;
static const unsigned long RECONNECT_INTERVAL_MS = 5000;

void signalk_client_init() {
    client_initialized = true;

    // Set up message callback
    ws_client.onMessage([](WebsocketsMessage message) {
        if (message.type() != MessageType::Text) {
            return;
        }

        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, message.data());

        if (error) {
            Serial.printf("[SignalK] JSON parse error: %s\n", error.c_str());
            return;
        }

        if (!doc["updates"].is<JsonArray>()) {
            return;
        }

        JsonArray updates = doc["updates"].as<JsonArray>();

        for (JsonObject update : updates) {
            if (!update["values"].is<JsonArray>()) {
                continue;
            }

            JsonArray values = update["values"].as<JsonArray>();

            for (JsonObject value_obj : values) {
                if (!value_obj["path"].is<const char*>()) {
                    continue;
                }

                const char* path = value_obj["path"];

                if (!value_obj["value"].is<float>()) {
                    Serial.printf("[SignalK] Skipping non-numeric value for %s\n", path);
                    continue;
                }

                float value = value_obj["value"].as<float>();

                if (isnan(value) || isinf(value)) {
                    Serial.printf("[SignalK] Skipping NaN/Inf for %s\n", path);
                    continue;
                }

                // Route to matching path in config
                for (int z = 0; z < g_config.zoneCount; z++) {
                    bool found = false;
                    for (int p = 0; p < g_config.zones[z].pathCount; p++) {
                        if (strcmp(path, g_config.zones[z].paths[p].signalkPath) == 0) {
                            g_config.zones[z].paths[p].data.value = value;
                            g_config.zones[z].paths[p].data.timestamp_ms = millis();
                            g_config.zones[z].paths[p].data.valid = true;
                            Serial.printf("[SignalK] %s = %.2f\n", path, value);
                            found = true;
                            break;
                        }
                    }
                    if (found) break;
                }
            }
        }
    });

    // Set up event callbacks
    ws_client.onEvent([](WebsocketsEvent event, String data) {
        if (event == WebsocketsEvent::ConnectionOpened) {
            Serial.println("[SignalK] WebSocket connected");
            client_connected = true;
            subscription_sent = false;
        } else if (event == WebsocketsEvent::ConnectionClosed) {
            Serial.println("[SignalK] WebSocket disconnected");
            client_connected = false;
            subscription_sent = false;
        } else if (event == WebsocketsEvent::GotPing) {
            Serial.println("[SignalK] Got ping");
        } else if (event == WebsocketsEvent::GotPong) {
            Serial.println("[SignalK] Got pong");
        }
    });

    Serial.println("[SignalK] Client initialized");
}

bool signalk_client_connect() {
    if (!client_initialized) {
        signalk_client_init();
    }

    if (client_connected) {
        return true;
    }

    unsigned long now = millis();
    if (now - last_connect_attempt_ms < RECONNECT_INTERVAL_MS) {
        return false;
    }

    ws_client.close();

    char url[128];
    snprintf(url, sizeof(url), "ws://%s:%d/signalk/v1/stream?subscribe=none",
             g_config.signalkHost, g_config.signalkPort);

    Serial.printf("[SignalK] Connecting to %s...\n", url);

    bool success = ws_client.connect(url);
    last_connect_attempt_ms = now;

    if (success) {
        Serial.println("[SignalK] Connection initiated");
    } else {
        Serial.println("[SignalK] Connection failed");
    }

    return success;
}

void signalk_client_subscribe() {
    if (!client_connected || subscription_sent) {
        return;
    }

    JsonDocument doc;
    doc["context"] = "vessels.self";

    JsonArray subscribe = doc["subscribe"].to<JsonArray>();

    for (int z = 0; z < g_config.zoneCount; z++) {
        for (int p = 0; p < g_config.zones[z].pathCount; p++) {
            JsonObject pathObj = subscribe.add<JsonObject>();
            pathObj["path"] = g_config.zones[z].paths[p].signalkPath;
            pathObj["period"] = 1000;
        }
    }

    String json;
    serializeJson(doc, json);

    Serial.printf("[SignalK] Subscribing: %s\n", json.c_str());
    ws_client.send(json);

    subscription_sent = true;
}

void signalk_client_update() {
    if (!client_initialized) {
        return;
    }

    if (client_connected) {
        ws_client.poll();
        signalk_client_subscribe();
    } else {
        signalk_client_connect();
    }
}

bool signalk_client_is_connected() {
    return client_connected;
}

const char* signalk_client_get_status() {
    if (client_connected) {
        return "Connected";
    } else {
        return "Disconnected";
    }
}
