/*
 * SPDX-License-Identifier: MIT
 * BLE-MIDI app: M5Stack StopWatch (BMI270) -> standard BLE-MIDI peripheral "StopWatch MIDI".
 * Start screen: BLUETOOTH ON/OFF + CONNECT (advertising); on a link the IMU screen sends
 * six axis CCs (all learnable): 74 tilt X, 71 tilt Y (inverted), 73 tilt Z (64 = flat),
 * 75 twist gyro Z, 76 pitch rate gyro X, 77 roll rate gyro Y (no compass CC: the BMM150 aux
 * path froze the I2C bus and was reverted). A CC is sent only when its
 * value moves by 2+ counts (dead band): silent at rest, so MIDI LEARN captures the axis you move.
 * Run screen controls: left button (A) locks the Y axis, right button (B) locks the X axis,
 * a tap on the screen locks / unlocks the rotation CCs (75, 76, 77) — the locked axis holds its
 * last value (and its ball position), everything else keeps streaming.
 * Uses ESP-IDF NimBLE (enabled in sdkconfig.defaults).
 */
#include "app_blemidi.h"
#include <icon_blemidi.h>
#include <hal/hal.h>
#include <mooncake.h>
#include <mooncake_log.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "esp_log.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include <apps/common/ble/ble_shared.h>

// BLE-MIDI service 03B80E5A-EDE8-4B33-A751-6CE34EC4C700 / MIDI I/O 7772E5DB-3868-4112-A1A9-F2669D106BF3,
// least significant octet first (the order ble_uuid_flat emits). The first version had both wrong
// (0x34 for 0xE3, 0x5a 0x08 0xa7 ... for 0xf3 0x6b ...): centrals found no BLE-MIDI service.
static const ble_uuid128_t s_svc_uuid = BLE_UUID128_INIT(0x00, 0xc7, 0xc4, 0x4e, 0xe3, 0x6c, 0x51, 0xa7,
                                                          0x33, 0x4b, 0xe8, 0xed, 0x5a, 0x0e, 0xb8, 0x03);
static const ble_uuid128_t s_chr_uuid = BLE_UUID128_INIT(0xf3, 0x6b, 0x10, 0x9d, 0x66, 0xf2, 0xa9, 0xa1,
                                                          0x12, 0x41, 0x68, 0x38, 0xdb, 0xe5, 0x72, 0x77);
static const ble_uuid16_t s_cccd_uuid = BLE_UUID16_INIT(0x2902);

static uint16_t s_val_handle            = 0;
static uint16_t s_conn_handle           = BLE_HS_CONN_HANDLE_NONE;
static volatile bool s_subscribed       = false;
static volatile bool s_started          = false;
static volatile bool s_adv_wanted       = false;   // CONNECT pressed (advertising wanted)
static volatile bool s_link_up          = false;   // a central is connected
// (no logging in the NimBLE callbacks: mclog + fmt overflowed the 4 KiB nimble_host task; the app logs the events)
static volatile int s_last_adv_rc       = -999;
static volatile uint32_t s_conn_count   = 0, s_disc_count = 0;
static volatile int s_last_disc_reason  = 0, s_last_conn_status = 0;
static uint32_t s_tx_ms = 0;   // CC send throttle (one burst per 15 ms: ~66 Hz per CC, far less radio + NimBLE log load)
static uint8_t s_own_addr_type;

static int chr_access(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_DSC) {
        uint8_t v = 0;
        if (os_mbuf_copydata(ctxt->om, 0, 1, &v) == 0) s_subscribed = (v & 1) != 0;
    }
    return 0;
}

static struct ble_gatt_dsc_def s_dscs[] = {
    {.uuid = &s_cccd_uuid.u, .att_flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE, .access_cb = chr_access},
    {0},
};
static const struct ble_gatt_chr_def s_chrs[] = {
    {.uuid = &s_chr_uuid.u,
     .access_cb = chr_access,
     .descriptors = s_dscs,
     .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_NOTIFY,
     .val_handle = &s_val_handle},
    {0},
};
static const struct ble_gatt_svc_def s_svcs[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &s_svc_uuid.u, .characteristics = s_chrs},
    {0},
};

static void derive_addr(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own_addr_type);
}

static int gap_event(struct ble_gap_event *event, void *arg);

static void advertise(void)
{
    if (!s_adv_wanted || s_conn_handle != BLE_HS_CONN_HANDLE_NONE || ble_gap_adv_active()) return;
    struct ble_gap_adv_params hp = {};
    struct ble_hs_adv_fields fields = {};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (const uint8_t *)"StopWatch MIDI";
    fields.name_len = strlen((const char *)fields.name);
    fields.name_is_complete = 1;
    ble_gap_adv_set_fields(&fields);
    // scan response: the BLE-MIDI service UUID (does not fit in the 31-octet advertising area with the name)
    struct ble_hs_adv_fields rsp = {};
    rsp.uuids128 = &s_svc_uuid;
    rsp.num_uuids128 = 1;
    rsp.uuids128_is_complete = 1;
    ble_gap_adv_rsp_set_fields(&rsp);
    hp.conn_mode = BLE_GAP_CONN_MODE_UND;
    hp.disc_mode = BLE_GAP_DISC_MODE_GEN;
    s_last_adv_rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &hp, gap_event, NULL);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0) {
                s_conn_handle = event->connect.conn_handle;
                s_link_up     = true;
                s_conn_count++;
            } else {
                s_last_conn_status = event->connect.status;
                advertise();
            }
            return 0;
        case BLE_GAP_EVENT_DISCONNECT:
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            s_subscribed  = false;
            s_link_up         = false;
            s_last_disc_reason = event->disconnect.reason;
            s_disc_count++;
            advertise();
            return 0;
        case BLE_GAP_EVENT_ADV_COMPLETE:
            advertise();
            return 0;
        case BLE_GAP_EVENT_SUBSCRIBE:
            s_subscribed = event->subscribe.cur_notify != 0;
            return 0;
        default:
            return 0;
    }
}

static void on_sync(void)
{
    derive_addr();
    advertise();
}
static void on_reset(int reason)
{
    (void)reason;
}
static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void midi_ble_start(void)
{
    if (s_started) return;
    // the NimBLE host logs every GATT procedure (a notify is two INFO lines): at IMU rates that is a flood
    esp_log_level_set("NimBLE", ESP_LOG_WARN);
    if (ble_shared::nimble_inited) {
        // NimBLE was already brought up by another app (e.g. PICS scanner).
        ble_gatts_count_cfg(s_svcs);
        ble_gatts_add_svcs(s_svcs);
        ble_svc_gap_device_name_set("StopWatch MIDI");
        s_started = true;
        if (ble_hs_synced()) {
            derive_addr();
            advertise();
        }
        return;
    }
    nimble_port_init();
    ble_shared::nimble_inited = true;
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_gatts_count_cfg(s_svcs);
    ble_gatts_add_svcs(s_svcs);
    ble_svc_gap_device_name_set("StopWatch MIDI");
    nimble_port_freertos_init(host_task);
    s_started = true;
}

static void midi_ble_adv(int on)
{
    s_adv_wanted = on != 0;
    if (!s_started || !ble_hs_synced()) return;
    if (s_adv_wanted) {
        if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE) advertise();
    } else if (ble_gap_adv_active()) {
        ble_gap_adv_stop();
    }
}

static void midi_ble_off(void)
{
    s_adv_wanted = false;
    if (!s_started || !ble_hs_synced()) return;
    if (ble_gap_adv_active()) ble_gap_adv_stop();
    if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(s_conn_handle, 0x13);
}

static void midi_ble_cc(uint8_t cc, uint8_t val)
{
    if (!s_started || s_conn_handle == BLE_HS_CONN_HANDLE_NONE || !s_subscribed) return;
    uint16_t ts = (uint16_t)(xTaskGetTickCount() & 0x1FFF);
    uint8_t pkt[5] = {(uint8_t)(0x80 | ((ts >> 7) & 0x3F)), (uint8_t)(0x80 | (ts & 0x7F)), 0xB0, cc, val};
    struct os_mbuf *om = ble_hs_mbuf_from_flat(pkt, sizeof(pkt));
    if (om) ble_gatts_notify_custom(s_conn_handle, s_val_handle, om);
}

static int bipolar_cc(float v, float span)   /* 64 at rest, 0..127 over +-span */
{
    float x = v / span;
    if (x > 1.0f) x = 1.0f;
    if (x < -1.0f) x = -1.0f;
    return 64 + (int)std::lround(x * 63.0f);
}

AppBleMidi::AppBleMidi()
{
    setAppInfo().name = "BLE MIDI";
    setAppInfo().icon = const_cast<mcui::render::SurfaceView *>(&stopwatch_assets::icon_blemidi);
}

void AppBleMidi::onCreate()
{
    mclog::tagInfo(getAppInfo().name, "on create");
}

void AppBleMidi::onOpen()
{
    mclog::tagInfo(getAppInfo().name, "on open (BLE-MIDI)");
    esp_log_level_set("NimBLE", ESP_LOG_WARN);
    _key_manager = std::make_unique<input::KeyManager>();
    _link_view   = std::make_unique<view::LinkView>();
    _bt_on       = true;
    _adv         = false;
    _connected   = false;
    _in_run      = false;
}

void AppBleMidi::do_connect()
{
    if (!_bt_on) _bt_on = true;
    if (!_adv) {
        midi_ble_start();
        midi_ble_adv(1);
        _adv = true;
        mclog::tagInfo(getAppInfo().name, "advertising as StopWatch MIDI");
    } else {
        midi_ble_adv(0);
        _adv = false;
    }
}

void AppBleMidi::do_toggle_bt()
{
    if (_bt_on) {
        _bt_on = false;
        _adv   = false;
        midi_ble_off();
        mclog::tagInfo(getAppInfo().name, "bluetooth off");
    } else {
        _bt_on = true;
        mclog::tagInfo(getAppInfo().name, "bluetooth on");
    }
}

void AppBleMidi::enter_run()
{
    _in_run    = true;
    _connected = true;
    std::memset(_last_cc, 0xFF, sizeof(_last_cc));   // 0xFF = nothing sent yet
    GetHAL().invalidateMooncakeFrame();
    _yaw       = 0.0f;
    _yaw_tick  = GetHAL().millis();
    _lock_x    = false;
    _lock_y    = false;
    _lock_rot  = false;
    _touch_down = false;
    _hold_x    = 0.0f;
    _hold_y    = 0.0f;
    _view = std::make_unique<view::ImuView>();
    _view->setTapToggleReadings(false);   // the tap locks / unlocks the rotation CCs instead
    mclog::tagInfo(getAppInfo().name, "link up: IMU / CC screen");
}

void AppBleMidi::leave_run()
{
    _in_run = false;
    _view.reset();
    GetHAL().invalidateMooncakeFrame();
}

void AppBleMidi::send_cc(uint8_t cc, int v)
{
    v = v < 0 ? 0 : (v > 127 ? 127 : v);
    if (_last_cc[cc] != 0xFF && std::abs(v - (int)_last_cc[cc]) < 2) return;   // dead band: quiet at rest
    _last_cc[cc] = (uint8_t)v;
    midi_ble_cc(cc, (uint8_t)v);
}

void AppBleMidi::onRunning()
{
    if (_key_manager->update() == input::KeyEvent::GoHome) {
        close();
        return;
    }
    _connected = s_link_up;
    if (s_last_adv_rc != _seen_adv) {
        _seen_adv = s_last_adv_rc;
        mclog::tagInfo(getAppInfo().name, "adv start rc={}", _seen_adv);
    }
    if (s_conn_count != _seen_conn) {
        _seen_conn = s_conn_count;
        mclog::tagInfo(getAppInfo().name, "connected handle={}", int(s_conn_handle));
    }
    if (s_disc_count != _seen_disc) {
        _seen_disc = s_disc_count;
        mclog::tagInfo(getAppInfo().name, "disconnected reason={}", s_last_disc_reason);
    }

    if (!_in_run) {
        if (GetHAL().btnA.wasPressed()) do_connect();
        else if (GetHAL().btnB.wasPressed()) do_toggle_bt();

        view::LinkScene sc;
        sc.bt_on       = _bt_on;
        sc.advertising = _adv && !_connected;
        sc.connected   = _connected;
        const int act  = _link_view->update(sc);
        if (act == view::kLinkConnect) do_connect();
        else if (act == view::kLinkToggleBt) do_toggle_bt();

        if (_connected && _bt_on) enter_run();
        return;
    }

    if (!_connected) {
        leave_run();
        return;
    }
    if (!_view) return;

    // left button (A): lock / unlock Y;  right button (B): lock / unlock X
    if (GetHAL().btnA.wasPressed()) {
        _lock_y = !_lock_y;
        mclog::tagInfo(getAppInfo().name, "lock y={}", _lock_y);
    }
    if (GetHAL().btnB.wasPressed()) {
        _lock_x = !_lock_x;
        mclog::tagInfo(getAppInfo().name, "lock x={}", _lock_x);
    }
    // tap the screen: lock / unlock the rotation CCs (75, 76, 77)
    if (GetHAL().getTouchPoint().num > 0) {
        _touch_down = true;
    } else if (_touch_down) {
        _touch_down = false;
        _lock_rot   = !_lock_rot;
        mclog::tagInfo(getAppInfo().name, "lock rot={}", _lock_rot);
    }

    GetHAL().updateImuData();
    const auto d = GetHAL().getImuData();
    const float ax = _lock_x ? _hold_x : (_hold_x = d.accelX);   // locked axis holds its last reading
    const float ay = _lock_y ? _hold_y : (_hold_y = d.accelY);

    const uint32_t now_ms = (uint32_t)(xTaskGetTickCount() * 1000u / configTICK_RATE_HZ);
    if (now_ms - s_tx_ms >= 15u) {
        s_tx_ms = now_ms;
        if (!_lock_x) send_cc(74, bipolar_cc(d.accelX, 0.65f));                    // X tilt
        if (!_lock_y) send_cc(71, 127 - bipolar_cc(d.accelY, 0.65f));              // Y tilt, inverted
        send_cc(73, 64 + (int)std::lround((d.accelZ - 1.0f) * 63.0f));             // Z tilt, 64 = flat
        if (!_lock_rot) {
            send_cc(75, bipolar_cc(d.gyroZ, 360.0f));                     // twist (yaw rate)
            send_cc(76, bipolar_cc(d.gyroX, 360.0f));                     // pitch rate
            send_cc(77, bipolar_cc(d.gyroY, 360.0f));                     // roll rate
        }
    }

    {
        static uint32_t dbg_ms = 0;
        if (now_ms - dbg_ms >= 2000u) {   // 2 s diagnostics line: accel / gyro
            dbg_ms = now_ms;
            mclog::tagInfo(getAppInfo().name, "a=({:.2f},{:.2f},{:.2f}) g=({:.0f},{:.0f},{:.0f})",
                           d.accelX, d.accelY, d.accelZ, d.gyroX, d.gyroY, d.gyroZ);
        }
    }

    const uint32_t tick = GetHAL().millis();
    float dt = float(tick - _yaw_tick) / 1000.0f;
    if (dt <= 0.0f) dt = 0.016f;
    if (dt > 0.2f) dt = 0.2f;
    _yaw_tick = tick;
    if (!_lock_rot) {
        _yaw += d.gyroZ * dt;   // rotation about the vertical: the orbit ball turns as the watch is turned
        if (_yaw >= 360.0f || _yaw <= -360.0f) _yaw = std::fmod(_yaw, 360.0f);
    }

    _view->setBallOffset(ax, ay);
    _view->setBallSize(std::fmin(1.0f, std::sqrt(d.gyroX * d.gyroX + d.gyroY * d.gyroY + d.gyroZ * d.gyroZ) / 180.0f));
    _view->setOrbitBallAngle(_yaw);
    _view->setAccelLabelValues(ax, ay, d.accelZ);
    _view->update();
}

void AppBleMidi::onClose()
{
    mclog::tagInfo(getAppInfo().name, "on close");
    midi_ble_off();
    _adv    = false;
    _in_run = false;
    _view.reset();
    _link_view.reset();
    _key_manager.reset();
    GetHAL().invalidateMooncakeFrame();
}
