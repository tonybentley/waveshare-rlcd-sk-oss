#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>

// WiFi manager initialization
void wifi_manager_init();

// Non-blocking WiFi connection
bool wifi_manager_connect();

// Check if WiFi is connected
bool wifi_manager_is_connected();

// Handle reconnection in main loop
void wifi_manager_update();

// Get connection status as string
const char* wifi_manager_get_status();

#endif // WIFI_MANAGER_H
