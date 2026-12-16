#include "app/main_loop.h"

#include "core/poll_source.h"
#include "wayland/surface.h"
#include "wayland/wayland_connection.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <poll.h>
#include <stdexcept>
#include <unordered_map>
#include <utility>

MainLoop::MainLoop(WaylandConnection& wayland, std::vector<PollSource*> sources, std::function<bool()> running)
    : m_wayland(wayland), m_sources(std::move(sources)), m_running(std::move(running)) {}

void MainLoop::run() {
  using Clock = std::chrono::steady_clock;
  std::unordered_map<PollSource*, Clock::time_point> deadlines;
  while (m_running()) {
    if (m_wayland.dispatchPending() < 0) {
      throw std::runtime_error("display dispatch failed");
    }
    Surface::drainPendingFrameWork();
    Surface::drainPendingRenders();
    if (!m_running()) {
      break;
    }

    std::vector<pollfd> fds{{.fd = m_wayland.displayFd(), .events = POLLIN, .revents = 0}};
    std::vector<std::size_t> starts;
    int timeout = -1;
    const auto now = Clock::now();
    for (auto* source : m_sources) {
      starts.push_back(source->addPollFds(fds));
      const int requested = source->pollTimeoutMs();
      if (requested >= 0) {
        const auto proposed = now + std::chrono::milliseconds(requested);
        auto [it, inserted] = deadlines.try_emplace(source, proposed);
        if (!inserted) {
          it->second = std::min(it->second, proposed);
        }
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(it->second - now).count();
        const int vote = static_cast<int>(std::max<std::int64_t>(0, remaining));
        timeout = timeout < 0 ? vote : std::min(timeout, vote);
      } else {
        deadlines.erase(source);
      }
    }
    if (Surface::hasPendingFrameWork() || Surface::hasPendingRenders()) {
      timeout = 0;
    }

    // Every successful prepareRead is paired with readEvents or cancelRead.
    // Noctalia's poll loop uses this ordering to avoid sleeping on queued events.
    if (m_wayland.prepareRead() != 0) {
      continue;
    }
    if (m_wayland.flush() < 0) {
      if (errno == EAGAIN) {
        fds.front().events |= POLLOUT;
      } else {
        m_wayland.cancelRead();
        throw std::runtime_error("display flush failed");
      }
    }
    const int result = ::poll(fds.data(), fds.size(), timeout);
    if (result < 0) {
      m_wayland.cancelRead();
      if (errno == EINTR) {
        continue;
      }
      throw std::runtime_error("event polling failed");
    }
    if ((fds.front().revents & POLLIN) != 0) {
      if (m_wayland.readEvents() < 0) {
        throw std::runtime_error("display connection lost");
      }
    } else {
      m_wayland.cancelRead();
    }
    if ((fds.front().revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
      throw std::runtime_error("display connection closed");
    }
    if (m_wayland.dispatchPending() < 0) {
      throw std::runtime_error("display dispatch failed");
    }
    const auto dispatchedAt = Clock::now();
    for (std::size_t i = 0; i < m_sources.size(); ++i) {
      if (auto it = deadlines.find(m_sources[i]); it != deadlines.end() && dispatchedAt >= it->second) {
        deadlines.erase(it);
      }
      m_sources[i]->dispatch(fds, starts[i]);
    }
  }
}
