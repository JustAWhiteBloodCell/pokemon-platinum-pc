// The box app's rules (docs/re/boxes.md): synthetic parties and boxes, with a synthetic Mail item and a box form
// that only marks what it changed.
#include <cstdio>
#include <vector>

#include "rom_fixture.h"
#include "sim/boxes.h"

using namespace pt;
using test::failures;

namespace {

namespace boxes = sim::boxes;
using boxes::Refusal;
using sim::battle::Battler;

constexpr std::uint16_t kMail = 137, kPotion = 17, kSurf = 57, kTackle = 33, kBoxedHp = 99;

Battler pokemon(std::uint16_t species, std::uint16_t hp, std::uint16_t move = kTackle) {
	Battler b;
	b.species = species;
	b.hp = hp;
	b.moves = {move, 0, 0, 0};
	return b;
}

Battler egg() {
	Battler b = pokemon(175, 0);
	b.egg = true;
	return b;
}

// The save's entry in slot s opens as species 400 + s, knowing Surf from slot 100 on. The Bag takes items while
// `bagRoom` is above 0, each one put there counted down; the form marks a Giratina holding the Griseous Orb as 1.
int bagRoom = 0;
boxes::Data data() {
	return {[](std::uint16_t item) { return item == kMail; },
			[](const Battler &b) -> rom::Result<Battler> {
				Battler boxed = b;
				boxed.hp = kBoxedHp;
				return boxed;
			},
			[](boxes::Saved s) -> rom::Result<Battler> {
				return pokemon(static_cast<std::uint16_t>(400 + s.slot), 1, s.slot >= 100 ? kSurf : kTackle);
			},
			[](std::uint16_t) -> rom::Result<bool> { return bagRoom > 0 && bagRoom-- > 0; },
			[](Battler &b) -> rom::Result<void> {
				b.form = b.species == boxes::kGiratina && b.item == boxes::kGriseousOrb ? 1 : 0;
				return {};
			}};
}

// One able member with an egg: it stays; the egg goes, into box 2's first slot.
void lastAble() {
	std::vector<Battler> party{pokemon(1, 10), egg()};
	boxes::Boxes b;
	auto r = boxes::deposit(party, b, 0, 2, data());
	PT_CHECK(r && *r == Refusal::LastAble && party.size() == 2);
	r = boxes::deposit(party, b, 1, 2, data());
	PT_CHECK(r && !*r && party.size() == 1 && std::get<Battler>(b.slots[60]).egg);
	// A fainted member goes, even as the only other.
	party = {pokemon(1, 10), pokemon(2, 0)};
	r = boxes::deposit(party, b, 1, 2, data());
	PT_CHECK(r && !*r && party.size() == 1 && std::get<Battler>(b.slots[61]).hp == kBoxedHp);
	// Two able: either goes.
	party = {pokemon(1, 10), pokemon(2, 5)};
	r = boxes::deposit(party, b, 0, 2, data());
	PT_CHECK(r && !*r && party.size() == 1 && party[0].species == 2);
}

void mailAndFull() {
	std::vector<Battler> party{pokemon(1, 10), pokemon(2, 10)};
	party[1].item = kMail;
	boxes::Boxes b;
	auto r = boxes::deposit(party, b, 1, 0, data());
	PT_CHECK(r && *r == Refusal::Mail);
	party[1].item = kPotion;
	for (std::uint16_t i = 0; i < boxes::kBoxSlots; ++i) {
		b.slots[i] = boxes::Saved{i};
	}
	r = boxes::deposit(party, b, 1, 0, data());
	PT_CHECK(r && *r == Refusal::BoxFull && party.size() == 2);
	r = boxes::deposit(party, b, 1, 1, data());
	PT_CHECK(r && !*r && boxes::filled(b.slots[30]));
	PT_CHECK(boxes::firstEmptyFrom(b) == 31);
	b.current = 17;
	PT_CHECK(boxes::firstEmptyFrom(b) == 17 * 30);
	PT_CHECK(!boxes::deposit(party, b, 5, 0, data()) && !boxes::deposit(party, b, 0, 18, data()));
}

void withdrawAndMove() {
	std::vector<Battler> party(6, pokemon(1, 10));
	boxes::Boxes b;
	b.slots[7] = boxes::Saved{7};
	auto r = boxes::withdraw(party, b, 7, data());
	PT_CHECK(r && *r == Refusal::PartyFull);
	party.pop_back();
	r = boxes::withdraw(party, b, 7, data());
	PT_CHECK(r && !*r && party.size() == 6 && party[5].species == 407 && !boxes::filled(b.slots[7]));
	PT_CHECK(!boxes::withdraw(party, b, 7, data()));
	b.slots[3] = boxes::Saved{3};
	PT_CHECK(boxes::move(b, 3, 539) && boxes::filled(b.slots[539]) && !boxes::filled(b.slots[3]));
	PT_CHECK(!boxes::move(b, 3, 540));
}

// Move mode's place: party to an empty slot or a full one (a swap), slot to the party's end or onto a member, within
// the boxes and within the party; the last able member stays unless an able one comes back; Mail stays; a full party
// takes no one more.
void places() {
	using boxes::Member;
	std::vector<Battler> party{pokemon(1, 10), pokemon(2, 10)};
	boxes::Boxes b;
	auto r = boxes::place(party, b, Member{0}, std::uint16_t{4}, data());
	PT_CHECK(r && !*r && party.size() == 1 && party[0].species == 2 && std::get<Battler>(b.slots[4]).hp == kBoxedHp);
	r = boxes::place(party, b, Member{0}, std::uint16_t{5}, data());
	PT_CHECK(r && *r == Refusal::LastAble && party.size() == 1);
	r = boxes::place(party, b, Member{0}, std::uint16_t{4}, data());  // a swap with an able one: allowed
	PT_CHECK(r && !*r && party.size() == 1 && party[0].species == 1 && std::get<Battler>(b.slots[4]).species == 2);
	b.slots[9] = boxes::Saved{9};
	r = boxes::place(party, b, std::uint16_t{9}, Member{1}, data());  // to the party's end
	PT_CHECK(r && !*r && party.size() == 2 && party[1].species == 409 && !boxes::filled(b.slots[9]));
	r = boxes::place(party, b, std::uint16_t{4}, Member{0}, data());  // onto a member: a swap
	PT_CHECK(r && !*r && party[0].species == 2 && std::get<Battler>(b.slots[4]).species == 1);
	r = boxes::place(party, b, std::uint16_t{4}, std::uint16_t{539}, data());
	PT_CHECK(r && !*r && boxes::filled(b.slots[539]) && !boxes::filled(b.slots[4]));
	r = boxes::place(party, b, Member{0}, Member{2}, data());  // to the party's end
	PT_CHECK(r && !*r && party[0].species == 409 && party[1].species == 2);
	party[1].item = kMail;
	r = boxes::place(party, b, Member{1}, std::uint16_t{0}, data());
	PT_CHECK(r && *r == Refusal::Mail && party.size() == 2);
	party.assign(6, pokemon(1, 10));
	r = boxes::place(party, b, std::uint16_t{539}, Member{6}, data());
	PT_CHECK(r && *r == Refusal::PartyFull);
	PT_CHECK(!boxes::place(party, b, std::uint16_t{4}, Member{0}, data()));  // an empty slot
	PT_CHECK(!boxes::place(party, b, Member{0}, Member{7}, data()));
}

void releases() {
	std::vector<Battler> party{pokemon(1, 10, kSurf), egg(), pokemon(2, 10)};
	boxes::Boxes b;
	b.slots[5] = boxes::Saved{5};
	auto r = boxes::release(party, b, boxes::Member{1}, data());
	PT_CHECK(r && *r == Refusal::Egg);
	party[2].item = kMail;
	r = boxes::release(party, b, boxes::Member{2}, data());
	PT_CHECK(r && *r == Refusal::Mail);
	party[2].item = 0;
	// The only one knowing Surf stays; with a boxed one knowing it, it goes.
	r = boxes::release(party, b, boxes::Member{0}, data());
	PT_CHECK(r && *r == Refusal::OnlyMove);
	b.slots[120] = boxes::Saved{120};
	r = boxes::release(party, b, boxes::Member{0}, data());
	PT_CHECK(r && !*r && party.size() == 2 && party[0].egg);
	// Now the last able member.
	r = boxes::release(party, b, boxes::Member{1}, data());
	PT_CHECK(r && *r == Refusal::LastAble);
	r = boxes::release(party, b, std::uint16_t{120}, data());
	PT_CHECK(r && *r == Refusal::OnlyMove);
	r = boxes::release(party, b, std::uint16_t{5}, data());
	PT_CHECK(r && !*r && !boxes::filled(b.slots[5]));
	PT_CHECK(!boxes::release(party, b, std::uint16_t{5}, data()));
}

}  // namespace

// Move items (docs/re/boxes.md, Move items): take, give, switch and put away, from the party and a box, and the
// refusals.
void items() {
	using boxes::ItemAsk;
	Battler holding = pokemon(1, 10), mailed = pokemon(3, 10);
	holding.item = kPotion;
	mailed.item = kMail;
	std::vector<Battler> party{holding, pokemon(2, 10), mailed, egg(), pokemon(boxes::kGiratina, 10)};
	boxes::Boxes b;
	b.slots[5] = boxes::Saved{5};
	std::uint16_t hand = 0;
	auto r = boxes::moveItem(party, b, boxes::Member{0}, ItemAsk::Take, hand, data());
	PT_CHECK(r && !*r && hand == kPotion && party[0].item == 0);
	r = boxes::moveItem(party, b, boxes::Member{2}, ItemAsk::Switch, hand, data());
	PT_CHECK(r && *r == Refusal::HeldMail && hand == kPotion && party[2].item == kMail);
	r = boxes::moveItem(party, b, boxes::Member{3}, ItemAsk::Give, hand, data());
	PT_CHECK(r && *r == Refusal::EggItem && hand == kPotion);
	// Given to the save's entry in slot 5, which is opened and kept as a Pokémon.
	r = boxes::moveItem(party, b, std::uint16_t{5}, ItemAsk::Give, hand, data());
	PT_CHECK(r && !*r && hand == 0 && std::get<Battler>(b.slots[5]).item == kPotion);
	PT_CHECK(!boxes::moveItem(party, b, boxes::Member{1}, ItemAsk::Give, hand, data()));  // nothing in hand
	// The Griseous Orb: refused to species 2; Giratina takes it and its form.
	hand = boxes::kGriseousOrb;
	r = boxes::moveItem(party, b, boxes::Member{1}, ItemAsk::Give, hand, data());
	PT_CHECK(r && *r == Refusal::OrbNotGiratina && hand == boxes::kGriseousOrb && party[1].item == 0);
	r = boxes::moveItem(party, b, boxes::Member{4}, ItemAsk::Give, hand, data());
	PT_CHECK(r && !*r && hand == 0 && party[4].form == 1);
	r = boxes::moveItem(party, b, boxes::Member{4}, ItemAsk::Take, hand, data());
	PT_CHECK(r && !*r && hand == boxes::kGriseousOrb && party[4].form == 0);
	// Put away: the hand's item first, then a held one; a full pocket refuses.
	bagRoom = 1;
	r = boxes::moveItem(party, b, std::uint16_t{5}, ItemAsk::Stow, hand, data());
	PT_CHECK(r && !*r && hand == 0 && std::get<Battler>(b.slots[5]).item == kPotion);
	r = boxes::moveItem(party, b, std::uint16_t{5}, ItemAsk::Stow, hand, data());
	PT_CHECK(r && *r == Refusal::BagFull && std::get<Battler>(b.slots[5]).item == kPotion);
	bagRoom = 1;
	r = boxes::moveItem(party, b, std::uint16_t{5}, ItemAsk::Stow, hand, data());
	PT_CHECK(r && !*r && std::get<Battler>(b.slots[5]).item == 0);
	r = boxes::moveItem(party, b, boxes::Member{2}, ItemAsk::Stow, hand, data());
	PT_CHECK(r && *r == Refusal::HeldMail && party[2].item == kMail);
	hand = kPotion;
	r = boxes::stowHand(hand, data());
	PT_CHECK(r && *r == Refusal::BagFull && hand == kPotion);
	bagRoom = 1;
	r = boxes::stowHand(hand, data());
	PT_CHECK(r && !*r && hand == 0);
	PT_CHECK(!boxes::stowHand(hand, data()));
	PT_CHECK(!boxes::moveItem(party, b, std::uint16_t{6}, ItemAsk::Take, hand, data()));
}

// The box shown becomes the current box (tools/harness/box_title.py); a box past the last is an error.
void shows() {
	boxes::Boxes b;
	PT_CHECK(boxes::show(b, 17) && b.current == 17);
	PT_CHECK(!boxes::show(b, boxes::kBoxCount) && b.current == 17);
}

int main() {
	shows();
	lastAble();
	mailAndFull();
	withdrawAndMove();
	releases();
	items();
	places();
	return test::finish("boxes_test");
}
