// lag_memory.h — what the TIP remembers, per app, about a web (async) text store that lagged
// (session.h setAsyncStore / restoreAsyncLag; HKCU\Software\VietTelex\WebStoreLag\<exe>).
//
// Why it is remembered at all (2026-12): once a store of an app has lagged, the app's web
// fields compose from the first letter for the rest of the process (#139). Without a memory
// every launch of that browser paid one unaccented word again.
//
// Why not as before (#225, 2026-12): the first version stored a plain "1" at the FIRST
// detection, for ever. One detection is weak evidence — a mouse click that moved the caret
// while a word was open read as lag — and from then on every web field of that app composed
// in every later run, with nothing to undo it but deleting the registry value by hand.
// The rules now:
//   * a detection is a STRIKE; strikes less than kStrikeGapMinutes apart count once (one
//     sitting, one browser hiccup);
//   * the app is remembered at kStrikesToRemember strikes, each within kStrikeWindowMinutes
//     of the one before — an older strike starts the count again at 1;
//   * remembered lasts kRememberMinutes from the last strike, then the app types in place
//     again. If it still lags, ONE strike in the following kStrikeWindowMinutes renews it;
//     after that the record is as good as empty.
// The in-process latch is unchanged: a process that saw its store lag composes until it
// exits, whatever is remembered.
//
// The record is one REG_QWORD: strikes in the high half, the time of the last counted strike
// (minutes since 1970-01-01 UTC) in the low half. The old REG_DWORD "1" is not a record
// (the TIP asks for a QWORD) and VietTelex.exe deletes those when it starts (app/src/main.cpp
// clearLegacyWebStoreLag): they were recorded under the one-detection rule.
// Pure, header-only; unit-tested on any OS.
#pragma once
#include <cstdint>

namespace vtx::lagmem {

constexpr uint32_t kStrikesToRemember = 3;
constexpr uint32_t kStrikeGapMinutes = 60;                  // 1 hour
constexpr uint32_t kStrikeWindowMinutes = 30u * 24u * 60u;  // 30 days
constexpr uint32_t kRememberMinutes = 30u * 24u * 60u;      // 30 days
// A last strike this far in the future is a clock that was wrong: the record is not trusted.
constexpr uint32_t kClockSlackMinutes = 24u * 60u;

struct Record {
    uint32_t strikes = 0;
    uint32_t lastMinutes = 0;  // of the last counted strike
    bool operator==(const Record& o) const { return strikes == o.strikes && lastMinutes == o.lastMinutes; }
};

inline uint64_t pack(const Record& r) { return (static_cast<uint64_t>(r.strikes) << 32) | r.lastMinutes; }
inline Record unpack(uint64_t v) {
    Record r;
    r.strikes = static_cast<uint32_t>(v >> 32);
    r.lastMinutes = static_cast<uint32_t>(v);
    return r;
}

// Minutes since the last counted strike; false = the record cannot be trusted (empty, or
// stamped in the future beyond the slack). A stamp slightly ahead counts as "just now".
inline bool ageOf(const Record& r, uint32_t nowMinutes, uint32_t& age) {
    if (r.strikes == 0) return false;
    if (r.lastMinutes > nowMinutes) {
        if (r.lastMinutes - nowMinutes > kClockSlackMinutes) return false;
        age = 0;
        return true;
    }
    age = nowMinutes - r.lastMinutes;
    return true;
}

// At a word start in a web field: does this app compose from the first letter?
inline bool remembered(const Record& r, uint32_t nowMinutes) {
    uint32_t age = 0;
    return ageOf(r, nowMinutes, age) && r.strikes >= kStrikesToRemember && age < kRememberMinutes;
}

// A store of the app lagged now: the record to store.
inline Record strike(const Record& r, uint32_t nowMinutes) {
    uint32_t age = 0;
    if (!ageOf(r, nowMinutes, age)) return {1, nowMinutes};
    if (r.strikes >= kStrikesToRemember) {
        // Remembered (the process had not read it yet), or expired and lagging again within
        // the renewal window: remembered from now. Expired for longer: from the start.
        if (age < kRememberMinutes + kStrikeWindowMinutes) return {kStrikesToRemember, nowMinutes};
        return {1, nowMinutes};
    }
    if (age < kStrikeGapMinutes) return r;                      // the same sitting: counted once
    if (age >= kStrikeWindowMinutes) return {1, nowMinutes};    // too long ago to add up
    return {r.strikes + 1, nowMinutes};
}

// A value of the old rule (REG_DWORD, registry type 4): one detection, for ever. VietTelex.exe
// deletes these at start; the TIP never takes one for a record.
constexpr uint32_t kRegTypeDword = 4;
constexpr uint32_t kRegTypeQword = 11;
inline bool legacyLatchValue(uint32_t regType) { return regType != kRegTypeQword; }

}  // namespace vtx::lagmem
