// v1.00 — Bounded signal and teardown watchdog.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 dcmpbass
#include "shutdown_guard.h"

#if !defined(_WIN32)
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <mutex>
#include <poll.h>
#include <pthread.h>
#include <system_error>
#include <thread>
#include <unistd.h>
#endif

namespace remix {
#if !defined(_WIN32)
namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kGracePeriod = std::chrono::seconds(5);

static_assert(std::atomic<bool>::is_always_lock_free);
static_assert(std::atomic<int>::is_always_lock_free);

std::mutex g_lifecycle_mutex;
std::atomic<bool> g_active{false};
std::atomic<int> g_in_handler{0};
int g_wake_write_fd = -1;
int g_wake_read_fd = -1;
struct sigaction g_prev_int{};
struct sigaction g_prev_term{};
std::thread g_watchdog;

void WakeWatchdog() noexcept {
  const unsigned char wake = 1;
  while (::write(g_wake_write_fd, &wake, sizeof(wake)) < 0 && errno == EINTR) {
  }
}

void ChainPreviousAction(const struct sigaction& previous, int sig, siginfo_t* info,
                         void* context) {
  if (previous.sa_handler == nullptr || previous.sa_handler == SIG_DFL ||
      previous.sa_handler == SIG_IGN) {
    return;
  }
  if ((previous.sa_flags & SA_SIGINFO) != 0) {
    previous.sa_sigaction(sig, info, context);
  } else {
    previous.sa_handler(sig);
  }
}

void SignalTrampoline(int sig, siginfo_t* info, void* context) {
  const int saved_errno = errno;
  g_in_handler.fetch_add(1);
  if (g_active.load()) {
    WakeWatchdog();
    errno = saved_errno;
    ChainPreviousAction(sig == SIGINT ? g_prev_int : g_prev_term, sig, info, context);
  }
  g_in_handler.fetch_sub(1);
  errno = saved_errno;
}

void RestoreIfOurs(int sig, const struct sigaction& previous) {
  struct sigaction current{};
  if (::sigaction(sig, nullptr, &current) == 0 && (current.sa_flags & SA_SIGINFO) != 0 &&
      current.sa_sigaction == SignalTrampoline) {
    ::sigaction(sig, &previous, nullptr);
  }
}

bool CreateWakePipe(int fds[2]) {
#if defined(__linux__)
  if (::pipe2(fds, O_CLOEXEC | O_NONBLOCK) == 0) {
    return true;
  }
#endif
  if (::pipe(fds) != 0) {
    return false;
  }
  for (int i = 0; i < 2; ++i) {
    if (::fcntl(fds[i], F_SETFD, FD_CLOEXEC) < 0 ||
        ::fcntl(fds[i], F_SETFL, O_NONBLOCK) < 0) {
      ::close(fds[0]);
      ::close(fds[1]);
      return false;
    }
  }
  return true;
}

void WatchdogMain(int read_fd) {
  auto deadline = Clock::time_point::max();
  struct pollfd wake{read_fd, POLLIN, 0};
  for (;;) {
    int timeout_ms = -1;
    if (deadline != Clock::time_point::max()) {
      const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
      if (remaining.count() <= 0) {
        break;
      }
      timeout_ms = static_cast<int>(remaining.count());
    }
    if (::poll(&wake, 1, timeout_ms) < 0) {
      if (errno == EINTR) {
        continue;
      }
      return;
    }
    if ((wake.revents & (POLLHUP | POLLERR | POLLNVAL)) != 0) {
      return;
    }
    if ((wake.revents & POLLIN) != 0) {
      if (deadline == Clock::time_point::max()) {
        deadline = Clock::now() + kGracePeriod;
      }
      unsigned char bytes[64];
      const auto n = ::read(read_fd, bytes, sizeof(bytes));
      if (n == 0 || (n < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) {
        return;
      }
    }
  }
  // Teardown can hold libc or SDK locks, so the deadline path exits directly.
  if (g_active.exchange(false)) {
    ::_exit(0);
  }
}

void CloseWakePipe() {
  // Closing the writer wakes poll even when the pipe is full.
  ::close(g_wake_write_fd);
  if (g_watchdog.joinable()) {
    g_watchdog.join();
  }
  ::close(g_wake_read_fd);
  g_wake_write_fd = -1;
  g_wake_read_fd = -1;
}

void StopWatchdog() {
  RestoreIfOurs(SIGINT, g_prev_int);
  RestoreIfOurs(SIGTERM, g_prev_term);
  g_active.store(false);
  while (g_in_handler.load() != 0) {
    std::this_thread::yield();
  }
  CloseWakePipe();
}

}  // namespace
#endif

void InstallShutdownGuard() {
#if !defined(_WIN32)
  std::lock_guard lock(g_lifecycle_mutex);
  if (g_watchdog.joinable()) {
    return;
  }
  if (::sigaction(SIGINT, nullptr, &g_prev_int) != 0 ||
      ::sigaction(SIGTERM, nullptr, &g_prev_term) != 0) {
    return;
  }
  int fds[2];
  if (!CreateWakePipe(fds)) {
    return;
  }
  g_wake_read_fd = fds[0];
  g_wake_write_fd = fds[1];

  sigset_t blocked, old_mask;
  ::sigemptyset(&blocked);
  ::sigaddset(&blocked, SIGINT);
  ::sigaddset(&blocked, SIGTERM);
  if (::pthread_sigmask(SIG_BLOCK, &blocked, &old_mask) != 0) {
    CloseWakePipe();
    return;
  }
  try {
    g_watchdog = std::thread(WatchdogMain, g_wake_read_fd);
  } catch (const std::system_error&) {
    ::pthread_sigmask(SIG_SETMASK, &old_mask, nullptr);
    CloseWakePipe();
    return;
  }

  struct sigaction action{};
  action.sa_sigaction = SignalTrampoline;
  action.sa_mask = blocked;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK;
  g_active.store(true);
  if (::sigaction(SIGINT, &action, nullptr) != 0 || ::sigaction(SIGTERM, &action, nullptr) != 0) {
    StopWatchdog();
  }
  ::pthread_sigmask(SIG_SETMASK, &old_mask, nullptr);
#endif
}

void ArmShutdownDeadline() {
#if !defined(_WIN32)
  std::lock_guard lock(g_lifecycle_mutex);
  if (g_active.load()) {
    WakeWatchdog();
  }
#endif
}

void DisarmShutdownGuard() {
#if !defined(_WIN32)
  std::lock_guard lock(g_lifecycle_mutex);
  if (g_watchdog.joinable()) {
    StopWatchdog();
  }
#endif
}

}  // namespace remix
