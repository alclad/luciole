#pragma once

#include "ui/controls/context_menu_popup.h"
#include "ui/controls/select_popup_context.h"
#include "ui/surface_shadow.h"

#include <cstdint>
#include <optional>

class RenderContext;
class WaylandConnection;
struct KeyboardEvent;
struct PointerEvent;

// A Select's dropdown is a context menu: this adapter maps DropdownRequest onto the shared
// ContextMenuPopup / ContextMenuControl stack so rows, scrolling, and keyboard navigation have a
// single implementation. Owners hold one instance per surface and route events into it.
class SelectDropdownPopup : public SelectPopupContext {
public:
  SelectDropdownPopup(WaylandConnection& wayland, RenderContext& renderContext);
  ~SelectDropdownPopup() override;

  void setParent(PopupParentAttach attach, display::SurfaceHandle parentSurface, display::OutputHandle output);
  void setParent(display::RoleHandle parentRole, display::SurfaceHandle parentSurface, display::OutputHandle output);
  void setShadowConfig(const ShadowStyle& shadow);
  // Text size multiplier for dropdowns opened after this call; nullopt follows the RenderContext.
  void setTextScale(std::optional<float> scale);

  void openSelectDropdown(const DropdownRequest& request, DropdownCallbacks callbacks) override;
  void closeSelectDropdown() override;
  bool isSelectDropdownOpen() const override;

  bool onPointerEvent(const PointerEvent& event);
  void onKeyboardEvent(const KeyboardEvent& event);

  display::SurfaceHandle surfaceHandle() const noexcept;
  display::RoleHandle roleHandle() const noexcept;
  std::uint32_t popupWidth() const noexcept;
  std::uint32_t popupHeight() const noexcept;

private:
  ContextMenuPopup m_popup;
  PopupParentAttach m_parentAttach;
  display::RoleHandle m_parentXdgSurface = nullptr;
  display::SurfaceHandle m_parentWlSurface = nullptr;
  display::OutputHandle m_parentOutput = nullptr;
  std::optional<float> m_textScale;
};
