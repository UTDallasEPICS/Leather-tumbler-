#pragma once
// Optional first-boot defaults. Copy this file to secrets.h (git-ignored) and fill it in.
// Anything saved later through the setup portal is stored in flash and takes priority.

#define DEFAULT_WIFI_SSID ""
#define DEFAULT_WIFI_PASS ""

// Only needed if OTP mode is "twilio" (SMS for the Forgot-PIN flow).
#define DEFAULT_TWILIO_SID ""
#define DEFAULT_TWILIO_TOKEN ""
#define DEFAULT_TWILIO_FROM ""

// Uncomment to boot straight into a working setup without the portal, e.g. hotspot + Cytron MD20A:
// #define DEFAULT_HOTSPOT true
// #define DEFAULT_AP_SSID "Tumbler-Iot"
// #define DEFAULT_AP_PASS "choose-a-password"   // 8+ characters
// #define DEFAULT_DRIVE "pwmdir"
// #define DEFAULT_MD_PWM_PIN 18
// #define DEFAULT_MD_DIR_PIN 25
// #define DEFAULT_SPEED 70

// Bluetooth Classic serial link (pair "DAVA-Tumbler", then: tools/usb_bridge.py --port /dev/rfcomm0).
// #define DEFAULT_BLUETOOTH true
// #define DEFAULT_BT_NAME "DAVA-Tumbler"
// Bluetooth only: skip the hotspot so Wi-Fi doesn't share the radio with Bluetooth.
// #define DEFAULT_BT_ONLY true
