#pragma once

// Backend-neutral configuration for window/popup roles. Moved verbatim from the
// Wayland role facades (step 6) so per-backend role platforms can share them.

#include <cstdint>
#include <string>

struct ToplevelSurfaceConfig {
  std::uint32_t width = 720;
  std::uint32_t height = 480;
  std::uint32_t minWidth = 0;
  std::uint32_t minHeight = 0;
  std::string title;
  std::string appId;
};

struct PopupSurfaceConfig {
  std::int32_t anchorX = 0;
  std::int32_t anchorY = 0;
  std::int32_t anchorWidth = 1;
  std::int32_t anchorHeight = 1;
  // Parent geometry the popup is constrained against (xdg_positioner.set_parent_size); 0 leaves it unset.
  std::int32_t parentWidth = 0;
  std::int32_t parentHeight = 0;
  std::uint32_t width = 1;
  std::uint32_t height = 1;
  std::uint32_t anchor = 0;
  std::uint32_t gravity = 0;
  std::uint32_t constraintAdjustment = 0;
  std::int32_t offsetX = 0;
  std::int32_t offsetY = 0;
  std::uint32_t serial = 0;
  bool grab = true;
  bool reactive = false;
};
