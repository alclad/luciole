#pragma once

#ifdef LUCIOLE_HAVE_X11

#include "clipboard/app_clipboard.h"
#include "core/poll_source.h"

#include <memory>

namespace luciole {
  // ICCCM CLIPBOARD selection implementation: UTF8_STRING/STRING text, file offers
  // (text/uri-list, x-special/gnome-copied-files, application/x-kde-cutselection)
  // both published and read from foreign owners with INCR support, XFixes ownership
  // notifications. Image offers and XDND drag-and-drop are later stage-2 steps.
  //
  // The clipboard owns a private XCB connection so its utility window can serve
  // SelectionRequest events from the main poll loop without coupling lib/x11's event
  // router to src/. As a PollSource it contributes that connection's fd to MainLoop.
  class X11TextClipboard final : public AppClipboard, public PollSource {
  public:
    X11TextClipboard();
    ~X11TextClipboard() override;
    X11TextClipboard(const X11TextClipboard&) = delete;
    X11TextClipboard& operator=(const X11TextClipboard&) = delete;

    bool available() const override;
    std::optional<std::string> clipboardText() override;
    void setClipboardText(std::string text) override;
    void requestClipboardText(std::function<void(std::optional<std::string>)> callback) override;

    bool setFiles(FilePayload payload) override;
    bool hasFiles() const override;
    bool hasImage() const override;
    bool isCut(const Location& location) const override;
    void requestFiles(std::function<void(std::optional<ClipboardFiles>)> callback) override;
    void requestImage(std::function<void(std::optional<ClipboardImage>)> callback) override;
    bool claimMove(std::uint64_t revision) override;
    void finishMove(const ClipboardFiles& selection, const std::vector<TransferResult>& results) override;
    void keyboardFocusEntered() override;
    void setChangedCallback(std::function<void()> callback) override;
    bool startDrag(
        FilePayload payload, display::SurfaceHandle origin, std::uint32_t pressSerial, const LoadedImageFile* image,
        std::function<void()> finished, std::optional<DragAction> forcedAction,
        std::function<void(std::optional<DragAction>)> actionChanged
    ) override;
    bool startDeferredDrag(
        DeferredFileDrag request, display::SurfaceHandle origin, std::uint32_t pressSerial, const LoadedImageFile* image,
        std::function<void()> finished, std::function<void(std::optional<DragAction>)> actionChanged,
        std::function<void(bool)> retired = {}
    ) override;
    const FilePayload* dragFiles() const override;
    void refreshDrag() override;
    void cancelDrag(bool includeDropped = false) override;
    void setDropCallbacks(
        std::function<FileDropTarget(display::SurfaceHandle, float, float)> hover, std::function<void()> leave
    ) override;

    // PollSource
    int pollTimeoutMs() const override;
    void dispatch(const std::vector<pollfd>& fds, std::size_t startIdx) override;

  private:
    struct State;
    std::unique_ptr<State> m_state;

    void doAddPollFds(std::vector<pollfd>& fds) override;
  };
} // namespace luciole

#endif // LUCIOLE_HAVE_X11
