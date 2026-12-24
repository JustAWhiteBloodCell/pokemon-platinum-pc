#include "script/tv.h"

#include <format>
#include <string>

namespace pt::script::tv {

namespace {

constexpr std::size_t kHoursToFive = 19, kHours = 24, kMinutesPerQuarter = 15, kQuartersPerHour = 4, kDaysToMonday = 6;

std::unexpected<Error> fail(const std::string &why) { return std::unexpected(Error{"TV timetable: " + why}); }

}  // namespace

Result<Timetable> read(Bytes timetable, Bytes programmes) {
	Timetable out;
	if (timetable.size() < out.programme.size()) {
		return fail(std::format("{} bytes of programmes, not {}", timetable.size(), out.programme.size()));
	}
	if (programmes.size() < kProgrammes * kProgrammeBytes) {
		return fail(std::format("{} bytes of programme records, not {}", programmes.size(), kProgrammes * kProgrammeBytes));
	}
	for (std::size_t i = 0; i < out.programme.size(); ++i) {
		if (timetable[i] == 0 || timetable[i] > kProgrammes) {
			return fail(std::format("slot {} holds programme {}", i, timetable[i]));
		}
		out.programme[i] = timetable[i];
	}
	for (std::size_t p = 0; p < kProgrammes; ++p) {
		const std::uint8_t group = programmes[p * kProgrammeBytes];
		if (group == 0 || group > kGroups) {
			return fail(std::format("programme {} has group {}", p + 1, group));
		}
		out.group[p] = group;
	}
	return out;
}

Result<Timetable> read(const fs::Tree &tree) {
	auto timetable = tree.member(kArchive, kTimetableMember);
	auto programmes = timetable ? tree.member(kArchive, kProgrammesMember) : std::unexpected(timetable.error());
	if (!programmes) {
		return fail(std::string(kArchive) + ": " + programmes.error().message);
	}
	return read(*timetable, *programmes);
}

std::size_t slotAt(std::uint8_t weekday, std::uint8_t hour, std::uint8_t minute) {
	const std::size_t row = minute / kMinutesPerQuarter + kQuartersPerHour * ((hour + kHoursToFive) % kHours);
	const std::size_t column = (weekday + kDaysToMonday) % kDays;
	return (row * kDays + column) % (kQuarters * kDays);
}

}  // namespace pt::script::tv
