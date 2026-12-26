/*
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "link_scene.h"
#include <array>
#include <cstdint>
#include <mooncake_ui/render/compositor.h>
#include <mooncake_ui/render/software_rasterizer.h>
#include <vector>

namespace view {

class LinkView {
public:
    LinkView();
    int update(const LinkScene& scene);   // returns LinkAction

private:
    static constexpr int16_t StripRows = 16;
    void render(const LinkScene& scene);

    bool _touch_down  = false;
    int _down_x       = 0, _down_y = 0;
    int _pending      = kLinkNone;
    bool _drawn_valid = false;
    LinkScene _drawn{};

    const mcui::render::DisplayCaps _caps;
    std::vector<uint16_t> _strip;
    std::array<mcui::render::DrawCmd, LinkSceneCommands> _commands{};
    std::array<mcui::render::DrawCmd, LinkSceneCommands> _previous{};
    mcui::render::DisplayList _list;
    mcui::render::SoftwareRasterizer _rasterizer;
    mcui::render::Compositor _compositor;
};

}  // namespace view
