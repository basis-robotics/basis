#include <gtest/gtest.h>

#include <basis/core/time.h>
#include <basis/core/time/chrono_adapter.h>

#include <array>
#include <chrono>
#include <thread>

namespace basis::core {
namespace {

struct ScopedSimulatedTimeReset {
  ~ScopedSimulatedTimeReset() { MonotonicTime::SetSimulatedTime(time::INVALID_NSECS, 0); }
};

TEST(TestTime, DurationConversions) {
  RealTimeDuration invalid;
  EXPECT_FALSE(invalid.IsValid());

  const RealTimeDuration one_sec = RealTimeDuration::FromSeconds(1.0);
  EXPECT_TRUE(one_sec.IsValid());
  EXPECT_EQ(one_sec.nsecs, 1'000'000'000);
  EXPECT_DOUBLE_EQ(one_sec.ToSeconds(), 1.0);

  const RealTimeDuration minus_one_sec = RealTimeDuration::FromSeconds(-1.0);
  EXPECT_TRUE(minus_one_sec.IsValid());
  EXPECT_EQ(minus_one_sec.nsecs, -1'000'000'000);
  EXPECT_DOUBLE_EQ(minus_one_sec.ToSeconds(), -1.0);

  const RealTimeDuration minus_10_25 = RealTimeDuration::FromSeconds(-10.25);
  EXPECT_TRUE(minus_10_25.IsValid());
  EXPECT_EQ(minus_10_25.nsecs, -10'250'000'000);
  EXPECT_DOUBLE_EQ(minus_10_25.ToSeconds(), -10.25);

  const Duration split = Duration::FromSecondsNanoseconds(3, 250'000'000);
  EXPECT_EQ(split.nsecs, 3'250'000'000);
  EXPECT_DOUBLE_EQ(split.ToSeconds(), 3.25);
  EXPECT_EQ(Duration::FromNanoseconds(42).nsecs, 42);

  // Representative integer and fractional seconds across positive, zero, and negative ranges.
  constexpr std::array<int, 9> kSampleSeconds = {-10'000'000, -1000, -10, -1, 0, 1, 10, 1000, 10'000'000};
  for (int sec : kSampleSeconds) {
    const RealTimeDuration d = RealTimeDuration::FromSeconds(sec);
    EXPECT_TRUE(d.IsValid()) << sec;
    EXPECT_DOUBLE_EQ(d.ToSeconds(), static_cast<double>(sec)) << sec;

    if (sec != 0) {
      const double frac = sec + 1.0 / sec;
      const RealTimeDuration d_frac = RealTimeDuration::FromSeconds(frac);
      EXPECT_TRUE(d_frac.IsValid()) << sec;
      EXPECT_NEAR(d_frac.ToSeconds(), frac, 1e-8) << sec;
    }
  }
}

TEST(TestTime, PosixAndRosConversions) {
  for (int sign : {-1, 0, 1}) {
    const int64_t secs = sign * 1'715'386'762;
    const int64_t nsecs = sign * 545'773'252;
    const int64_t total_nsecs = sign * 1'715'386'762'545'773'252;
    const double expected_double = sign * 1715386762.545773252;

    MonotonicTime t = MonotonicTime::FromNanoseconds(total_nsecs);
    EXPECT_DOUBLE_EQ(t.ToSeconds(), expected_double);

    // ToRosTime() returns unsigned uint32_t pairs, so only check non-negative timestamps.
    if (sign >= 0) {
      const std::pair<uint32_t, uint32_t> expected_ros(secs, nsecs);
      EXPECT_EQ(t.ToRosTime(), expected_ros);
    }

    // Current implementation truncates toward zero for negative values (matching ToTimespec()).
    const timeval tv = t.ToTimeval();
    EXPECT_EQ(tv.tv_sec, secs);
    EXPECT_EQ(tv.tv_usec, nsecs / 1000);

    const timespec ts = t.ToTimespec();
    EXPECT_EQ(ts.tv_sec, secs);
    EXPECT_EQ(ts.tv_nsec, nsecs);

    Duration d = Duration::FromNanoseconds(total_nsecs);
    const std::pair<int32_t, int32_t> expected_ros_dur(secs, nsecs);
    EXPECT_EQ(d.ToRosDuration(), expected_ros_dur);
  }
}

TEST(TestTime, MonotonicTimeArithmeticAndComparison) {
  const MonotonicTime t0 = MonotonicTime::FromSecondsNanoseconds(10, 500'000'000);
  const Duration delta = Duration::FromSecondsNanoseconds(2, 750'000'000);

  const MonotonicTime t1 = t0 + delta;
  EXPECT_EQ(t1.nsecs, 13'250'000'000);
  EXPECT_GT(t1, t0);
  EXPECT_LT(t0, t1);
  EXPECT_EQ(t1 - t0, delta);

  MonotonicTime t2 = t0;
  t2 += delta;
  EXPECT_EQ(t2, t1);
}

TEST(TestTime, SimulatedTimeAndChronoClock) {
  ScopedSimulatedTimeReset reset;

  EXPECT_FALSE(MonotonicTime::UsingSimulatedTime());
  const MonotonicTime real_before = MonotonicTime::Now();
  EXPECT_TRUE(real_before.IsValid());

  constexpr int64_t kSimNs = 123'456'789'000;
  constexpr uint64_t kRunToken = 7;
  MonotonicTime::SetSimulatedTime(kSimNs, kRunToken);

  EXPECT_TRUE(MonotonicTime::UsingSimulatedTime());
  EXPECT_EQ(MonotonicTime::GetRunToken(), kRunToken);
  EXPECT_EQ(MonotonicTime::Now().nsecs, kSimNs);
  EXPECT_NE(MonotonicTime::Now(/*ignore_simulated_time=*/true).nsecs, kSimNs);

  const auto chrono_now = basis::time::ChronoClock::now();
  EXPECT_EQ(chrono_now.time_since_epoch().count(), kSimNs);
  EXPECT_EQ(basis::time::ChronoClock::to_time_t(chrono_now), 123);

  // SleepUntil should wake up once simulated time advances past target.
  const MonotonicTime target = MonotonicTime::FromNanoseconds(kSimNs + 5'000'000);
  std::thread advancer([&]() {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    MonotonicTime::SetSimulatedTime(target.nsecs, kRunToken);
  });
  target.SleepUntil(kRunToken);
  advancer.join();
  EXPECT_GE(MonotonicTime::Now(), target);

  // SleepUntil should also exit promptly if the run token changes before target time is reached.
  const MonotonicTime far_target = MonotonicTime::FromNanoseconds(kSimNs + 100'000'000'000);
  std::thread token_changer([&]() {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    MonotonicTime::SetSimulatedTime(target.nsecs, kRunToken + 1);
  });
  far_target.SleepUntil(kRunToken);
  token_changer.join();
  EXPECT_EQ(MonotonicTime::GetRunToken(), kRunToken + 1);
  EXPECT_LT(MonotonicTime::Now(), far_target);
}

} // namespace
} // namespace basis::core
