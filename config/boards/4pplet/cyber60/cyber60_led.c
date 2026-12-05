#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#include <zmk/event_manager.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/rgb_underglow.h>

#define FLASH_TIMEOUT_MS 3000 // Auto-off/restore time (3s, changing to match the stock caps lock led setup)
#define INDICATOR_BRI 35      // Brightness (0-100)
#define DEFAULT_EFFECT 2      // 2 = Spectrum (all LEDs cycle), 3 = Swirl (rainbow wave)

static bool was_on_before_indicator = false;
static struct zmk_led_hsb prev_color;
static bool indicator_active = false;

static void set_underglow_color(uint16_t h, uint8_t s, uint8_t b) {
    struct zmk_led_hsb color = { .h = h, .s = s, .b = b };
    if (!indicator_active) {
        zmk_rgb_underglow_get_state(&was_on_before_indicator);
        prev_color = zmk_rgb_underglow_calc_brt(0);
        indicator_active = true;
    }
    zmk_rgb_underglow_select_effect(0); // 0 = Solid color for indicator flash
    zmk_rgb_underglow_set_hsb(color);
    zmk_rgb_underglow_on();
}

static void restore_underglow(void) {
    if (indicator_active) {
        zmk_rgb_underglow_set_hsb(prev_color);
        zmk_rgb_underglow_select_effect(DEFAULT_EFFECT);
        if (!was_on_before_indicator) {
            zmk_rgb_underglow_off();
        }
        indicator_active = false;
    }
}

static void ug_work_handler(struct k_work *work) {
    restore_underglow();
}

K_WORK_DEFINE(ug_work, ug_work_handler);

static void ug_timer_expiry(struct k_timer *timer) {
    k_work_submit(&ug_work);
}

K_TIMER_DEFINE(ug_timer, ug_timer_expiry, NULL);

static int led_listener(const zmk_event_t *eh) {
    const struct zmk_ble_active_profile_changed *profile_ev = as_zmk_ble_active_profile_changed(eh);
    if (!profile_ev) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    k_timer_stop(&ug_timer);
    switch (profile_ev->index) {
        case 0: set_underglow_color(120, 100, INDICATOR_BRI); break; // Green (Default)
        case 1: set_underglow_color(180, 100, INDICATOR_BRI); break; // Pure cyan (matches false, true, true); changed from Blue
        case 2: set_underglow_color(240,  100, INDICATOR_BRI); break; // Blue, changed from yellow
        case 3: set_underglow_color(0,   100, INDICATOR_BRI); break; // Red
        case 4: set_underglow_color(300, 100, INDICATOR_BRI); break; // Magenta
        default: restore_underglow(); return ZMK_EV_EVENT_BUBBLE;
    }
    k_timer_start(&ug_timer, K_MSEC(FLASH_TIMEOUT_MS), K_NO_WAIT);

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(led_output_status, led_listener);
#if defined(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(led_output_status, zmk_ble_active_profile_changed);
#endif
