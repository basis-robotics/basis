# Basis Codebase Bug Hunt (`bug-hunt-1`)

This document tracks bugs and weaknesses found in the Basis codebase, ordered from highest-likelihood areas (concurrency, memory, networking) to lowest-likelihood areas (build system, tooling).

## Summary

| # | Area | Issue | Severity | Reproducer Test |
|---|------|-------|----------|-----------------|
| 1 | TCP / Epoll | Race condition in `Epoll::AddFd` can permanently drop socket events | High | `TestTcpTransport.Torture` (flaky) |
| 2 | TCP / Epoll | `Epoll::MainThread` exits permanently on `EINTR` | High | — |
| 3 | TCP | `TcpConnection::Receive` uses `%i` instead of `{}` in log format | Low | — |
| 4 | Synchronizers | `FieldSync` buffers grow without bound on stream desync/drop | Medium | — |
| 5 | Synchronizers | `ApproximatelyEqual` fails to compile / underflows on unsigned types | Medium | `TestSyncField.UnsignedApproximatelyEqual` |
| 6 | Containers | `SubscriberOverallQueue::Pop` returns immediately on expired callbacks | Medium | `SubscriberQueueTest.PopWaitsWhenOnlyExpiredCallbacksPresent` |
| 7 | Containers | `SubscriberQueue` retains consumed `std::function` wrappers | Low | — |
| 8 | Time | `MonotonicTime::SleepUntil` returns early on `EINTR`; `Now()` has a TOCTOU race | Medium | `TestTime.SleepUntilResumesAfterEINTR` |
| 9 | Replayer | `Replayer::LoadRecording` ignores `mcap_reader.open()` errors | Low | — |
| 10 | Replayer | `Replayer::OnRecordLoaded` crashes if a channel has no schema | High | — |
| 11 | Replayer | `Replayer::Run` crashes if an MCAP file has no statistics record | High | — |
| 12 | Replayer / CLI | `replay` prints a raw pointer address on unknown CLI arguments | Low | — |
| 13 | Replayer / CLI | `replay` loops forever waiting for coordinator before validating input file | Medium | — |
| 14 | Python / Tests | `test_validate_unit.py` hardcodes `/basis/unit/schema.yaml` | Low | `python3 -m unittest discover -s python/unit` |
| 15 | Networking | `Socket::Select` uses `FD_SET` without checking `fd < FD_SETSIZE` (stack overflow) | High | — |
| 16 | Networking | `TcpSocket::Connect` leaks `addrinfo` (`freeaddrinfo`) on `socket()` failure | Low | — |
| 17 | Python / Codegen | `generate_unit.py` generates invalid C++ identifiers for topics starting with a digit | Low | — |
| 18 | Python / Codegen | `generate_unit.py` crashes with `ValueError` if `io['type']` lacks `:` | Low | — |

---

## Findings

### 1. `Epoll::AddFd` can permanently lose socket events
- **Where**: `cpp/plugins/transport/tcp/src/epoll.cpp` (lines 65–89)
- **Severity**: High
- **What's wrong**:
  1. Line 66 checks `assert(callbacks.count(fd) == 0)` without locking `callbacks_mutex`, racing with `MainThread()` and `RemoveFd()`.
  2. `epoll_ctl(epoll_fd, EPOLL_CTL_ADD, ...)` is called **before** inserting `fd` into the `callbacks` map. Because `MainThread()` is already running and uses `EPOLLET | EPOLLONESHOT`, an immediately-readable socket can wake up `MainThread()`, fail to find `fd` in `callbacks`, and drop the event. Since `EPOLLONESHOT` is armed, that socket will never fire again.
- **Reproducer**: `TestTcpTransport.Torture` (fails intermittently under full `ctest` runs).

### 2. `Epoll::MainThread` dies permanently on signal interruption (`EINTR`)
- **Where**: `cpp/plugins/transport/tcp/src/epoll.cpp` (lines 34–38)
- **Severity**: High
- **What's wrong**: `epoll_wait` returns `-1` with `errno == EINTR` whenever a signal arrives. `MainThread()` treats any negative return value as fatal and returns, silently killing the entire TCP epoll event loop.

### 3. `TcpConnection::Receive` uses `printf` format specifier in `spdlog`
- **Where**: `cpp/plugins/transport/tcp/src/tcp_connection.cpp` (line 80)
- **Severity**: Low
- **What's wrong**: `BASIS_LOG_ERROR("TcpConnection::Receive Error: %i", errno);` uses `%i` instead of `{}`.

### 4. `FieldSync::OnMessage` can grow memory without bound
- **Where**: `cpp/synchronizers/include/basis/synchronizers/field.h` (line 69)
- **Severity**: Medium
- **What's wrong**: Every incoming message is appended to `sync_buffers` with no maximum size or eviction policy. If one topic stops publishing or has unmatched field values, `sync_buffers` grows until out-of-memory.

### 5. `ApproximatelyEqual` breaks on unsigned types (e.g., `uint64_t` timestamps)
- **Where**: `cpp/synchronizers/include/basis/synchronizers/field.h` (lines 164–168)
- **Severity**: Medium
- **What's wrong**: `std::abs(t1 - t2) <= EPSILON` is ambiguous for unsigned integers (fails to compile) and would underflow when `t1 < t2`.
- **Reproducer**: `TestSyncField.UnsignedApproximatelyEqual` in `cpp/synchronizers/test/test_synchronizers.cpp` (guarded by `#ifdef BASIS_REPRODUCE_COMPILE_BUGS` so the main build stays green).

### 6. `SubscriberOverallQueue::Pop` skips waiting when only expired callbacks are queued
- **Where**: `cpp/core/containers/include/basis/core/containers/subscriber_callback_queue.h` (lines 20–38)
- **Severity**: Medium
- **What's wrong**: `cv.wait_for` only checks `!queue.empty()`. If the queue only contains expired `std::weak_ptr`s (e.g., from a dropped subscriber or evicted by `EnforceLimit()`), `Pop()` drains them and returns `std::nullopt` immediately instead of waiting for the requested timeout. Callers in a poll loop can busy-spin.
- **Reproducer**: `SubscriberQueueTest.PopWaitsWhenOnlyExpiredCallbacksPresent` in `cpp/core/containers/test/test_containers.cpp` (fails: returns in `0ms` instead of `>= 80ms`).

### 7. `SubscriberQueue` retains consumed `std::function` wrappers
- **Where**: `cpp/core/containers/include/basis/core/containers/subscriber_callback_queue.h` (lines 28–31, 72–93)
- **Severity**: Low
- **What's wrong**: `SubscriberOverallQueue::Pop` moves out the `std::function` (which frees its captured data), but `SubscriberQueue::callbacks` still holds the `std::shared_ptr<std::function<void()>>` until `limit` new callbacks are pushed.

### 8. `MonotonicTime::SleepUntil` returns early on `EINTR` & `Now()` has a TOCTOU race
- **Where**: `cpp/core/time/src/time.cpp` (lines 22–25, 45–48)
- **Severity**: Medium
- **What's wrong**:
  1. `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr)` ignores its return value, so any signal (`EINTR`) causes `SleepUntil` to wake up early.
  2. `Now()` checks `UsingSimulatedTime()` and then reads `simulated_time_ns` a second time; if another thread resets it to `INVALID_NSECS` in between, `Now()` returns `INVALID_NSECS`.
- **Reproducer**: `TestTime.SleepUntilResumesAfterEINTR` in `cpp/core/time/test/test_time.cpp` (fails: `SleepUntil(100ms)` returns in `~20ms` when interrupted by `SIGUSR1`).

### 9. `Replayer::LoadRecording` ignores `mcap_reader.open()` errors
- **Where**: `cpp/replayer/src/replayer.cpp` (lines 20–26)
- **Severity**: Low
- **What's wrong**: The `status` from `mcap_reader.open(...)` is immediately overwritten by `mcap_reader.readSummary(...)` without checking if `open()` succeeded.

### 10. `Replayer::OnRecordLoaded` crashes on channels without a schema
- **Where**: `cpp/replayer/src/replayer.cpp` (lines 35–37)
- **Severity**: High
- **What's wrong**: `mcap_reader.schema(channel->schemaId)` returns `nullptr` for schemaless channels (`schemaId == 0`) or missing schemas, and `mcap_schema->name` dereferences it without a null check.

### 11. `Replayer::Run` crashes if an MCAP file has no statistics record
- **Where**: `cpp/replayer/src/replayer.cpp` (lines 60, 76–78)
- **Severity**: High
- **What's wrong**: `mcap_reader.statistics()` returns `std::optional<mcap::Statistics>`, which is dereferenced unconditionally (`statistics->messageStartTime`). Additionally, `time_publisher` is advertised inside the channel loop (line 60) instead of once, leaving it null if there are 0 channels.
