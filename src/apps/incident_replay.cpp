#include "apps/incident_replay.h"

#include <algorithm>
#include <iterator>

namespace pt::play {

using rom::Error;
using rom::Result;

Result<void> Replay::start(apps::Game &game, PlaySteps &steps, std::uint64_t from) {
	const auto &moments = incident_->moments;
	std::size_t at = 0;
	for (std::size_t i = 0; i < moments.size(); ++i) {
		at = moments[i].whole && moments[i].moment.step <= from ? i : at;
	}
	if (moments.empty()) {
		return std::unexpected(Error{"the incident has no moment"});
	}
	if (auto loaded = game.load(*moments[at].moment.state); !loaded) {
		if (incident_->startSave.empty()) {
			return std::unexpected(Error{"its state does not load, and it has no battery save: " + loaded.error().message});
		}
		exact_ = false;
		at = 0;
	}
	step_ = lastSame_ = moments[at].moment.step;
	moment_ = at + 1;
	steps.resume(game);
	if (!exact_) {
		return {};
	}
	if (auto known = steps.remember(game, moments[at].moment.memory); !known) {
		forgot_ = known.error().message;
	}
	return replace(game, steps, true);
}

Result<void> Replay::replace(apps::Game &game, PlaySteps &steps, bool afterMoment) {
	for (const apps::Replaced &r : incident_->replaced) {
		if (r.step != step_ || r.afterMoment != afterMoment) {
			continue;
		}
		if (auto loaded = game.load(*r.state); !loaded) {
			return std::unexpected(Error{"the state loaded before step " + std::to_string(r.step) + ": " + loaded.error().message});
		}
		steps.replaced(game);
	}
	return {};
}

void Replay::compare(const apps::Game &game, const apps::IncidentMoment &moment) {
	const std::vector<std::uint8_t> now = game.save(), &kept = *moment.moment.state;
	if (now == kept) {
		++same_;
		lastSame_ = step_;
		return;
	}
	const auto [mine, its] = std::ranges::mismatch(now, kept);
	difference_ = Difference{step_, static_cast<std::size_t>(std::distance(now.begin(), mine)), now.size(), kept.size(), lastSame_};
}

Result<void> Replay::stepped(apps::Game &game, PlaySteps &steps) {
	++step_;
	if (!exact_) {
		return {};  // the states that replaced play's are of the version that does not load
	}
	if (auto done = replace(game, steps, false); !done) {
		return done;
	}
	const auto &moments = incident_->moments;
	const bool met = moment_ < moments.size() && moments[moment_].moment.step == step_;
	const bool last = moment_ + 1 == moments.size();
	// The last moment is where play was left, with whatever replaced the state by then.
	if (met && !last && !difference_) {
		compare(game, moments[moment_]);
	}
	if (auto done = replace(game, steps, true); !done) {
		return done;
	}
	if (met && last && !difference_) {
		compare(game, moments[moment_]);
	}
	moment_ += met ? 1 : 0;
	return {};
}

}  // namespace pt::play
