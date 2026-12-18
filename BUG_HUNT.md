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
| 19 | Launch / UX | `FindUnit` hardcodes `/opt/basis/unit/` (local builds cannot run `basis launch`) | High | `basis launch launch_two_process.yaml` |
| 20 | Launch / CLI | `basis launch --mermaid` crashes with `SIGABRT` when a unit is missing | Medium | `basis launch --mermaid launch_two_process.yaml` |
| 21 | Launch / CLI | `basis launch --process <unknown>` crashes with `SIGABRT` (`std::out_of_range`) | Medium | `TestLaunchDefinition.NonexistentProcessFilterDoesNotThrow` |
| 22 | Replayer / CLI | `replay` always exits `0` even when `Replayer::Run()` fails | Medium | `replay /tmp/empty.mcap` |
| 23 | Launch | `LaunchWithProcessForks` ignores `SIGTERM`; `readlink` return unchecked | Medium | — |
| 24 | Launch / CLI | `basis launch` crashes with `SIGABRT` on malformed YAML syntax | Medium | `basis launch --dry-run /tmp/bad.launch.yaml` |
| 25 | CLI | `basis topic info` / `TopicCommand` returns `1` as `bool` (`true`), exiting `0` on errors | Low | `basis topic info /nonexistent` |
| 26 | Python / Codegen | Generated `Base::cached_args` is `private` with no getter | Medium | — |
| 27 | Python / Codegen | `generate_unit.py` crashes with `UndefinedError` if `cpp_includes` is omitted | Medium | `python/unit/test_generate_unit.py` |
| 28 | Python / Codegen | `generate_unit.py` runs twice per invocation (missing `if __name__ == "__main__"`) | Low | `python/unit/test_generate_unit.py` |
| 29 | Python / Codegen | Unescaped `help` string in `.unit.yaml` generates invalid C++ | Medium | `python/unit/test_generate_unit.py` |
| 30 | Python / Codegen | Hyphenated `.unit.yaml` filenames generate invalid C++ (`namespace unit::my - unit`) | Low | `python/unit/test_generate_unit.py` |
| 31 | Launch / CLI | Omitting `type` on a launch `args` entry crashes with `SIGABRT` | Medium | `TestLaunchDefinition.MissingArgTypeDoesNotThrow` |
| 32 | Launch / CLI | Setting both `optional: true` and `default:` in launch `args` crashes with `SIGABRT` | Medium | `TestLaunchDefinition.OptionalAndDefaultReturnsNullopt` |
| 33 | Transport | `SubscriberBase` hardcodes `"127.0.0.1"` (no multi-host TCP pub/sub) | High | — |
| 34 | Transport | `SubscriberBase` matches `inproc` by `getpid()` (breaks across containers) | Medium | — |
| 35 | Transport | `SubscriberBase` never reconnects after a TCP disconnect | Medium | — |
| 36 | Transport | `IncompleteMessagePacket` never validates magic bytes or `data_size` (up to 4GB alloc) | Medium | — |
| 37 | Foxglove | `split_serializer_and_schema` mishandles missing `:`; channel removal logs `schema` | Low | — |
| 38 | Recorder | `glob::GlobToRegex` compiles raw glob `pattern` instead of `regex_str` | High | — |
| 39 | Recorder | `Recorder::Split` produces MCAP files missing all schemas and channels | High | — |
| 40 | Recorder | `AsyncRecorder` data race between `WorkThread()` and `RegisterTopic()` | High | — |
| 41 | Recorder | `Recorder::WriteMessage` crashes on unregistered or filtered-out topics | Medium | — |
| 42 | Serialization | `ProtobufSerializer::LoadSchema` permanently caches failed schemas | Medium | — |
| 43 | Serialization | `RosmsgSerializer::DumpMessageJSONString` dereferences null `parser` | High | — |
| 44 | Serialization | `RosmsgSerializer` serialize/deserialize do not catch `StreamOverrunException` | Medium | — |
| 45 | Replayer | `Replayer::Run` sorts by `LogTimeOrder` while pacing by `publishTime` | Low | — |
| 46 | Coordinator | `Coordinator::Connection` calls `SetNonblocking()` on moved-from socket | High | — |
| 47 | Coordinator | `CoordinatorConnector::Update` dereferences `DeserializeFromSpan` without null check | High | — |
| 48 | TCP | `TcpPublisher::SetMaxQueueSize` data race on `senders` and `max_queue_size` | Medium | — |
| 49 | Logging | `RecorderSink::sink_it_` stores wall-clock time as `MonotonicTime` | Low | — |
| 50 | Launch | `LaunchProcessDefinition` hangs forever on reconnect; signal handlers installed too late | Medium | — |
| 51 | CLI | `basis topic` subcommands index `publishers()[0]` without checking if empty | Medium | — |
| 52 | CLI | `LoadPlugins` ignores `readlink("/proc/self/exe", ...)` return value | Low | — |
| 53 | Unit | `Unit::WaitForCoordinatorConnection` has no stop token or timeout | Low | — |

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

### 12. `replay` CLI prints a raw pointer address on unknown arguments
- **Where**: `cpp/replayer/src/replay_args.cpp` / `cpp/replayer/src/replay.cpp`
- **Severity**: Low
- **What's wrong**: Running `replay --input /tmp/does_not_exist.mcap` prints `Unknown argument: --input` followed by a raw pointer address (e.g. `0x564d23afab50`) with no trailing newline.

### 13. `replay` loops forever waiting for coordinator before validating input file
- **Where**: `cpp/replayer/src/replay.cpp` / `cpp/replayer/src/replayer.cpp`
- **Severity**: Medium
- **What's wrong**: Running `replay /tmp/empty.mcap` enters an infinite loop logging `No connection to the coordinator, waiting 1 second and trying again` instead of validating the `.mcap` file first and failing fast.

### 14. `test_validate_unit.py` hardcodes `/basis/unit/schema.yaml`
- **Where**: `python/unit/test_validate_unit.py` (line 8)
- **Severity**: Low
- **What's wrong**: `SCHEMA_PATH` is hardcoded to `/basis/unit/schema.yaml`, so `python3 -m unittest discover -s python/unit` fails with `FileNotFoundError` outside the Docker container.

### 15. `Socket::Select` uses `FD_SET` without checking `fd < FD_SETSIZE`
- **Where**: `cpp/core/networking/src/socket.cpp` (lines 37–57)
- **Severity**: High
- **What's wrong**: `FD_SET(fd, &fds)` is called without checking `fd < FD_SETSIZE` (1024 on Linux). If a process has >= 1024 open file descriptors, `FD_SET` writes out of bounds on the stack.

### 16. `TcpSocket::Connect` leaks `addrinfo` on `socket()` failure
- **Where**: `cpp/core/networking/src/socket.cpp` (lines 78–80)
- **Severity**: Low
- **What's wrong**: If `socket(...)` returns `-1`, `TcpSocket::Connect` returns an error without calling `freeaddrinfo(res)`.

### 17. `generate_unit.py` generates invalid C++ identifiers for digit-prefixed topics
- **Where**: `python/unit/generate_unit.py` (lines 69–73)
- **Severity**: Low
- **What's wrong**: `cpp_topic_name` strips non-alphanumeric characters and leading underscores, so a topic like `/1hz_clock` becomes `1hz_clock`, which is not a valid C++ identifier.

### 18. `generate_unit.py` crashes with `ValueError` if `io['type']` lacks `:`
- **Where**: `python/unit/generate_unit.py` (line 74)
- **Severity**: Low
- **What's wrong**: `type_serializer, cpp_type = io['type'].split(':', 1)` raises an unhandled `ValueError` if `io['type']` does not contain a colon.

### 19. `FindUnit` hardcodes `/opt/basis/unit/`, breaking local `basis launch`
- **Where**: `cpp/launch/src/launch.cpp` (lines 43–53)
- **Severity**: High
- **What's wrong**: `FindUnit()` only checks `/opt/basis/unit/<name>.unit.so`. There is no environment variable (such as `BASIS_UNIT_PATH`) or working-directory/build-directory fallback. Any user building a project locally (like `basis-examples/cpp/simple_pub_sub`) cannot run `basis launch` without installing into `/opt/basis/unit/`.
- **Reproducer**: Run `basis launch launch/launch_two_process.yaml` from `basis-examples/cpp/simple_pub_sub` (`Failed to find unit type simple_pub`).

### 20. `basis launch --mermaid` crashes with `SIGABRT` on missing unit
- **Where**: `cpp/launch/src/mermaid_formatter.cpp` (lines 15–19)
- **Severity**: Medium
- **What's wrong**: When `FindUnit()` fails, `LaunchDefinitionMermaidFormatter::FormatUnit()` throws an uncaught `std::runtime_error`, aborting the process (`EXIT=134`) with a stack trace instead of printing a clean error and exiting `1`.
- **Reproducer**: Run `basis launch --mermaid launch/launch_two_process.yaml` without units installed in `/opt/basis/unit/`.

### 21. `basis launch --process <unknown>` crashes with `SIGABRT`
- **Where**: `cpp/launch/src/launch.cpp` (line 358)
- **Severity**: Medium
- **What's wrong**: `LaunchYamlDefinition` calls `launch.processes.at(context.process_filter)` without checking if the key exists, throwing an uncaught `std::out_of_range` (`SIGABRT`).
- **Reproducer**: `TestLaunchDefinition.NonexistentProcessFilterDoesNotThrow` in `cpp/launch/test/test_launch_definition.cpp` (fails: throws `std::out_of_range`).

### 22. `replay` always returns exit code `0`, even on failure
- **Where**: `cpp/replayer/src/replay.cpp` (lines 36–38)
- **Severity**: Medium
- **What's wrong**: `main()` calls `replayer.Run();` and ignores its `bool` return value, always returning `0`. Scripts or CI pipelines checking `$?` cannot detect failed replays (e.g., missing/corrupt MCAP files).
- **Reproducer**: Run `replay /tmp/empty.mcap` with coordinator running (`REPLAY_EXIT=0` despite `LoadRecording` failing).

### 23. `LaunchWithProcessForks` ignores `SIGTERM` & `CreateSublauncherProcess` ignores `readlink` errors
- **Where**: `cpp/launch/src/launch.cpp` (lines 156–158, 233)
- **Severity**: Medium
- **What's wrong**:
  1. `LaunchWithProcessForks` only installs a signal handler for `SIGINT`, not `SIGTERM`, so `kill <pid>` terminates the parent without forwarding a shutdown signal or waiting for children.
  2. `readlink("/proc/self/exe", execv_target, sizeof(execv_target))` does not check for `-1` or truncation (`>= sizeof(execv_target)`).

### 24. `basis launch` crashes with `SIGABRT` on malformed YAML syntax
- **Where**: `cpp/launch/src/launch_definition.cpp`
- **Severity**: Medium
- **What's wrong**: `ParseTemplatedLaunchDefinitionYAMLContents` does not catch `YAML::Exception` (or `inja::InjaError`), so a syntax error in a `.launch.yaml` file aborts the CLI (`EXIT=134`) with a full C++ stack trace instead of printing the parse error and returning `1`.
- **Reproducer**: `basis launch --dry-run /tmp/bad.launch.yaml` with `groups:\n  bad: [\n`.

### 25. `basis topic info` and `TopicCommand` return `1` from `bool` functions, exiting `0` on failure
- **Where**: `cpp/cli/src/cli_topic.h` (lines 154, 229)
- **Severity**: Low
- **What's wrong**: `TopicInfoCommand::HandleArgs` and `TopicCommand::HandleArgs` both have return type `bool` (where `true` means success and `false` means failure), yet return `1` on error (`No publishers for topic ...` and timeout waiting for `NetworkInfo`). `1` implicitly converts to `true`, so `basis` exits with status `0` instead of `1`. Similarly, `PrintTopic` returns `void`, so `basis topic print /nonexistent` also exits `0`.
- **Reproducer**: Run `basis topic info /nonexistent` with coordinator running (`EXIT=0`).

### 26. Generated `Base::cached_args` is `private` with no getter
- **Where**: `python/unit/templates/unit_base.h.j2` (line 81)
- **Severity**: Medium
- **What's wrong**: The generated `Base` class stores `const unit::<name>::Args cached_args;` as `private` and provides no `GetArgs()` accessor. User unit classes inheriting from `Base` cannot read their own parsed `args` unless they manually duplicate them in their constructor.

### 27. `generate_unit.py` crashes if `cpp_includes` is omitted
- **Where**: `python/unit/templates/unit_base.h.j2` (line 10), `python/unit/generate_unit.py`
- **Severity**: Medium
- **What's wrong**: `unit/schema.yaml` does not require `cpp_includes`, but `unit_base.h.j2` iterates `{% for include in cpp_includes %}` under `jinja2.StrictUndefined`, crashing with `UndefinedError: 'cpp_includes' is undefined`.
- **Reproducer**: `TestGenerateUnit.test_missing_cpp_includes` in `python/unit/test_generate_unit.py`.

### 28. `generate_unit.py` executes twice on every invocation
- **Where**: `python/unit/generate_unit.py` (lines 42, 160–168)
- **Severity**: Low
- **What's wrong**: `jinja2.PackageLoader("generate_unit")` imports `generate_unit` as a module while `generate_unit.py` is running as `__main__`. Because lines 160–168 are not guarded by `if __name__ == "__main__":`, the entire codegen and `clang-format` pass runs twice on every build.
- **Reproducer**: `TestGenerateUnit.test_runs_once` in `python/unit/test_generate_unit.py`.

### 29. Unescaped `help` string in `.unit.yaml` generates uncompilable C++
- **Where**: `python/unit/templates/unit_base.cpp.j2` (line 12)
- **Severity**: Medium
- **What's wrong**: `help` is interpolated as `"{{argument.get('help')}}"` without `|tojson` or escaping. A `help` string containing `"` (e.g. `say "hello"`) generates `"say " hello ""`, which fails to compile.
- **Reproducer**: `TestGenerateUnit.test_quotes_in_help` in `python/unit/test_generate_unit.py`.

### 30. Hyphenated `.unit.yaml` filenames generate invalid C++ identifiers
- **Where**: `python/unit/generate_unit.py` (line 29), `python/unit/templates/unit_base.h.j2`
- **Severity**: Low
- **What's wrong**: `unit_name = os.path.basename(unit_path).split(".")[0]` is used directly as a C++ namespace and class name, so `my-unit.unit.yaml` generates `namespace unit::my - unit {`.
- **Reproducer**: `TestGenerateUnit.test_hyphenated_unit_name` in `python/unit/test_generate_unit.py`.

### 31. Omitting `type` on a launch `args` entry crashes with `SIGABRT`
- **Where**: `cpp/launch/src/launch_definition.cpp` (line 189)
- **Severity**: Medium
- **What's wrong**: `arg_yaml["type"].as<std::string>()` is called without checking `if (!arg_yaml["type"])` and outside a `try/catch`, throwing an uncaught `YAML::InvalidNode` (`EXIT=134`) instead of returning `{}`.
- **Reproducer**: `TestLaunchDefinition.MissingArgTypeDoesNotThrow` in `cpp/launch/test/test_launch_definition.cpp`.

### 32. Setting both `optional: true` and `default:` in launch `args` crashes with `SIGABRT`
- **Where**: `cpp/launch/src/launch_definition.cpp` (lines 186–188)
- **Severity**: Medium
- **What's wrong**: `if (optional && default_value)` logs `BASIS_LOG_FATAL(...)` but forgets to `return {};`. Execution continues into `argparse::Argument::present()` which throws `std::logic_error: Argument with default value always presents` (`EXIT=134`).
- **Reproducer**: `TestLaunchDefinition.OptionalAndDefaultReturnsNullopt` in `cpp/launch/test/test_launch_definition.cpp`.

### 33. `SubscriberBase` hardcodes `"127.0.0.1"` for TCP connections
- **Where**: `cpp/core/transport/src/subscriber.cpp` (line 48)
- **Severity**: High
- **What's wrong**: `transport_subscriber->Connect("127.0.0.1", pub_transport_endpoint, publisher_id)` hardcodes localhost, making multi-machine TCP pub/sub impossible.

### 34. `SubscriberBase` checks `inproc` identity using `getpid()` only
- **Where**: `cpp/core/transport/src/subscriber.cpp` (line 37)
- **Severity**: Medium
- **What's wrong**: If a publisher and subscriber run in separate Docker containers or PID namespaces and happen to share the same PID (e.g., PID `1`), `SubscriberBase` treats the publisher as in-process and skips connecting over TCP.

### 35. `SubscriberBase` never reconnects to a publisher after a TCP disconnect
- **Where**: `cpp/core/transport/src/subscriber.cpp` (lines 24–31)
- **Severity**: Medium
- **What's wrong**: Disconnect handling is disabled (`#if 0`), so once `publisher_id` is in `publisher_id_to_transport_sub`, `HandlePublisherInfo` always `continue`s and never reconnects if the TCP connection drops.

### 36. `IncompleteMessagePacket` does not validate `magic_version` or `data_size`
- **Where**: `cpp/core/transport/include/basis/core/transport/transport.h` (lines 40–44)
- **Severity**: Medium
- **What's wrong**: After reading `sizeof(MessageHeader)` bytes, `AdvanceCounter` immediately allocates `header.data_size + sizeof(MessageHeader)` bytes without checking `magic_version` (`"BAS\0"`) or bounding `data_size`. Arbitrary TCP traffic (e.g., an HTTP request or port scan) can trigger up to a 4GB allocation per connection.

### 37. `FoxgloveBridge` mishandles schema IDs without `:` and logs `schema` instead of `topic`
- **Where**: `cpp/plugins/bridges/foxglove/src/foxglove_bridge.cpp` (lines 308–311, 354)
- **Severity**: Low
- **What's wrong**:
  1. `split_serializer_and_schema` does `name.substr(pos + 1)` without checking `pos == std::string::npos`, returning the entire string as both serializer and schema name.
  2. Line 354 logs `channelIt->second.schema` instead of `channelIt->second.topic` when removing a channel.

### 38. `glob::GlobToRegex` compiles raw glob `pattern` instead of `regex_str`
- **Where**: `cpp/recorder/include/basis/recorder/glob.h` (line 140)
- **Severity**: High
- **What's wrong**: After building the escaped ECMAScript regex in `regex_str`, line 140 returns `std::regex(pattern, std::regex::ECMAScript)`. Any glob such as `/*` or `/topic?` compiles the raw glob syntax instead of `regex_str`, throwing `std::regex_error` or matching the wrong topics.
- **Reproducer**: Call `glob::GlobToRegex("/*")` (throws `std::regex_error`).

### 39. `Recorder::Split` produces MCAP files missing all schemas and channels
- **Where**: `cpp/recorder/src/recorder.cpp` (lines 12–16)
- **Severity**: High
- **What's wrong**: `Split(new_name)` calls `Stop()` then `Start(new_name)` without re-registering existing `schema_id_to_mcap_schema` and `topic_to_channel` entries into the new `mcap::McapWriter`. Calling `RegisterTopic()` again returns early from `topic_to_channel.find(topic)` (line 36), so subsequent `WriteMessage()` calls reference channel/schema IDs missing from the new file.

### 40. `AsyncRecorder` data race between `WorkThread()` and `RegisterTopic()`
- **Where**: `cpp/recorder/include/basis/recorder.h` (lines 132–136, 149, 155)
- **Severity**: High
- **What's wrong**: `RegisterTopic()` locks `mutex` before calling `recorder.RegisterTopic(...)` (mutating `topic_to_channel`, `schema_id_to_mcap_schema`, and `writer`), but `WorkThread()` calls `recorder.WriteMessage(...)` without acquiring `mutex`. Concurrent topic registration and message recording race on `std::unordered_map` and `mcap::McapWriter`.

### 41. `Recorder::WriteMessage` crashes on unregistered or filtered-out topics
- **Where**: `cpp/recorder/src/recorder.cpp` (line 21)
- **Severity**: Medium
- **What's wrong**: `msg.channelId = topic_to_channel.at(topic)->id;` does not check whether `topic` exists (throws `std::out_of_range`) or whether the `std::optional<mcap::Channel>` is engaged (filtered-out topics are stored as `std::nullopt` at line 49, so `->id` is UB/crash).

### 42. `ProtobufSerializer::LoadSchema` permanently caches failed schemas
- **Where**: `cpp/plugins/serialization/protobuf/include/basis/plugins/serialization/protobuf.h` (lines 121–130)
- **Severity**: Medium
- **What's wrong**: `known_schemas.insert(schema_name_str)` runs before `google::protobuf::TextFormat::Parse(&stream, &fdSet)`. If parsing fails and returns `false`, subsequent calls with the same `schema_name` (even with a valid schema) hit `known_schemas.contains(...)` and silently return `true` without adding the schema to `protoDb`.

### 43. `RosmsgSerializer::DumpMessageJSONString` dereferences null `parser`
- **Where**: `cpp/plugins/serialization/rosmsg/include/basis/plugins/serialization/rosmsg.h` (lines 65–66)
- **Severity**: High
- **What's wrong**: `auto parser = parser_collection.getParser(std::string(schema_name));` is immediately dereferenced (`parser->deserializeIntoJson(...)`) with no null check. Calling `DumpMessageJSONString` (or `DumpMessageString`) for an unregistered schema segfaults.

### 44. `RosmsgSerializer` serialize/deserialize do not catch `StreamOverrunException`
- **Where**: `cpp/plugins/serialization/rosmsg/include/basis/plugins/serialization/rosmsg.h` (lines 24–31, 38–47)
- **Severity**: Medium
- **What's wrong**: `ros::serialization::serialize` and `deserialize` throw `ros::serialization::StreamOverrunException` when the output buffer is too small or input bytes are truncated/corrupt. Neither function catches it, crashing the caller instead of returning `false` / `nullptr`.

### 45. `Replayer::Run` sorts by `LogTimeOrder` while pacing by `publishTime`
- **Where**: `cpp/replayer/src/replayer.cpp` (lines 81, 91)
- **Severity**: Low
- **What's wrong**: `readMessages` sorts by `LogTimeOrder`, but the pacing loop advances `now` using `message.message.publishTime`. When `publishTime` differs from `logTime` out of order, later messages with earlier `publishTime` are burst-replayed with wrong timestamps.

### 46. `Coordinator::Connection` calls `SetNonblocking()` on a moved-from socket
- **Where**: `cpp/core/coordinator/include/basis/core/coordinator.h` (line 59)
- **Severity**: High
- **What's wrong**: `Connection(core::networking::TcpSocket &&socket) : TcpSender(std::move(socket)) { socket.SetNonblocking(); }` moves `socket` into `TcpSender` before calling `SetNonblocking()`, so `fcntl` runs on `-1` and fails silently with `EBADF`. Every coordinator client connection remains blocking, allowing a stalled client to block `Coordinator::Update()` for the whole system.

### 47. `CoordinatorConnector::Update` dereferences `DeserializeFromSpan` without null check
- **Where**: `cpp/core/coordinator/include/basis/core/coordinator_connector.h` (lines 87–89)
- **Severity**: High
- **What's wrong**: `basis::DeserializeFromSpan<proto::CoordinatorMessage>(complete->GetPayload())` is immediately dereferenced via `message->PossibleMessages_case()` with no null check. Any corrupt or malformed message from the coordinator crashes the client.

### 48. `TcpPublisher::SetMaxQueueSize` data race on `senders` and `max_queue_size`
- **Where**: `cpp/plugins/transport/tcp/src/tcp.cpp` (lines 44, 87–92)
- **Severity**: Medium
- **What's wrong**: `TcpPublisher::SetMaxQueueSize` iterates `senders` without locking `senders_mutex`, racing with `CheckForNewSubscriptions()` (lines 105–107), which appends to `senders` under `senders_mutex`. Similarly, `TcpSender::SetMaxQueueSize` writes `max_queue_size` outside `send_mutex`, racing with `TcpSender::SendMessage` reading it under `send_mutex`.

### 49. `RecorderSink::sink_it_` stores wall-clock time as `MonotonicTime`
- **Where**: `cpp/core/logging/src/logging.cpp` (line 27)
- **Severity**: Low
- **What's wrong**: `spdlog`'s `msg.time` is a `system_clock` (wall-clock) timestamp, but `sink_it_` passes it directly into `basis::core::MonotonicTime::FromNanoseconds(...)`. Downstream `LogHandler` implementations receive Unix epoch timestamps labeled as monotonic time.

### 50. `LaunchProcessDefinition` hangs forever on reconnect; signal handlers installed too late
- **Where**: `cpp/launch/src/launch.cpp` (lines 296–305)
- **Severity**: Medium
- **What's wrong**: The `while (!system_coordinator_connector)` loop does not check `!global_stop`, and `InstallSignalHandler(SIGINT)` / `InstallSignalHandler(SIGHUP)` are only called after the loop exits. If the coordinator is unreachable, the child process loops indefinitely and ignores shutdown signals.

### 51. `basis topic` subcommands index `publishers()[0]` without checking if empty
- **Where**: `cpp/cli/src/cli_topic.h` (lines 22, 82, 133, 158)
- **Severity**: Medium
- **What's wrong**: `PrintTopic`, `RateTopic`, `TopicLsCommand::HandleArgs`, and `TopicInfoCommand::HandleArgs` index `publishers()[0]` without checking `!publishers().empty()`. If the coordinator reports a topic entry with zero publishers, the CLI hits out-of-bounds access.

### 52. `LoadPlugins` ignores `readlink("/proc/self/exe", ...)` return value
- **Where**: `cpp/cli/src/cli.cpp` (lines 74–75)
- **Severity**: Low
- **What's wrong**: `readlink("/proc/self/exe", buf, 1024)` does not check for `-1` or truncation (`>= 1024`). On failure or paths >= 1024 bytes, `search_path` is malformed or empty and binary-relative plugins fail to load.

### 53. `Unit::WaitForCoordinatorConnection` has no stop token or timeout
- **Where**: `cpp/unit/include/basis/unit.h` (lines 244–253)
- **Severity**: Low
- **What's wrong**: `while (!coordinator_connector)` retries every 1 second forever with no cancellation mechanism. Standalone units and launched unit threads block indefinitely if the coordinator is unreachable, which can also hang `UnitExecutor::~UnitExecutor()` on `thread.join()`.
