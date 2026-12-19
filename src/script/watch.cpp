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

void countStep(Watch &watch) {
	if (watch.given && watch.counting) {
		watch.steps = watch.steps + 1 >= kPedometerWrap ? 0 : watch.steps + 1;
	}
}

}  // namespace pt::script::watch
