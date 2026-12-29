#pragma once

#include "app/nameplate_manager_render.h"

namespace hailstone::app {
struct UiHost;
struct PersonalFade {
    nameplates::IdleFade fade;
    bool hovered = false;
};
void draw_nameplate_personal(const UiHost&, PersonalFade&);
}
