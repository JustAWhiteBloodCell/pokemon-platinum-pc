// The Frontier scene's people, looks, animated objects, fades, sounds and random draws, and its change to another
// scene (frontier-scripts.md, Scene commands).

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <utility>

#include "frontier/commands.h"
#include "rom/bytes.h"

namespace pt::frontier {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// A list a command names by its W operand (frontier-scripts.md, Lists), read in place: the script goes on after the
// operand. Values in it resolve as x operands do.
class List {
public:
	explicit List(Machine &m, std::uint32_t at) : m_(m), at_(at) {}
	Result<std::uint8_t> u8() {
		if (!rom::fits(m_.file(), at_, 1)) {
			return fail("a list past the end of the file");
		}
		return m_.file()[at_++];
	}
	Result<std::uint16_t> u16() {
		if (!rom::fits(m_.file(), at_, 2)) {
			return fail("a list past the end of the file");
		}
		const std::uint16_t v = rom::le16(m_.file(), at_);
		at_ += 2;
		return v;
	}
	// An x field: a number, a mark, or a variable's content.
	Result<std::uint16_t> value() {
		auto id = u16();
		if (!id || *id < kFirstLocal || *id == kListEnd || *id == kPlayerMark || *id == kPartnerMark) {
			return id;
		}
		const std::uint16_t *v = variableAt(m_.state(), m_.context(), *id);
		if (v == nullptr) {
			return fail(std::format("list value {:#x} names no variable", *id));
		}
		return *v;
	}

private:
	Machine &m_;
	std::uint32_t at_;
};

Result<List> listOf(Machine &m) {
	auto relative = m.s32();
	if (!relative) {
		return std::unexpected(relative.error());
	}
	const std::int64_t at = std::int64_t{m.context().pc} + *relative;
	if (at < 0 || at >= static_cast<std::int64_t>(m.file().size())) {
		return fail(std::format("a list at {} outside the file", at));
	}
	return List(m, static_cast<std::uint32_t>(at));
}

// 4 (x A, x B): the scene asks to go to scene A, and this script ends.
Result<Flow> onChangeScene(Machine &m) {
	auto scene = m.value();
	auto entry = scene ? m.value() : std::unexpected(scene.error());
	if (!entry) {
		return std::unexpected(entry.error());
	}
	if (*scene >= kSceneCount) {
		return fail(std::format("scene {} past the {} of the table", *scene, kSceneCount));
	}
	m.state().request = SceneRequest{static_cast<std::uint8_t>(*scene), *entry};
	return Flow::End;
}

// 19 (h A, h B, h C, h D): both screens fade over A steps of B frames, in for C 1 and out for C 0, from or to white
// for D 0x7FFF and black for D 0.
constexpr std::uint16_t kFadeOut = 0, kFadeIn = 1, kBlack = 0, kWhite = 0x7FFF;

Result<Flow> onFade(Machine &m) {
	std::array<std::uint16_t, 4> o{};
	for (std::uint16_t &v : o) {
		auto read = m.u16();
		if (!read) {
			return std::unexpected(read.error());
		}
		v = *read;
	}
	const auto [steps, stepFrames, kind, colour] = o;
	if ((kind != kFadeOut && kind != kFadeIn) || (colour != kBlack && colour != kWhite) || steps == 0 ||
		stepFrames == 0) {
		return fail(std::format("a fade {} {} {} {} the engine does not make", steps, stepFrames, kind, colour));
	}
	m.state().fade = Fade{kind == kFadeIn, colour == kWhite, steps, stepFrames, 0};
	return Flow::Continue;
}

// 20: the script waits for the fade to be over.
Result<Flow> onWaitFade(Machine &m) {
	m.context().until = Until::Fade;
	return Flow::Yield;
}

// 34 (W): each record, a look (x) and its variant (b), is loaded unless it is already; 0xEEEE is the player's look
// and 0xEEEF a link player's, which loads nothing outside a link. The next command runs in the next frame
// (tools/harness/frontier_tower_scene.py).
Result<Flow> onLoadLooks(Machine &m) {
	auto list = listOf(m);
	if (!list) {
		return std::unexpected(list.error());
	}
	for (;;) {
		auto look = list->value();
		if (!look || *look == kListEnd) {
			return look ? Result<Flow>(Flow::Yield) : std::unexpected(look.error());
		}
		auto variant = list->u8();
		if (!variant) {
			return std::unexpected(variant.error());
		}
		std::vector<Look> &looks = m.state().looks;
		if (*look == kPartnerMark || std::ranges::find(looks, *look, &Look::look) != looks.end()) {
			continue;
		}
		if (looks.size() >= kLookCount) {
			return fail(std::format("more than {} looks loaded", kLookCount));
		}
		looks.push_back(Look{*look, *variant});
	}
}

// 35 (x): the look goes.
Result<Flow> onDropLook(Machine &m) {
	auto look = m.value();
	if (!look) {
		return std::unexpected(look.error());
	}
	std::vector<Look> &looks = m.state().looks;
	const auto at = std::ranges::find(looks, *look, &Look::look);
	if (at == looks.end()) {
		return fail(std::format("look {:#x} is not loaded", *look));
	}
	looks.erase(at);
	return Flow::Continue;
}

// 36 (W): each record makes a person: id, look, a byte, x, y, a pose byte and a kept byte (and the link player's
// index when the look is 0xEEEF). The player takes the last slot, anyone else the first free one.
Result<Flow> onAddPeople(Machine &m) {
	auto list = listOf(m);
	if (!list) {
		return std::unexpected(list.error());
	}
	for (;;) {
		auto id = list->value();
		if (!id || *id == kListEnd) {
			return id ? Result<Flow>(Flow::Continue) : std::unexpected(id.error());
		}
		Person p{.id = *id};
		auto look = list->value();
		auto kind = look ? list->u8() : std::unexpected(look.error());
		auto x = kind ? list->u16() : std::unexpected(kind.error());
		auto y = x ? list->u16() : std::unexpected(x.error());
		auto pose = y ? list->u8() : std::unexpected(y.error());
		auto kept = pose ? list->u8() : std::unexpected(pose.error());
		if (!kept) {
			return std::unexpected(kept.error());
		}
		if (*look == kPartnerMark) {
			return fail("a link player's person: link play is not made");
		}
		const std::vector<Look> &looks = m.state().looks;
		if (std::ranges::find(looks, *look, &Look::look) == looks.end()) {
			return fail(std::format("person {:#x} has look {:#x}, which 34 did not load", *id, *look));
		}
		p.look = *look;
		p.kind = *kind;
		p.x = *x;
		p.y = *y;
		p.pose = *pose;
		p.kept = *kept;
		auto &people = m.state().people;
		const auto free = [](const std::optional<Person> &q) { return !q; };
		auto slot = *look == kPlayerMark ? people.begin() + kPlayerSlot
										 : std::ranges::find_if(people.begin(), people.begin() + kPlayerSlot, free);
		if (slot == people.begin() + kPlayerSlot && (*look != kPlayerMark || people[kPlayerSlot])) {
			return fail(std::format("no free slot for person {:#x}", *id));
		}
		*slot = p;
	}
}

// 37 (x): the person with that id goes.
Result<Flow> onRemovePerson(Machine &m) {
	auto id = m.value();
	if (!id) {
		return std::unexpected(id.error());
	}
	auto &people = m.state().people;
	const auto at = std::ranges::find_if(people, [&](const std::optional<Person> &p) { return p && p->id == *id; });
	if (at == people.end()) {
		return fail(std::format("no person {:#x}", *id));
	}
	if (std::ranges::find(m.state().moves, *id, &Move::person) != m.state().moves.end()) {
		return fail(std::format("person {:#x} is still moving", *id));
	}
	at->reset();
	return Flow::Continue;
}

// The movement lists' timing (frontier-scripts.md, Movement): the scene's people step every second frame (a tick),
// and each code takes its family's ticks per repeat. The waits take their ticks once, whatever the count; 0x27 and
// 0x28 take none. Faces take 2 ticks, which fits the harness's walks (a `guess`).
constexpr std::uint32_t kTickFrames = 2, kEndTicks = 2, kFaceTicks = 2, kResumeFrames = 2;
constexpr std::uint16_t kFaceLast = 0x03, kWaitFirst = 0x20, kWaitLast = 0x26, kShowCode = 0x27, kHideCode = 0x28;
constexpr std::array<std::uint8_t, 7> kFamilyTicks{8, 16, 4, 8, 16, 2, 4};  // codes 0x04-0x1F, four to a family
constexpr std::array<std::uint8_t, 7> kWaitTicks{1, 2, 4, 8, 15, 16, 32};   // codes 0x20-0x26

Result<std::uint32_t> movementTicks(std::uint16_t code, std::uint16_t count) {
	constexpr std::uint16_t kFamilyCodes = 4, kFirstFamily = 0x04;
	if (code <= kFaceLast) {
		return std::uint32_t{kFaceTicks} * count;
	}
	if (code < kWaitFirst) {
		return std::uint32_t{kFamilyTicks[static_cast<std::size_t>((code - kFirstFamily) / kFamilyCodes)]} * count;
	}
	if (code <= kWaitLast) {
		return kWaitTicks[static_cast<std::size_t>(code - kWaitFirst)];
	}
	if (code == kShowCode || code == kHideCode) {
		return 0u;
	}
	return fail(std::format("movement code {:#x} the engine does not time", code));
}

// 40 (x id, w): the person starts the movement list at the end of the command plus w; the script goes on. Each 40
// after the first in one frame starts a tick later (a `guess` that fits the harness).
Result<Flow> onMove(Machine &m) {
	auto id = m.value();
	auto relative = id ? m.s32() : std::unexpected(id.error());
	if (!relative) {
		return std::unexpected(relative.error());
	}
	State &s = m.state();
	const auto &people = s.people;
	if (std::ranges::none_of(people, [&](const std::optional<Person> &p) { return p && p->id == *id; })) {
		return fail(std::format("no person {:#x} to move", *id));
	}
	if (std::ranges::find(s.moves, *id, &Move::person) != s.moves.end()) {
		return fail(std::format("person {:#x} is already moving", *id));
	}
	std::int64_t at = std::int64_t{m.context().pc} + *relative;
	std::uint32_t ticks = kEndTicks;
	for (;;) {
		if (at < 0 || !rom::fits(m.file(), static_cast<std::size_t>(at), 2)) {
			return fail("a movement list outside the file");
		}
		const std::uint16_t code = rom::le16(m.file(), static_cast<std::size_t>(at));
		if (code == kListEnd) {
			break;
		}
		if (!rom::fits(m.file(), static_cast<std::size_t>(at), 4)) {
			return fail("a movement list outside the file");
		}
		auto add = movementTicks(code, rom::le16(m.file(), static_cast<std::size_t>(at) + 2));
		if (!add) {
			return std::unexpected(add.error());
		}
		ticks += *add;
		at += 4;
	}
	s.movedThen = s.movedOn == s.frame ? static_cast<std::uint8_t>(s.movedThen + 1) : 0;
	s.movedOn = s.frame;
	s.moves.push_back(Move{*id, kTickFrames * (ticks + s.movedThen) + kResumeFrames});
	return Flow::Continue;
}

// 41: the script waits until every movement is over.
Result<Flow> onWaitMoves(Machine &m) {
	m.context().until = Until::Moved;
	return Flow::Yield;
}

// 42 (W): each record, a graphics set of frontier_obj.narc (x), is loaded.
Result<Flow> onLoadSets(Machine &m) {
	auto list = listOf(m);
	if (!list) {
		return std::unexpected(list.error());
	}
	for (;;) {
		auto set = list->value();
		if (!set || *set == kListEnd) {
			return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
		}
		m.state().objectSets.push_back(*set);
	}
}

// 43 (x): the set goes.
Result<Flow> onDropSet(Machine &m) {
	auto set = m.value();
	if (!set) {
		return std::unexpected(set.error());
	}
	std::vector<std::uint16_t> &sets = m.state().objectSets;
	const auto at = std::ranges::find(sets, *set);
	if (at == sets.end()) {
		return fail(std::format("graphics set {} is not loaded", *set));
	}
	sets.erase(at);
	return Flow::Continue;
}

// Slot S of the objects, which must hold one unless `empty`.
Result<std::size_t> objectSlot(Machine &m, bool empty = false) {
	auto slot = m.value();
	if (!slot) {
		return std::unexpected(slot.error());
	}
	if (*slot >= kObjectSlots || m.state().objects[*slot].has_value() == empty) {
		return fail(std::format("object slot {} is {}", *slot, *slot >= kObjectSlots ? "past the 8" : empty ? "taken"
																												: "empty"));
	}
	return *slot;
}

void markAnimating(State &s, std::size_t slot, bool on) {
	const auto bit = static_cast<std::uint8_t>(1u << slot);
	s.animating = static_cast<std::uint8_t>(on ? s.animating | bit : s.animating & ~bit);
}

// The object in `slot` plays `sequence` from its start: a tick (2 frames) for each unit of the animation's frame
// lengths, and one tick more for 51 to see the end (the explainer's reading, frontier-scripts.md; it fits the
// harness's 42 frames for file 6's first).
Result<void> play(Machine &m, std::size_t slot, std::uint16_t sequence) {
	constexpr std::uint32_t kSeenTicks = 1;
	const script::Input *input = m.input();
	if (input == nullptr || !input->sceneAnimation) {
		return fail("a scene animation needs the graphics sets' animations");
	}
	SceneObject &o = *m.state().objects[slot];
	const auto length = input->sceneAnimation(o.set, sequence);
	if (!length) {
		return fail(std::format("graphics set {} has no sequence {}", o.set, sequence));
	}
	o.sequence = sequence;
	o.loops = length->loops;
	o.left = kTickFrames * (length->ticks + kSeenTicks);
	markAnimating(m.state(), slot, true);
	return {};
}

// 44 (W): each record, a set (x), x, y and a sequence (x), then T and S (b), makes an object in slot S, which 51
// waits on when T is 1.
Result<Flow> onAddObjects(Machine &m) {
	auto list = listOf(m);
	if (!list) {
		return std::unexpected(list.error());
	}
	for (;;) {
		auto set = list->value();
		if (!set || *set == kListEnd) {
			return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
		}
		auto x = list->value();
		auto y = x ? list->value() : std::unexpected(x.error());
		auto sequence = y ? list->value() : std::unexpected(y.error());
		auto waited = sequence ? list->u8() : std::unexpected(sequence.error());
		auto slot = waited ? list->u8() : std::unexpected(waited.error());
		if (!slot) {
			return std::unexpected(slot.error());
		}
		if (*slot >= kObjectSlots || m.state().objects[*slot]) {
			return fail(std::format("object slot {} is {}", *slot, *slot >= kObjectSlots ? "past the 8" : "taken"));
		}
		if (std::ranges::find(m.state().objectSets, *set) == m.state().objectSets.end()) {
			return fail(std::format("graphics set {} is not loaded", *set));
		}
		m.state().objects[*slot] = SceneObject{*set, static_cast<std::int16_t>(*x), static_cast<std::int16_t>(*y),
											   *sequence, false};
		if (*waited != 0) {
			if (auto played = play(m, *slot, *sequence); !played) {
				return std::unexpected(played.error());
			}
		} else {
			markAnimating(m.state(), *slot, false);
		}
	}
}

// 45 (x S): the object goes.
Result<Flow> onRemoveObject(Machine &m) {
	auto slot = objectSlot(m);
	if (!slot) {
		return std::unexpected(slot.error());
	}
	m.state().objects[*slot].reset();
	markAnimating(m.state(), *slot, false);
	return Flow::Continue;
}

// 47 (x S): the object is shown (a `guess` of what the game's call does).
Result<Flow> onShowObject(Machine &m) {
	auto slot = objectSlot(m);
	if (!slot) {
		return std::unexpected(slot.error());
	}
	m.state().objects[*slot]->shown = true;
	return Flow::Continue;
}

// 49 (x S, x Q): the object plays sequence Q, and 51 waits on it.
Result<Flow> onAnimate(Machine &m) {
	auto slot = objectSlot(m);
	auto sequence = slot ? m.value() : std::unexpected(slot.error());
	if (!sequence) {
		return std::unexpected(sequence.error());
	}
	auto played = play(m, *slot, *sequence);
	return played ? Result<Flow>(Flow::Continue) : std::unexpected(played.error());
}

// 51 (x S): the script waits until the object's animation is over, at once if it does not play.
Result<Flow> onWaitAnimation(Machine &m) {
	auto slot = m.value();
	if (!slot) {
		return std::unexpected(slot.error());
	}
	if (*slot >= kObjectSlots) {
		return fail(std::format("object slot {} past the 8", *slot));
	}
	m.context().slot = static_cast<std::uint8_t>(*slot);
	m.context().until = Until::Animated;
	return Flow::Yield;
}

// 50 (x S): the object stops, and 51 no longer waits on it.
Result<Flow> onStopWaiting(Machine &m) {
	auto slot = m.value();
	if (!slot) {
		return std::unexpected(slot.error());
	}
	if (*slot >= kObjectSlots) {
		return fail(std::format("object slot {} past the 8", *slot));
	}
	markAnimating(m.state(), *slot, false);
	return Flow::Continue;
}

// 56 (v, x N): v gets the field generator's next draw mod N; the next command runs two frames later
// (tools/harness/frontier_tower_scene.py).
Result<Flow> onRandom(Machine &m) {
	auto out = m.variable();
	auto n = out ? m.value() : std::unexpected(out.error());
	if (!n) {
		return std::unexpected(n.error());
	}
	if (*n == 0) {
		return fail("a draw mod 0");
	}
	std::optional<std::uint32_t> &kept = m.field().fieldSeed;
	const std::optional<std::uint32_t> from = kept ? kept : m.input() ? m.input()->fieldSeed : std::nullopt;
	if (!from) {
		return fail("a draw needs the field generator's state");
	}
	constexpr std::uint32_t kMultiplier = 0x41C64E6Du, kIncrement = 0x6073u, kHighShift = 16;
	kept = *from * kMultiplier + kIncrement;
	**out = static_cast<std::uint16_t>((*kept >> kHighShift) % *n);
	m.context().until = Until::Frame;
	return Flow::Yield;
}

// 85 (x): a sound effect starts, for whoever plays sounds to take; the script goes on at once.
Result<Flow> onSound(Machine &m) {
	auto sound = m.value();
	if (!sound) {
		return std::unexpected(sound.error());
	}
	m.state().sounds.push_back(*sound);
	return Flow::Continue;
}

}  // namespace

void addScene(Commands &c) {
	c.set(command::kChangeScene, onChangeScene);
	c.set(command::kFade, onFade);
	c.set(command::kWaitFade, onWaitFade);
	c.set(command::kLoadLooks, onLoadLooks);
	c.set(command::kDropLook, onDropLook);
	c.set(command::kAddPeople, onAddPeople);
	c.set(command::kRemovePerson, onRemovePerson);
	c.set(command::kMove, onMove);
	c.set(command::kWaitMoves, onWaitMoves);
	c.set(command::kLoadSets, onLoadSets);
	c.set(command::kDropSet, onDropSet);
	c.set(command::kAddObjects, onAddObjects);
	c.set(command::kRemoveObject, onRemoveObject);
	c.set(command::kShowObject, onShowObject);
	c.set(command::kAnimate, onAnimate);
	c.set(command::kStopWaiting, onStopWaiting);
	c.set(command::kWaitAnimation, onWaitAnimation);
	c.set(command::kRandom, onRandom);
	c.set(command::kSound, onSound);
}

}  // namespace pt::frontier
