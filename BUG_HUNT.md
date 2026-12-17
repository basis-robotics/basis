# Basis Codebase Bug Hunt (`bug-hunt-1`)

## Strategy: Ranked Exploration (Most Likely -> Least Likely)

To avoid focusing only on the most obvious targets, we explore the codebase in ranked order from highest-likelihood bug areas to lowest-likelihood:

1. **Concurrency, Threading, & Synchronization** (`cpp/core/threading`, `cpp/synchronizers`, `cpp/core/coordinator`, `cpp/plugins/transport/tcp/src/epoll.cpp`)
2. **Memory Safety, Lifetimes, & Resource Management** (`cpp/core/containers`, `cpp/core/serialization`, `cpp/plugins/serialization`)
3. **Transport, Networking, & IPC** (`cpp/core/networking`, `cpp/plugins/transport`)
4. **Time, Clocks, & Playback/Recording** (`cpp/core/time`, `cpp/recorder`, `cpp/replayer`)
5. **Lifecycle, Launch, & Coordinator** (`cpp/launch`, `cpp/core/coordinator`, `cpp/unit`)
6. **CLI, Arguments, & Config Parsing** (`cpp/arguments`, `cpp/cli`, `python/unit`)
7. **Code Generation & Python Tooling** (`python/unit`)
8. **Build System & Portability** (`CMakeLists.txt`, `unit/`)

---

## Findings

### 1. `Epoll::AddFd` Race Condition / Lost Edge-Triggered Event
- **Location**: `cpp/plugins/transport/tcp/src/epoll.cpp:65-89`
- **Severity**: High (Permanent hang / lost socket events)
- **Details**:
  1. `assert(callbacks.count(fd) == 0);` (line 66) accesses `callbacks` without holding `callbacks_mutex`, causing a data race with `MainThread()` and `RemoveFd()`.
  2. `epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &event)` (line 79) is called **before** inserting `fd` into `callbacks` (line 86). Because `epoll_main_thread` is already running and `EPOLLET | EPOLLONESHOT` is used, if `fd` is immediately readable, `MainThread()` can wake up, fail to find `fd` in `callbacks`, and drop the event. Because of `EPOLLONESHOT` + `EPOLLET`, `fd` will never be reactivated and will hang forever.

### 2. `Epoll::MainThread` Exits Permanently on `EINTR`
- **Location**: `cpp/plugins/transport/tcp/src/epoll.cpp:34-38`
- **Severity**: High (Silent event loop death)
- **Details**:
  `epoll_wait` returns `-1` with `errno == EINTR` when interrupted by a signal (e.g., `SIGCHLD`, `SIGWINCH`, debugger attach). `MainThread()` treats any `nfds < 0` as fatal and returns immediately, silently killing all TCP epoll event processing.

### 3. `TcpConnection::Receive` Format String Bug
- **Location**: `cpp/plugins/transport/tcp/src/tcp_connection.cpp:80`
- **Severity**: Low (Broken error log)
- **Details**:
  Uses `printf`-style `%i` instead of `fmt`/`spdlog` `{}`:
  ```cpp
  BASIS_LOG_ERROR("TcpConnection::Receive Error: %i", errno);
  ```

### 4. `FieldSync::OnMessage` Unbounded Memory Growth
- **Location**: `cpp/synchronizers/include/basis/synchronizers/field.h:69`
- **Severity**: Medium (Memory leak / OOM under stream desync or drop)
- **Details**:
  `std::get<INDEX>(sync_buffers).push_back(msg);` appends every incoming message to `sync_buffers` with no maximum buffer size or eviction policy. If one topic stops publishing or has unmatched field values, `sync_buffers` grows unboundedly until OOM.

### 5. `ApproximatelyEqual` Unsigned Integer Underflow
- **Location**: `cpp/synchronizers/include/basis/synchronizers/field.h:164-168`
- **Severity**: Medium (Incorrect sync matching / UB)
- **Details**:
  ```cpp
  template <auto EPSILON> struct ApproximatelyEqual {
    template <typename T1, typename T2> auto operator()(const T1 &t1, const T2 &t2) {
      return std::abs(t1 - t2) <= EPSILON;
    }
  };
  ```
  If `T1`/`T2` are unsigned (e.g., `uint64_t` nanosecond timestamps), `t1 - t2` wraps around on underflow when `t1 < t2`, and `std::abs` on unsigned types is ill-formed in standard C++.
