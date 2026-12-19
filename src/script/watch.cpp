#include "script/watch.h"

namespace pt::script::watch {

bool holds(const Watch &watch, App app) { return ((watch.apps >> static_cast<unsigned>(app)) & 1u) != 0; }

void add(Watch &watch, App app) {
	watch.apps |= 1u << static_cast<unsigned>(app);
	if (app == App::Pedometer) {
		watch.counting = true;
	}
}

void page(Watch &watch, bool next) {
	auto at = static_cast<unsigned>(watch.shown);
	for (unsigned tried = 1; tried < kApps; ++tried) {
		at = next ? (at + 1) % kApps : (at + kApps - 1) % kApps;
		if (holds(watch, static_cast<App>(at))) {
			watch.shown = static_cast<App>(at);
			return;
		}
	}
}

void apply(Watch &watch, const Change &change, std::uint8_t month) {
	constexpr std::uint32_t kLastDay = 31;
	constexpr unsigned kBitsPerDot = 2, kDotsPerByte = 4, kShades = 4;
	if (change.page) {
		page(watch, change.next);
	}
	if (change.resetSteps) {
		watch.steps = 0;
	}
	if (change.markDay >= 1 && change.markDay <= kLastDay) {
		if (watch.month != month) {
			watch.days = 0;
			watch.month = month;
		}
		watch.days ^= 1u << (change.markDay - 1);
	}
	constexpr std::uint8_t kColours = 8;
	if (change.colour != 0 && change.colour <= kColours) {
		watch.colour = static_cast<std::uint8_t>(change.colour - 1);
	}
	if (change.mark != 0 && change.mark <= kMarks) {
		watch.marks[change.mark - 1u] = change.markAt;
	}
	if (change.dot != 0) {
		const unsigned n = change.dot - 1u, byte = n / kDotsPerByte, shift = kBitsPerDot * (n % kDotsPerByte);
		if (byte < watch.dots.size()) {
			const unsigned shade = (watch.dots[byte] >> shift) & (kShades - 1);
			const unsigned next = (shade + 1) % kShades;
			watch.dots[byte] = static_cast<std::uint8_t>((watch.dots[byte] & ~((kShades - 1) << shift)) | next << shift);
			watch.picture = true;
		}
	}
}

void countStep(Watch &watch) {
	if (watch.given && watch.counting) {
		watch.steps = watch.steps + 1 >= kPedometerWrap ? 0 : watch.steps + 1;
	}
}

}  // namespace pt::script::watch
