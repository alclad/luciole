#pragma once

#include "core/timer_manager.h"
#include "display/surface_platform.h"

#include <xcb/xcb.h>

#include <cstdint>
#include <vector>

class Surface;
class X11DisplayBackend;

// X11 surface platform: one xcb window per Surface. Frame pacing replaces the
// wl_surface.frame callback with a one-shot frame-budget timer fired from the
// main loop (never re-entrantly inside render()). Scale is fixed at 1.0.
class X11SurfacePlatform final : public SurfacePlatform {
public:
  X11SurfacePlatform(Surface& owner, X11DisplayBackend& backend);
  ~X11SurfacePlatform() override;

  X11SurfacePlatform(const X11SurfacePlatform&) = delete;
  X11SurfacePlatform& operator=(const X11SurfacePlatform&) = delete;

  bool create() override;
  void destroy() override;

  display::SurfaceHandle surfaceHandle() const noexcept override;
  display::NativeWindow nativeWindow() const noexcept override;

  void requestFrame() override;
  bool hasPendingFrame() const noexcept override;
  void discardPendingFrame() override;
  void commitState() override;
  void presented() override;

  void setInputRegion(const std::vector<InputRect>& rects) override;
  void setOpaque(bool opaque) override;

  bool supportsFractionalScale() const noexcept override;
  void applyScaleState(std::uint32_t width, std::uint32_t height, std::int32_t bufferScale) override;
  void applyViewportSource(
      std::uint32_t bufferWidth, std::uint32_t bufferHeight, std::uint32_t logicalWidth, std::uint32_t logicalHeight,
      std::uint32_t scaleNumerator
  ) override;
  void clearViewportSource() override;

  xcb_window_t window() const noexcept { return m_window; }
  Surface& owner() const noexcept { return m_owner; }

private:
  void armFrameTimer();

  Surface& m_owner;
  X11DisplayBackend& m_backend;
  xcb_window_t m_window = 0;
  bool m_framePending = false;
  Timer m_frameTimer;
};
