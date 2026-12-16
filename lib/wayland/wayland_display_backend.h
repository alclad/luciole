#pragma once

#include "display/display_backend.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

struct wl_compositor;
struct wl_display;
struct wl_registry;
struct wl_seat;
struct wl_shm;
struct wl_subcompositor;
struct xdg_activation_v1;
struct xdg_wm_base;
struct wp_cursor_shape_manager_v1;
struct wp_fractional_scale_manager_v1;
struct wp_viewporter;
struct zwp_text_input_manager_v3;
struct zxdg_output_manager_v1;
class TextInputService;

// Wayland display backend: owns the wl_display, registry, every bound global,
// the seat, outputs, surface-output maps, and advertised globals, and drives
// extension replay/release through the facade. All protocol ordering, roundtrips,
// alive-token checks, and callback conditions are preserved from the former
// WaylandConnection implementation.
class WaylandDisplayBackend final : public DisplayBackend {
public:
  WaylandDisplayBackend(WaylandConnection& facade, display::ConnectionPurpose purpose);
  ~WaylandDisplayBackend() override;

  WaylandDisplayBackend(const WaylandDisplayBackend&) = delete;
  WaylandDisplayBackend& operator=(const WaylandDisplayBackend&) = delete;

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

  // Registry listener entrypoints
  static void
  handleGlobal(void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version);
  static void handleGlobalRemove(void* data, wl_registry* registry, std::uint32_t name);

private:
  struct AdvertisedGlobal {
    std::uint32_t name = 0;
    std::string interface;
    std::uint32_t version = 0;
  };

  void bindGlobal(wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version);
  void bindTextInputService();
  [[nodiscard]] bool setupDisplay(wl_display* display, std::string& error);
  void logStartupSummary() const;

  WaylandConnection& m_facade;
  display::ConnectionPurpose m_purpose = display::ConnectionPurpose::Primary;
  wl_display* m_display = nullptr;
  wl_registry* m_registry = nullptr;
  wl_compositor* m_compositor = nullptr;
  wl_seat* m_seat = nullptr;
  wl_shm* m_shm = nullptr;
  wl_subcompositor* m_subcompositor = nullptr;
  zxdg_output_manager_v1* m_xdgOutputManager = nullptr;
  xdg_wm_base* m_xdgWmBase = nullptr;
  wp_cursor_shape_manager_v1* m_cursorShapeManager = nullptr;
  xdg_activation_v1* m_xdgActivation = nullptr;
  wp_fractional_scale_manager_v1* m_fractionalScaleManager = nullptr;
  std::function<std::span<const WaylandOutputMetadata>()> m_outputMetadataSource;
  PopupGrabHost* m_popupGrabHost = nullptr;
  wp_viewporter* m_viewporter = nullptr;
  zwp_text_input_manager_v3* m_textInputManager = nullptr;
  TextInputService* m_textInputService = nullptr;
  std::vector<WaylandOutput> m_outputs;
  std::function<void()> m_outputChangeCallback;
  std::function<void(display::OutputHandle)> m_outputAddedCallback;
  std::function<void(display::OutputHandle)> m_outputRemovedCallback;
  std::unordered_map<display::SurfaceHandle, display::OutputHandle> m_surfaceOutputMap;
  std::unordered_map<display::SurfaceHandle, std::vector<display::OutputHandle>> m_surfaceOutputs;
  display::OutputHandle m_lastPointerOutput = nullptr;
  std::chrono::steady_clock::time_point m_lastPointerOutputAt;
  Seat::PointerEventCallback m_pointerEventCallback;
  Seat::KeyboardFocusCallback m_keyboardFocusCallback;
  std::shared_ptr<int> m_aliveToken = std::make_shared<int>(0);

  Seat m_seatHandler;
  std::vector<AdvertisedGlobal> m_advertisedGlobals;
};
