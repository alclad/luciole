#include "wayland/wayland_surface_platform.h"

#include "core/log.h"
#include "fractional-scale-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "wayland/handle_cast.h"
#include "wayland/surface.h"
#include "wayland/wayland_connection.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

  constexpr Logger kLog("surface");
  constexpr std::uint32_t kFractionalScaleDenominator = 120U;

  void surfaceEnter(void* data, wl_surface* surface, wl_output* output) {
    auto* self = static_cast<Surface*>(data);
    self->onSurfaceOutputEnter(wayland::toSurfaceHandle(surface), wayland::toOutputHandle(output));
  }

  void surfaceLeave(void* data, wl_surface* surface, wl_output* output) {
    auto* self = static_cast<Surface*>(data);
    self->onSurfaceOutputLeave(wayland::toSurfaceHandle(surface), wayland::toOutputHandle(output));
  }

  const wl_surface_listener kSurfaceListener = {
      .enter = surfaceEnter,
      .leave = surfaceLeave,
      .preferred_buffer_scale = nullptr,
      .preferred_buffer_transform = nullptr,
  };

  void preferredFractionalScale(void* data, wp_fractional_scale_v1* /*fractionalScale*/, std::uint32_t scale) {
    auto* self = static_cast<Surface*>(data);
    self->onPreferredFractionalScale(scale);
  }

  const wp_fractional_scale_v1_listener kFractionalScaleListener = {
      .preferred_scale = preferredFractionalScale,
  };

} // namespace

WaylandSurfacePlatform::WaylandSurfacePlatform(Surface& owner, WaylandConnection& connection)
    : m_owner(owner), m_connection(connection) {}

WaylandSurfacePlatform::~WaylandSurfacePlatform() { destroy(); }

bool WaylandSurfacePlatform::create() {
  m_surface = wl_compositor_create_surface(m_connection.compositor());
  if (m_surface == nullptr) {
    return false;
  }
  wl_surface_add_listener(m_surface, &kSurfaceListener, &m_owner);
  initializeScaleProtocol();
  return true;
}

void WaylandSurfacePlatform::destroy() {
  if (m_fractionalScale != nullptr) {
    wp_fractional_scale_v1_destroy(m_fractionalScale);
    m_fractionalScale = nullptr;
  }
  if (m_viewport != nullptr) {
    wp_viewport_destroy(m_viewport);
    m_viewport = nullptr;
    m_viewportSourceWidth = 0;
    m_viewportSourceHeight = 0;
  }
  if (m_surface != nullptr) {
    wl_surface_destroy(m_surface);
    m_surface = nullptr;
    m_opaque = false;
  }
}

display::SurfaceHandle WaylandSurfacePlatform::surfaceHandle() const noexcept {
  return wayland::toSurfaceHandle(m_surface);
}

display::NativeWindow WaylandSurfacePlatform::nativeWindow() const noexcept {
  return display::NativeWindow{.kind = display::NativeWindowKind::Wayland, .wlSurface = m_surface};
}

void WaylandSurfacePlatform::handleFrameDone(void* data, wl_callback* callback, std::uint32_t /*callbackData*/) {
  auto* self = static_cast<WaylandSurfacePlatform*>(data);
  if (callback != nullptr) {
    wl_callback_destroy(callback);
  }
  self->m_frameCallback = nullptr;
  self->m_owner.frameDone();
}

void WaylandSurfacePlatform::requestFrame() {
  if (m_surface == nullptr) {
    return;
  }
  m_frameCallback = wl_surface_frame(m_surface);
  if (m_frameCallback != nullptr) {
    static const wl_callback_listener kFrameListener = {.done = &WaylandSurfacePlatform::handleFrameDone};
    wl_callback_add_listener(m_frameCallback, &kFrameListener, this);
  }
}

bool WaylandSurfacePlatform::hasPendingFrame() const noexcept { return m_frameCallback != nullptr; }

void WaylandSurfacePlatform::discardPendingFrame() {
  if (m_frameCallback != nullptr) {
    wl_callback_destroy(m_frameCallback);
    m_frameCallback = nullptr;
  }
}

void WaylandSurfacePlatform::commitState() {
  if (m_surface != nullptr) {
    wl_surface_commit(m_surface);
  }
}

void WaylandSurfacePlatform::setInputRegion(const std::vector<InputRect>& rects) {
  if (m_surface == nullptr) {
    return;
  }
  wl_region* region = wl_compositor_create_region(m_connection.compositor());
  if (region == nullptr) {
    return;
  }
  for (const auto& r : rects) {
    wl_region_add(region, r.x, r.y, r.width, r.height);
  }
  wl_surface_set_input_region(m_surface, region);
  wl_region_destroy(region);
}

void WaylandSurfacePlatform::setOpaque(bool opaque) {
  if (m_surface == nullptr || m_opaque == opaque) {
    return;
  }
  if (!opaque) {
    wl_surface_set_opaque_region(m_surface, nullptr);
    m_opaque = false;
    return;
  }
  wl_region* region = wl_compositor_create_region(m_connection.compositor());
  if (region == nullptr) {
    return;
  }
  // The compositor clips the region to the surface, so it stays valid across resizes.
  wl_region_add(region, 0, 0, std::numeric_limits<std::int32_t>::max(), std::numeric_limits<std::int32_t>::max());
  wl_surface_set_opaque_region(m_surface, region);
  wl_region_destroy(region);
  m_opaque = true;
}

bool WaylandSurfacePlatform::supportsFractionalScale() const noexcept {
  return m_fractionalScale != nullptr && m_viewport != nullptr;
}

void WaylandSurfacePlatform::initializeScaleProtocol() {
  if (m_surface == nullptr || !m_connection.hasFractionalScale()) {
    return;
  }
  auto* viewporter = m_connection.viewporter();
  auto* fractionalScaleManager = m_connection.fractionalScaleManager();
  if (viewporter == nullptr || fractionalScaleManager == nullptr) {
    return;
  }
  m_viewport = wp_viewporter_get_viewport(viewporter, m_surface);
  m_fractionalScale = wp_fractional_scale_manager_v1_get_fractional_scale(fractionalScaleManager, m_surface);
  if (m_fractionalScale != nullptr) {
    wp_fractional_scale_v1_add_listener(m_fractionalScale, &kFractionalScaleListener, &m_owner);
  }
  // Fractional-scale-v1 requires wl_surface buffer scale to remain 1; viewport
  // destination keeps the surface-local size equal to the role configure size.
  wl_surface_set_buffer_scale(m_surface, 1);
}

void WaylandSurfacePlatform::applyScaleState(std::uint32_t width, std::uint32_t height, std::int32_t bufferScale) {
  if (m_surface == nullptr) {
    return;
  }
  if (supportsFractionalScale()) {
    wl_surface_set_buffer_scale(m_surface, 1);
    if (width > 0 && height > 0) {
      constexpr auto kMaxViewportExtent = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
      if (width > kMaxViewportExtent || height > kMaxViewportExtent) {
        kLog.warn("skipping viewport destination with out-of-range size {}x{}", width, height);
      } else {
        wp_viewport_set_destination(m_viewport, static_cast<std::int32_t>(width), static_cast<std::int32_t>(height));
      }
    }
    return;
  }
  wl_surface_set_buffer_scale(m_surface, std::max(1, bufferScale));
}

void WaylandSurfacePlatform::applyViewportSource(
    std::uint32_t bufferWidth, std::uint32_t bufferHeight, std::uint32_t logicalWidth, std::uint32_t logicalHeight,
    std::uint32_t scaleNumerator
) {
  // The source rect must fit the buffer it is committed with, so the backend sets it right before the swap, sized
  // from that swap's actual buffer; any earlier commit (popup resize, frame callback) would apply it to the old one.
  constexpr auto kMaxFixedExtent = static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max() >> 8);
  if (m_viewport == nullptr
      || m_fractionalScale == nullptr
      || logicalWidth == 0
      || logicalHeight == 0
      || bufferWidth == 0
      || bufferHeight == 0
      || bufferWidth > kMaxFixedExtent
      || bufferHeight > kMaxFixedExtent) {
    clearViewportSource();
    return;
  }
  // Crop the ceiled buffer to the exact logical*scale extent so the compositor
  // scales at a constant ratio across resizes instead of stretching the rounded buffer.
  const double exactScale = static_cast<double>(scaleNumerator) / static_cast<double>(kFractionalScaleDenominator);
  const auto maxSrcW = static_cast<double>(bufferWidth);
  const auto maxSrcH = static_cast<double>(bufferHeight);
  const wl_fixed_t srcW = std::clamp(
      wl_fixed_from_double(std::min(static_cast<double>(logicalWidth) * exactScale, maxSrcW)), wl_fixed_from_int(1),
      wl_fixed_from_int(static_cast<int>(bufferWidth))
  );
  const wl_fixed_t srcH = std::clamp(
      wl_fixed_from_double(std::min(static_cast<double>(logicalHeight) * exactScale, maxSrcH)), wl_fixed_from_int(1),
      wl_fixed_from_int(static_cast<int>(bufferHeight))
  );
  if (srcW == m_viewportSourceWidth && srcH == m_viewportSourceHeight) {
    return;
  }
  m_viewportSourceWidth = srcW;
  m_viewportSourceHeight = srcH;
  wp_viewport_set_source(m_viewport, wl_fixed_from_int(0), wl_fixed_from_int(0), srcW, srcH);
}

void WaylandSurfacePlatform::clearViewportSource() {
  if (m_viewport == nullptr || (m_viewportSourceWidth == 0 && m_viewportSourceHeight == 0)) {
    return;
  }
  m_viewportSourceWidth = 0;
  m_viewportSourceHeight = 0;
  const wl_fixed_t unset = wl_fixed_from_int(-1);
  wp_viewport_set_source(m_viewport, unset, unset, unset, unset);
}
