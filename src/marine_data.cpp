#include "marine_data.h"
#include <math.h>
#include <cstdio>

float ms_to_knots(float ms) {
    return ms * 1.94384f;
}

float radians_to_degrees(float rad) {
    float deg = rad * 57.2958f;
    while (deg < 0) deg += 360.0f;
    while (deg >= 360.0f) deg -= 360.0f;
    return deg;
}

float apply_conversion(float raw, Conversion conv) {
    switch (conv) {
        case CONV_MS_TO_KNOTS:  return ms_to_knots(raw);
        case CONV_RAD_TO_DEG:   return radians_to_degrees(raw);
        case CONV_NONE:
        default:                return raw;
    }
}

void format_value(const DataPoint& dp, Conversion conv, char* out, size_t len) {
    if (!dp.valid) {
        snprintf(out, len, "--");
        return;
    }
    float converted = apply_conversion(dp.value, conv);
    switch (conv) {
        case CONV_RAD_TO_DEG:
            snprintf(out, len, "%.0f", converted);
            break;
        case CONV_MS_TO_KNOTS:
        case CONV_NONE:
        default:
            snprintf(out, len, "%.1f", converted);
            break;
    }
}

bool is_data_stale(const DataPoint& dp, int thresholdMs) {
    if (!dp.valid) return true;
    unsigned long age_ms = millis() - dp.timestamp_ms;
    return age_ms > (unsigned long)thresholdMs;
}
