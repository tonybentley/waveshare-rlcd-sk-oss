/**
 * SignalK Marine Data Display with DSEG7 Seven-Segment Font
 *
 * Dual template system:
 * - Wind zone: 2-line template (speed + direction)
 * - Other zones: 3-line template (title + value + unit)
 *
 * Font usage:
 * - DSEG7 font: Numbers (0-9) and delimiters (. : -)
 * - Ubuntu font: Titles and unit labels
 */

#include <Arduino.h>
#include <esp_log.h>
#include <esp_sleep.h>  // For deep sleep functions
#include <cstring>  // For strcmp, strlen
#include <cstdio>   // For snprintf
#include "display_bsp.h"
#include "font_40px_full.h"              // Ubuntu for titles/units
#include "font_roboto_24px.h"            // Roboto 24px for units
#include "font_roboto_12px.h"            // Roboto 12px for battery percentage
#include "font_7segment_modern_40px.h"   // DSEG7 40px for numeric values
#include "font_7segment_modern_24px.h"   // DSEG7 24px for wind zone
#include "signalk_logo.h"               // SignalK 1-bit logo bitmap
#include "wifi_logo.h"                  // WiFi 1-bit logo bitmap
#include <ArduinoOTA.h>
#include "wifi_manager.h"
#include "signalk_client.h"
#include "config_manager.h"

static const char *TAG = "SIGNALK_7SEG";

// ============================================================================
// Font Spacing Constants
// ============================================================================

#define CHAR_SPACING_40PX 2
#define SPACE_WIDTH_40PX  10
#define CHAR_SPACING_24PX 2
#define SPACE_WIDTH_24PX  4
#define CHAR_SPACING_12PX 1
#define SPACE_WIDTH_12PX  2
#define CHAR_SPACING_7SEG40 2
#define SPACE_WIDTH_7SEG40  10
#define CHAR_SPACING_7SEG24 2
#define SPACE_WIDTH_7SEG24  6

#define LINE_SPACING_PX 3

// Baseline alignment for DSEG7 40px + Roboto 24px UPPERCASE
// DSEG7 baseline: row 38, Roboto uppercase last row: 16
// Offset: 38 - 16 = 22 pixels
#define UNIT_BASELINE_OFFSET 22

// ============================================================================
// Pin Definitions
// ============================================================================

#define PIN_MOSI 12
#define PIN_SCK  11
#define PIN_DC   5
#define PIN_CS   40
#define PIN_RST  41

#define BATTERY_ADC_PIN 4  // ADC1 Channel 3 = GPIO4
#define KEY_BUTTON_PIN  18 // KEY button for testing

// ============================================================================
// Display Dimensions
// ============================================================================

#define DISPLAY_WIDTH  400
#define DISPLAY_HEIGHT 300

// ============================================================================
// Layout Zones (2×2 Grid)
// ============================================================================

struct Zone {
    int x;
    int y;
    int width;
    int height;
};

const Zone ZONE_TOP_LEFT     = {0,   0,   200, 150};
const Zone ZONE_TOP_RIGHT    = {200, 0,   200, 150};
const Zone ZONE_BOTTOM_LEFT  = {0,   150, 200, 150};
const Zone ZONE_BOTTOM_RIGHT = {200, 150, 200, 150};

// ============================================================================
// Forward Declarations
// ============================================================================

void draw_filled_rect(int x, int y, int width, int height, uint8_t color);

// ============================================================================
// Global Variables
// ============================================================================

DisplayPort *display = NULL;
bool display_ready = false;  // Don't show display until after wake from sleep
bool woke_from_sleep = false;  // Track if we woke from deep sleep

// ============================================================================
// Ubuntu Font Rendering (40px) - For Titles
// ============================================================================

void draw_char_40px(int x, int y, char c, int scale) {
    if (c < 33 || c > 126) return;

    int idx = c - 33;
    const uint64_t *font_data = char_bitmaps_40px[idx];
    int width = char_widths_40px[idx];
    int height = FONT_HEIGHT_40PX;

    for (int row = 0; row < height; row++) {
        uint64_t line = font_data[row];

        for (int col = 0; col < width; col++) {
            if (line & (1ULL << col)) {
                int pixel_x = col * scale;
                int pixel_y = row * scale;

                for (int sy = 0; sy < scale; sy++) {
                    for (int sx = 0; sx < scale; sx++) {
                        display->RLCD_SetPixel(x + pixel_x + sx,
                                              y + pixel_y + sy,
                                              ColorBlack);
                    }
                }
            }
        }
    }
}

int draw_text_40px(int x, int y, const char* text, int scale) {
    int cursor_x = x;

    while (*text) {
        char c = *text;

        if (c >= 33 && c <= 126) {
            draw_char_40px(cursor_x, y, c, scale);
            int idx = c - 33;
            int char_width = char_widths_40px[idx];
            cursor_x += (char_width * scale) + (CHAR_SPACING_40PX * scale);
        } else if (c == ' ') {
            cursor_x += SPACE_WIDTH_40PX * scale;
        }

        text++;
    }

    if (cursor_x > x) {
        cursor_x -= (CHAR_SPACING_40PX * scale);
    }

    return cursor_x - x;
}

int calculate_text_width_40px(const char* text, int scale) {
    int width = 0;
    const char* p = text;

    while (*p) {
        char c = *p;
        if (c >= 33 && c <= 126) {
            int idx = c - 33;
            width += (char_widths_40px[idx] * scale) + (CHAR_SPACING_40PX * scale);
        } else if (c == ' ') {
            width += SPACE_WIDTH_40PX * scale;
        }
        p++;
    }

    if (width > 0) {
        width -= (CHAR_SPACING_40PX * scale);
    }

    return width;
}

// ============================================================================
// Ubuntu Font Rendering (24px) - For Units
// ============================================================================

void draw_char_24px(int x, int y, char c, int scale) {
    if (c < 33 || c > 126) return;

    int idx = c - 33;
    const uint32_t *font_data = char_bitmaps_roboto24[idx];
    int width = char_widths_roboto24[idx];
    int height = FONT_HEIGHT_ROBOTO24;

    for (int row = 0; row < height; row++) {
        uint32_t line = font_data[row];

        for (int col = 0; col < width; col++) {
            if (line & (1U << col)) {
                int pixel_x = col * scale;
                int pixel_y = row * scale;

                for (int sy = 0; sy < scale; sy++) {
                    for (int sx = 0; sx < scale; sx++) {
                        display->RLCD_SetPixel(x + pixel_x + sx,
                                              y + pixel_y + sy,
                                              ColorBlack);
                    }
                }
            }
        }
    }
}

int draw_text_24px(int x, int y, const char* text, int scale) {
    int cursor_x = x;

    while (*text) {
        char c = *text;

        if (c >= 33 && c <= 126) {
            draw_char_24px(cursor_x, y, c, scale);
            int idx = c - 33;
            int char_width = char_widths_roboto24[idx];
            cursor_x += (char_width * scale) + (CHAR_SPACING_24PX * scale);
        } else if (c == ' ') {
            cursor_x += SPACE_WIDTH_24PX * scale;
        }

        text++;
    }

    if (cursor_x > x) {
        cursor_x -= (CHAR_SPACING_24PX * scale);
    }

    return cursor_x - x;
}

int calculate_text_width_24px(const char* text, int scale) {
    int width = 0;
    const char* p = text;

    while (*p) {
        char c = *p;
        if (c >= 33 && c <= 126) {
            int idx = c - 33;
            width += (char_widths_roboto24[idx] * scale) + (CHAR_SPACING_24PX * scale);
        } else if (c == ' ') {
            width += SPACE_WIDTH_24PX * scale;
        }
        p++;
    }

    if (width > 0) {
        width -= (CHAR_SPACING_24PX * scale);
    }

    return width;
}

// ============================================================================
// Roboto Font Rendering (12px) - For Battery Percentage
// ============================================================================

void draw_char_12px(int x, int y, char c, int scale) {
    if (c < 33 || c > 126) return;

    int idx = c - 33;
    const uint16_t *font_data = char_bitmaps_roboto12[idx];
    int width = char_widths_roboto12[idx];
    int height = FONT_HEIGHT_ROBOTO12;

    for (int row = 0; row < height; row++) {
        uint16_t line = font_data[row];

        for (int col = 0; col < width; col++) {
            if (line & (1U << col)) {
                int pixel_x = col * scale;
                int pixel_y = row * scale;

                for (int sy = 0; sy < scale; sy++) {
                    for (int sx = 0; sx < scale; sx++) {
                        display->RLCD_SetPixel(x + pixel_x + sx,
                                              y + pixel_y + sy,
                                              ColorBlack);
                    }
                }
            }
        }
    }
}

int draw_text_12px(int x, int y, const char* text, int scale) {
    int cursor_x = x;

    while (*text) {
        char c = *text;

        if (c >= 33 && c <= 126) {
            draw_char_12px(cursor_x, y, c, scale);
            int idx = c - 33;
            int char_width = char_widths_roboto12[idx];
            cursor_x += (char_width * scale) + (CHAR_SPACING_12PX * scale);
        } else if (c == ' ') {
            cursor_x += SPACE_WIDTH_12PX * scale;
        }

        text++;
    }

    if (cursor_x > x) {
        cursor_x -= (CHAR_SPACING_12PX * scale);
    }

    return cursor_x - x;
}

int calculate_text_width_12px(const char* text, int scale) {
    int width = 0;
    const char* p = text;

    while (*p) {
        char c = *p;
        if (c >= 33 && c <= 126) {
            int idx = c - 33;
            width += (char_widths_roboto12[idx] * scale) + (CHAR_SPACING_12PX * scale);
        } else if (c == ' ') {
            width += SPACE_WIDTH_12PX * scale;
        }
        p++;
    }

    if (width > 0) {
        width -= (CHAR_SPACING_12PX * scale);
    }

    return width;
}

// ============================================================================
// DSEG7 Font Rendering (40px) - For Numeric Values with Delimiter Offsets
// ============================================================================

void draw_char_7seg40(int x, int y, char c, int scale, int y_offset = 0) {
    if (c < 33 || c > 126) return;

    int idx = c - 33;
    const uint64_t *font_data = char_bitmaps_7seg_modern[idx];
    int width = char_widths_7seg_modern[idx];
    int height = FONT_HEIGHT_7SEG_MODERN;

    for (int row = 0; row < height; row++) {
        uint64_t line = font_data[row];

        for (int col = 0; col < width; col++) {
            if (line & (1ULL << col)) {
                int pixel_x = col * scale;
                int pixel_y = row * scale;

                for (int sy = 0; sy < scale; sy++) {
                    for (int sx = 0; sx < scale; sx++) {
                        display->RLCD_SetPixel(x + pixel_x + sx,
                                              y + y_offset + pixel_y + sy,
                                              ColorBlack);
                    }
                }
            }
        }
    }
}

int draw_text_7seg40_with_delimiters(int x, int y, const char* text, int scale) {
    int cursor_x = x;

    while (*text) {
        char c = *text;
        int y_offset = 0;

        // Apply delimiter offsets (validated)
        if (c == ':') {
            y_offset = COLON_BASE_OFFSET_40PX * scale;
        } else if (c == '.') {
            // Custom period rendering: 4×4px square with 2px padding on each side
            // Position at baseline (bottom of digits)
            int period_size = 4 * scale;  // Increased from 2 to 4
            int padding = 2 * scale;
            int period_y = y + (FONT_HEIGHT_7SEG_MODERN * scale) - (period_size + (2 * scale));

            // Add left padding
            cursor_x += padding;
            draw_filled_rect(cursor_x, period_y, period_size, period_size, ColorBlack);
            cursor_x += period_size + padding + (CHAR_SPACING_7SEG40 * scale);
            text++;
            continue;  // Skip font rendering for period
        } else if (c == '-') {
            y_offset = MINUS_BASE_OFFSET_40PX * scale;
        }

        if (c >= 33 && c <= 126) {
            draw_char_7seg40(cursor_x, y, c, scale, y_offset);
            int idx = c - 33;
            int char_width = char_widths_7seg_modern[idx];
            int extra_padding = 4 * scale;  // 4px padding on right side of each character
            cursor_x += (char_width * scale) + (CHAR_SPACING_7SEG40 * scale) + extra_padding;
        } else if (c == ' ') {
            cursor_x += SPACE_WIDTH_7SEG40 * scale;
        }

        text++;
    }

    if (cursor_x > x) {
        cursor_x -= (CHAR_SPACING_7SEG40 * scale);
    }

    return cursor_x - x;
}

int calculate_text_width_7seg40(const char* text, int scale) {
    int width = 0;
    const char* p = text;

    while (*p) {
        char c = *p;
        if (c == '.') {
            // Custom period: 4px size + 2px padding on each side
            int period_size = 4 * scale;
            int padding = 2 * scale;
            width += padding + period_size + padding + (CHAR_SPACING_7SEG40 * scale);
        } else if (c >= 33 && c <= 126) {
            int idx = c - 33;
            int extra_padding = 4 * scale;  // 4px padding on right side
            width += (char_widths_7seg_modern[idx] * scale) + (CHAR_SPACING_7SEG40 * scale) + extra_padding;
        } else if (c == ' ') {
            width += SPACE_WIDTH_7SEG40 * scale;
        }
        p++;
    }

    if (width > 0) {
        width -= (CHAR_SPACING_7SEG40 * scale) + (4 * scale);  // Remove last spacing and padding
    }

    return width;
}

// ============================================================================
// DSEG7 Font Rendering (24px) - For Wind Zone
// ============================================================================

void draw_char_7seg24(int x, int y, char c, int scale, int y_offset = 0) {
    if (c < 33 || c > 126) return;

    int idx = c - 33;
    const uint32_t *font_data = char_bitmaps_7seg_modern24[idx];
    int width = char_widths_7seg_modern24[idx];
    int height = FONT_HEIGHT_7SEG_MODERN24;

    for (int row = 0; row < height; row++) {
        uint32_t line = font_data[row];

        for (int col = 0; col < width; col++) {
            if (line & (1U << col)) {
                int pixel_x = col * scale;
                int pixel_y = row * scale;

                for (int sy = 0; sy < scale; sy++) {
                    for (int sx = 0; sx < scale; sx++) {
                        display->RLCD_SetPixel(x + pixel_x + sx,
                                              y + y_offset + pixel_y + sy,
                                              ColorBlack);
                    }
                }
            }
        }
    }
}

int draw_text_7seg24_with_delimiters(int x, int y, const char* text, int scale) {
    int cursor_x = x;

    while (*text) {
        char c = *text;
        int y_offset = 0;

        // Apply delimiter offsets (scaled from 40px)
        if (c == ':') {
            y_offset = COLON_BASE_OFFSET_24PX * scale;
        } else if (c == '.') {
            // Custom period rendering: 2×2px square (font period is too small)
            // Position at baseline (bottom of digits)
            int period_size = 2 * scale;
            int period_y = y + (FONT_HEIGHT_7SEG_MODERN24 * scale) - (period_size + (2 * scale));
            draw_filled_rect(cursor_x, period_y, period_size, period_size, ColorBlack);
            cursor_x += period_size + (CHAR_SPACING_7SEG24 * scale);
            text++;
            continue;  // Skip font rendering for period
        } else if (c == '-') {
            y_offset = MINUS_BASE_OFFSET_24PX * scale;
        }

        if (c >= 33 && c <= 126) {
            draw_char_7seg24(cursor_x, y, c, scale, y_offset);
            int idx = c - 33;
            int char_width = char_widths_7seg_modern24[idx];
            cursor_x += (char_width * scale) + (CHAR_SPACING_7SEG24 * scale);
        } else if (c == ' ') {
            cursor_x += SPACE_WIDTH_7SEG24 * scale;
        }

        text++;
    }

    if (cursor_x > x) {
        cursor_x -= (CHAR_SPACING_7SEG24 * scale);
    }

    return cursor_x - x;
}

int calculate_text_width_7seg24(const char* text, int scale) {
    int width = 0;
    const char* p = text;

    while (*p) {
        char c = *p;
        if (c >= 33 && c <= 126) {
            int idx = c - 33;
            width += (char_widths_7seg_modern24[idx] * scale) + (CHAR_SPACING_7SEG24 * scale);
        } else if (c == ' ') {
            width += SPACE_WIDTH_7SEG24 * scale;
        }
        p++;
    }

    if (width > 0) {
        width -= (CHAR_SPACING_7SEG24 * scale);
    }

    return width;
}

// ============================================================================
// Helper Functions
// ============================================================================

// Thick line using Bresenham, each pixel drawn as a (thickness x thickness) square
void draw_thick_line(int x0, int y0, int x1, int y1, int thickness) {
    int dx = abs(x1 - x0), dy = abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    int half = thickness / 2;
    while (true) {
        draw_filled_rect(x0 - half, y0 - half, thickness, thickness, ColorBlack);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 <  dx) { err += dx; y0 += sy; }
    }
}

// ✓  30×30px, 3px stroke
#define CHECKMARK_W 30
#define CHECKMARK_H 30
void draw_checkmark(int x, int y) {
    draw_thick_line(x,      y + 18, x + 9,  y + 27, 3);  // short left arm
    draw_thick_line(x + 9,  y + 27, x + 29, y + 2,  3);  // long right arm
}

// ✗  30×30px, 3px stroke
#define XMARK_W 30
#define XMARK_H 30
void draw_xmark(int x, int y) {
    draw_thick_line(x + 2,  y + 2,  x + 27, y + 27, 3);
    draw_thick_line(x + 27, y + 2,  x + 2,  y + 27, 3);
}

// Draws — ✓ or — ✗ depending on connected flag.
// Returns the total pixel width consumed.
#define STATUS_DASH_W    14
#define STATUS_DASH_H     3
#define STATUS_MARK_GAP   6   // gap between dash and mark
#define STATUS_LOGO_GAP   8   // gap between logo and dash

int draw_status_mark(int x, int y, int logo_h, bool connected) {
    // Vertically center dash and mark within logo_h
    int dash_y  = y + (logo_h - STATUS_DASH_H) / 2;
    int mark_h  = connected ? CHECKMARK_H : XMARK_H;
    int mark_y  = y + (logo_h - mark_h) / 2;

    // Dash
    draw_filled_rect(x, dash_y, STATUS_DASH_W, STATUS_DASH_H, ColorBlack);

    // Check or X
    int mark_x = x + STATUS_DASH_W + STATUS_MARK_GAP;
    if (connected) {
        draw_checkmark(mark_x, mark_y);
    } else {
        draw_xmark(mark_x, mark_y);
    }

    int mark_w = connected ? CHECKMARK_W : XMARK_W;
    return STATUS_DASH_W + STATUS_MARK_GAP + mark_w;
}

/**
 * Draw zone border
 */
void draw_zone_border(const Zone& zone, int thickness) {
    // Top
    for (int t = 0; t < thickness; t++) {
        for (int x = zone.x; x < zone.x + zone.width; x++) {
            display->RLCD_SetPixel(x, zone.y + t, ColorBlack);
        }
    }
    // Bottom
    for (int t = 0; t < thickness; t++) {
        for (int x = zone.x; x < zone.x + zone.width; x++) {
            display->RLCD_SetPixel(x, zone.y + zone.height - 1 - t, ColorBlack);
        }
    }
    // Left
    for (int t = 0; t < thickness; t++) {
        for (int y = zone.y; y < zone.y + zone.height; y++) {
            display->RLCD_SetPixel(zone.x + t, y, ColorBlack);
        }
    }
    // Right
    for (int t = 0; t < thickness; t++) {
        for (int y = zone.y; y < zone.y + zone.height; y++) {
            display->RLCD_SetPixel(zone.x + zone.width - 1 - t, y, ColorBlack);
        }
    }
}

/**
 * Clear zone to white
 */
void clear_zone(const Zone& zone) {
    for (int y = zone.y; y < zone.y + zone.height; y++) {
        for (int x = zone.x; x < zone.x + zone.width; x++) {
            display->RLCD_SetPixel(x, y, ColorWhite);
        }
    }
}

/**
 * Map ZonePosition enum to display Zone rect
 */
const Zone& get_zone_rect(ZonePosition pos) {
    switch (pos) {
        case POS_TOP_RIGHT:    return ZONE_TOP_RIGHT;
        case POS_BOTTOM_LEFT:  return ZONE_BOTTOM_LEFT;
        case POS_BOTTOM_RIGHT: return ZONE_BOTTOM_RIGHT;
        case POS_TOP_LEFT:
        default:               return ZONE_TOP_LEFT;
    }
}

// ============================================================================
// Battery Monitoring
// ============================================================================

float get_battery_voltage() {
    int adc_raw = analogRead(BATTERY_ADC_PIN);
    float adc_voltage = (adc_raw / 4095.0) * 3.3;
    return adc_voltage * 3.0;  // Account for voltage divider
}

uint8_t get_battery_percentage(float voltage) {
    const float BATTERY_FULL = 4.2;
    const float BATTERY_EMPTY = 3.0;

    if (voltage < BATTERY_EMPTY) return 0;
    if (voltage > BATTERY_FULL) return 100;

    return (uint8_t)(((voltage - BATTERY_EMPTY) / (BATTERY_FULL - BATTERY_EMPTY)) * 100);
}

void draw_filled_rect(int x, int y, int width, int height, uint8_t color) {
    for (int dy = 0; dy < height; dy++) {
        for (int dx = 0; dx < width; dx++) {
            display->RLCD_SetPixel(x + dx, y + dy, color);
        }
    }
}

void draw_rect_outline(int x, int y, int width, int height, int thickness, uint8_t color) {
    for (int t = 0; t < thickness; t++) {
        for (int dx = 0; dx < width; dx++) {
            display->RLCD_SetPixel(x + dx, y + t, color);
            display->RLCD_SetPixel(x + dx, y + height - 1 - t, color);
        }
    }
    for (int t = 0; t < thickness; t++) {
        for (int dy = 0; dy < height; dy++) {
            display->RLCD_SetPixel(x + t, y + dy, color);
            display->RLCD_SetPixel(x + width - 1 - t, y + dy, color);
        }
    }
}

void draw_battery_icon(int x, int y, uint8_t percentage) {
    const int BATTERY_WIDTH = 30;
    const int BATTERY_HEIGHT = 15;
    const int TIP_WIDTH = 2;
    const int TIP_HEIGHT = 6;
    const int BORDER_THICKNESS = 2;
    const int INNER_PADDING = 2;

    // Draw battery body outline
    draw_rect_outline(x, y, BATTERY_WIDTH, BATTERY_HEIGHT, BORDER_THICKNESS, ColorBlack);

    // Draw battery tip (right side)
    int tip_x = x + BATTERY_WIDTH;
    int tip_y = y + (BATTERY_HEIGHT - TIP_HEIGHT) / 2;
    draw_filled_rect(tip_x, tip_y, TIP_WIDTH, TIP_HEIGHT, ColorBlack);

    // Calculate fill level (4 segments)
    int inner_x = x + BORDER_THICKNESS + INNER_PADDING;
    int inner_y = y + BORDER_THICKNESS + INNER_PADDING;
    int inner_width = BATTERY_WIDTH - (2 * BORDER_THICKNESS) - (2 * INNER_PADDING);
    int inner_height = BATTERY_HEIGHT - (2 * BORDER_THICKNESS) - (2 * INNER_PADDING);

    // Determine how many segments to fill (0-4)
    int segments_filled = 0;
    if (percentage > 75) {
        segments_filled = 4;
    } else if (percentage > 50) {
        segments_filled = 3;
    } else if (percentage > 25) {
        segments_filled = 2;
    } else if (percentage > 5) {
        segments_filled = 1;
    }

    // Draw filled segments
    int segment_width = inner_width / 4;
    for (int i = 0; i < segments_filled; i++) {
        int seg_x = inner_x + (i * segment_width);
        draw_filled_rect(seg_x, inner_y, segment_width - 1, inner_height, ColorBlack);
    }
}

// ============================================================================
// 3-Line Wind Template (Wind Zone: Title + Speed + Direction)
// ============================================================================

void draw_wind_template(const Zone& zone,
                        const char* title,
                        const char* speed_value,
                        const char* speed_unit,
                        const char* direction_value,
                        const char* direction_unit) {
    const int v_margin = 4;
    const int spacing = LINE_SPACING_PX;
    const int unit_gap = 4;

    // 3 lines: Title, Speed+unit, Direction+unit
    int title_scale = 1;      // 40px @ 1x
    int value_scale = 1;      // 7seg40 @ 1x
    int unit_scale = 1;       // 24px @ 1x

    int title_height = FONT_HEIGHT_40PX * title_scale;           // 40px
    int value_height = FONT_HEIGHT_7SEG_MODERN * value_scale;    // 40px

    // Calculate total height
    int total_height = title_height + spacing + value_height + spacing + value_height;

    // Vertical centering
    int start_y = zone.y + v_margin + (zone.height - 2*v_margin - total_height) / 2;

    // Line 1: Title
    int title_width = calculate_text_width_40px(title, title_scale);
    int title_x = zone.x + (zone.width - title_width) / 2;
    int title_y = start_y;
    draw_text_40px(title_x, title_y, title, title_scale);

    // Line 2: Speed value + unit (fixed unit position)
    const int value_region_width = 80;  // ~4 chars DSEG7 at scale 1

    int speed_value_width = calculate_text_width_7seg40(speed_value, value_scale);
    int speed_unit_width = calculate_text_width_24px(speed_unit, unit_scale);

    // Center the value+unit block
    int speed_total_width = value_region_width + unit_gap + speed_unit_width;
    int speed_region_x = zone.x + (zone.width - speed_total_width) / 2;
    int speed_line_y = start_y + title_height + spacing;

    // Right-align value within region (grows left)
    int speed_value_x = speed_region_x + value_region_width - speed_value_width;
    draw_text_7seg40_with_delimiters(speed_value_x, speed_line_y, speed_value, value_scale);

    // Unit at fixed position
    int speed_unit_x = speed_region_x + value_region_width + unit_gap;
    int speed_unit_y = speed_line_y + UNIT_BASELINE_OFFSET;
    draw_text_24px(speed_unit_x, speed_unit_y, speed_unit, unit_scale);

    // Line 3: Direction value + unit (fixed unit position)
    int dir_value_width = calculate_text_width_7seg40(direction_value, value_scale);
    int dir_unit_width = calculate_text_width_24px(direction_unit, unit_scale);

    // Center the value+unit block
    int dir_total_width = value_region_width + unit_gap + dir_unit_width;
    int dir_region_x = zone.x + (zone.width - dir_total_width) / 2;
    int dir_line_y = start_y + title_height + spacing + value_height + spacing;

    // Right-align value within region (grows left)
    int dir_value_x = dir_region_x + value_region_width - dir_value_width;
    draw_text_7seg40_with_delimiters(dir_value_x, dir_line_y, direction_value, value_scale);

    // Unit at fixed position
    int dir_unit_x = dir_region_x + value_region_width + unit_gap;
    int dir_unit_y = dir_line_y + UNIT_BASELINE_OFFSET;
    draw_text_24px(dir_unit_x, dir_unit_y, direction_unit, unit_scale);
}

// ============================================================================
// 2-Line Marine Cell Template with Inline Units (Other Zones)
// ============================================================================

void draw_marine_cell_template(const Zone& zone,
                                const char* title,
                                const char* value_numeric,
                                const char* unit) {
    const int v_margin = 4;
    const int spacing = LINE_SPACING_PX;
    const int unit_gap = 4;  // Gap between value and unit

    // Scales for values
    int title_scale = 1;   // 40px @ 1x = 40px
    int value_scale = 1;   // 7seg40 @ 1x = 40px
    int unit_scale = 1;    // 24px @ 1x = 24px

    int title_height = FONT_HEIGHT_40PX * title_scale;  // 40px
    int value_height = FONT_HEIGHT_7SEG_MODERN * value_scale;  // 40px

    // Define fixed value region width
    const int value_region_width = 80;  // ~4 chars DSEG7 at scale 1

    // Calculate widths
    int value_width = calculate_text_width_7seg40(value_numeric, value_scale);
    int unit_width = calculate_text_width_24px(unit, unit_scale);

    // 2-line layout: title on line 1, value+unit on line 2
    int total_height = title_height + spacing + value_height;

    // Vertical centering
    int start_y = zone.y + v_margin + (zone.height - 2*v_margin - total_height) / 2;

    // Line 1: Title (Roboto 40px @ 1x, centered)
    int title_width = calculate_text_width_40px(title, title_scale);
    int title_x = zone.x + (zone.width - title_width) / 2;
    int title_y = start_y;
    draw_text_40px(title_x, title_y, title, title_scale);

    // Line 2: Value + Unit with fixed unit position
    int value_unit_total_width = value_region_width + unit_gap + unit_width;
    int region_x = zone.x + (zone.width - value_unit_total_width) / 2;
    int line2_y = start_y + title_height + spacing;

    // Right-align value within region (grows left when changing)
    int value_x = region_x + value_region_width - value_width;
    draw_text_7seg40_with_delimiters(value_x, line2_y, value_numeric, value_scale);

    // Unit at fixed position
    int unit_x = region_x + value_region_width + unit_gap;
    int unit_y = line2_y + UNIT_BASELINE_OFFSET;
    draw_text_24px(unit_x, unit_y, unit, unit_scale);
}

// ============================================================================
// Marine Data Display
// ============================================================================

void display_marine_data_7seg() {
    for (int z = 0; z < g_config.zoneCount; z++) {
        ZoneConfig& zc = g_config.zones[z];
        const Zone& rect = get_zone_rect(zc.position);
        draw_zone_border(rect, 1);

        if (zc.templateType == TEMPLATE_DUAL_VALUE && zc.pathCount >= 2) {
            char val0[32], val1[32];
            format_value(zc.paths[0].data, zc.paths[0].conversion, val0, sizeof(val0));
            format_value(zc.paths[1].data, zc.paths[1].conversion, val1, sizeof(val1));
            draw_wind_template(rect, zc.title, val0, zc.paths[0].unit, val1, zc.paths[1].unit);
        } else {
            char val[32];
            format_value(zc.paths[0].data, zc.paths[0].conversion, val, sizeof(val));
            draw_marine_cell_template(rect, zc.title, val, zc.paths[0].unit);
        }
    }
}

// ============================================================================
// Connection Status Display
// ============================================================================

void draw_logo_bitmap(int x, int y, const uint8_t* bitmap, int width, int height, int bytes_per_row) {
    for (int row = 0; row < height; row++) {
        for (int bi = 0; bi < bytes_per_row; bi++) {
            uint8_t byte_val = bitmap[row * bytes_per_row + bi];
            for (int bit = 0; bit < 8; bit++) {
                int col = bi * 8 + bit;
                if (col < width && (byte_val & (1 << (7 - bit)))) {
                    display->RLCD_SetPixel(x + col, y + row, ColorBlack);
                }
            }
        }
    }
}

void display_connection_status() {
    const int logo_h   = SIGNALK_LOGO_HEIGHT;  // both logos 40px tall
    const int line_gap = 20;

    bool sk_ok   = (strcmp(signalk_client_get_status(), "Connected") == 0);
    bool wifi_ok = (strcmp(wifi_manager_get_status(),   "Connected") == 0);

    int mark_w = STATUS_DASH_W + STATUS_MARK_GAP + CHECKMARK_W;  // same width for ✓ and ✗

    int sk_line_w   = SIGNALK_LOGO_WIDTH + STATUS_LOGO_GAP + mark_w;
    int wifi_line_w = WIFI_LOGO_WIDTH    + STATUS_LOGO_GAP + mark_w;

    char server[64];
    snprintf(server, sizeof(server), "%s:%d", g_config.signalkHost, g_config.signalkPort);
    int server_w = calculate_text_width_40px(server, 1);

    // Vertically center all three lines
    int total_h = logo_h + line_gap + logo_h + line_gap + FONT_HEIGHT_40PX;
    int y0 = (DISPLAY_HEIGHT - total_h) / 2;

    // Line 1: SK logo — ✓/✗
    int sk_x = (DISPLAY_WIDTH - sk_line_w) / 2;
    draw_logo_bitmap(sk_x, y0,
                     &signalk_logo_bitmap[0][0],
                     SIGNALK_LOGO_WIDTH, SIGNALK_LOGO_HEIGHT, SIGNALK_LOGO_BYTES_PER_ROW);
    draw_status_mark(sk_x + SIGNALK_LOGO_WIDTH + STATUS_LOGO_GAP, y0, logo_h, sk_ok);

    // Line 2: WiFi logo — ✓/✗
    int y1 = y0 + logo_h + line_gap;
    int wifi_x = (DISPLAY_WIDTH - wifi_line_w) / 2;
    draw_logo_bitmap(wifi_x, y1,
                     &wifi_logo_bitmap[0][0],
                     WIFI_LOGO_WIDTH, WIFI_LOGO_HEIGHT, WIFI_LOGO_BYTES_PER_ROW);
    draw_status_mark(wifi_x + WIFI_LOGO_WIDTH + STATUS_LOGO_GAP, y1, logo_h, wifi_ok);

    // Line 3: server IP:port
    int y2 = y1 + logo_h + line_gap;
    draw_text_40px((DISPLAY_WIDTH - server_w) / 2, y2, server, 1);
}

// ============================================================================
// Display Update
// ============================================================================

void update_display() {
    display->RLCD_ColorClear(ColorWhite);

    // Track connection state to add 2-second hold before switching to grid
    static bool last_connected = false;
    static unsigned long connected_since = 0;
    bool is_connected = signalk_client_is_connected();

    if (is_connected && !last_connected) {
        connected_since = millis();
    }
    last_connected = is_connected;

    // Show grid only after connected for 2+ seconds
    bool show_grid = is_connected && (millis() - connected_since >= 2000);

    if (show_grid) {
        display_marine_data_7seg();
    } else {
        display_connection_status();
    }

    // Draw battery percentage in upper right corner (overlays on top)
    float battery_voltage = get_battery_voltage();
    uint8_t battery_percentage = get_battery_percentage(battery_voltage);

    // Format percentage text
    char battery_text[8];
    snprintf(battery_text, sizeof(battery_text), "%d%%", battery_percentage);

    // Position 5px from top, 5px from right edge (using 12px Roboto font)
    int text_width = calculate_text_width_12px(battery_text, 1);
    int text_x = DISPLAY_WIDTH - text_width - 5;
    int text_y = 5;
    draw_text_12px(text_x, text_y, battery_text, 1);

    display->RLCD_Display();
}

// ============================================================================
// Setup
// ============================================================================

void setup() {
    Serial.begin(115200);
    delay(1000);

    // Check wake reason
    esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
    switch(wakeup_reason) {
        case ESP_SLEEP_WAKEUP_EXT0:
            ESP_LOGI(TAG, "=== WOKE FROM DEEP SLEEP (KEY BUTTON) ===");
            Serial.println("=== WOKE FROM DEEP SLEEP (KEY BUTTON) ===");
            woke_from_sleep = true;
            display_ready = false;  // Keep display off until WiFi connects
            break;
        case ESP_SLEEP_WAKEUP_UNDEFINED:
            ESP_LOGI(TAG, "Power-on reset or manual reset");
            display_ready = true;  // Show display immediately on normal boot
            break;
        default:
            ESP_LOGI(TAG, "Wakeup reason: %d", wakeup_reason);
            display_ready = true;  // Show display immediately
            break;
    }

    // Load config from LittleFS
    if (!config_load()) {
        ESP_LOGE(TAG, "Config load failed — halting");
        // Show error on display after it initializes below
    }

    ESP_LOGI(TAG, "SignalK Marine Display with DSEG7 Font");
    ESP_LOGI(TAG, "Display: %dx%d", DISPLAY_WIDTH, DISPLAY_HEIGHT);

    // Initialize display
    display = new DisplayPort(PIN_MOSI, PIN_SCK, PIN_DC, PIN_CS, PIN_RST,
                              DISPLAY_WIDTH, DISPLAY_HEIGHT);
    display->RLCD_Init();

    ESP_LOGI(TAG, "Display initialized");

    // Initialize ADC for battery monitoring
    analogReadResolution(12);  // 12-bit resolution (0-4095)
    analogSetAttenuation(ADC_11db);  // 0-3.3V range
    ESP_LOGI(TAG, "Battery monitoring initialized (GPIO%d)", BATTERY_ADC_PIN);

    // Initialize KEY button
    pinMode(KEY_BUTTON_PIN, INPUT_PULLUP);
    ESP_LOGI(TAG, "KEY button initialized (GPIO%d)", KEY_BUTTON_PIN);

    // Initialize modules
    wifi_manager_init();
    signalk_client_init();

    ESP_LOGI(TAG, "Modules initialized");

    // Connect to WiFi
    wifi_manager_connect();

    // Configure OTA updates
    ArduinoOTA.setHostname(g_config.otaHostname);
    ArduinoOTA.onStart([]() {
        ESP_LOGI(TAG, "[OTA] Update starting...");
    });
    ArduinoOTA.onError([](ota_error_t error) {
        ESP_LOGE(TAG, "[OTA] Error[%u]: %s", error,
                 error == OTA_AUTH_ERROR ? "Auth Failed" :
                 error == OTA_BEGIN_ERROR ? "Begin Failed" :
                 error == OTA_CONNECT_ERROR ? "Connect Failed" :
                 error == OTA_RECEIVE_ERROR ? "Receive Failed" :
                 error == OTA_END_ERROR ? "End Failed" : "Unknown");
    });
    ArduinoOTA.begin();
    ESP_LOGI(TAG, "[OTA] Ready - hostname: %s", g_config.otaHostname);

    // Display behavior:
    // - Normal boot: Show WiFi status immediately
    // - Wake from sleep: Keep display off until WiFi reconnects
}

// ============================================================================
// Main Loop
// ============================================================================

void loop() {
    // Update network layers
    wifi_manager_update();

    if (wifi_manager_is_connected()) {
        ArduinoOTA.handle();
        signalk_client_update();

        // Enable display once WiFi is connected (if we woke from sleep)
        if (!display_ready && woke_from_sleep) {
            display_ready = true;
            ESP_LOGI(TAG, "WiFi connected after wake - enabling display");
        }
    }

    // Update display at fixed interval
    // Show status during normal boot, but suppress until WiFi connects if waking from sleep
    static unsigned long last_update = 0;
    if (display_ready && (millis() - last_update >= (unsigned long)g_config.displayUpdateIntervalMs)) {
        last_update = millis();
        update_display();
    }

    // Check KEY button for deep sleep test
    static bool last_button_state = HIGH;
    bool current_button_state = digitalRead(KEY_BUTTON_PIN);

    if (current_button_state == LOW && last_button_state == HIGH) {
        // Button pressed - enter deep sleep after debounce
        delay(50);  // Debounce
        if (digitalRead(KEY_BUTTON_PIN) == LOW) {
            ESP_LOGI(TAG, "*** ENTERING DEEP SLEEP - Press KEY to wake ***");
            Serial.println("*** ENTERING DEEP SLEEP - Press KEY to wake ***");

            // Show "SLEEPING..." message on display
            display->RLCD_ColorClear(ColorWhite);

            // Draw sleep messages using Ubuntu 40px, properly centered
            const char* msg1 = "SLEEPING...";
            const char* msg2 = "Press KEY to wake";
            const int line_gap = 20;
            const int total_height = FONT_HEIGHT_40PX * 2 + line_gap;
            int y1 = (DISPLAY_HEIGHT - total_height) / 2;
            int y2 = y1 + FONT_HEIGHT_40PX + line_gap;

            int msg1_width = calculate_text_width_40px(msg1, 1);
            int msg2_width = calculate_text_width_40px(msg2, 1);
            int x1 = (DISPLAY_WIDTH - msg1_width) / 2;
            int x2 = (DISPLAY_WIDTH - msg2_width) / 2;

            draw_text_40px(x1, y1, msg1, 1);
            draw_text_40px(x2, y2, msg2, 1);
            display->RLCD_Display();

            delay(2000);  // Show message for 2 seconds

            // Clear display completely (turn off)
            display->RLCD_ColorClear(ColorWhite);
            display->RLCD_Display();

            // Configure wake source: KEY button on GPIO18, wake when LOW (pressed)
            esp_sleep_enable_ext0_wakeup(GPIO_NUM_18, 0);

            // Enter deep sleep NOW
            esp_deep_sleep_start();
            // Never reaches here - device restarts on wake
        }
    }

    last_button_state = current_button_state;

    delay(50);
}
