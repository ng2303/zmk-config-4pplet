#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#include <zmk/ble.h>
#include <zmk/event_manager.h>
#include <zmk/events/ble_active_profile_changed.h>
#if defined(CONFIG_ZMK_HID_INDICATORS)
#include <zmk/events/hid_indicators_changed.h>
#include <dt-bindings/zmk/hid_indicators.h>
#endif

#define LED_NODE_R DT_ALIAS(ledred)
#define LED_NODE_G DT_ALIAS(ledgreen)
#define LED_NODE_B DT_ALIAS(ledblue)

#define LED_TIMEOUT_S 3 // Auto-off timeout for BT profile flash (3 seconds)

#if !DT_NODE_HAS_STATUS(LED_NODE_R, okay) || !DT_NODE_HAS_STATUS(LED_NODE_G, okay) || !DT_NODE_HAS_STATUS(LED_NODE_B, okay)
#error "Unsupported board: led devicetree alias is not defined"
#endif

static const struct gpio_dt_spec LED_R = GPIO_DT_SPEC_GET(LED_NODE_R, gpios);
static const struct gpio_dt_spec LED_G = GPIO_DT_SPEC_GET(LED_NODE_G, gpios);
static const struct gpio_dt_spec LED_B = GPIO_DT_SPEC_GET(LED_NODE_B, gpios);

static bool caps_lock_on = false;
static bool bt_flash_active = false;

void reset_leds(void) {
    gpio_pin_configure_dt(&LED_R, GPIO_DISCONNECTED);
    gpio_pin_configure_dt(&LED_G, GPIO_DISCONNECTED);
    gpio_pin_configure_dt(&LED_B, GPIO_DISCONNECTED);
}

void set_led_rgb(bool r, bool g, bool b) {
    reset_leds();
    if (r) {
        gpio_pin_configure_dt(&LED_R, GPIO_OUTPUT_LOW); // Drive LOW = ON
    }
    if (g) {
        gpio_pin_configure_dt(&LED_G, GPIO_OUTPUT_LOW); // Drive LOW = ON
    }
    if (b) {
        gpio_pin_configure_dt(&LED_B, GPIO_OUTPUT_LOW); // Drive LOW = ON
    }
}

static void update_caps_led(void) {
    if (caps_lock_on) {
        set_led_rgb(false, true, false); // Green when Caps Lock is ON
    } else {
        reset_leds();
    }
}

void led_work_handler(struct k_work *work) {
    bt_flash_active = false;
    update_caps_led(); // Restores Green if Caps Lock is still on, otherwise turns off
}

K_WORK_DEFINE(led_work, led_work_handler);

void led_expiry_function(struct k_timer *timer) {
    k_work_submit(&led_work);
}

K_TIMER_DEFINE(led_timer, led_expiry_function, NULL);

int led_listener(const zmk_event_t *eh) {
#if defined(CONFIG_ZMK_HID_INDICATORS)
    // 1. Caps Lock indicator from host OS
    const struct zmk_hid_indicators_changed *ind_ev = as_zmk_hid_indicators_changed(eh);
    if (ind_ev) {
        caps_lock_on = (ind_ev->indicators & HID_INDICATOR_CAPS_LOCK) != 0;
        if (!bt_flash_active) {
            update_caps_led();
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
#endif

    // 2. Bluetooth profile flash (3s)
    const struct zmk_ble_active_profile_changed *profile_ev = as_zmk_ble_active_profile_changed(eh);
    if (profile_ev) {
        bt_flash_active = true;
        k_timer_stop(&led_timer);
        switch (profile_ev->index) {
            case 0: set_led_rgb(false, true, false); break; // Green, changed from red. Shifted everything up by one, green used to be case 1
            case 1: set_led_rgb(false, true, true); break; // Cyan, changed from Blue
            case 2: set_led_rgb(false, false, true);  break; // Blue, changed from Yellow
            case 3: set_led_rgb(true, false, false); break; // Red
            case 4: set_led_rgb(true, false, true);  break; // Magenta; shifted it to pos 4 aka pos -1
            default: reset_leds(); break;
        }
        k_timer_start(&led_timer, K_SECONDS(LED_TIMEOUT_S), K_NO_WAIT);
    }

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(led_output_status, led_listener);
#if defined(CONFIG_ZMK_HID_INDICATORS)
ZMK_SUBSCRIPTION(led_output_status, zmk_hid_indicators_changed);
#endif
#if defined(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(led_output_status, zmk_ble_active_profile_changed);
#endif
