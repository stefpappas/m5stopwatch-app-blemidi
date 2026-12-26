/*
 * SPDX-License-Identifier: MIT
 * BLE-MIDI start screen: BLUETOOTH ON/OFF + CONNECT (the IMU / CC screen follows once the FM-1 is linked).
 */
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <UiMontserrat24.h>
#include <UiMontserrat28.h>
#include <mooncake_ui/render/canvas.h>

namespace view {

enum LinkAction : int {
    kLinkNone     = 0,
    kLinkConnect  = 1,   // CONNECT button: start advertising / cancel it
    kLinkToggleBt = 2,   // BLUETOOTH row: on <-> off
};

// touch zones (466 px display)
inline constexpr int LinkRowX0 = 80, LinkRowX1 = 386;
inline constexpr int LinkRowY0 = 166, LinkRowY1 = 250;
inline constexpr int LinkBtnX0 = 80, LinkBtnX1 = 386;
inline constexpr int LinkBtnY0 = 262, LinkBtnY1 = 358;

inline bool link_hit_bt(int x, int y)
{
    return x >= LinkRowX0 && x <= LinkRowX1 && y >= LinkRowY0 && y <= LinkRowY1;
}
inline bool link_hit_connect(int x, int y)
{
    return x >= LinkBtnX0 && x <= LinkBtnX1 && y >= LinkBtnY0 && y <= LinkBtnY1;
}

struct LinkScene {
    bool bt_on       = true;
    bool advertising = false;
    bool connected   = false;
};

inline constexpr int LinkSceneCommands = 32;

inline void draw_link_scene(mcui::render::Canvas& canvas, const mcui::render::Rect& screen, const LinkScene& sc)
{
    using namespace mcui::render;

    constexpr auto Bg     = Color::FromHex(0x070b14);
    constexpr auto Card   = Color::FromHex(0x0d1524);
    constexpr auto CardEd = Color::FromHex(0x1a2940);
    constexpr auto Text   = Color::FromHex(0xf1f5ff);
    constexpr auto Dim    = Color::FromHex(0x7c8ea3);
    constexpr auto Accent = Color::FromHex(0x38bdf8);
    constexpr auto Green  = Color::FromHex(0x32d74b);
    constexpr auto Amber  = Color::FromHex(0xfbbf24);
    constexpr auto Red    = Color::FromHex(0xff453a);

    const int cx = screen.x + screen.width / 2;

    canvas.FillRect(0, screen, Bg);

    // Title.
    const char* title = "BLE MIDI";
    const auto ts     = UiMontserrat28.MeasureText(title, std::strlen(title));
    canvas.Text(1, {int16_t(cx - ts.width / 2), 62}, title, UiMontserrat28, Text);

    // Status pill.
    const char* status = "STANDBY";
    auto scol          = Dim;
    if (!sc.bt_on) {
        status = "BT OFF";
        scol   = Red;
    } else if (sc.connected) {
        status = "CONNECTED";
        scol   = Green;
    } else if (sc.advertising) {
        status = "ADVERTISING";
        scol   = Amber;
    }
    canvas.RoundRect(2, {int16_t(cx - 110), 112, 220, 42}, 21, Card);
    const auto ss = UiMontserrat24.MeasureText(status, std::strlen(status));
    canvas.Text(3, {int16_t(cx - ss.width / 2), 119}, status, UiMontserrat24, scol);

    // BLUETOOTH row: label + pill switch.
    canvas.RoundRect(4, {LinkRowX0, LinkRowY0, LinkRowX1 - LinkRowX0, LinkRowY1 - LinkRowY0},
                     (LinkRowY1 - LinkRowY0) / 2, Card);
    const char* bl = "BLUETOOTH";
    canvas.Text(5, {LinkRowX0 + 24, LinkRowY0 + 25}, bl, UiMontserrat24, sc.bt_on ? Text : Dim);
    const int sw_x = LinkRowX1 - 96, sw_y = LinkRowY0 + 20, sw_w = 76, sw_h = 40;
    canvas.RoundRect(6, {int16_t(sw_x), int16_t(sw_y), sw_w, sw_h}, sw_h / 2, sc.bt_on ? Accent : CardEd);
    const int knob = sw_y + sw_h / 2;
    canvas.RoundRect(7, {int16_t(sc.bt_on ? sw_x + sw_w - 20 : sw_x + 20), int16_t(knob), 40, 40}, 20, Text);

    // CONNECT / CANCEL button.
    const bool can_connect = sc.bt_on;
    const char* blabel     = sc.advertising ? "CANCEL" : "CONNECT";
    const auto blc         = sc.advertising ? Text : (can_connect ? Text : Dim);
    canvas.RoundRect(8, {LinkBtnX0, LinkBtnY0, LinkBtnX1 - LinkBtnX0, LinkBtnY1 - LinkBtnY0},
                     (LinkBtnY1 - LinkBtnY0) / 2, can_connect ? Accent : CardEd);
    const auto bs = UiMontserrat28.MeasureText(blabel, std::strlen(blabel));
    canvas.Text(9, {int16_t(cx - bs.width / 2), LinkBtnY0 + 30}, blabel, UiMontserrat28,
                can_connect ? (sc.advertising ? Text : Color::FromHex(0x070b14)) : Dim);

    // Hint.
    const char* hint = "A CONNECT  B BT";
    const auto hs    = UiMontserrat24.MeasureText(hint, std::strlen(hint));
    canvas.Text(10, {int16_t(cx - hs.width / 2), 384}, hint, UiMontserrat24, Dim);
}

}  // namespace view
