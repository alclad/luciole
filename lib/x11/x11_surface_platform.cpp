#include "x11/x11_surface_platform.h"

#include "wayland/surface.h"
#include "x11/x11_common.h"
#include "x11/x11_display_backend.h"

#include <xcb/shape.h>

#include <chrono>

X11SurfacePlatform::X11SurfacePlatform(Surface& owner, X11DisplayBackend& backend)
    : m_owner(owner), m_backend(backend) {}

X11SurfacePlatform::~X11SurfacePlatform() { destroy(); }

bool X11SurfacePlatform::create() {
  xcb_connection_t* connection = m_backend.connection();
  const xcb_screen_t* screen = m_backend.screen();
  if (connection == nullptr || screen == nullptr) {
    return false;
  }

  m_window = xcb_generate_id(connection);
  const std::uint32_t valueMask = XCB_CW_EVENT_MASK;
  const std::uint32_t values[] = {
      XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_BUTTON_PRESS
      | XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_POINTER_MOTION | XCB_EVENT_MASK_ENTER_WINDOW
      | XCB_EVENT_MASK_LEAVE_WINDOW | XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_KEY_RELEASE
      | XCB_EVENT_MASK_FOCUS_CHANGE | XCB_EVENT_MASK_PROPERTY_CHANGE,
  };
  const xcb_void_cookie_t cookie = xcb_create_window_checked(
      connection, screen->root_depth, m_window, screen->root, 0, 0, 720, 480, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
      screen->root_visual, valueMask, values
  );
  x11::checkRequest(connection, cookie, "create window");
  m_backend.registerWindow(m_window, this);
  return true;
}

void X11SurfacePlatform::destroy() {
  m_frameTimer.stop();
  m_framePending = false;
  if (m_window != 0) {
    m_backend.unregisterWindow(m_window);
    xcb_destroy_window(m_backend.connection(), m_window);
    m_window = 0;
  }
}

display::SurfaceHandle X11SurfacePlatform::surfaceHandle() const noexcept {
  // nullptr until create() succeeds: the facades use a null handle as "not created".
  if (m_window == 0) {
    return nullptr;
  }
  return reinterpret_cast<display::SurfaceHandle>(const_cast<X11SurfacePlatform*>(this));
}

display::NativeWindow X11SurfacePlatform::nativeWindow() const noexcept {
  return display::NativeWindow{.kind = display::NativeWindowKind::X11, .xcbWindow = m_window};
}

void X11SurfacePlatform::requestFrame() { m_framePending = true; }

bool X11SurfacePlatform::hasPendingFrame() const noexcept { return m_framePending; }

void X11SurfacePlatform::discardPendingFrame() {
  m_framePending = false;
  m_frameTimer.stop();
}

void X11SurfacePlatform::presented() {
  if (m_framePending) {
    armFrameTimer();
  }
}

void X11SurfacePlatform::commitState() {
  if (m_framePending) {
    armFrameTimer();
  }
}

void X11SurfacePlatform::armFrameTimer() {
  const int intervalMs = m_backend.frameIntervalMs();
  m_frameTimer.start(std::chrono::milliseconds(intervalMs), [this] {
    m_framePending = false;
    // Last statement: frameDone() can tear down the owning surface and this platform.
    m_owner.frameDone();
  });
}

void X11SurfacePlatform::setInputRegion(const std::vector<InputRect>& rects) {
  if (m_window == 0) {
    return;
  }
  xcb_connection_t* connection = m_backend.connection();
  if (rects.empty()) {
    xcb_shape_rectangles(
        connection, XCB_SHAPE_SO_SET, XCB_SHAPE_SK_INPUT, XCB_CLIP_ORDERING_UNSORTED, m_window, 0, 0, 0, nullptr
    );
    return;
  }
  std::vector<xcb_rectangle_t> rectangles;
  rectangles.reserve(rects.size());
  for (const InputRect& rect : rects) {
    rectangles.push_back(
        xcb_rectangle_t{
            .x = static_cast<std::int16_t>(rect.x),
            .y = static_cast<std::int16_t>(rect.y),
            .width = static_cast<std::uint16_t>(rect.width),
            .height = static_cast<std::uint16_t>(rect.height),
        }
    );
  }
  xcb_shape_rectangles(
      connection, XCB_SHAPE_SO_SET, XCB_SHAPE_SK_INPUT, XCB_CLIP_ORDERING_UNSORTED, m_window, 0, 0,
      static_cast<std::uint32_t>(rectangles.size()), rectangles.data()
  );
}

void X11SurfacePlatform::setOpaque(bool /*opaque*/) {}

bool X11SurfacePlatform::supportsFractionalScale() const noexcept { return false; }

void X11SurfacePlatform::applyScaleState(std::uint32_t, std::uint32_t, std::int32_t) {}

void X11SurfacePlatform::applyViewportSource(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) {}

void X11SurfacePlatform::clearViewportSource() {}
