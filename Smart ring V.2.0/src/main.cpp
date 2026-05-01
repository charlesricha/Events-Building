#include <Arduino.h>
#include <esp_display_panel.hpp>
#include <lvgl.h>
#include "lvgl_v8_port.h"
#include <BleKeyboard.h>

using namespace esp_panel::drivers;
using namespace esp_panel::board;

// BLE Keyboard instance
BleKeyboard bleKeyboard("SmartRing SM-02", "Gemini", 100);

// UI Elements
static lv_obj_t *scroll_cont;
static lv_obj_t *status_label;
static const int CIRCLE_COUNT = 8;
static lv_obj_t *circles[CIRCLE_COUNT];

// Navigation State
static float scroll_offset = 0.0f;
static int last_index = 0;

/**
 * Updates the size and position of circles based on scroll_offset
 * Now includes "snapping" feedback
 */
void update_ui(float offset) {
    int center_y = lv_obj_get_height(scroll_cont) / 2;
    int spacing = 70;
    
    // Calculate current "selected" index
    int current_index = (int)roundf(-offset / spacing) % CIRCLE_COUNT;
    if (current_index < 0) current_index += CIRCLE_COUNT;

    // Trigger Haptic/HID Feedback on index change
    if (current_index != last_index) {
        if (bleKeyboard.isConnected()) {
            if (current_index > last_index || (last_index == CIRCLE_COUNT-1 && current_index == 0)) {
                bleKeyboard.write(KEY_TAB); // Move Focus Forward
            } else {
                // Shift + Tab for backward navigation
                bleKeyboard.press(KEY_LEFT_SHIFT);
                bleKeyboard.write(KEY_TAB);
                bleKeyboard.release(KEY_LEFT_SHIFT);
            }
        }
        last_index = current_index;
    }

    for (int i = 0; i < CIRCLE_COUNT; i++) {
        float y_pos = center_y + (i * spacing) + offset;
        
        // Wrap around logic
        while (y_pos < -spacing) y_pos += CIRCLE_COUNT * spacing;
        while (y_pos > (CIRCLE_COUNT * spacing)) y_pos -= CIRCLE_COUNT * spacing;

        float dist_from_center = fabsf(y_pos - center_y);
        float radius = 30.0f - (dist_from_center * 0.2f);
        if (radius < 5.0f) radius = 5.0f;

        lv_obj_set_size(circles[i], radius * 2, radius * 2);
        lv_obj_set_style_radius(circles[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_pos(circles[i], (lv_obj_get_width(scroll_cont) / 2) - radius, y_pos - radius);
        
        // Highlight active circle
        if (i == current_index) {
            lv_obj_set_style_bg_color(circles[i], lv_color_hex(0xFFCC00), 0); // Gold
            lv_obj_set_style_opa(circles[i], 255, 0);
        } else {
            lv_obj_set_style_bg_color(circles[i], lv_color_hex(0x00AEEF), 0); // Cyan
            uint8_t opa = 255 - (uint8_t)fminf(200.0f, dist_from_center * 1.5f);
            lv_obj_set_style_opa(circles[i], opa, 0);
        }
    }
}

// Gesture: Clicking and Home
static void gesture_event_cb(lv_event_t * e) {
    lv_event_code_t code = lv_event_get_code(e);
    
    if (code == LV_EVENT_SHORT_CLICKED) {
        if (bleKeyboard.isConnected()) {
            bleKeyboard.write(KEY_RETURN); // "Click" the selected item
        }
        // Visual feedback
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x333333), 0);
    } else if (code == LV_EVENT_LONG_PRESSED) {
        if (bleKeyboard.isConnected()) {
            // Android "Home" command is often Consumer Key Home or specific shortcut
            // Using Media keys as an alternative for some devices
            bleKeyboard.write(KEY_ESC); // Acts as "Back"
        }
    } else if (code == LV_EVENT_PRESSING) {
        lv_indev_t * indev = lv_indev_get_act();
        lv_point_t vect;
        lv_indev_get_vect(indev, &vect);
        scroll_offset += vect.y;
        update_ui(scroll_offset);
    } else if (code == LV_EVENT_RELEASED) {
        lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);
    }
}

void setup() {
    Serial.begin(115200);

    Board *board = new Board();
    board->init();
#if LVGL_PORT_AVOID_TEARING_MODE
    board->getLCD()->configFrameBufferNumber(LVGL_PORT_DISP_BUFFER_NUM);
#endif
    assert(board->begin());
    lvgl_port_init(board->getLCD(), board->getTouch());

    lvgl_port_lock(-1);
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);
    
    // Gesture Layer
    lv_obj_t *gesture_layer = lv_obj_create(scr);
    lv_obj_set_size(gesture_layer, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(gesture_layer, 0, 0);
    lv_obj_add_event_cb(gesture_layer, gesture_event_cb, LV_EVENT_ALL, NULL);

    // Main UI
    lv_obj_t *main_rect = lv_obj_create(scr);
    lv_obj_set_size(main_rect, 200, 300);
    lv_obj_align(main_rect, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(main_rect, lv_color_hex(0x1A1A1A), 0);
    lv_obj_set_style_radius(main_rect, 20, 0);
    lv_obj_clear_flag(main_rect, LV_OBJ_FLAG_CLICKABLE);

    status_label = lv_label_create(scr);
    lv_label_set_text(status_label, "SM-02: Waiting...");
    lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 20);

    scroll_cont = lv_obj_create(main_rect);
    lv_obj_set_size(scroll_cont, 80, 260);
    lv_obj_align(scroll_cont, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_opa(scroll_cont, 0, 0);
    lv_obj_set_style_border_width(scroll_cont, 0, 0);
    lv_obj_clear_flag(scroll_cont, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < CIRCLE_COUNT; i++) {
        circles[i] = lv_obj_create(scroll_cont);
        lv_obj_clear_flag(circles[i], LV_OBJ_FLAG_CLICKABLE);
    }

    update_ui(0);
    lvgl_port_unlock();

    // Start BLE Advertising last to ensure display/touch are ready
    bleKeyboard.begin();
    Serial.println("BLE SM-02 Advertising Started!");
}

void loop() {
    static uint32_t last_bt_check = 0;
    if (millis() - last_bt_check > 500) {
        last_bt_check = millis();
        lvgl_port_lock(-1);
        if (bleKeyboard.isConnected()) {
            lv_label_set_text(status_label, "SM-02: ACTIVE");
            lv_obj_set_style_text_color(status_label, lv_color_hex(0x00FF00), 0);
        } else {
            lv_label_set_text(status_label, "SM-02: Waiting...");
            lv_obj_set_style_text_color(status_label, lv_color_hex(0xFF0000), 0);
        }
        lvgl_port_unlock();
    }
    delay(10);
}
