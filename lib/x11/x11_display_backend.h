#pragma once

#include "display/display_backend.h"
#include "x11/x11_atoms.h"

#include <xcb/xcb.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

class X11PopupPlatform;
class X11SeatPlatform;
class X11SurfacePlatform;
class X11ToplevelPlatform;

// X11/Xorg display backend: owns the xcb connection, root screen, atom table,
// seat, outputs, and the window→platform registries the event router dispatches
// through. Implements every DisplayBackend seam; Wayland-only raw getters return
// nullptr. Clipboard (ICCCM selection) owns a private XCB connection in
// src/clipboard/x11_text_clipboard.cpp and is polled as a PollSource.
class X11DisplayBackend final : public DisplayBackend {
public:
  explicit X11DisplayBackend(WaylandConnection& facade);
  ~X11DisplayBackend() override;

  X11DisplayBackend(const X11DisplayBackend&) = delete;
  X11DisplayBackend& operator=(const X11DisplayBackend&) = delete;

  bool connect() override;
  bool
  connectUntil(std::chrono::steady_clock::time_point deadline, WaylandConnection* eventConnection, std::string& error)
      override;
  bool isConnected() const noexcept override;
  std::string describeDisplayError(int operationErrno) const override;
  void cleanup() override;

  int displayFd() const noexcept override;
  int dispatchPending() override;
  int prepareRead() override;
  int flush() override;
  int roundtrip() override;
  int readEvents() override;
  void cancelRead() noexcept override;

  const std::vector<WaylandOutput>& outputs() const noexcept override;
  WaylandOutput* findOutputByWl(display::OutputHandle wlOutput) override;
  const WaylandOutput* findOutputByWl(display::OutputHandle wlOutput) const override;
  WaylandOutput* findOutputByXdg(zxdg_output_v1* xdgOutput) override;
  display::OutputHandle outputForSurface(display::SurfaceHandle surface) const noexcept override;
  display::OutputHandle lastPointerOutput() const noexcept override;
  bool hasFreshPointerOutput(std::chrono::milliseconds maxAge) const noexcept override;
  bool recomputeConfiguredScale(WaylandOutput& out) override;
  void applyOutputMetadata() override;
  void setOutputMetadataSource(std::function<std::span<const WaylandOutputMetadata>()> source) override;
  void setOutputChangeCallback(std::function<void()> callback) override;
  void setOutputLifecycleCallbacks(
      std::function<void(display::OutputHandle)> added, std::function<void(display::OutputHandle)> removed
  ) override;
  void notifyOutputReady(display::OutputHandle output) override;

  void registerSurfaceOutput(display::SurfaceHandle surface, display::OutputHandle output) override;
  void notifySurfaceOutputEnter(display::SurfaceHandle surface, display::OutputHandle output) override;
  void notifySurfaceOutputLeave(display::SurfaceHandle surface, display::OutputHandle output) override;
  void unregisterSurface(display::SurfaceHandle surface) override;

  void setPointerEventCallback(Seat::PointerEventCallback callback) override;
  void setKeyboardEventCallback(Seat::KeyboardEventCallback callback) override;
  void setKeyboardFocusCallback(Seat::KeyboardFocusCallback callback) override;
  void setKeyboardModifiersCallback(Seat::KeyboardModifiersCallback callback) override;
  void setLockKeysChangeCallback(Seat::LockKeysChangeCallback callback) override;
  void setKeyboardLayoutChangeCallback(Seat::KeyboardLayoutChangeCallback callback) override;

  void setCursorShape(std::uint32_t serial, std::uint32_t shape) override;
  void hideCursor(std::uint32_t serial) override;

  std::uint32_t lastInputSerial() const noexcept override;
  display::SurfaceHandle lastPointerSurface() const noexcept override;
  display::SurfaceHandle lastKeyboardSurface() const noexcept override;
  std::uint32_t keyboardModifiers() const noexcept override;
  bool hasPointerPosition() const noexcept override;
  double lastPointerX() const noexcept override;
  double lastPointerY() const noexcept override;
  Seat::InputSource lastInputSource() const noexcept override;
  std::string currentKeyboardLayoutName() const override;
  std::vector<std::string> keyboardLayoutNames() const override;
  Seat::LockKeysState keyboardLockKeysState() const override;
  double userIdleSeconds() const noexcept override;
  int repeatPollTimeoutMs() const override;
  void repeatTick() override;
  void stopKeyRepeat() override;

  std::string requestActivationToken(display::SurfaceHandle surface) const override;
  void activateSurface(display::SurfaceHandle surface) override;

  bool hasSubcompositor() const noexcept override;
  bool hasXdgOutputManager() const noexcept override;
  bool hasXdgShell() const noexcept override;
  bool hasXdgActivation() const noexcept override;
  bool hasFractionalScale() const noexcept override;
  bool supportsToplevels() const noexcept override;
  bool supportsPopups() const noexcept override;

  std::unique_ptr<SurfacePlatform> createSurfacePlatform(Surface& owner) override;
  std::unique_ptr<ToplevelPlatform> createToplevelPlatform(ToplevelSurface& owner) override;
  std::unique_ptr<PopupPlatform> createPopupPlatform(PopupSurface& owner) override;

  void setTextInputService(TextInputService* textInputService) override;
  TextInputService* textInputService() const noexcept override;
  void setPopupGrabHost(PopupGrabHost* host) noexcept override;
  PopupGrabHost* popupGrabHost() const noexcept override;

  display::NativeDisplay nativeDisplay() const noexcept override;
  wl_display* display() const noexcept override;
  wl_compositor* compositor() const noexcept override;
  wl_seat* seat() const noexcept override;
  wl_pointer* pointer() const noexcept override;
  wl_shm* shm() const noexcept override;
  wl_subcompositor* subcompositor() const noexcept override;
  xdg_wm_base* xdgWmBase() const noexcept override;
  wp_viewporter* viewporter() const noexcept override;
  wp_fractional_scale_manager_v1* fractionalScaleManager() const noexcept override;

  void replayGlobals(WaylandExtension& extension) override;

  // Seams used by the X11 platform objects.
  xcb_connection_t* connection() const noexcept { return m_connection; }
  xcb_screen_t* screen() const noexcept { return m_screen; }
  xcb_window_t root() const noexcept { return m_root; }
  const X11Atoms& atoms() const noexcept { return m_atoms; }
  int frameIntervalMs() const noexcept { return m_frameIntervalMs; }
  void setSeatPlatform(X11SeatPlatform* platform) noexcept { m_x11Seat = platform; }
  void registerWindow(xcb_window_t window, X11SurfacePlatform* platform);
  void unregisterWindow(xcb_window_t window);
  void registerToplevel(xcb_window_t window, X11ToplevelPlatform* platform);
  void unregisterToplevel(xcb_window_t window);
  void updateSurfaceOutput(xcb_window_t window);
  bool hasWindowManager() const noexcept;
  void setActiveDrag(X11ToplevelPlatform* drag) noexcept { m_activeDrag = drag; }
  X11ToplevelPlatform* activeDrag() const noexcept { return m_activeDrag; }

  // Role-handle → window registry so a popup can resolve its parent's geometry from the
  // opaque RoleHandle the facade passes (toplevel or another popup).
  void registerRole(display::RoleHandle role, xcb_window_t window);
  void unregisterRole(display::RoleHandle role);
  xcb_window_t windowForRole(display::RoleHandle role) const;
  display::SurfaceHandle surfaceForWindow(xcb_window_t window) const;
  xcb_window_t focusedWindow() const noexcept { return m_focusedWindow; }
  bool windowIsToplevel(xcb_window_t window) const { return m_toplevels.contains(window); }

  // Grab stack: the top popup holds the real X pointer/keyboard grab. Opening a submenu
  // pushes a new grab (X11 grabs are exclusive); closing it re-grabs the next one down.
  void pushGrab(X11PopupPlatform* popup);
  void removeGrab(X11PopupPlatform* popup);
  bool hasGrab() const noexcept { return !m_grabStack.empty(); }
  X11PopupPlatform* topGrab() const noexcept { return m_grabStack.empty() ? nullptr : m_grabStack.back(); }

private:
  // Where a pointer event should land while a popup grab is active: inside the top popup
  // it goes to the popup, otherwise to the popup's parent (xdg grab semantics). `outside`
  // marks the latter so a ButtonPress can dismiss the grabbing popup.
  struct GrabRoute {
    display::SurfaceHandle surface = nullptr;
    std::int16_t x = 0;
    std::int16_t y = 0;
    bool outside = false;
  };
  GrabRoute routeGrabPointer(std::int32_t rootX, std::int32_t rootY) const;
  void grabTop();
  void releaseGrab();

  // Stable identity token for an output; published handles point at these so they
  // survive m_outputs rebuilds (handles are compared, never dereferenced).
  struct OutputIdentity {};

  int drainEvents();
  void routeEvent(xcb_generic_event_t* event);
  void refreshOutputs();
  display::OutputHandle outputHandleForName(const std::string& name);
  display::OutputHandle outputAtWindowCenter(xcb_window_t window) const;
  X11SurfacePlatform* findSurface(xcb_window_t window) const;

  WaylandConnection& m_facade;
  xcb_connection_t* m_connection = nullptr;
  xcb_screen_t* m_screen = nullptr;
  xcb_window_t m_root = 0;
  X11Atoms m_atoms;
  std::uint8_t m_randrBaseEvent = 0;
  int m_frameIntervalMs = 16;

  // Declared before m_seatHandler: the X11SeatPlatform constructor registers itself here.
  X11SeatPlatform* m_x11Seat = nullptr;
  // Initialized in the constructor (X11SeatPlatform is incomplete here).
  Seat m_seatHandler;

  std::vector<WaylandOutput> m_outputs;
  std::vector<std::unique_ptr<OutputIdentity>> m_outputIdentities;
  std::unordered_map<std::string, display::OutputHandle> m_outputHandleByName;
  std::unordered_map<xcb_window_t, X11SurfacePlatform*> m_windows;
  std::unordered_map<xcb_window_t, X11ToplevelPlatform*> m_toplevels;
  X11ToplevelPlatform* m_activeDrag = nullptr;
  std::unordered_map<display::RoleHandle, xcb_window_t> m_roleWindows;
  std::vector<X11PopupPlatform*> m_grabStack;
  std::unordered_map<display::SurfaceHandle, display::OutputHandle> m_surfaceOutputMap;
  std::unordered_map<display::SurfaceHandle, std::vector<display::OutputHandle>> m_surfaceOutputs;
  display::OutputHandle m_lastPointerOutput = nullptr;
  std::chrono::steady_clock::time_point m_lastPointerOutputAt;
  xcb_window_t m_focusedWindow = 0;

  std::function<std::span<const WaylandOutputMetadata>()> m_outputMetadataSource;
  std::function<void()> m_outputChangeCallback;
  std::function<void(display::OutputHandle)> m_outputAddedCallback;
  std::function<void(display::OutputHandle)> m_outputRemovedCallback;
  Seat::PointerEventCallback m_pointerEventCallback;
  Seat::KeyboardFocusCallback m_keyboardFocusCallback;
  TextInputService* m_textInputService = nullptr;
  PopupGrabHost* m_popupGrabHost = nullptr;
};
