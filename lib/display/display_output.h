#pragma once

#include "display/handles.h"
#include "wayland/output_scale.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

struct zxdg_output_v1;

// Neutral per-output description published by the display backend. The name
// stays WaylandOutput for caller compatibility; the xdgOutput field is a
// Wayland-only seam (nullptr under other backends).
struct WaylandOutput {
  std::uint32_t name = 0;
  std::string interfaceName;
  std::string connectorName;
  std::string description;
  // Supplied by an output metadata extension (wl_output has no serial); empty otherwise.
  std::string make;
  std::string model;
  std::string serialNumber;
  std::uint32_t version = 0;
  display::OutputHandle output = nullptr;
  std::int32_t scale = 1;
  std::int32_t width = 0;
  std::int32_t height = 0;
  std::int32_t logicalWidth = 0;
  std::int32_t logicalHeight = 0;
  std::int32_t logicalX = 0;
  std::int32_t logicalY = 0;
  std::int32_t transform = 0;
  // Transform from an output metadata extension, when it publishes one for this output.
  std::optional<std::int32_t> headTransform;
  zxdg_output_v1* xdgOutput = nullptr;
  bool done = false;
  // Fixed scale factor from an output metadata extension (0 == not reported).
  double headScaleFactor = 0.0;
  // Canonical published render scale as a /120 numerator (120 == 1.0). Resolved
  // from metadata scale, then mode/logical ratio, then integer wl_output.scale.
  std::int32_t configuredScaleNumerator = wayland::kScaleNumeratorBase;

  float configuredScale() const noexcept {
    return static_cast<float>(configuredScaleNumerator) / static_cast<float>(wayland::kScaleNumeratorBase);
  }

  std::int32_t effectiveTransform() const noexcept { return headTransform.value_or(transform); }

  std::int32_t effectiveLogicalWidth() const noexcept {
    if (logicalWidth > 0) {
      return logicalWidth;
    }
    if (width <= 0 || scale <= 0) {
      return 0;
    }
    const std::int32_t scaled = width / scale;
    return scaled > 0 ? scaled : 1;
  }

  std::int32_t effectiveLogicalHeight() const noexcept {
    if (logicalHeight > 0) {
      return logicalHeight;
    }
    if (height <= 0 || scale <= 0) {
      return 0;
    }
    const std::int32_t scaled = height / scale;
    return scaled > 0 ? scaled : 1;
  }

  // Logical length in buffer pixels at the configured (possibly fractional) scale.
  std::int32_t toPixels(float logical) const noexcept {
    return static_cast<std::int32_t>(std::ceil(logical * configuredScale()));
  }

  // Displayed (post-transform) pixel size: what a full-output wallpaper buffer covers.
  std::int32_t effectivePixelWidth() const noexcept { return toPixels(static_cast<float>(effectiveLogicalWidth())); }
  std::int32_t effectivePixelHeight() const noexcept { return toPixels(static_cast<float>(effectiveLogicalHeight())); }

  bool hasUsableGeometry() const noexcept { return effectiveLogicalWidth() > 0 && effectiveLogicalHeight() > 0; }
};

// Output metadata an extension publishes per connector name (e.g. from wlr-output-management heads).
struct WaylandOutputMetadata {
  std::string connectorName;
  std::string make;
  std::string model;
  std::string serialNumber;
  // Fixed scale factor (0 == not reported).
  double scaleFactor = 0.0;
  std::optional<std::int32_t> transform;
};
