#pragma once

#include "display/display_output.h"
#include "display/handles.h"
#include "display/native_window.h"
#include "display/seat.h"
#include "wayland/wayland_extension.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

struct wl_compositor;
struct wl_display;
struct wl_pointer;
struct wl_registry;
struct wl_seat;
struct wl_shm;
struct wl_subcompositor;
struct xdg_wm_base;
struct wp_fractional_scale_manager_v1;
struct wp_viewporter;
struct zxdg_output_v1;
class PopupGrabHost;
class PopupPlatform;
class PopupSurface;
class Surface;
class SurfacePlatform;
class TextInputService;
class ToplevelPlatform;
class ToplevelSurface;
class WaylandConnection;

namespace display {

  // A sibling connection reaches the primary connection's compositor through connectUntil() and binds only
  // wl_shm and wl_output itself; its extensions bind the rest.
  enum class ConnectionPurpose : std::uint8_t {
    Primary,
    Sibling,
  };

} // namespace display

// Per-connection backend seam. The WaylandConnection/DisplayConnection facade
// forwards every backend-variable operation here; the Wayland implementation
// owns the wl_display, registry, bound globals, outputs, seat wiring, and
// surface-output maps. Raw wl_* getters are Wayland-only seams (nullptr under
// other backends).
class DisplayBackend {
public:
  virtual ~DisplayBackend() = default;

  virtual bool connect() = 0;
  virtual bool
  connectUntil(std::chrono::steady_clock::time_point deadline, WaylandConnection* eventConnection, std::string& error) = 0;
  virtual bool isConnected() const noexcept = 0;
  virtual std::string describeDisplayError(int operationErrno) const = 0;
  // Releases extensions (newest first), destroys every protocol object, and disconnects. Idempotent.
  virtual void cleanup() = 0;

  // Main-loop integration: the poll/read/dispatch dance.
  virtual int displayFd() const noexcept = 0;
  virtual int dispatchPending() = 0;
  // Returns non-zero when events are already queued (caller must not sleep).
  virtual int prepareRead() = 0;
  virtual int flush() = 0;
  // Blocks until the compositor has processed all pending requests (initial role setup).
  virtual int roundtrip() = 0;
  virtual int readEvents() = 0;
  virtual void cancelRead() noexcept = 0;

  // Outputs
  virtual const std::vector<WaylandOutput>& outputs() const noexcept = 0;
  virtual WaylandOutput* findOutputByWl(display::OutputHandle wlOutput) = 0;
  virtual const WaylandOutput* findOutputByWl(display::OutputHandle wlOutput) const = 0;
  virtual WaylandOutput* findOutputByXdg(zxdg_output_v1* xdgOutput) = 0;
  virtual display::OutputHandle outputForSurface(display::SurfaceHandle surface) const noexcept = 0;
  virtual display::OutputHandle lastPointerOutput() const noexcept = 0;
  virtual bool hasFreshPointerOutput(std::chrono::milliseconds maxAge) const noexcept = 0;
  // Recompute out.configuredScaleNumerator from current metadata/mode/logical/wl-scale
  // data. Returns true when the published numerator changed.
  virtual bool recomputeConfiguredScale(WaylandOutput& out) = 0;
  virtual void applyOutputMetadata() = 0;
  virtual void setOutputMetadataSource(std::function<std::span<const WaylandOutputMetadata>()> source) = 0;
  virtual void setOutputChangeCallback(std::function<void()> callback) = 0;
  virtual void setOutputLifecycleCallbacks(
      std::function<void(display::OutputHandle)> added, std::function<void(display::OutputHandle)> removed
  ) = 0;
  virtual void notifyOutputReady(display::OutputHandle output) = 0;

  // Surface-output registration
  virtual void registerSurfaceOutput(display::SurfaceHandle surface, display::OutputHandle output) = 0;
  virtual void notifySurfaceOutputEnter(display::SurfaceHandle surface, display::OutputHandle output) = 0;
  virtual void notifySurfaceOutputLeave(display::SurfaceHandle surface, display::OutputHandle output) = 0;
  virtual void unregisterSurface(display::SurfaceHandle surface) = 0;

  // Input delegate setters
  virtual void setPointerEventCallback(Seat::PointerEventCallback callback) = 0;
  virtual void setKeyboardEventCallback(Seat::KeyboardEventCallback callback) = 0;
  virtual void setKeyboardFocusCallback(Seat::KeyboardFocusCallback callback) = 0;
  virtual void setKeyboardModifiersCallback(Seat::KeyboardModifiersCallback callback) = 0;
  virtual void setLockKeysChangeCallback(Seat::LockKeysChangeCallback callback) = 0;
  virtual void setKeyboardLayoutChangeCallback(Seat::KeyboardLayoutChangeCallback callback) = 0;

  // Cursor
  virtual void setCursorShape(std::uint32_t serial, std::uint32_t shape) = 0;
  virtual void hideCursor(std::uint32_t serial) = 0;

  // Seat queries
  virtual std::uint32_t lastInputSerial() const noexcept = 0;
  virtual display::SurfaceHandle lastPointerSurface() const noexcept = 0;
  virtual display::SurfaceHandle lastKeyboardSurface() const noexcept = 0;
  virtual std::uint32_t keyboardModifiers() const noexcept = 0;
  virtual bool hasPointerPosition() const noexcept = 0;
  virtual double lastPointerX() const noexcept = 0;
  virtual double lastPointerY() const noexcept = 0;
  virtual Seat::InputSource lastInputSource() const noexcept = 0;
  virtual std::string currentKeyboardLayoutName() const = 0;
  virtual std::vector<std::string> keyboardLayoutNames() const = 0;
  virtual Seat::LockKeysState keyboardLockKeysState() const = 0;
  virtual double userIdleSeconds() const noexcept = 0;
  virtual int repeatPollTimeoutMs() const = 0;
  virtual void repeatTick() = 0;
  virtual void stopKeyRepeat() = 0;

  // Activation
  virtual std::string requestActivationToken(display::SurfaceHandle surface) const = 0;
  virtual void activateSurface(display::SurfaceHandle surface) = 0;

  // Capabilities
  virtual bool hasSubcompositor() const noexcept = 0;
  virtual bool hasXdgOutputManager() const noexcept = 0;
  virtual bool hasXdgShell() const noexcept = 0;
  virtual bool hasXdgActivation() const noexcept = 0;
  virtual bool hasFractionalScale() const noexcept = 0;
  virtual bool supportsToplevels() const noexcept = 0;
  virtual bool supportsPopups() const noexcept = 0;

  // Platform factories
  virtual std::unique_ptr<SurfacePlatform> createSurfacePlatform(Surface& owner) = 0;
  virtual std::unique_ptr<ToplevelPlatform> createToplevelPlatform(ToplevelSurface& owner) = 0;
  virtual std::unique_ptr<PopupPlatform> createPopupPlatform(PopupSurface& owner) = 0;

  // Text input / popup grab host
  virtual void setTextInputService(TextInputService* textInputService) = 0;
  virtual TextInputService* textInputService() const noexcept = 0;
  virtual void setPopupGrabHost(PopupGrabHost* host) noexcept = 0;
  virtual PopupGrabHost* popupGrabHost() const noexcept = 0;

  // Native display descriptor handed to the render layer (EGL). Wayland returns
  // {Wayland, wl_display}; X11 returns {X11, xcb_connection}.
  virtual display::NativeDisplay nativeDisplay() const noexcept = 0;

  // Wayland-only raw getters (nullptr under other backends).
  virtual wl_display* display() const noexcept = 0;
  virtual wl_compositor* compositor() const noexcept = 0;
  virtual wl_seat* seat() const noexcept = 0;
  virtual wl_pointer* pointer() const noexcept = 0;
  virtual wl_shm* shm() const noexcept = 0;
  virtual wl_subcompositor* subcompositor() const noexcept = 0;
  virtual xdg_wm_base* xdgWmBase() const noexcept = 0;
  virtual wp_viewporter* viewporter() const noexcept = 0;
  virtual wp_fractional_scale_manager_v1* fractionalScaleManager() const noexcept = 0;

  // Extension support: replays every advertised global (advertisement order) to a
  // newly created extension. The facade keeps the extension registry and calls
  // this from extension<T>(); the backend drives live onGlobal/onGlobalRemove
  // dispatch through the facade and releases extensions during cleanup().
  virtual void replayGlobals(WaylandExtension& extension) = 0;
};

// Single backend creation point; the X11 branch lands here behind LUCIOLE_HAVE_X11.
// The facade reference lets the backend construct platform objects and dispatch
// targets against the public facade API.
std::unique_ptr<DisplayBackend> createDisplayBackend(WaylandConnection& facade, display::ConnectionPurpose purpose);
