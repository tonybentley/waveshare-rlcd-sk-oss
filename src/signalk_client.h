#ifndef SIGNALK_CLIENT_H
#define SIGNALK_CLIENT_H

#include <Arduino.h>

// SignalK client initialization
void signalk_client_init();

// Connect to SignalK server
bool signalk_client_connect();

// Subscribe to data paths
void signalk_client_subscribe();

// Update in main loop (poll messages, handle reconnect)
void signalk_client_update();

// Check connection status
bool signalk_client_is_connected();

// Get connection status as string
const char* signalk_client_get_status();

#endif // SIGNALK_CLIENT_H
