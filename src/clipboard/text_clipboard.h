#pragma once

#include "clipboard/app_clipboard.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <wayland-client.h>

namespace luciole {
  // Text, file selection and drag/drop share the ordinary application data device.
  class WaylandTextClipboard final : public AppClipboard {
  public:
    WaylandTextClipboard(
        wl_display* display, wl_data_device_manager* manager, wl_seat* seat, std::function<std::uint32_t()> serial,
        wl_compositor* compositor, wl_shm* shm
    );
    ~WaylandTextClipboard() override;
    WaylandTextClipboard(const WaylandTextClipboard&) = delete;
    WaylandTextClipboard& operator=(const WaylandTextClipboard&) = delete;
    bool available() const override;
    std::optional<std::string> clipboardText() override;
    void setClipboardText(std::string text) override;
    void requestClipboardText(std::function<void(std::optional<std::string>)> callback) override;

    bool setFiles(FilePayload payload) override;
    bool hasFiles() const override;
    // True while the selection offers image data Luciole can paste as a new file.
    bool hasImage() const override;
    bool isCut(const Location& location) const override;
    void requestFiles(std::function<void(std::optional<ClipboardFiles>)> callback) override;
    void requestImage(std::function<void(std::optional<ClipboardImage>)> callback) override;
    bool claimMove(std::uint64_t revision) override;
    void finishMove(const ClipboardFiles& selection, const std::vector<TransferResult>& results) override;
    // Selection notifications precede keyboard enter. Resume only after both.
    void keyboardFocusEntered() override;
    void setChangedCallback(std::function<void()> callback) override;
    bool startDrag(
        FilePayload payload, display::SurfaceHandle origin, std::uint32_t pressSerial, const LoadedImageFile* image,
        std::function<void()> finished, std::optional<DragAction> forcedAction,
        std::function<void(std::optional<DragAction>)> actionChanged
    ) override;
    // The drag starts with the press serial; URI data can be prepared asynchronously on demand.
    bool startDeferredDrag(
        DeferredFileDrag request, display::SurfaceHandle origin, std::uint32_t pressSerial, const LoadedImageFile* image,
        std::function<void()> finished, std::function<void(std::optional<DragAction>)> actionChanged,
        std::function<void(bool)> retired = {}
    ) override;
    const FilePayload* dragFiles() const override;
    void refreshDrag() override;
    void cancelDrag(bool includeDropped = false) override;
    void setDropCallbacks(std::function<FileDropTarget(display::SurfaceHandle, float, float)> hover, std::function<void()> leave)
        override;

  private:
    struct State;
    std::shared_ptr<State> m_state;
  };
} // namespace luciole
