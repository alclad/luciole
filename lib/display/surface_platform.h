#pragma once

#include "display/handles.h"
#include "display/input_rect.h"
#include "display/native_window.h"

#include <cstdint>
#include <vector>

class Surface;

// Per-surface backend seam. Surface owns the backend-neutral scheduling core
// (dirty queues, frame work, render pacing intent); the platform owns every
// display-server object and protocol call for one surface.
class SurfacePlatform {
public:
  virtual ~SurfacePlatform() = default;

  // Creates the native surface and its scale protocol objects. Returns false on failure.
  virtual bool create() = 0;
  // Destroys scale protocol objects and the native surface. The frame callback must already be
  // discarded and the render target destroyed before this runs.
  virtual void destroy() = 0;

  virtual display::SurfaceHandle surfaceHandle() const noexcept = 0;
  virtual display::NativeWindow nativeWindow() const noexcept = 0;

  // Frame pacing. requestFrame arms one frame completion; when it fires the platform calls
  // Surface::frameDone(). hasPendingFrame reports an in-flight completion.
  virtual void requestFrame() = 0;
  virtual bool hasPendingFrame() const noexcept = 0;
  virtual void discardPendingFrame() = 0;
  // State-only commit that activates a pending frame without repainting (animation idle loop).
  virtual void commitState() = 0;
  // Called by Surface right after a frame is rendered/presented. Wayland: no-op (the wl frame
  // callback drives completion). X11: schedules frameDone() on a frame-budget timer.
  virtual void presented() {}

  virtual void setInputRegion(const std::vector<InputRect>& rects) = 0;
  virtual void setOpaque(bool opaque) = 0;

  // Fractional-scale support: true when both fractional-scale and viewport objects are active.
  virtual bool supportsFractionalScale() const noexcept = 0;
  virtual void applyScaleState(std::uint32_t width, std::uint32_t height, std::int32_t bufferScale) = 0;
  virtual void applyViewportSource(
      std::uint32_t bufferWidth, std::uint32_t bufferHeight, std::uint32_t logicalWidth, std::uint32_t logicalHeight,
      std::uint32_t scaleNumerator
  ) = 0;
  virtual void clearViewportSource() = 0;
};
