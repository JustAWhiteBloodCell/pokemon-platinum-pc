#include "apps/time_machine.h"

#include <algorithm>
#include <bit>
#include <iterator>
#include <limits>
#include <set>
#include <utility>

namespace pt::apps {

using rom::Error;
using rom::Result;

namespace {

// inputs.bin: magic, version, the first step, the end, the count of runs, then the runs: the first step, the actions
// held and pressed, the marks, the speed, the HP drain's time, the pointer's place if its mark is set, then the letters' count and them.
constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'I', 'N'};
constexpr std::uint32_t kVersion = 2;
constexpr std::size_t kHeaderBytes = 4 + 4 + 8 + 8 + 4;
constexpr std::size_t kRunBytes = 8 + 8 + 8 + 1 + 1 + 2 + 1;  // without a pointer or letters
constexpr std::size_t kPlaceBytes = 8;
constexpr std::uint8_t kConfirm = 1, kStoodStill = 2, kPointed = 4, kMoved = 8, kClicked = 0x10, kPointerHeld = 0x20,
					   kAllMarks = 0x3F;
constexpr std::size_t kMostTyped = std::numeric_limits<std::uint8_t>::max();

static_assert(input::kActions <= 64);

void put(std::vector<std::uint8_t> &out, std::uint64_t v, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
	}
}

// Reads on from `at`; past the end it says so and gives 0.
struct Reader {
	std::span<const std::uint8_t> bytes;
	std::size_t at = 0;
	bool cut = false;

	std::uint64_t get(std::size_t count) {
		if (count > bytes.size() - at) {
			cut = true;
			at = bytes.size();
			return 0;
		}
		std::uint64_t v = 0;
		for (std::size_t i = 0; i < count; ++i) {
			v |= std::uint64_t{bytes[at + i]} << (8 * i);
		}
		at += count;
		return v;
	}
};

std::uint8_t marksOf(const StepInput &in) {
	return static_cast<std::uint8_t>((in.confirm ? kConfirm : 0) | (in.stoodStill ? kStoodStill : 0) |
									 (in.pointer.at ? kPointed : 0) | (in.pointer.moved ? kMoved : 0) |
									 (in.pointer.clicked ? kClicked : 0) | (in.pointer.held ? kPointerHeld : 0));
}

}  // namespace

void InputRecord::push(const StepInput &in) {
	if (runs_.empty() || runs_.back().in != in) {
		runs_.push_back({end_, in});
	}
	++end_;
}

std::size_t InputRecord::runAt(std::uint64_t step) const {
	const auto after = std::ranges::upper_bound(runs_, step, {}, &Run::from);
	return static_cast<std::size_t>(std::distance(runs_.begin(), after)) - 1;
}

std::optional<StepInput> InputRecord::at(std::uint64_t n) const {
	if (n < first_ || n >= end_) {
		return std::nullopt;
	}
	return runs_[runAt(n)].in;
}

void InputRecord::dropBefore(std::uint64_t step) {
	if (step <= first_) {
		return;
	}
	if (step >= end_) {
		startAt(end_);
		return;
	}
	runs_.erase(runs_.begin(), runs_.begin() + static_cast<std::ptrdiff_t>(runAt(step)));
	first_ = runs_.front().from = step;
}

void InputRecord::cutTo(std::uint64_t step) {
	if (step >= end_) {
		return;
	}
	if (step <= first_) {
		startAt(step);
		return;
	}
	runs_.erase(runs_.begin() + static_cast<std::ptrdiff_t>(runAt(step - 1) + 1), runs_.end());
	end_ = step;
}

void InputRecord::startAt(std::uint64_t step) {
	runs_.clear();
	first_ = end_ = step;
}

InputRecord InputRecord::between(std::uint64_t from, std::uint64_t to) const {
	InputRecord out = *this;
	out.cutTo(to);
	out.dropBefore(from);
	return out;
}

std::vector<std::uint8_t> InputRecord::save() const {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	put(out, kVersion, 4);
	put(out, first_, 8);
	put(out, end_, 8);
	put(out, runs_.size(), 4);
	for (const Run &run : runs_) {
		put(out, run.from, 8);
		put(out, run.in.held.to_ullong(), 8);
		put(out, run.in.pressed.to_ullong(), 8);
		put(out, marksOf(run.in), 1);
		put(out, run.in.speed, 1);
		put(out, run.in.drainMs, 2);
		if (run.in.pointer.at) {
			for (const float v : *run.in.pointer.at) {
				put(out, std::bit_cast<std::uint32_t>(v), 4);
			}
		}
		const std::string typed = run.in.typed.substr(0, kMostTyped);
		put(out, typed.size(), 1);
		out.insert(out.end(), typed.begin(), typed.end());
	}
	return out;
}

Result<InputRecord> InputRecord::load(std::span<const std::uint8_t> bytes) {
	const auto fail = [](const std::string &why) { return std::unexpected(Error{"the input record: " + why}); };
	if (bytes.size() < kHeaderBytes || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return fail("not one, or cut off in its header");
	}
	Reader r{bytes, kMagic.size()};
	if (r.get(4) != kVersion) {
		return fail("of another version");
	}
	InputRecord out;
	out.first_ = r.get(8);
	out.end_ = r.get(8);
	const auto count = static_cast<std::size_t>(r.get(4));
	if (count > (bytes.size() - kHeaderBytes) / kRunBytes || out.end_ < out.first_ || (count == 0) != (out.first_ == out.end_)) {
		return fail("its counts do not fit");
	}
	for (std::size_t i = 0; i < count; ++i) {
		Run run;
		run.from = r.get(8);
		const std::uint64_t held = r.get(8), pressed = r.get(8);
		const auto marks = static_cast<std::uint8_t>(r.get(1));
		run.in.speed = static_cast<std::uint8_t>(r.get(1));
		run.in.drainMs = static_cast<std::uint16_t>(r.get(2));
		if (marks > kAllMarks || held >> input::kActions != 0 || pressed >> input::kActions != 0) {
			return fail("a step's actions or marks are out of range");
		}
		if (run.in.speed == 0 && !r.cut) {
			return fail("a step's speed is 0");
		}
		run.in.held = input::Actions(held);
		run.in.pressed = input::Actions(pressed);
		run.in.confirm = (marks & kConfirm) != 0;
		run.in.stoodStill = (marks & kStoodStill) != 0;
		run.in.pointer.moved = (marks & kMoved) != 0;
		run.in.pointer.clicked = (marks & kClicked) != 0;
		run.in.pointer.held = (marks & kPointerHeld) != 0;
		if ((marks & kPointed) != 0) {
			std::array<float, 2> at{};
			for (float &v : at) {
				v = std::bit_cast<float>(static_cast<std::uint32_t>(r.get(kPlaceBytes / 2)));
				if (!(v >= 0 && v <= 1)) {
					return fail("the pointer is off the picture");
				}
			}
			run.in.pointer.at = at;
		}
		const auto letters = static_cast<std::size_t>(r.get(1));
		for (std::size_t k = 0; k < letters && !r.cut; ++k) {
			run.in.typed.push_back(static_cast<char>(r.get(1)));
		}
		if (r.cut) {
			return fail("cut off in a step");
		}
		const bool ordered = i == 0 ? run.from == out.first_ : run.from > out.runs_.back().from;
		if (!ordered || run.from >= out.end_) {
			return fail("its steps are out of order");
		}
		out.runs_.push_back(std::move(run));
	}
	if (r.at != bytes.size()) {
		return fail("more bytes than its steps");
	}
	return out;
}

bool TimeMachine::due() const {
	return std::ranges::any_of(rings_, [this](const Ring &ring) { return step() >= ring.next; });
}

std::size_t TimeMachine::places(std::size_t r, std::size_t size) const {
	std::size_t all = 0;
	for (const RingSize &ring : kRings) {
		all += ring.places;
	}
	const std::size_t fit = most_ / std::max<std::size_t>(size, 1);
	return fit >= all ? kRings[r].places : std::max<std::size_t>(1, kRings[r].places * fit / all);
}

void TimeMachine::take(std::vector<std::uint8_t> state, const MomentPlace &place, std::vector<std::uint8_t> memory) {
	const std::size_t size = state.size();
	const Moment moment{step(), place, std::make_shared<const std::vector<std::uint8_t>>(std::move(state)), std::move(memory)};
	for (std::size_t r = 0; r < rings_.size(); ++r) {
		Ring &ring = rings_[r];
		if (step() < ring.next) {
			continue;
		}
		ring.moments.push_back(moment);
		ring.next = step() + kRings[r].spacing;
		while (ring.moments.size() > places(r, size)) {
			ring.moments.pop_front();
		}
	}
	std::uint64_t oldest = step();
	for (const Ring &ring : rings_) {
		oldest = ring.moments.empty() ? oldest : std::min(oldest, ring.moments.front().step);
	}
	inputs_.dropBefore(oldest);
	// The oldest moment holds what replaced the state before it was taken.
	while (!replaced_.empty() && (replaced_.front().step < oldest || (replaced_.front().step == oldest && !replaced_.front().afterMoment))) {
		replaced_.pop_front();
	}
}

void TimeMachine::replaced(std::vector<std::uint8_t> state) {
	const bool taken = std::ranges::any_of(
		rings_, [this](const Ring &ring) { return !ring.moments.empty() && ring.moments.back().step == step(); });
	const bool again = !replaced_.empty() && *replaced_.back().state == state;
	replaced_.push_back({step(), taken,
						 again ? replaced_.back().state : std::make_shared<const std::vector<std::uint8_t>>(std::move(state))});
	if (replaced_.size() > kMostReplaced) {
		replaced_.pop_front();
	}
}

std::vector<Moment> TimeMachine::moments() const {
	std::map<std::uint64_t, Moment> byStep;
	for (const Ring &ring : rings_) {
		for (const Moment &m : ring.moments) {
			byStep.emplace(m.step, m);
		}
	}
	std::vector<Moment> out;
	out.reserve(byStep.size());
	for (auto &[step, m] : byStep) {
		out.push_back(std::move(m));
	}
	return out;
}

void TimeMachine::goBack(std::uint64_t step) {
	for (std::size_t r = 0; r < rings_.size(); ++r) {
		Ring &ring = rings_[r];
		while (!ring.moments.empty() && ring.moments.back().step > step) {
			ring.moments.pop_back();
		}
		ring.next = ring.moments.empty() ? step : ring.moments.back().step + kRings[r].spacing;
	}
	inputs_.cutTo(step);
	while (!replaced_.empty() && (replaced_.back().step > step || (replaced_.back().step == step && replaced_.back().afterMoment))) {
		replaced_.pop_back();
	}
}

void TimeMachine::startAt(std::uint64_t step) {
	for (Ring &ring : rings_) {
		ring.moments.clear();
		ring.next = step;
	}
	replaced_.clear();
	inputs_.startAt(step);
}

std::size_t TimeMachine::bytes() const {
	std::set<const void *> seen;
	std::size_t out = 0;
	for (const Ring &ring : rings_) {
		for (const Moment &m : ring.moments) {
			out += seen.insert(m.state.get()).second ? m.state->size() : 0;
		}
	}
	return out;
}

}  // namespace pt::apps
