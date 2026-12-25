// The time machine's rings, its input record and its screen (docs/design/time-machine.md): when a moment is due, what
// each ring keeps, the memory limit, going back, and the record's file with cut and changed bytes.
#include "apps/time_machine.h"
#include "apps/time_machine_screen.h"
#include "rom_fixture.h"

#include <algorithm>
#include <cstdint>
#include <vector>

using namespace pt;
using apps::StepInput;
using apps::TimeMachine;
using input::Action;

namespace {

StepInput pressing(Action a) {
	StepInput in;
	in.pressed.set(static_cast<std::size_t>(a));
	return in;
}

input::Actions only(Action a) { return pressing(a).pressed; }

// Runs `steps` steps, taking a moment of `size` bytes whenever one is due.
void run(TimeMachine &t, std::uint64_t steps, std::size_t size = 8) {
	for (std::uint64_t i = 0; i < steps; ++i) {
		t.record(pressing(t.step() % 7 == 0 ? Action::Up : Action::Down));
		if (t.due()) {
			t.take(std::vector<std::uint8_t>(size, static_cast<std::uint8_t>(t.step())), {});
		}
	}
}

void rings() {
	TimeMachine t;
	PT_CHECK(t.due() && t.moments().empty());
	constexpr std::uint64_t kHours = 3 * 60 * 60 * apps::kPlayStepsPerSecond;
	run(t, kHours);
	const auto moments = t.moments();
	// Each step once, in order, and none older than the widest ring reaches.
	PT_CHECK(std::ranges::is_sorted(moments, std::ranges::less_equal{}, &apps::Moment::step));
	PT_CHECK(moments.size() <= 210 && moments.size() > 150);
	const std::uint64_t oldest = t.step() - moments.front().step;
	const auto &widest = apps::kRings.back();
	PT_CHECK(oldest >= widest.spacing * (widest.places - 1) && oldest <= widest.spacing * widest.places);
	// The last half minute has one a second.
	const auto recent = std::ranges::count_if(moments, [&](const apps::Moment &m) {
		return t.step() - m.step < 29 * apps::kPlayStepsPerSecond;
	});
	PT_CHECK(recent >= 29);
	// The record goes back as far as the moments, and no further.
	PT_CHECK(t.inputs().first() == moments.front().step && t.inputs().end() == t.step());
}

void waits() {
	// A moment that is due waits for a step that can be taken, and the ring's spacing counts from there.
	TimeMachine t;
	run(t, 1);
	for (int i = 0; i < 100; ++i) {
		t.record({});
	}
	PT_CHECK(t.due());
	t.take({1}, {});
	PT_CHECK(!t.due() && t.moments().back().step == 101);
}

void limit() {
	// States of 1 MiB with room for 21: every ring gets a tenth of its places.
	constexpr std::size_t kState = std::size_t{1} << 20;
	TimeMachine t(21 * kState);
	run(t, 60 * 60 * apps::kPlayStepsPerSecond, kState);
	PT_CHECK(t.bytes() <= 21 * kState && t.moments().size() >= 10);
}

void goingBack() {
	TimeMachine t;
	run(t, 5000);
	const auto before = t.moments();
	const apps::Moment to = before[before.size() / 2];
	const auto given = t.inputs().at(to.step - 1);
	t.goBack(to.step);
	PT_CHECK(t.step() == to.step && t.moments().back().step == to.step && t.inputs().at(to.step - 1) == given);
	PT_CHECK(!t.inputs().at(to.step));
	run(t, 600);
	PT_CHECK(t.step() == to.step + 600 && t.moments().back().step > to.step);
	t.startAt(77);
	PT_CHECK(t.step() == 77 && t.moments().empty() && t.due() && t.inputs().entries() == 0);
}

void record() {
	apps::InputRecord r;
	r.startAt(10);
	for (int i = 0; i < 5; ++i) {
		r.push({});
	}
	StepInput rich = pressing(Action::Rewind);
	rich.held.set(static_cast<std::size_t>(Action::Run));
	rich.pointer = {std::array{0.25f, 1.0f}, true, false, true};
	rich.confirm = rich.stoodStill = true;
	rich.speed = 10;
	rich.drainMs = 0;
	rich.typed = "Ab1";
	r.push(rich);
	r.push(rich);
	r.push({});
	PT_CHECK(r.entries() == 3 && r.first() == 10 && r.end() == 18);
	PT_CHECK(r.at(14) == StepInput{} && r.at(15) == rich && r.at(16) == rich && r.at(17) == StepInput{});
	PT_CHECK(!r.at(9) && !r.at(18));
	const apps::InputRecord part = r.between(12, 16);
	PT_CHECK(part.first() == 12 && part.end() == 16 && part.at(12) == StepInput{} && part.at(15) == rich);

	const auto bytes = r.save();
	const auto read = apps::InputRecord::load(bytes);
	PT_CHECK(read && *read == r);
	const auto empty = apps::InputRecord::load(apps::InputRecord{}.save());
	PT_CHECK(empty && empty->entries() == 0);
	for (std::size_t n = 0; n < bytes.size(); ++n) {
		PT_CHECK(!apps::InputRecord::load(std::span(bytes).first(n)));
	}
	auto longer = bytes;
	longer.push_back(0);
	PT_CHECK(!apps::InputRecord::load(longer));
	// Any byte changed gives an error or another record, never the same one, and no read past the end.
	for (std::size_t n = 0; n < bytes.size(); ++n) {
		auto changed = bytes;
		changed[n] ^= 0xFF;
		const auto got = apps::InputRecord::load(changed);
		PT_CHECK(!got || *got != r);
	}
	// Speed 0, which a step would divide by.
	apps::InputRecord still;
	still.push({.speed = 0});
	PT_CHECK(!apps::InputRecord::load(still.save()));
}

// What replaced the state lies before or after the moment of its step, and goes with the steps it belongs to.
void replaced() {
	TimeMachine t;
	run(t, 60);
	t.replaced({1});
	run(t, 1);  // which takes a moment at step 61, a second after the first
	PT_CHECK(t.moments().back().step == 61);
	t.replaced({1});
	run(t, 30);
	t.replaced({2});
	const auto &r = t.replacements();
	PT_CHECK(r.size() == 3 && r[0].step == 60 && !r[0].afterMoment && r[1].step == 61 && r[1].afterMoment);
	PT_CHECK(r.size() == 3 && *r[0].state == *r[1].state && r[2].step == 91 && *r[2].state == std::vector<std::uint8_t>{2});
	t.goBack(61);
	PT_CHECK(r.size() == 1 && !r[0].afterMoment);
	for (std::size_t i = 0; i < 2 * apps::kMostReplaced; ++i) {
		t.replaced({3});
	}
	PT_CHECK(r.size() == apps::kMostReplaced);
	t.startAt(7);
	PT_CHECK(r.empty());
}

void screen() {
	apps::TimeScreen s;
	for (std::uint64_t i = 0; i < 25; ++i) {
		s.moments.push_back({i * 60, {}, nullptr});
	}
	s.at = 24;
	s.now = 1500;
	s.sources = 2;
	PT_CHECK(apps::stepTimeScreen(s, only(Action::Left)) == apps::TimeAsk::None && s.at == 23);
	(void)apps::stepTimeScreen(s, only(Action::L));
	PT_CHECK(s.at == 13);
	(void)apps::stepTimeScreen(s, only(Action::L));
	(void)apps::stepTimeScreen(s, only(Action::L));
	PT_CHECK(s.at == 0);
	(void)apps::stepTimeScreen(s, only(Action::Left));
	PT_CHECK(s.at == 0);
	(void)apps::stepTimeScreen(s, only(Action::R));
	(void)apps::stepTimeScreen(s, only(Action::Right));
	PT_CHECK(s.at == 11);
	for (int i = 0; i < 3; ++i) {
		(void)apps::stepTimeScreen(s, only(Action::R));
	}
	PT_CHECK(s.at == 24);
	PT_CHECK(apps::stepTimeScreen(s, only(Action::Up)) == apps::TimeAsk::None);
	PT_CHECK(apps::stepTimeScreen(s, only(Action::Down)) == apps::TimeAsk::Source && s.source == 1);
	PT_CHECK(apps::stepTimeScreen(s, only(Action::Down)) == apps::TimeAsk::None);
	PT_CHECK(apps::stepTimeScreen(s, only(Action::Confirm)) == apps::TimeAsk::Go);
	PT_CHECK(apps::stepTimeScreen(s, only(Action::Item)) == apps::TimeAsk::Keep);
	PT_CHECK(apps::stepTimeScreen(s, only(Action::Cancel)) == apps::TimeAsk::Close);
	PT_CHECK(apps::stepTimeScreen(s, only(Action::Rewind)) == apps::TimeAsk::Close);
	s.moments.clear();
	PT_CHECK(apps::stepTimeScreen(s, only(Action::Confirm)) == apps::TimeAsk::None);

	PT_CHECK(apps::agoWords(59 * 60 + 59) == "59 s ago");
	PT_CHECK(apps::agoWords(200 * 60) == "3 min 20 s ago");
	PT_CHECK(apps::agoWords(3725 * 60) == "1 h 2 min ago");
}

}  // namespace

int main() {
	rings();
	waits();
	limit();
	goingBack();
	record();
	replaced();
	screen();
	return test::finish("time_machine_test");
}
