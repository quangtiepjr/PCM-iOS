// easyMirror BLE HID bridge — ESP32-S3 + NimBLE-Arduino 2.x
//
// USB CDC (from easyMirror)  ──►  frames  ──►  BLE HID reports (to the iPhone)
//
// The iPhone sees a standard Bluetooth mouse/keyboard. With AssistiveTouch
// enabled, the mouse drives the on-screen pointer and clicks act as taps.
// Nothing here touches iOS itself; it is an ordinary HID accessory.
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include <Preferences.h>

#include "BridgeProtocol.h"
#include "HidReportMaps.h"

#ifndef PCM_FW_MAJOR
#define PCM_FW_MAJOR 1
#endif
#ifndef PCM_FW_MINOR
#define PCM_FW_MINOR 0
#endif

namespace {

Preferences prefs;
bridge::Mode mode = bridge::Composite;
NimBLEServer* server = nullptr;
NimBLEHIDDevice* hid = nullptr;
NimBLECharacteristic* kbIn = nullptr;
NimBLECharacteristic* mouseIn = nullptr;
NimBLECharacteristic* consumerIn = nullptr;
volatile bool connected = false;
volatile bool secured = false;
volatile uint16_t connInterval = 0;  // 1.25 ms units
bridge::Decoder decoder;

void sendFrame(uint8_t cmd, const uint8_t* payload, uint8_t len) {
    uint8_t buf[80];
    const size_t n = bridge::encode(buf, cmd, payload, len);
    Serial.write(buf, n);
}

void sendStatus() {
    const uint8_t p[2] = {static_cast<uint8_t>(connected && secured), static_cast<uint8_t>(mode)};
    sendFrame(bridge::Status, p, sizeof(p));
}

void logLine(const char* text) { sendFrame(bridge::Log, reinterpret_cast<const uint8_t*>(text), strlen(text)); }

// Notify with a short retry: NimBLE refuses when its TX buffers are full, which
// is exactly when we must wait for the next connection event.
void notify(NimBLECharacteristic* c, const uint8_t* data, size_t len) {
    if (!c || !connected) return;
    c->setValue(data, len);
    for (int i = 0; i < 25; ++i) {
        if (c->notify()) return;
        delay(1);
    }
}

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override {
        connected = true;
        connInterval = info.getConnInterval();
        // 11.25–15 ms: the shortest interval Apple's accessory guidelines allow for HID.
        s->updateConnParams(info.getConnHandle(), 9, 12, 0, 300);
        sendStatus();
    }
    void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int reason) override {
        connected = false;
        secured = false;
        char msg[48];
        snprintf(msg, sizeof(msg), "BLE disconnected (reason %d)", reason);
        logLine(msg);
        sendStatus();
        NimBLEDevice::startAdvertising();
    }
    void onConnParamsUpdate(NimBLEConnInfo& info) override { connInterval = info.getConnInterval(); }
    void onAuthenticationComplete(NimBLEConnInfo& info) override {
        secured = info.isEncrypted();
        logLine(secured ? "BLE link encrypted (paired)" : "BLE pairing failed");
        sendStatus();
    }
};

void setupBle() {
    const char* name = mode == bridge::KeyboardOnly ? "easyMirror Keyboard"
                       : mode == bridge::MouseOnly  ? "easyMirror Mouse"
                                                    : "easyMirror HID";
    NimBLEDevice::init(name);
    NimBLEDevice::setPower(9);  // dBm; the iPhone sits next to the PC
    NimBLEDevice::setSecurityAuth(true, false, true);  // bonding, no MITM, LE Secure Connections
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);  // "Just Works"

    server = NimBLEDevice::createServer();
    server->setCallbacks(new ServerCallbacks());
    hid = new NimBLEHIDDevice(server);
    hid->setManufacturer("easyMirror");
    hid->setPnp(0x02, 0x303A, 0x8001, 0x0100);  // USB-IF VID source, Espressif VID
    hid->setHidInfo(0x00, 0x01);

    switch (mode) {
        case bridge::KeyboardOnly:
            hid->setReportMap(const_cast<uint8_t*>(kMapKeyboardOnly), sizeof(kMapKeyboardOnly));
            kbIn = hid->getInputReport(1);
            hid->getOutputReport(1);
            consumerIn = hid->getInputReport(3);
            break;
        case bridge::MouseOnly:
            hid->setReportMap(const_cast<uint8_t*>(kMapMouseOnly), sizeof(kMapMouseOnly));
            mouseIn = hid->getInputReport(2);
            consumerIn = hid->getInputReport(3);
            break;
        default:
            hid->setReportMap(const_cast<uint8_t*>(kMapComposite), sizeof(kMapComposite));
            kbIn = hid->getInputReport(1);
            hid->getOutputReport(1);
            mouseIn = hid->getInputReport(2);
            consumerIn = hid->getInputReport(3);
            break;
    }
    hid->startServices();
    hid->setBatteryLevel(100);

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->setAppearance(mode == bridge::KeyboardOnly ? HID_KEYBOARD : HID_MOUSE);
    adv->addServiceUUID(hid->getHidService()->getUUID());
    adv->setName(name);
    adv->enableScanResponse(true);
    adv->start();
}

void releaseAll() {
    const uint8_t zeroKb[8] = {0};
    const uint8_t zeroMouse[7] = {0};
    const uint8_t zeroConsumer[2] = {0};
    notify(kbIn, zeroKb, sizeof(zeroKb));
    notify(mouseIn, zeroMouse, sizeof(zeroMouse));
    notify(consumerIn, zeroConsumer, sizeof(zeroConsumer));
}

void handleFrame() {
    const uint8_t* p = decoder.payload();
    const uint8_t n = decoder.len();
    switch (decoder.cmd()) {
        case bridge::Mouse:  // buttons, dx(LE16), dy(LE16), wheel, pan — same layout as report 2
            if (n == 7) notify(mouseIn, p, 7);
            break;
        case bridge::Keyboard: {  // modifiers, keys[6] -> modifiers, reserved, keys[6]
            if (n != 7) break;
            const uint8_t r[8] = {p[0], 0, p[1], p[2], p[3], p[4], p[5], p[6]};
            notify(kbIn, r, sizeof(r));
            break;
        }
        case bridge::Consumer:
            if (n == 2) notify(consumerIn, p, 2);
            break;
        case bridge::ReleaseAll:
            releaseAll();
            break;
        case bridge::Ping: {
            if (n != 4) break;
            const uint8_t r[10] = {p[0], p[1], p[2], p[3], static_cast<uint8_t>(connected && secured),
                                   static_cast<uint8_t>(mode), PCM_FW_MAJOR, PCM_FW_MINOR,
                                   static_cast<uint8_t>(connInterval & 0xFF), static_cast<uint8_t>(connInterval >> 8)};
            sendFrame(bridge::Pong, r, sizeof(r));
            break;
        }
        case bridge::SetMode:
            if (n == 1 && p[0] <= bridge::MouseOnly && p[0] != mode) {
                // A different report map is a different accessory for iOS: persist and reboot.
                prefs.putUChar("mode", p[0]);
                logLine("mode changed, restarting");
                Serial.flush();
                delay(50);
                ESP.restart();
            }
            break;
        default:
            break;
    }
}

}  // namespace

void setup() {
    Serial.begin(921600);
    prefs.begin("pcm", false);
    mode = static_cast<bridge::Mode>(prefs.getUChar("mode", bridge::Composite));
    if (mode > bridge::MouseOnly) mode = bridge::Composite;
    setupBle();
    logLine("easyMirror HID bridge ready");
}

void loop() {
    while (Serial.available() > 0) {
        if (decoder.push(static_cast<uint8_t>(Serial.read()))) handleFrame();
    }
    delay(0);  // yield to the BLE host task
}
