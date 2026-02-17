#ifndef MARINE_DATA_H
#define MARINE_DATA_H

#include <Arduino.h>

// Individual data point with timestamp and validity
struct DataPoint {
    float value;
    unsigned long timestamp_ms;
    bool valid;
};

// Unit conversion type
enum Conversion {
    CONV_NONE,
    CONV_MS_TO_KNOTS,
    CONV_RAD_TO_DEG
};

// Unit conversion functions
float ms_to_knots(float ms);
float radians_to_degrees(float rad);

// Apply conversion by enum
float apply_conversion(float raw, Conversion conv);

// Format a value into a display string
// If data is invalid, writes "--". Otherwise applies conversion and formats.
void format_value(const DataPoint& dp, Conversion conv, char* out, size_t len);

// Data staleness check with configurable threshold
bool is_data_stale(const DataPoint& dp, int thresholdMs);

#endif // MARINE_DATA_H
