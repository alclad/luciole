#pragma once

// Backend-neutral xdg_positioner placement math. Wayland delegates placement to the
// compositor's positioner; this mirrors the xdg-shell algorithm for backends that must
// place popups themselves (X11). All coordinates are parent-surface-local.

#include <cstdint>

namespace display {

  struct PositionerInput {
    std::int32_t anchorX, anchorY, anchorWidth, anchorHeight;
    std::uint32_t width, height;           // popup size
    std::uint32_t anchor, gravity;          // XDG_POSITIONER_ANCHOR_* / GRAVITY_* values
    std::uint32_t constraintAdjustment;     // bitmask SLIDE_X/SLIDE_Y/FLIP_X/FLIP_Y
    std::int32_t offsetX, offsetY;
    std::int32_t parentWidth, parentHeight; // 0 = unconstrained
  };

  struct PositionerResult {
    std::int32_t x, y;
  };

  // Computes the popup's top-left position from the anchor rectangle, anchor/gravity
  // enums and offset, then applies constraint adjustments against the parent bounds
  // in xdg-shell order: flip_x, flip_y, slide_x, slide_y. Flip inverts the anchor and
  // gravity on the constrained axis and recomputes from the original anchor rectangle
  // and offset; a flip that lands constrained again is reverted. Slide clamps the
  // popup into the parent bounds (a popup larger than the parent aligns to 0).
  PositionerResult computePopupPosition(const PositionerInput& in);

} // namespace display
