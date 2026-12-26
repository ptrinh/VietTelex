// #225 (2026-12): the per-app "web store lags" memory (core/lag_memory.h). The first version
// stored "1" at the first detection, for ever: one mouse click read as lag made every web
// field of that browser compose in every later run. On the test machine Edge carried such a
// value (msedge.exe = 1) from an earlier session.
#include "lag_memory.h"
#include "test.h"

using namespace vtx::lagmem;

namespace {
constexpr uint32_t kHour = 60, kDay = 24 * 60;
constexpr uint32_t kT0 = 30000000;  // some minute in 2027
}  // namespace

TEST(lag_memory_one_detection_is_not_remembered) {
    const Record none;
    CHECK(!remembered(none, kT0));
    const Record one = strike(none, kT0);
    CHECK_EQ(one.strikes, 1u);
    CHECK(!remembered(one, kT0));
    CHECK(!remembered(one, kT0 + 5 * kDay));
    // Two are not enough either.
    const Record two = strike(one, kT0 + kDay);
    CHECK_EQ(two.strikes, 2u);
    CHECK(!remembered(two, kT0 + kDay));
}

TEST(lag_memory_three_independent_detections_are_remembered) {
    Record r;
    r = strike(r, kT0);
    r = strike(r, kT0 + 2 * kHour);
    CHECK(!remembered(r, kT0 + 2 * kHour));
    r = strike(r, kT0 + 3 * kDay);
    CHECK_EQ(r.strikes, kStrikesToRemember);
    CHECK(remembered(r, kT0 + 3 * kDay));
    CHECK(remembered(r, kT0 + 3 * kDay + kRememberMinutes - 1));
}

TEST(lag_memory_detections_in_one_sitting_count_once) {
    // A browser restarted five times in a few minutes (or five windows' processes).
    Record r;
    for (uint32_t i = 0; i < 5; ++i) r = strike(r, kT0 + i * 10);
    CHECK_EQ(r.strikes, 1u);
    CHECK_EQ(r.lastMinutes, kT0);  // the gap runs from the counted strike, not the last try
    r = strike(r, kT0 + kStrikeGapMinutes - 1);
    CHECK_EQ(r.strikes, 1u);
    r = strike(r, kT0 + kStrikeGapMinutes);
    CHECK_EQ(r.strikes, 2u);
}

TEST(lag_memory_old_strikes_do_not_add_up) {
    Record r = strike({}, kT0);
    r = strike(r, kT0 + kDay);
    CHECK_EQ(r.strikes, 2u);
    // The next one comes more than 30 days later: the count starts again.
    r = strike(r, kT0 + kDay + kStrikeWindowMinutes);
    CHECK_EQ(r.strikes, 1u);
    CHECK(!remembered(r, kT0 + kDay + kStrikeWindowMinutes));
}

TEST(lag_memory_expires_and_one_detection_renews_it) {
    Record r{kStrikesToRemember, kT0};
    CHECK(remembered(r, kT0 + kRememberMinutes - 1));
    CHECK(!remembered(r, kT0 + kRememberMinutes));  // 30 days: in place again
    // Still lagging: the first detection after the expiry remembers it again...
    const uint32_t later = kT0 + kRememberMinutes + 2 * kDay;
    const Record renewed = strike(r, later);
    CHECK(remembered(renewed, later));
    CHECK_EQ(renewed.lastMinutes, later);
    // ...but not once the renewal window has passed too: from the start.
    const uint32_t muchLater = kT0 + kRememberMinutes + kStrikeWindowMinutes;
    const Record fresh = strike(r, muchLater);
    CHECK_EQ(fresh.strikes, 1u);
    CHECK(!remembered(fresh, muchLater));
}

TEST(lag_memory_record_round_trips_and_ignores_a_wrong_clock) {
    const Record r{3, kT0};
    CHECK(unpack(pack(r)) == r);
    CHECK_EQ(pack(Record{}), uint64_t(0));
    // The old REG_DWORD "1" read as a number would be strikes 0: nothing remembered.
    CHECK(!remembered(unpack(1), kT0));
    // A stamp a little ahead (clock adjusted): as if now. Far ahead: not trusted.
    CHECK(remembered(r, kT0 - kHour));
    CHECK(!remembered(r, kT0 - 2 * kClockSlackMinutes));
    CHECK_EQ(strike(r, kT0 - 2 * kClockSlackMinutes).strikes, 1u);
    // Strikes beyond the threshold (a hand-edited value) behave like the threshold.
    CHECK(remembered(Record{99, kT0}, kT0));
    CHECK_EQ(strike(Record{99, kT0}, kT0 + kDay).strikes, kStrikesToRemember);
}

TEST(lag_memory_old_rule_values_are_told_apart_by_type) {
    CHECK(legacyLatchValue(kRegTypeDword));  // "1" of the one-detection rule: cleared
    CHECK(!legacyLatchValue(kRegTypeQword)); // a record of the new rule: kept
    CHECK(legacyLatchValue(1));              // anything else under the key is not ours
}
