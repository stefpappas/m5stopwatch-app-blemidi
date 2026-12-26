/*
 * SPDX-License-Identifier: MIT
 */
#include "view.h"
#include <hal/hal.h>

namespace {
constexpr auto BackgroundColor = mcui::render::Color::FromHex(0x070b14);

bool same_scene(const view::LinkScene& a, const view::LinkScene& b)
{
    return a.bt_on == b.bt_on && a.advertising == b.advertising && a.connected == b.connected;
}
}  // namespace

namespace view {

LinkView::LinkView()
    : _caps(GetHAL().getMooncakeDisplay().Caps()),
      _strip(_caps.width * StripRows),
      _list(_commands.data(), _commands.size()),
      _compositor(GetHAL().getMooncakeDisplay(), _rasterizer,
                  {.mode              = mcui::render::RenderMode::kPartialStrip,
                   .primary_surface   = {_strip.data(), _caps.width, StripRows, _caps.width, _caps.format},
                   .prev_cmd_storage  = _previous.data(),
                   .prev_cmd_capacity = _previous.size(),
                   .clear_color       = BackgroundColor})
{
}

int LinkView::update(const LinkScene& scene)
{
    if (GetHAL().refreshMooncakeFrameIfNeeded(_compositor)) {
        _touch_down  = false;
        _drawn_valid = false;
    }

    const auto tp   = GetHAL().getTouchPoint();
    const bool down = tp.num > 0;
    if (down && !_touch_down) {
        _touch_down = true;
        _down_x     = tp.x;
        _down_y     = tp.y;
    } else if (!down && _touch_down) {
        _touch_down = false;
        if (link_hit_connect(_down_x, _down_y))
            _pending = kLinkConnect;
        else if (link_hit_bt(_down_x, _down_y))
            _pending = kLinkToggleBt;
    }

    if (!_drawn_valid || !same_scene(scene, _drawn)) {
        render(scene);
        _drawn       = scene;
        _drawn_valid = true;
    }

    const int action = _pending;
    _pending         = kLinkNone;
    return action;
}

void LinkView::render(const LinkScene& scene)
{
    const mcui::render::Rect screen{0, 0, _caps.width, _caps.height};
    _list.Clear();
    mcui::render::Canvas canvas(_list, screen);
    draw_link_scene(canvas, screen, scene);
    _compositor.RenderFrame(_list);
}

}  // namespace view
