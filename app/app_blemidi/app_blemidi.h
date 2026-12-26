/*
 * SPDX-License-Identifier: MIT
 * BLE-MIDI app for the stock M5StopWatch launcher (ChordMove bridge).
 * Start screen: BLUETOOTH ON/OFF + CONNECT; after the FM-1 links the IMU (CC) screen runs.
 */
#pragma once
#include "../app_imu/view/view.h"
#include "view/view.h"
#include <apps/common/key_manager/key_manager.h>
#include <mooncake.h>
#include <memory>

class AppBleMidi : public mooncake::AppAbility {
public:
    AppBleMidi();
    void onCreate() override;
    void onOpen() override;
    void onRunning() override;
    void onClose() override;

private:
    void do_connect();
    void do_toggle_bt();
    void enter_run();
    void leave_run();
    void send_cc(uint8_t cc, int v);

    std::unique_ptr<view::LinkView> _link_view;
    std::unique_ptr<view::ImuView> _view;
    std::unique_ptr<input::KeyManager> _key_manager;
    uint8_t _last_cc[128] = {};
    bool _bt_on           = true;
    bool _adv             = false;
    bool _connected       = false;
    bool _in_run          = false;
    int _seen_adv         = -999;
    uint32_t _seen_conn   = 0;
    uint32_t _seen_disc   = 0;
    float _yaw            = 0.0f;
    uint32_t _yaw_tick    = 0;
    bool _lock_x          = false;
    bool _lock_y          = false;
    bool _lock_rot        = false;
    bool _touch_down      = false;
    float _hold_x         = 0.0f;
    float _hold_y         = 0.0f;
};
