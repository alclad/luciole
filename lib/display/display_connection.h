#pragma once

#include "display/display_backend.h"
#include "display/display_output.h"
#include "display/handles.h"
#include "display/seat.h"
#include "wayland/wayland_extension.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <utility>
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

// Backend-neutral display connection facade: the public API of the former
// WaylandConnection, forwarding every backend-variable operation to a
// per-backend DisplayBackend (Wayland now; X11 via createDisplayBackend()).
//
// The class keeps the name WaylandConnection because callers across src/ and
// lib/ui forward-declare `class WaylandConnection;` and extension<T>() constructs
// extensions from a WaylandConnection&; a typedef alias would be ill-formed
// against those declarations. DisplayConnection is the neutral alias.
class WaylandConnection {
public:
  // A sibling connection reaches the primary connection's compositor through connectUntil() and binds only
  // wl_shm and wl_output itself; its extensions bind the rest.
  using Purpose = display::ConnectionPurpose;

  explicit WaylandConnection(Purpose purpose = Purpose::Primary);
  ~WaylandConnection();

  WaylandConnection(const WaylandConnection&) = delete;
  WaylandConnection& operator=(const WaylandConnection&) = delete;

  using ChangeCallback = std::function<void()>;
  using OutputMetadataSource = std::function<std::span<const WaylandOutputMetadata>()>;

  bool connect();
  bool
  connectUntil(std::chrono::steady_clock::time_point deadline, WaylandConnection* eventConnection, std::string& error);

  // Delegate setters
  void setOutputChangeCallback(ChangeCallback callback);
  void setOutputLifecycleCallbacks(std::function<void(display::OutputHandle)> added, std::function<void(display::OutputHandle)> removed);
  void setPointerEventCallback(Seat::PointerEventCallback callback);
  void setKeyboardEventCallback(Seat::KeyboardEventCallback callback);
  // Application observer, independent of TextInputService registration. Seat queries and
  // serials are updated first, then text-input focus, then this callback.
  void setKeyboardFocusCallback(Seat::KeyboardFocusCallback callback);
  void setKeyboardModifiersCallback(Seat::KeyboardModifiersCallback callback);
  void setLockKeysChangeCallback(Seat::LockKeysChangeCallback callback);
  void setKeyboardLayoutChangeCallback(Seat::KeyboardLayoutChangeCallback callback);
  void setTextInputService(TextInputService* textInputService);
  void setCursorShape(std::uint32_t serial, std::uint32_t shape);
  // Hides the pointer over the surface it is in, until the next setCursorShape or pointer enter.
  void hideCursor(std::uint32_t serial);

  // Installs an extension's live output metadata; pass {} to remove it. Entries apply to the output with the same
  // connector name when that output reports its name and on applyOutputMetadata().
  void setOutputMetadataSource(OutputMetadataSource source);
  // Applies the source's entries to matching outputs, recomputing their configured scale, and fires the output change
  // callback once if anything changed.
  void applyOutputMetadata();

  // Returns this connection's instance of T, constructing it from the connection on first use. A new
  // extension first receives every global advertised so far, in advertisement order, then each later
  // announcement. Before disconnecting the display the connection calls releaseGlobals() on every
  // extension, newest first.
  template <typename T> T& extension() {
    static_assert(std::is_base_of_v<WaylandExtension, T>);
    const std::type_index key(typeid(T));
    for (auto& [type, instance] : m_extensions) {
      if (type == key) {
        return static_cast<T&>(*instance);
      }
    }
    auto& created = static_cast<T&>(*m_extensions.emplace_back(key, std::make_unique<T>(*this)).second);
    m_backend->replayGlobals(created);
    return created;
  }

  // Constructs the per-surface backend platform object (Wayland now; X11 via the backend split).
  std::unique_ptr<SurfacePlatform> createSurfacePlatform(Surface& owner);
  // Constructs the per-role backend platform objects (Wayland now; X11 via the backend split).
  std::unique_ptr<ToplevelPlatform> createToplevelPlatform(ToplevelSurface& owner);
  std::unique_ptr<PopupPlatform> createPopupPlatform(PopupSurface& owner);

  // Main-loop integration: the poll/read/dispatch dance, backend-neutral.
  int displayFd() const noexcept;
  int dispatchPending();
  // Returns non-zero when events are already queued (caller must not sleep).
  int prepareRead();
  int flush();
  // Blocks until the compositor has processed all pending requests (initial role setup).
  int roundtrip();
  int readEvents();
  void cancelRead() noexcept;

  int repeatPollTimeoutMs() const;
  void repeatTick();
  void stopKeyRepeat();

  // Queries
  bool isConnected() const noexcept;
  bool hasSubcompositor() const noexcept;
  bool hasXdgOutputManager() const noexcept;
  bool hasXdgShell() const noexcept;
  // Neutral role-support queries (Wayland: xdg-shell; X11 will answer from its own capabilities).
  bool supportsToplevels() const noexcept;
  bool supportsPopups() const noexcept;
  bool hasFractionalScale() const noexcept;
  wp_fractional_scale_manager_v1* fractionalScaleManager() const noexcept;
  // The focus-grab owner that popups enroll with instead of taking xdg_popup_grab, or nullptr.
  void setPopupGrabHost(PopupGrabHost* host) noexcept;
  PopupGrabHost* popupGrabHost() const noexcept;
  TextInputService* textInputService() const noexcept;
  wp_viewporter* viewporter() const noexcept;
  wl_display* display() const noexcept;
  // Native display descriptor for the render layer; also reports the active backend kind.
  display::NativeDisplay nativeDisplay() const noexcept;
  bool isX11() const noexcept;
  std::string describeDisplayError(int operationErrno = 0) const;
  wl_compositor* compositor() const noexcept;
  wl_seat* seat() const noexcept;
  wl_pointer* pointer() const noexcept;
  wl_shm* shm() const noexcept;
  wl_subcompositor* subcompositor() const noexcept;
  xdg_wm_base* xdgWmBase() const noexcept;
  const std::vector<WaylandOutput>& outputs() const noexcept;
  WaylandOutput* findOutputByWl(display::OutputHandle wlOutput);
  const WaylandOutput* findOutputByWl(display::OutputHandle wlOutput) const;
  WaylandOutput* findOutputByXdg(zxdg_output_v1* xdgOutput);

  bool hasXdgActivation() const noexcept;
  std::string requestActivationToken(display::SurfaceHandle surface) const;
  void activateSurface(display::SurfaceHandle surface);

  display::OutputHandle lastPointerOutput() const noexcept;
  display::SurfaceHandle lastPointerSurface() const noexcept;
  display::SurfaceHandle lastKeyboardSurface() const noexcept;
  std::uint32_t keyboardModifiers() const noexcept;
  bool hasPointerPosition() const noexcept;
  double lastPointerX() const noexcept;
  double lastPointerY() const noexcept;
  Seat::InputSource lastInputSource() const noexcept;
  std::string currentKeyboardLayoutName() const;
  std::vector<std::string> keyboardLayoutNames() const;
  Seat::LockKeysState keyboardLockKeysState() const;
  std::uint32_t lastInputSerial() const noexcept;
  double userIdleSeconds() const noexcept;
  bool hasFreshPointerOutput(std::chrono::milliseconds maxAge) const noexcept;
  display::OutputHandle outputForSurface(display::SurfaceHandle surface) const noexcept;

  void registerSurfaceOutput(display::SurfaceHandle surface, display::OutputHandle output);
  void notifySurfaceOutputEnter(display::SurfaceHandle surface, display::OutputHandle output);
  void notifySurfaceOutputLeave(display::SurfaceHandle surface, display::OutputHandle output);
  void unregisterSurface(display::SurfaceHandle surface);
  void notifyOutputReady(display::OutputHandle output);

  // Recompute out.configuredScaleNumerator from current metadata/mode/logical/wl-scale
  // data. Returns true when the published numerator changed.
  bool recomputeConfiguredScale(WaylandOutput& out);

  // Backend seams: the display backend drives the extension registry through these.
  // Live registry announcements, after the backend bound its own globals for them.
  void notifyGlobal(wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version);
  void notifyGlobalRemove(std::uint32_t name);
  // Releases every extension's protocol objects, newest first (before disconnect).
  void releaseExtensions();

private:
  // Declared before m_backend so the backend (and its cleanup/disconnect) is destroyed
  // first; extension destructors then run after the disconnect, as before.
  std::vector<std::pair<std::type_index, std::unique_ptr<WaylandExtension>>> m_extensions;
  std::unique_ptr<DisplayBackend> m_backend;
};

// Neutral name for the facade above.
using DisplayConnection = WaylandConnection;
