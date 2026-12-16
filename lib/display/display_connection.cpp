#include "display/display_connection.h"

#include "display/role_platform.h"
#include "display/surface_platform.h"
#include "wayland/wayland_display_backend.h"

#ifdef LUCIOLE_HAVE_X11
#include "x11/x11_display_backend.h"
#endif

#include <cstdlib>
#include <ranges>
#include <string_view>
#include <utility>

WaylandConnection::WaylandConnection(Purpose purpose) : m_backend(createDisplayBackend(*this, purpose)) {}

WaylandConnection::~WaylandConnection() = default;

bool WaylandConnection::connect() { return m_backend->connect(); }

bool WaylandConnection::connectUntil(
    std::chrono::steady_clock::time_point deadline, WaylandConnection* eventConnection, std::string& error
) {
  return m_backend->connectUntil(deadline, eventConnection, error);
}

void WaylandConnection::setOutputChangeCallback(ChangeCallback callback) {
  m_backend->setOutputChangeCallback(std::move(callback));
}

void WaylandConnection::setOutputLifecycleCallbacks(
    std::function<void(display::OutputHandle)> added, std::function<void(display::OutputHandle)> removed
) {
  m_backend->setOutputLifecycleCallbacks(std::move(added), std::move(removed));
}

void WaylandConnection::setPointerEventCallback(Seat::PointerEventCallback callback) {
  m_backend->setPointerEventCallback(std::move(callback));
}

void WaylandConnection::setKeyboardEventCallback(Seat::KeyboardEventCallback callback) {
  m_backend->setKeyboardEventCallback(std::move(callback));
}

void WaylandConnection::setKeyboardFocusCallback(Seat::KeyboardFocusCallback callback) {
  m_backend->setKeyboardFocusCallback(std::move(callback));
}

void WaylandConnection::setKeyboardModifiersCallback(Seat::KeyboardModifiersCallback callback) {
  m_backend->setKeyboardModifiersCallback(std::move(callback));
}

void WaylandConnection::setLockKeysChangeCallback(Seat::LockKeysChangeCallback callback) {
  m_backend->setLockKeysChangeCallback(std::move(callback));
}

void WaylandConnection::setKeyboardLayoutChangeCallback(Seat::KeyboardLayoutChangeCallback callback) {
  m_backend->setKeyboardLayoutChangeCallback(std::move(callback));
}

void WaylandConnection::setTextInputService(TextInputService* textInputService) {
  m_backend->setTextInputService(textInputService);
}

void WaylandConnection::setCursorShape(std::uint32_t serial, std::uint32_t shape) {
  m_backend->setCursorShape(serial, shape);
}

void WaylandConnection::hideCursor(std::uint32_t serial) { m_backend->hideCursor(serial); }

void WaylandConnection::setOutputMetadataSource(OutputMetadataSource source) {
  m_backend->setOutputMetadataSource(std::move(source));
}

void WaylandConnection::applyOutputMetadata() { m_backend->applyOutputMetadata(); }

std::unique_ptr<SurfacePlatform> WaylandConnection::createSurfacePlatform(Surface& owner) {
  return m_backend->createSurfacePlatform(owner);
}

std::unique_ptr<ToplevelPlatform> WaylandConnection::createToplevelPlatform(ToplevelSurface& owner) {
  return m_backend->createToplevelPlatform(owner);
}

std::unique_ptr<PopupPlatform> WaylandConnection::createPopupPlatform(PopupSurface& owner) {
  return m_backend->createPopupPlatform(owner);
}

int WaylandConnection::displayFd() const noexcept { return m_backend->displayFd(); }

int WaylandConnection::dispatchPending() { return m_backend->dispatchPending(); }

int WaylandConnection::prepareRead() { return m_backend->prepareRead(); }

int WaylandConnection::flush() { return m_backend->flush(); }

int WaylandConnection::roundtrip() { return m_backend->roundtrip(); }

int WaylandConnection::readEvents() { return m_backend->readEvents(); }

void WaylandConnection::cancelRead() noexcept { m_backend->cancelRead(); }

int WaylandConnection::repeatPollTimeoutMs() const { return m_backend->repeatPollTimeoutMs(); }

void WaylandConnection::repeatTick() { m_backend->repeatTick(); }

void WaylandConnection::stopKeyRepeat() { m_backend->stopKeyRepeat(); }

bool WaylandConnection::isConnected() const noexcept { return m_backend->isConnected(); }

bool WaylandConnection::hasSubcompositor() const noexcept { return m_backend->hasSubcompositor(); }

bool WaylandConnection::hasXdgOutputManager() const noexcept { return m_backend->hasXdgOutputManager(); }

bool WaylandConnection::hasXdgShell() const noexcept { return m_backend->hasXdgShell(); }

bool WaylandConnection::supportsToplevels() const noexcept { return m_backend->supportsToplevels(); }

bool WaylandConnection::supportsPopups() const noexcept { return m_backend->supportsPopups(); }

bool WaylandConnection::hasFractionalScale() const noexcept { return m_backend->hasFractionalScale(); }

wp_fractional_scale_manager_v1* WaylandConnection::fractionalScaleManager() const noexcept {
  return m_backend->fractionalScaleManager();
}

void WaylandConnection::setPopupGrabHost(PopupGrabHost* host) noexcept { m_backend->setPopupGrabHost(host); }

PopupGrabHost* WaylandConnection::popupGrabHost() const noexcept { return m_backend->popupGrabHost(); }

TextInputService* WaylandConnection::textInputService() const noexcept { return m_backend->textInputService(); }

wp_viewporter* WaylandConnection::viewporter() const noexcept { return m_backend->viewporter(); }

wl_display* WaylandConnection::display() const noexcept { return m_backend->display(); }

display::NativeDisplay WaylandConnection::nativeDisplay() const noexcept { return m_backend->nativeDisplay(); }

bool WaylandConnection::isX11() const noexcept {
  return m_backend->nativeDisplay().kind == display::NativeDisplayKind::X11;
}

std::string WaylandConnection::describeDisplayError(int operationErrno) const {
  return m_backend->describeDisplayError(operationErrno);
}

wl_compositor* WaylandConnection::compositor() const noexcept { return m_backend->compositor(); }

wl_seat* WaylandConnection::seat() const noexcept { return m_backend->seat(); }

wl_pointer* WaylandConnection::pointer() const noexcept { return m_backend->pointer(); }

wl_shm* WaylandConnection::shm() const noexcept { return m_backend->shm(); }

wl_subcompositor* WaylandConnection::subcompositor() const noexcept { return m_backend->subcompositor(); }

xdg_wm_base* WaylandConnection::xdgWmBase() const noexcept { return m_backend->xdgWmBase(); }

const std::vector<WaylandOutput>& WaylandConnection::outputs() const noexcept { return m_backend->outputs(); }

WaylandOutput* WaylandConnection::findOutputByWl(display::OutputHandle wlOutput) {
  return m_backend->findOutputByWl(wlOutput);
}

const WaylandOutput* WaylandConnection::findOutputByWl(display::OutputHandle wlOutput) const {
  return m_backend->findOutputByWl(wlOutput);
}

WaylandOutput* WaylandConnection::findOutputByXdg(zxdg_output_v1* xdgOutput) {
  return m_backend->findOutputByXdg(xdgOutput);
}

bool WaylandConnection::hasXdgActivation() const noexcept { return m_backend->hasXdgActivation(); }

std::string WaylandConnection::requestActivationToken(display::SurfaceHandle surface) const {
  return m_backend->requestActivationToken(surface);
}

void WaylandConnection::activateSurface(display::SurfaceHandle surface) { m_backend->activateSurface(surface); }

display::OutputHandle WaylandConnection::lastPointerOutput() const noexcept { return m_backend->lastPointerOutput(); }

display::SurfaceHandle WaylandConnection::lastPointerSurface() const noexcept {
  return m_backend->lastPointerSurface();
}

display::SurfaceHandle WaylandConnection::lastKeyboardSurface() const noexcept {
  return m_backend->lastKeyboardSurface();
}

std::uint32_t WaylandConnection::keyboardModifiers() const noexcept { return m_backend->keyboardModifiers(); }

bool WaylandConnection::hasPointerPosition() const noexcept { return m_backend->hasPointerPosition(); }

double WaylandConnection::lastPointerX() const noexcept { return m_backend->lastPointerX(); }

double WaylandConnection::lastPointerY() const noexcept { return m_backend->lastPointerY(); }

Seat::InputSource WaylandConnection::lastInputSource() const noexcept { return m_backend->lastInputSource(); }

std::string WaylandConnection::currentKeyboardLayoutName() const { return m_backend->currentKeyboardLayoutName(); }

std::vector<std::string> WaylandConnection::keyboardLayoutNames() const { return m_backend->keyboardLayoutNames(); }

Seat::LockKeysState WaylandConnection::keyboardLockKeysState() const { return m_backend->keyboardLockKeysState(); }

std::uint32_t WaylandConnection::lastInputSerial() const noexcept { return m_backend->lastInputSerial(); }

double WaylandConnection::userIdleSeconds() const noexcept { return m_backend->userIdleSeconds(); }

bool WaylandConnection::hasFreshPointerOutput(std::chrono::milliseconds maxAge) const noexcept {
  return m_backend->hasFreshPointerOutput(maxAge);
}

display::OutputHandle WaylandConnection::outputForSurface(display::SurfaceHandle surface) const noexcept {
  return m_backend->outputForSurface(surface);
}

void WaylandConnection::registerSurfaceOutput(display::SurfaceHandle surface, display::OutputHandle output) {
  m_backend->registerSurfaceOutput(surface, output);
}

void WaylandConnection::notifySurfaceOutputEnter(display::SurfaceHandle surface, display::OutputHandle output) {
  m_backend->notifySurfaceOutputEnter(surface, output);
}

void WaylandConnection::notifySurfaceOutputLeave(display::SurfaceHandle surface, display::OutputHandle output) {
  m_backend->notifySurfaceOutputLeave(surface, output);
}

void WaylandConnection::unregisterSurface(display::SurfaceHandle surface) { m_backend->unregisterSurface(surface); }

void WaylandConnection::notifyOutputReady(display::OutputHandle output) { m_backend->notifyOutputReady(output); }

bool WaylandConnection::recomputeConfiguredScale(WaylandOutput& out) { return m_backend->recomputeConfiguredScale(out); }

void WaylandConnection::notifyGlobal(
    wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version
) {
  // Extensions created from inside onGlobal already saw this global through their replay.
  const std::size_t extensionCount = m_extensions.size();
  for (std::size_t i = 0; i < extensionCount; ++i) {
    m_extensions[i].second->onGlobal(registry, name, interface, version);
  }
}

void WaylandConnection::notifyGlobalRemove(std::uint32_t name) {
  const std::size_t extensionCount = m_extensions.size();
  for (std::size_t i = 0; i < extensionCount; ++i) {
    m_extensions[i].second->onGlobalRemove(name);
  }
}

void WaylandConnection::releaseExtensions() {
  for (auto& [type, extension] : std::views::reverse(m_extensions)) {
    extension->releaseGlobals();
  }
}

std::unique_ptr<DisplayBackend> createDisplayBackend(WaylandConnection& facade, display::ConnectionPurpose purpose) {
#ifdef LUCIOLE_HAVE_X11
  // Sibling connections are a Wayland-only seam (capture sockets); X11 serves the primary connection.
  if (purpose == display::ConnectionPurpose::Primary) {
    const char* env = std::getenv("LUCIOLE_BACKEND");
    const std::string_view choice = env != nullptr ? env : "auto";
    bool useX11 = false;
    if (choice == "x11") {
      useX11 = true;
    } else if (choice != "wayland") {
      const char* waylandDisplay = std::getenv("WAYLAND_DISPLAY");
      const char* xDisplay = std::getenv("DISPLAY");
      useX11 = (waylandDisplay == nullptr || waylandDisplay[0] == '\0') && xDisplay != nullptr && xDisplay[0] != '\0';
    }
    if (useX11) {
      return std::make_unique<X11DisplayBackend>(facade);
    }
  }
#endif
  return std::make_unique<WaylandDisplayBackend>(facade, purpose);
}
