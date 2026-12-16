#pragma once

#include "clipboard/file_payload.h"
#include "display/handles.h"
#include "core/text_clipboard.h"
#include "render/core/image_decoder.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace luciole {
  struct ClipboardFiles {
    FilePayload payload;
    std::uint64_t revision;
  };
  // Raw image bytes from a foreign clipboard offer, with the file extension of the MIME type they arrived as.
  struct ClipboardImage {
    std::string extension;
    std::string bytes;
  };
  using DropCompletion = std::function<void(bool)>;
  using FileDragReply = std::function<void(std::optional<FilePayload>)>;
  using DeferredFileDrag = std::function<void(FileDragReply)>;
  enum class DragAction { Copy, Move, Ask };
  struct DropOptions {
    DragAction action = DragAction::Copy;
    bool canCopy = false, canMove = false;
    // Drop point in window scene coordinates, used to anchor the action menu.
    float x = 0.0F, y = 0.0F;
    // Select once before starting work. Link uses the non-destructive Copy wire action.
    std::function<bool(TransferAction)> select;
  };
  using FileDropHandler = std::function<void(FilePayload, DropOptions, DropCompletion)>;
  struct FileDropTarget {
    FileDropHandler receive = nullptr;
    // The source application performs extraction; completion acknowledges only the request handoff.
    std::function<void(ExtractionOffer, DropCompletion)> extract = nullptr;
    std::function<void(std::string)> failed = nullptr;
    DragAction preferred = DragAction::Move;
    bool copyOnly = false;
    bool moveOnly = false;
  };

  // Transport-neutral application clipboard: text, file selection and drag/drop. The Wayland implementation
  // shares the ordinary application data device; other transports provide their own backend.
  class AppClipboard : public TextClipboard {
  public:
    ~AppClipboard() override = default;
    virtual bool available() const = 0;
    std::optional<std::string> clipboardText() override = 0;
    void setClipboardText(std::string text) override = 0;
    void requestClipboardText(std::function<void(std::optional<std::string>)> callback) override = 0;

    virtual bool setFiles(FilePayload payload) = 0;
    virtual bool hasFiles() const = 0;
    // True while the selection offers image data Luciole can paste as a new file.
    virtual bool hasImage() const = 0;
    virtual bool isCut(const Location& location) const = 0;
    virtual void requestFiles(std::function<void(std::optional<ClipboardFiles>)> callback) = 0;
    virtual void requestImage(std::function<void(std::optional<ClipboardImage>)> callback) = 0;
    virtual bool claimMove(std::uint64_t revision) = 0;
    virtual void finishMove(const ClipboardFiles& selection, const std::vector<TransferResult>& results) = 0;
    // Selection notifications precede keyboard enter. Resume only after both.
    virtual void keyboardFocusEntered() = 0;
    virtual void setChangedCallback(std::function<void()> callback) = 0;
    virtual bool startDrag(
        FilePayload payload, display::SurfaceHandle origin, std::uint32_t pressSerial, const LoadedImageFile* image,
        std::function<void()> finished, std::optional<DragAction> forcedAction,
        std::function<void(std::optional<DragAction>)> actionChanged
    ) = 0;
    // The drag starts with the press serial; URI data can be prepared asynchronously on demand.
    virtual bool startDeferredDrag(
        DeferredFileDrag request, display::SurfaceHandle origin, std::uint32_t pressSerial, const LoadedImageFile* image,
        std::function<void()> finished, std::function<void(std::optional<DragAction>)> actionChanged,
        std::function<void(bool)> retired = {}
    ) = 0;
    virtual const FilePayload* dragFiles() const = 0;
    virtual void refreshDrag() = 0;
    virtual void cancelDrag(bool includeDropped = false) = 0;
    virtual void
    setDropCallbacks(std::function<FileDropTarget(display::SurfaceHandle, float, float)> hover, std::function<void()> leave) = 0;
  };
} // namespace luciole
