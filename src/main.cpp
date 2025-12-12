// ESP32-4848S040 Touch Display with LVGL and Relay Control

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <ESP32_4848S040.h>
#include <lvgl.h>
#include "touch.h"

// Display backlight pin
// Display backlight pin
#define GFX_BL 38

// Display objects
Arduino_ESP32SPI *bus;
Arduino_RGB_Display *gfx;

// Display dimensions (unused legacy variables)
int16_t w, h, text_size, banner_height, graph_baseline, graph_height, channel_width, signal_width;

// LVGL buffer definitions
#define BYTE_PER_PIXEL (LV_COLOR_FORMAT_GET_SIZE(LV_COLOR_FORMAT_RGB565))  // Will be 2 for RGB565
static uint8_t buf1[480 * 480 / 10 * BYTE_PER_PIXEL];
lv_display_t *display;

// LVGL display configuration
#define TFT_HOR_RES   480
#define TFT_VER_RES   480
#define TFT_ROTATION  LV_DISPLAY_ROTATION_90

// LVGL draw buffer: 1/10 screen size usually works well (size is in bytes)
#define DRAW_BUF_SIZE (TFT_HOR_RES * TFT_VER_RES / 10 * (LV_COLOR_DEPTH / 8))
uint32_t draw_buf[DRAW_BUF_SIZE / 4];

// Relay GPIO configuration
#define GPIO_RELAY1  40
#define GPIO_RELAY2  2
#define GPIO_RELAY3  1

// Display rotation tracking
static lv_display_t *disp = NULL;
static int current_rotation = 0;

// Backlight level tracking (0=low, 1=medium, 2=high)
static int backlight_level = 2;

lv_color_t xcolor_primary;
lv_color_t xcolor_secondary;

void relay_gui(void);

// Display flushing callback for LVGL
void my_disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
  uint32_t w = (area->x2 - area->x1 + 1);
  uint32_t h = (area->y2 - area->y1 + 1);

#if (LV_COLOR_16_SWAP != 0)
  gfx->draw16bitBeRGBBitmap(area->x1, area->y1, (uint16_t *)px_map, w, h);
#else
  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)px_map, w, h);
#endif

  lv_disp_flush_ready(disp);
}

// Touchpad input callback for LVGL
void my_touchpad_read(lv_indev_t *indev, lv_indev_data_t *data)
{
  if (touch_has_signal())
  {
    if (touch_touched())
    {
      data->state = LV_INDEV_STATE_PRESSED;
      data->point.x = touch_last_x;
      data->point.y = touch_last_y;
    }
    else if (touch_released())
    {
      data->state = LV_INDEV_STATE_RELEASED;
    }
  }
  else
  {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

// Tick callback for LVGL
static uint32_t my_tick(void)
{
  return millis();
}

// Process relay button events
void process_relay_action(lv_event_t *e, int relay)
{
  lv_event_code_t code = lv_event_get_code(e);
  lv_obj_t * btn = (lv_obj_t*)lv_event_get_current_target(e);

  if(code == LV_EVENT_CLICKED) { // If it's a simple push button
    LV_LOG_USER("Clicked");
  }
  else if(code == LV_EVENT_VALUE_CHANGED) { // case of toggle button
    Serial.println("Toggled");
    int gpio = 0;
    switch (relay) {
      case 1 : gpio = GPIO_RELAY1; break;
      case 2 : gpio = GPIO_RELAY2; break;
      case 3 : gpio = GPIO_RELAY3; break;                 
    }    
    if (lv_obj_has_state(btn, LV_STATE_CHECKED) == true) {
      Serial.println("Is now checked");    
      pinMode(gpio, OUTPUT);
      digitalWrite(gpio, HIGH);
    }
    else {
      Serial.println("Is now released");
      pinMode(gpio, OUTPUT);
      digitalWrite(gpio, LOW);
    }
  }

}

// Event handler for relay 1 button
static void event_handler_relay1(lv_event_t *e)
{
  process_relay_action(e, 1);
}

// Event handler for relay 2 button
static void event_handler_relay2(lv_event_t *e)
{
  process_relay_action(e, 2);
}

// Event handler for relay 3 button
static void event_handler_relay3(lv_event_t *e)
{
  process_relay_action(e, 3);
}

// Event handler for backlight button
static void event_handler_backlight(lv_event_t *e)
{
  lv_event_code_t code = lv_event_get_code(e);
  
  if (code == LV_EVENT_CLICKED)
  {
    // Cycle through backlight levels: low -> medium -> high -> low
    backlight_level = (backlight_level + 1) % 3;
    
    int brightness;
    const char* level_name;
    
    switch (backlight_level)
    {
      case 0:  // Low
        brightness = 64;
        level_name = "Low";
        break;
      case 1:  // Medium
        brightness = 128;
        level_name = "Medium";
        break;
      case 2:  // High
        brightness = 255;
        level_name = "High";
        break;
      default:
        brightness = 255;
        level_name = "High";
        break;
    }
    
    analogWrite(GFX_BL, brightness);
    Serial.print("Backlight level changed to: ");
    Serial.println(level_name);
  }
}

// Event handler for rotation button
static void event_handler_rotation(lv_event_t *e)
{
  lv_event_code_t code = lv_event_get_code(e);
  
  if (code == LV_EVENT_CLICKED)
  {
    // Cycle through rotations: 0° -> 90° -> 180° -> 270° -> 0°
    current_rotation = (current_rotation + 1) % 4;
    
    lv_display_rotation_t rotation;
    const char* rotation_name;
    
    switch (current_rotation)
    {
      case 0:
        rotation = LV_DISPLAY_ROTATION_0;
        rotation_name = "0°";
        break;
      case 1:
        rotation = LV_DISPLAY_ROTATION_90;
        rotation_name = "90°";
        break;
      case 2:
        rotation = LV_DISPLAY_ROTATION_180;
        rotation_name = "180°";
        break;
      case 3:
        rotation = LV_DISPLAY_ROTATION_270;
        rotation_name = "270°";
        break;
      default:
        rotation = LV_DISPLAY_ROTATION_0;
        rotation_name = "0°";
        break;
    }
    
    if (disp != NULL)
    {
      lv_display_set_rotation(disp, rotation);
      gfx->setRotation((4 - current_rotation) % 4); // Set rotation based on current_rotation

      Serial.print("Display rotation changed to: ");
      Serial.println(rotation_name);
      
      // Clean screen and recreate GUI to match new orientation
      lv_obj_clean(lv_screen_active());
      relay_gui();
    }
  }
}

// Create GUI with three relay control buttons
void relay_gui(void)
{
  lv_obj_t *label;

  // Create relay 1 button
  // lv_obj_t *btn1 = lv_button_create(lv_screen_active());
  // lv_obj_add_event_cb(btn1, event_handler_relay1, LV_EVENT_ALL, NULL);
  // lv_obj_align(btn1, LV_ALIGN_CENTER, 0, -160);
  // lv_obj_add_flag(btn1, LV_OBJ_FLAG_CHECKABLE);
  // lv_obj_set_size(btn1, 300, 75);
  // label = lv_label_create(btn1);
  // lv_obj_set_style_text_font(label, &lv_font_montserrat_48, 0);
  // lv_label_set_text(label, "Mads");
  // lv_obj_center(label);

  // Create relay 2 button
  lv_obj_t *btn2 = lv_button_create(lv_screen_active());
  lv_obj_add_event_cb(btn2, event_handler_relay2, LV_EVENT_ALL, NULL);
  lv_obj_align(btn2, LV_ALIGN_CENTER, 0, 0);
  lv_obj_add_flag(btn2, LV_OBJ_FLAG_CHECKABLE);
  lv_obj_set_size(btn2, 300, 75);
  label = lv_label_create(btn2);
  lv_obj_set_style_text_font(label, &lv_font_montserrat_48, 0);
  lv_label_set_text(label, "Mide");
  lv_obj_center(label);

  // Create relay 3 button
  lv_obj_t *btn3 = lv_button_create(lv_screen_active());
  lv_obj_add_event_cb(btn3, event_handler_relay3, LV_EVENT_ALL, NULL);
  lv_obj_align(btn3, LV_ALIGN_CENTER, 0, 160);
  lv_obj_add_flag(btn3, LV_OBJ_FLAG_CHECKABLE);
  lv_obj_set_size(btn3, 300, 75);
  label = lv_label_create(btn3);
  lv_obj_set_style_text_font(label, &lv_font_montserrat_48, 0);
  lv_label_set_text(label, "Jesper");
  lv_obj_center(label);

  // show primary and secondary color HEX
  // lv_obj_t *color_label = lv_label_create(lv_screen_active());
  // lv_obj_set_style_text_font(color_label, &lv_font_montserrat_14, 0);
  // char color_text[64];
  // sprintf(color_text, "Primary: #%02X%02X%02X\nSecondary: #%02X%02X%02X",
  //         LV_COLOR_GET_R(color_primary), LV_COLOR_GET_G(color_primary), LV_COLOR_GET_B(color_primary),
  //         LV_COLOR_GET_R(color_secondary), LV_COLOR_GET_G(color_secondary), LV_COLOR_GET_B(color_secondary));
  // lv_label_set_text(color_label, color_text);
  // lv_obj_align(color_label, LV_ALIGN_TOP_MID, 0, 10);

  // show primary and secondary color raw value as HEX
  lv_obj_t *color_raw_label = lv_label_create(lv_screen_active());
  lv_obj_set_style_text_font(color_raw_label, &lv_font_montserrat_14, 0);
  char color_raw_text[64];
  sprintf(color_raw_text, "Primary raw: 0x%04X\nSecondary raw: 0x%04X",
          lv_color_to_u16(xcolor_primary), lv_color_to_u16(xcolor_secondary));
  lv_label_set_text(color_raw_label, color_raw_text);
  lv_obj_align(color_raw_label, LV_ALIGN_TOP_MID, 0, 60);

  // Create backlight button (bottom left)
  lv_obj_t *btn_backlight = lv_button_create(lv_screen_active());
  lv_obj_add_event_cb(btn_backlight, event_handler_backlight, LV_EVENT_ALL, NULL);
  lv_obj_align(btn_backlight, LV_ALIGN_BOTTOM_LEFT, 10, -10);
  lv_obj_set_size(btn_backlight, 100, 60);
  label = lv_label_create(btn_backlight);
  lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
  lv_label_set_text(label, "Light");
  lv_obj_center(label);

  // Create rotation button
  lv_obj_t *btn_rotate = lv_button_create(lv_screen_active());
  lv_obj_add_event_cb(btn_rotate, event_handler_rotation, LV_EVENT_ALL, NULL);
  lv_obj_align(btn_rotate, LV_ALIGN_BOTTOM_RIGHT, -10, -10);
  lv_obj_set_size(btn_rotate, 100, 60);
  label = lv_label_create(btn_rotate);
  lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
  lv_label_set_text(label, "Rotate");
  lv_obj_center(label);
}

void setup()
{
  Serial.begin(115200);
  Serial.println("Setup...");
  touch_init();

  // Initialize 9-bit mode SPI
  bus = new Arduino_ESP32SPI(
    GFX_NOT_DEFINED /* DC */, 39 /* CS */, 48 /* SCK */, 47 /* MOSI */, GFX_NOT_DEFINED /* MISO */);


      #define red_pins 11, 12, 13, 14, 0
      #define green_pins 8, 20, 3, 46, 9, 10
      #define blue_pins 4, 5, 6, 7, 15


  // Initialize RGB panel (hardware specific)
  Arduino_ESP32RGBPanel *rgbpanel = new Arduino_ESP32RGBPanel(
    18 /* DE */, 17 /* VSYNC */, 16 /* HSYNC */, 21 /* PCLK */,
    // 4 /* R0 */, 5 /* R1 */, 6 /* R2 */, 7 /* R3 */, 15 /* R4 */,
    // 8 /* G0 */, 20 /* G1 */, 3 /* G2 */, 46 /* G3 */, 9 /* G4 */, 10 /* G5 */,
    // 11 /* B0 */, 12 /* B1 */, 13 /* B2 */, 14 /* B3 */, 0 /* B4 */,
    red_pins,
    green_pins,
    blue_pins,
    1 /* hsync_polarity */, 10 /* hsync_front_porch */, 8 /* hsync_pulse_width */, 50 /* hsync_back_porch */,
    1 /* vsync_polarity */, 10 /* vsync_front_porch */, 8 /* vsync_pulse_width */, 20 /* vsync_back_porch */);

  // Initialize display panel
  gfx = new Arduino_RGB_Display(
    480 /* width */, 480 /* height */, rgbpanel, 0 /* rotation */, true /* auto_flush */,
    bus, GFX_NOT_DEFINED /* RST */, st7701_4848s040_init_operations, sizeof(st7701_4848s040_init_operations));

  // Check if display initialization succeeded
  if (!gfx->begin())
  {
    Serial.println("gfx->begin() failed!");
  }

  // Turn on backlight
#ifdef GFX_BL
  pinMode(GFX_BL, OUTPUT);
  digitalWrite(GFX_BL, HIGH);
#endif

  // Display startup screen
  gfx->setCursor(100, 200);
  gfx->displayOn();
  gfx->fillScreen(BLACK);
  gfx->setTextColor(BLUE);
  gfx->setTextSize(6 /* x scale */, 6 /* y scale */, 2 /* pixel_margin */);
  gfx->println("Starting...");

  // Initialize LVGL
  lv_init();

  
  // Set tick source for LVGL timing
  lv_tick_set_cb(my_tick);
  
  // Create LVGL display
  disp = lv_display_create(TFT_HOR_RES, TFT_VER_RES);
  lv_display_set_flush_cb(disp, my_disp_flush);
  lv_display_set_buffers(disp, draw_buf, NULL, sizeof(draw_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);

  // Initialize default theme with dark mode
  xcolor_primary = lv_palette_main(LV_PALETTE_GREEN);
  xcolor_secondary = lv_palette_main(LV_PALETTE_RED);

  lv_theme_t * theme = lv_theme_default_init(NULL, xcolor_primary, xcolor_secondary, true, LV_FONT_DEFAULT);
  lv_disp_set_theme(disp, theme);

  // Initialize touch input
  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, my_touchpad_read);

  // Build GUI
  relay_gui();
}

void loop()
{
  // Let LVGL handle GUI tasks
  lv_timer_handler();
  delay(5);
}