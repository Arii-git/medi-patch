#include "ble_link.h"

#if defined(WOKWI_SIM) || defined(NO_BLE)
// Wokwi does not simulate Bluetooth: compile to no-ops.
namespace ble_link {
bool begin() { return true; }
bool ready_for_data() { return false; }
bool send_ecg(const uint8_t*, size_t) { return false; }
void send_status(const uint8_t*, size_t) {}
void refresh_info() {}
void poll_rssi() {}
void send_aux(const uint8_t*, size_t) {}
}  // namespace ble_link
#else

#include <NimBLEDevice.h>

#include "app_state.h"
#include "device_info.h"
#include "debug_log.h"

namespace ble_link {
namespace {

#define MP_UUID(x) "4d454449-5041-5443-4800-00000000000" x
const char* kSvc = MP_UUID("1");
const char* kEcg = MP_UUID("2");
const char* kStatus = MP_UUID("3");
const char* kCtrl = MP_UUID("4");
const char* kInfo = MP_UUID("5");
const char* kAux = MP_UUID("6");

// ATT MTU we ask for: 247 gives 244-byte writes (one OTA chunk + header in a
// single packet). Hosts that settle on less send smaller chunks.
constexpr uint16_t kMtu = 247;
constexpr uint16_t kCtrlMaxLen = kMtu - 3;

NimBLEServer* s_server = nullptr;
NimBLECharacteristic* s_ecg = nullptr;
NimBLECharacteristic* s_status = nullptr;
NimBLECharacteristic* s_info = nullptr;
NimBLECharacteristic* s_aux = nullptr;
volatile uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* srv, NimBLEConnInfo& info) override {
    s_conn = info.getConnHandle();
    g_state.ble_connected = true;
    // 7.5-15 ms interval (units of 1.25 ms), no latency, 4 s supervision timeout
    srv->updateConnParams(info.getConnHandle(), 6, 12, 0, 400);
    DLOG("BLE connected");
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int reason) override {
    s_conn = BLE_HS_CONN_HANDLE_NONE;
    g_state.ble_connected = false;
    g_state.ble_subscribed = false;
    g_state.rssi_dbm = 0;
    DLOG("BLE disconnected, reason %d; advertising again", reason);
    (void)reason;  // only logged in debug builds
  }
};

class EcgCb : public NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo&, uint16_t sub) override {
    g_state.ble_subscribed = (sub & 0x0001) != 0;
    // Subscribing is the dashboard's signal to stream.
    if (g_state.ble_subscribed) g_state.streaming = true;
  }
};

class CtrlCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    // Runs in the NimBLE host task. OTA commands are only queued here (see
    // ota.h); everything else is quick.
    const NimBLEAttValue& v = c->getValue();
    handle_control(v.data(), v.size(), Link::Ble);
  }
};

ServerCb s_server_cb;
EcgCb s_ecg_cb;
CtrlCb s_ctrl_cb;

}  // namespace

bool begin() {
  if (!NimBLEDevice::init(device_info::ble_name())) return false;
  NimBLEDevice::setPower(9);  // +9 dBm
  NimBLEDevice::setMTU(kMtu);

  s_server = NimBLEDevice::createServer();
  s_server->setCallbacks(&s_server_cb, false);
  s_server->advertiseOnDisconnect(true);

  NimBLEService* svc = s_server->createService(kSvc);
  s_ecg = svc->createCharacteristic(kEcg, NIMBLE_PROPERTY::NOTIFY);
  s_ecg->setCallbacks(&s_ecg_cb);
  s_status = svc->createCharacteristic(kStatus, NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ);
  NimBLECharacteristic* ctrl =
      svc->createCharacteristic(kCtrl, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR, kCtrlMaxLen);
  ctrl->setCallbacks(&s_ctrl_cb);
  s_info = svc->createCharacteristic(kInfo, NIMBLE_PROPERTY::READ, 256);
  s_aux = svc->createCharacteristic(kAux, NIMBLE_PROPERTY::NOTIFY, 32);
  refresh_info();  // NimBLE 2.x starts the service when advertising starts

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setName(device_info::ble_name());
  adv->addServiceUUID(kSvc);
  adv->enableScanResponse(true);
  adv->setPreferredParams(6, 12);
  return adv->start();
}

bool ready_for_data() {
  return g_state.ble_connected && g_state.ble_subscribed && g_state.streaming;
}

bool send_ecg(const uint8_t* p, size_t n) {
  if (!ready_for_data()) return false;
  return s_ecg->notify(p, n);
}

void send_status(const uint8_t* p, size_t n) {
  s_status->setValue(p, n);
  if (g_state.ble_connected) s_status->notify();
}

void refresh_info() {
  char buf[256];
  const size_t n = device_info::json(buf, sizeof buf);
  if (s_info && n) s_info->setValue(reinterpret_cast<const uint8_t*>(buf), n);
}

void send_aux(const uint8_t* p, size_t n) {
  if (s_aux && g_state.ble_connected) s_aux->notify(p, n);
}

void poll_rssi() {
  const uint16_t h = s_conn;
  if (h == BLE_HS_CONN_HANDLE_NONE) return;
  int8_t rssi = 0;
  if (ble_gap_conn_rssi(h, &rssi) == 0) g_state.rssi_dbm = rssi;
}

}  // namespace ble_link
#endif
