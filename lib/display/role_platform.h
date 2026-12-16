#pragma once

#include "display/handles.h"
#include "display/role_config.h"

#include <cstdint>
#include <string>

// Per-role backend seams. ToplevelSurface/PopupSurface own the backend-neutral
// state (pending sizes, lifecycle callbacks, liveness tokens); the platform owns
// every display-server role object and protocol call for one role.

class ToplevelPlatform {
public:
  virtual ~ToplevelPlatform() = default;
  // Creates the role on the owner's already-created native surface. Returns the role handle, or nullptr on failure.
  virtual display::RoleHandle create(const ToplevelSurfaceConfig& config) = 0;
  virtual void destroy() = 0;
  virtual display::RoleHandle roleHandle() const noexcept = 0;
  virtual void setMinSize(std::uint32_t w, std::uint32_t h) = 0;
  virtual void beginMove(std::uint32_t serial) = 0;
  virtual void beginResize(std::uint32_t serial, std::uint32_t edges) = 0;
  virtual void minimize() = 0;
  virtual void setMaximized(bool on) = 0;
  virtual void setFullscreen(bool on) = 0;
  virtual void setTitle(const std::string& title) = 0;
  virtual void showWindowMenu(std::uint32_t serial, std::int32_t x, std::int32_t y) = 0;
  virtual void commit() = 0;
};

class PopupPlatform {
public:
  virtual ~PopupPlatform() = default;
  // parentRole == nullptr: parentless popup (attach callback assigns parent later).
  virtual display::RoleHandle create(const PopupSurfaceConfig& config, display::RoleHandle parentRole) = 0;
  virtual void destroy() = 0;
  virtual display::RoleHandle roleHandle() const noexcept = 0;
  virtual void wireGrab(const PopupSurfaceConfig& config) = 0;
  virtual void unenrollGrabHost() = 0;
  // Returns true if a reposition was issued (version supports it). token is supplied by the facade.
  virtual bool reposition(const PopupSurfaceConfig& config, std::uint32_t token) = 0;
  virtual void commit() = 0;
};
