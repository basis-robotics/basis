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
- **Reproducer Test**: `TestSyncField.UnsignedApproximatelyEqual` in `cpp/synchronizers/test/test_synchronizers.cpp` (guarded by `#ifdef BASIS_REPRODUCE_COMPILE_BUGS` because it fails to compile).

### 6. `SubscriberOverallQueue::Pop` Spurious Immediate Return on Expired Callbacks
- **Location**: `cpp/core/containers/include/basis/core/containers/subscriber_callback_queue.h:20-38`
- **Severity**: Medium (Busy-spin / missed wait timeout)
- **Details**:
  `cv.wait_for` only checks `!queue.empty()`. If `queue` contains only expired `std::weak_ptr`s (evicted by `SubscriberQueue::EnforceLimit()`), `Pop()` wakes up, drains the expired entries, and returns `std::nullopt` immediately without waiting for the remaining `sleep` duration, which can cause a busy-spin in callers.
- **Reproducer Test**: `SubscriberQueueTest.PopWaitsWhenOnlyExpiredCallbacksPresent` in `cpp/core/containers/test/test_containers.cpp` (fails at runtime: returns in 0ms instead of waiting >=80ms).

### 7. `SubscriberQueue::callbacks` Retains Consumed `std::function` Wrappers
- **Location**: `cpp/core/containers/include/basis/core/containers/subscriber_callback_queue.h:28-31, 72-93`
- **Severity**: Low (Retains `shared_ptr<std::function<void()>>` until `limit` new callbacks arrive)
- **Details**:
  `SubscriberOverallQueue::Pop` locks `front` (`weak_ptr`), pops it from `overall_queue`, and does `return std::move(*front_ptr);`. While moving out of `std::function` releases its captured state, `SubscriberQueue::callbacks` still holds the `std::shared_ptr<std::function<void()>>` until `limit` more callbacks are pushed.

### 8. `MonotonicTime::SleepUntil` Ignores `EINTR` & `Now()` TOCTOU on `simulated_time_ns`
- **Location**: `cpp/core/time/src/time.cpp:22-25, 45-48`
- **Severity**: Medium (Premature wakeup on signals; race returning `INVALID_NSECS`)
- **Details**:
  1. `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr);` (line 47) ignores its return value. Any signal (`EINTR`) causes `SleepUntil` to return early.
  2. `Now()` (lines 23-24) calls `UsingSimulatedTime()` (reading `simulated_time_ns`) and then reads `simulated_time_ns` a second time. If another thread resets `simulated_time_ns` to `INVALID_NSECS` between the two atomic loads, `Now()` returns `INVALID_NSECS`.
- **Reproducer Test**: `TestTime.SleepUntilResumesAfterEINTR` in `cpp/core/time/test/test_time.cpp` (fails at runtime: `SleepUntil(100ms)` returns in ~20ms when interrupted by `SIGUSR1`).

### 9. `Replayer::LoadRecording` Ignores `mcap_reader.open()` Failure
- **Location**: `cpp/replayer/src/replayer.cpp:20-26`
- **Severity**: Low (Misleading error / unnecessary `readSummary` call)
- **Details**:
  `auto status = mcap_reader.open(...)` is immediately overwritten by `status = mcap_reader.readSummary(...)` without checking if `open()` succeeded.

### 10. `Replayer::OnRecordLoaded` Null Pointer Dereference on Missing Schema
- **Location**: `cpp/replayer/src/replayer.cpp:35-37`
- **Severity**: High (Crash / segfault on schemaless or malformed MCAP channels)
- **Details**:
  `mcap_reader.schema(channel->schemaId)` returns `nullptr` if `schemaId == 0` or the schema is missing, and `mcap_schema->name` dereferences it unconditionally.

### 11. `Replayer::Run` Unchecked `std::optional` Dereference on `statistics()`
- **Location**: `cpp/replayer/src/replayer.cpp:76-78`
- **Severity**: High (Undefined behavior / crash on MCAP files without statistics)
- **Details**:
  `mcap_reader.statistics()` returns `std::optional<mcap::Statistics>`. Calling `statistics->messageStartTime` without checking `statistics.has_value()` is UB on MCAP files lacking a statistics record. Additionally, `time_publisher` is advertised inside the channel loop (line 60) rather than once, so an empty recording leaves `time_publisher` null.


