#pragma once

#include "display/surface_platform.h"

#include <cstdint>

struct wl_callback;
struct wl_output;
struct wl_surface;
struct wp_fractional_scale_v1;
struct wp_viewport;
class WaylandConnection;

class WaylandSurfacePlatform final : public SurfacePlatform {
public:
  WaylandSurfacePlatform(Surface& owner, WaylandConnection& connection);
  ~WaylandSurfacePlatform() override;

  WaylandSurfacePlatform(const WaylandSurfacePlatform&) = delete;
  WaylandSurfacePlatform& operator=(const WaylandSurfacePlatform&) = delete;

  bool create() override;
  void destroy() override;
  display::SurfaceHandle surfaceHandle() const noexcept override;
  display::NativeWindow nativeWindow() const noexcept override;

  void requestFrame() override;
  bool hasPendingFrame() const noexcept override;
  void discardPendingFrame() override;
  void commitState() override;

  void setInputRegion(const std::vector<InputRect>& rects) override;
  void setOpaque(bool opaque) override;

  bool supportsFractionalScale() const noexcept override;
  void applyScaleState(std::uint32_t width, std::uint32_t height, std::int32_t bufferScale) override;
  void applyViewportSource(
      std::uint32_t bufferWidth, std::uint32_t bufferHeight, std::uint32_t logicalWidth, std::uint32_t logicalHeight,
      std::uint32_t scaleNumerator
  ) override;
  void clearViewportSource() override;

private:
  static void handleFrameDone(void* data, wl_callback* callback, std::uint32_t callbackData);
  void initializeScaleProtocol();

  Surface& m_owner;
  WaylandConnection& m_connection;
  wl_surface* m_surface = nullptr;
  wl_callback* m_frameCallback = nullptr;
  wp_viewport* m_viewport = nullptr;
  wp_fractional_scale_v1* m_fractionalScale = nullptr;
  std::int32_t m_viewportSourceWidth = 0;
  std::int32_t m_viewportSourceHeight = 0;
  bool m_opaque = false;
};
