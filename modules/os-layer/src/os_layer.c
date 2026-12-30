/*
 * SPDX-License-Identifier: MIT
 *
 * OS layers: 0 Android, 1 Mac, 2 Windows.
 *
 * - Selecting a Bluetooth profile also selects the OS layer of that profile.
 *   The saved profile gives the OS layer at power-on.
 * - &to 0/1/2 still works by hand, and stays until another profile is selected.
 * - When the OS changes, the LED shows its color for a short time. Held layers
 *   (3 to 5) keep the constant color that zmk-rgbled-widget shows, so layers 1
 *   and 2 are set to black in the .conf.
 *
 * The LED part uses internals of zmk-rgbled-widget (led_msgq and struct
 * blink_item). Check them again when changing its revision in west.yml.
 */

#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <zmk/ble.h>
#include <zmk/event_manager.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>

/* OS layer for each Bluetooth profile: 0 Android, 1 Mac, 2 to 4 Windows */
static const uint8_t profile_os[] = {0, 1, 2, 2, 2};

/* LED colors: Android white, Mac red, Windows green */
static const uint8_t os_colors[] = {7, 1, 2};

#define SHOW_MS 2000
/* Let layer changes finish, and let the widget queue its connection blink (16 ms) first. */
#define SETTLE_MS 30
/* Settings, with the saved profile, are loaded in main() after init. */
#define BOOT_MS 1000

BUILD_ASSERT(CONFIG_RGBLED_WIDGET_LAYER_0_COLOR == 0 && CONFIG_RGBLED_WIDGET_LAYER_1_COLOR == 0 &&
                 CONFIG_RGBLED_WIDGET_LAYER_2_COLOR == 0,
             "OS layers must have no constant color");

/* Same layout as in zmk-rgbled-widget src/widget.c. */
struct blink_item {
    uint8_t color;
    uint32_t duration_ms;
    uint32_t sleep_ms;
};
extern struct k_msgq led_msgq;

static uint8_t shown_os;
static int last_profile = -1;

static uint8_t current_os(void) {
    return zmk_keymap_layer_active(2) ? 2 : zmk_keymap_layer_active(1) ? 1 : 0;
}

static void show_os_cb(struct k_work *work) {
    uint8_t os = current_os();

    if (os == shown_os) {
        return;
    }
    shown_os = os;

    struct blink_item item = {.color = os_colors[os], .duration_ms = SHOW_MS};
    k_msgq_put(&led_msgq, &item, K_NO_WAIT);
}
static K_WORK_DELAYABLE_DEFINE(show_os_work, show_os_cb);

static void follow_profile_cb(struct k_work *work) {
    int profile = zmk_ble_active_profile_index();

    /* The event also comes when a device connects or disconnects. */
    if (profile == last_profile || profile < 0 || profile >= ARRAY_SIZE(profile_os)) {
        return;
    }

    uint8_t os = profile_os[profile];
    if (last_profile < 0) {
        shown_os = os; /* power-on: do not show it on the LED */
    }
    last_profile = profile;

    /*
     * Only change the OS layers, so that a held layer stays on. locking = true like &to:
     * a layer turned on by &to can only be turned off that way.
     */
    for (uint8_t layer = 1; layer <= 2; layer++) {
        if (layer == os) {
            zmk_keymap_layer_activate(layer, true);
        } else {
            zmk_keymap_layer_deactivate(layer, true);
        }
    }
}
static K_WORK_DELAYABLE_DEFINE(follow_profile_work, follow_profile_cb);

static int os_layer_listener(const zmk_event_t *eh) {
    if (as_zmk_ble_active_profile_changed(eh) != NULL) {
        /* Before the first run, the boot timer does it. */
        if (last_profile >= 0) {
            k_work_reschedule(&follow_profile_work, K_NO_WAIT);
        }
    } else {
        k_work_reschedule(&show_os_work, K_MSEC(SETTLE_MS));
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(os_layer, os_layer_listener);
ZMK_SUBSCRIPTION(os_layer, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(os_layer, zmk_ble_active_profile_changed);

static int os_layer_init(void) {
    k_work_schedule(&follow_profile_work, K_MSEC(BOOT_MS));
    return 0;
}
SYS_INIT(os_layer_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
