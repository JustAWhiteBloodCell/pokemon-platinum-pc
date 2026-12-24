#pragma once

#include <array>
#include <cstdint>

#include "fs/tree.h"
#include "rom/bytes.h"

// The TV's timetable (docs/re/script-commands/500-599.md, Command 565): which programme each quarter of an hour shows
// and each programme's group.
namespace pt::script::tv {

using rom::Bytes;
using rom::Error;
using rom::Result;

inline constexpr const char *kArchive = "arc/tv.narc";
inline constexpr std::size_t kTimetableMember = 0, kProgrammesMember = 1;
inline constexpr std::size_t kQuarters = 96, kDays = 7;  // rows of a day from 05:00, columns from Monday
inline constexpr std::size_t kProgrammes = 9;  // numbered 1 to 9
inline constexpr std::size_t kProgrammeBytes = 12;  // the group, then up to 11 topics
inline constexpr std::uint8_t kGroups = 5;  // numbered 1 to 5

struct Timetable {
	std::array<std::uint8_t, kQuarters * kDays> programme{};  // row x kDays + column, each 1 to kProgrammes
	std::array<std::uint8_t, kProgrammes> group{};  // programme - 1: its group, 1 to kGroups
	bool operator==(const Timetable &) const = default;
};

// The two members' data. Refuses a member too short, a programme of 0 or past 9 in the first kQuarters x kDays bytes,
// and a group of 0 or past 5.
[[nodiscard]] Result<Timetable> read(Bytes timetable, Bytes programmes);
// read() on kArchive's members.
[[nodiscard]] Result<Timetable> read(const fs::Tree &tree);
// The slot of a time in Timetable::programme: the row is the quarter + 4 x ((hour + 19) mod 24), the column
// (weekday + 6) mod 7, with weekday 0 Sunday.
[[nodiscard]] std::size_t slotAt(std::uint8_t weekday, std::uint8_t hour, std::uint8_t minute);

}  // namespace pt::script::tv
