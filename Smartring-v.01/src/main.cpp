#include <Arduino.h>
#include <esp_display_panel.hpp>
#include <lvgl.h>
#include "lvgl_v8_port.h"
#include <BleMouse.h>

using namespace esp_panel::drivers;
using namespace esp_panel::board;

// BLE Mouse instance
BleMouse bleMouse("Smart Ring", "Gemini", 100);

// UI Elements
static lv_obj_t *scroll_cont;
static lv_obj_t *status_label;
static const int CIRCLE_COUNT = 10;
static lv_obj_t *circles[CIRCLE_COUNT];

// Scrolling state
static float scroll_offset = 0.0f;
static float last_sent_offset = 0.0f;

/**
 * Updates the size and position of circles based on scroll_offset
 */
void update_circles(float offset) {
    int center_y = lv_obj_get_height(scroll_cont) / 2;
    int spacing = 60;

    for (int i = 0; i < CIRCLE_COUNT; i++) {
        float y_pos = (i * spacing) + (int)offset % (CIRCLE_COUNT * spacing);
        if (y_pos < 0) y_pos += (CIRCLE_COUNT * spacing);
        if (y_pos > (CIRCLE_COUNT * spacing)) y_pos -= (CIRCLE_COUNT * spacing);

        float dist_from_center = fabsf(y_pos - center_y);
        float radius = 25.0f - (dist_from_center * 0.15f);
        if (radius < 5.0f) radius = 5.0f;

        lv_obj_set_size(circles[i], radius * 2, radius * 2);
        lv_obj_set_style_radius(circles[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_pos(circles[i], (lv_obj_get_width(scroll_cont) / 2) - radius, y_pos - radius);
        
        uint8_t opa = 255 - (uint8_t)fminf(200.0f, dist_from_center * 1.5f);
        lv_obj_set_style_opa(circles[i], opa, 0);
    }
}

// Event callback for manual touch scrolling
static void scroll_event_cb(lv_event_t * e) {
    lv_indev_t * indev = lv_indev_get_act();
    if (indev) {
        lv_point_t vect;
        lv_indev_get_vect(indev, &vect);
        scroll_offset += vect.y;
        update_circles(scroll_offset);
    }
}

void setup() {
    Serial.begin(115200);
    Serial.println("Smart Ring HID Prototype Starting...");

    // Start BLE Mouse
    bleMouse.begin();

    // 1. Initialize Board
    Board *board = new Board();
    board->init();
#if LVGL_PORT_AVOID_TEARING_MODE
    auto lcd = board->getLCD();
    lcd->configFrameBufferNumber(LVGL_PORT_DISP_BUFFER_NUM);
#endif
    assert(board->begin());

    // 2. Initialize LVGL
    lvgl_port_init(board->getLCD(), board->getTouch());

    // 3. Create UI
    lvgl_port_lock(-1);

    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);
    
    // Add an invisible touch layer for scrolling
    lv_obj_t *touch_layer = lv_obj_create(scr);
    lv_obj_set_size(touch_layer, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(touch_layer, 0, 0);
    lv_obj_set_style_border_width(touch_layer, 0, 0);
    lv_obj_add_event_cb(touch_layer, scroll_event_cb, LV_EVENT_PRESSING, NULL);

    // Center Rectangle
    lv_obj_t *main_rect = lv_obj_create(scr);
    lv_obj_set_size(main_rect, 200, 300);
    lv_obj_align(main_rect, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(main_rect, lv_color_hex(0x1A1A1A), 0);
    lv_obj_set_style_border_color(main_rect, lv_color_hex(0x444444), 0);
    lv_obj_set_style_border_width(main_rect, 2, 0);
    lv_obj_set_style_radius(main_rect, 15, 0);
    lv_obj_clear_flag(main_rect, LV_OBJ_FLAG_CLICKABLE);

    // Status Label
    status_label = lv_label_create(scr);
    lv_label_set_text(status_label, "BLE: Searching...");
    lv_obj_set_style_text_color(status_label, lv_color_hex(0xFF0000), 0);
    lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 20);

    // Lines and Scroll Container
    static lv_point_t line_points[] = {{0, 0}, {0, 260}};
    lv_obj_t *line_left = lv_line_create(main_rect);
    lv_line_set_points(line_left, line_points, 2);
    lv_obj_align(line_left, LV_ALIGN_TOP_LEFT, 40, 20);

    lv_obj_t *line_right = lv_line_create(main_rect);
    lv_line_set_points(line_right, line_points, 2);
    lv_obj_align(line_right, LV_ALIGN_TOP_RIGHT, -40, 20);

    scroll_cont = lv_obj_create(main_rect);
    lv_obj_set_size(scroll_cont, 80, 260);
    lv_obj_align(scroll_cont, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_opa(scroll_cont, 0, 0);
    lv_obj_set_style_border_width(scroll_cont, 0, 0);
    lv_obj_clear_flag(scroll_cont, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < CIRCLE_COUNT; i++) {
        circles[i] = lv_obj_create(scroll_cont);
        lv_obj_set_style_bg_color(circles[i], lv_color_hex(0x00AEEF), 0);
        lv_obj_clear_flag(circles[i], LV_OBJ_FLAG_CLICKABLE);
    }

    update_circles(0);
    lvgl_port_unlock();
}

void loop() {
    static uint32_t last_bt_check = 0;
    
    // Update Connection Status
    if (millis() - last_bt_check > 500) {
        last_bt_check = millis();
        lvgl_port_lock(-1);
        if (bleMouse.isConnected()) {
            lv_label_set_text(status_label, "BLE: Connected");
            lv_obj_set_style_text_color(status_label, lv_color_hex(0x00FF00), 0);
        } else {
            lv_label_set_text(status_label, "BLE: Searching...");
            lv_obj_set_style_text_color(status_label, lv_color_hex(0xFF0000), 0);
        }
        lvgl_port_unlock();
    }

    // Handle HID Scrolling
    if (bleMouse.isConnected()) {
        float delta = scroll_offset - last_sent_offset;
        // Sensitivity threshold: 10 pixels on screen = 1 scroll unit on phone
        if (fabsf(delta) > 10.0f) {
            int scroll_units = (int)(delta / 10.0f);
            bleMouse.move(0, 0, scroll_units);
            last_sent_offset += (scroll_units * 10.0f);
        }
    }

    delay(10);
}
