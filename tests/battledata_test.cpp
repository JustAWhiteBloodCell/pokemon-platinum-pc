// The battle data readers on synthetic records built here: moves, the type table, items, trainers and parties, and
// battle scripts, and the move animations' sounds, on good, truncated and corrupt input. With PT_ROM set, every record and script of the player's ROM
// is read.

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "formats/battlescript.h"
#include "formats/item.h"
#include "formats/move.h"
#include "formats/move_animation.h"
#include "formats/trainer.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;
namespace move = formats::move;
namespace item = formats::item;
namespace trainer = formats::trainer;
namespace bs = formats::battlescript;
namespace anim = formats::move_animation;

namespace {

Blob moveRecord(std::uint8_t kind, std::uint8_t power, std::int8_t priority = 0, std::uint16_t target = 0) {
	Blob b;
	test::append16(b, 12);
	b.insert(b.end(), {kind, power, 9, 95, 15, 30});
	test::append16(b, target);
	b.push_back(static_cast<std::uint8_t>(priority));
	b.insert(b.end(), {0x13, 4, 2});
	test::append16(b, 0);
	return b;
}

void moves() {
	auto m = move::readMove(moveRecord(1, 80, -3, 0x10));
	PT_CHECK(m && m->effect == 12 && m->kind == 1 && m->power == 80 && m->type == 9 && m->accuracy == 95 && m->pp == 15 &&
			 m->effectChance == 30 && m->target == 0x10 && m->priority == -3 && m->flags == 0x13 &&
			 m->contestEffect == 4 && m->contestKind == 2);
	const Blob good = moveRecord(0, 40);
	PT_CHECK(!move::readMove(Blob(good.begin(), good.end() - 1)).has_value());
	for (auto [at, v] : {std::pair{2, 3}, {4, 18}, {5, 101}, {7, 101}, {8, 3}, {14, 1}}) {
		Blob bad = good;
		bad[static_cast<std::size_t>(at)] = static_cast<std::uint8_t>(v);
		PT_CHECK(!move::readMove(bad).has_value());
	}
}

void typeTable() {
	Blob t = {0, 0, 0, 3, 7, 5, 2, 5, 20, 0xFE, 0xFE, 0, 4, 6, 0, 0xFF, 0xFF, 0};
	auto r = move::readTypeTable(t, 3);
	PT_CHECK(r && r->rows.size() == 3 && r->split == 2 && r->rows[0].attacker == 3 && r->rows[0].defender == 7 &&
			 r->rows[0].factor == 5);
	PT_CHECK(r && r->rows[1].factor == 20 && r->rows[2].factor == 0);
	PT_CHECK(!move::readTypeTable(Blob(t.begin(), t.end() - 3), 3).has_value());  // no end mark
	Blob badFactor = t;
	badFactor[8] = 10;
	PT_CHECK(!move::readTypeTable(badFactor, 3).has_value());
	Blob twice = {1, 2, 5, 1, 2, 20, 0xFF, 0xFF, 0};
	PT_CHECK(!move::readTypeTable(twice, 0).has_value());
}

Blob itemRecord(std::uint8_t naturalPower, std::uint8_t type) {
	Blob b;
	test::append16(b, 300);
	b.insert(b.end(), {5, 10, 0, 0, 30, naturalPower});
	test::append16(b, static_cast<std::uint32_t>(type | 1u << 7));
	b.insert(b.end(), {6, 1, 1, 0});
	for (std::uint8_t k = 0; k < 18; ++k) {
		b.push_back(k);
	}
	b.insert(b.end(), {0, 0});
	return b;
}

void items() {
	auto berry = item::readItem(itemRecord(60, 12));
	PT_CHECK(berry && berry->price == 300 && berry->naturalType == 12 && berry->flags == 1 << 7 && berry->fieldUse == 6 &&
			 berry->battleUse == 1 && berry->partyUse && berry->partyParameters[17] == 17);
	auto plain = item::readItem(itemRecord(0, 31));
	PT_CHECK(plain && !plain->naturalType.has_value());
	PT_CHECK(item::readItem(Blob(34, 0)).has_value());
	PT_CHECK(!item::readItem(itemRecord(60, 31)).has_value());
	PT_CHECK(!item::readItem(itemRecord(0, 12)).has_value());
	PT_CHECK(!item::readItem(itemRecord(60, 18)).has_value());
	PT_CHECK(!item::readItem(Blob(33, 0)).has_value());
	auto medicine = item::readItem(itemRecord(0, 31));
	PT_CHECK(medicine && medicine->pocket() == 1);  // bit 7 of the word at 8
	// The item table: a code image with item i naming record i % 5.
	Blob code(item::kTable.offset + item::itemCount * item::tableEntrySize, 0);
	for (std::size_t i = 0; i < item::itemCount; ++i) {
		test::put16(code, item::kTable.offset + i * item::tableEntrySize, static_cast<std::uint32_t>(i % 5));
	}
	auto table = item::readTable(code, 5);
	PT_CHECK(table && table->size() == item::itemCount && (*table)[467] == 2);
	PT_CHECK(!item::readTable(code, 4));  // record 4 of 4
	PT_CHECK(!item::readTable(Blob(code.begin(), code.end() - 1), 5));  // cut
	// The TMs' moves: move i + 1 for machine i.
	Blob moves(item::kMachineMoves.offset + 2 * item::machineCount, 0);
	for (std::size_t i = 0; i < item::machineCount; ++i) {
		test::put16(moves, item::kMachineMoves.offset + 2 * i, static_cast<std::uint32_t>(i + 1));
	}
	auto taught = item::readMachineMoves(moves, 101);
	PT_CHECK(taught && (*taught)[0] == 1 && (*taught)[99] == 100);
	PT_CHECK(!item::readMachineMoves(moves, 100));  // move 100 of 100
	PT_CHECK(!item::readMachineMoves(Blob(moves.begin(), moves.end() - 1), 101));
	test::put16(moves, item::kMachineMoves.offset + 10, 0);
	PT_CHECK(!item::readMachineMoves(moves, 101));  // no move
}

// Mart lists from a synthetic ARM9 image: a pointer per list to items ended by 0xFFFF, and refusals.
void martLists() {
	const std::uint32_t loaded = 0x02000000;
	const std::size_t table = item::kMartLists.offset, items = table + 4 * item::martListCount;
	Blob code(items + 2 * 80, 0);
	for (std::size_t l = 0; l < item::martListCount; ++l) {
		test::put32(code, table + 4 * l, static_cast<std::uint32_t>(loaded + items));
	}
	test::put16(code, items, 17);
	test::put16(code, items + 2, 4);
	test::put16(code, items + 4, 0xFFFF);
	auto list = item::readMartList(code, loaded, 3);
	PT_CHECK(list && *list == (std::vector<std::uint16_t>{17, 4}));
	PT_CHECK(!item::readMartList(code, loaded, item::martListCount));
	PT_CHECK(!item::readMartList(Blob(code.begin(), code.begin() + static_cast<std::ptrdiff_t>(items)), loaded, 0));
	Blob empty = code;
	test::put16(empty, items, 0xFFFF);
	PT_CHECK(item::readMartList(empty, loaded, 0) && item::readMartList(empty, loaded, 0)->empty());
	Blob bad = code;
	test::put16(bad, items + 2, static_cast<std::uint32_t>(item::itemCount));
	PT_CHECK(!item::readMartList(bad, loaded, 0));
	test::put16(bad, items + 2, 0);
	PT_CHECK(!item::readMartList(bad, loaded, 0));
	Blob endless = code;
	for (std::size_t i = 0; i < 80; ++i)
		test::put16(endless, items + 2 * i, 17);
	PT_CHECK(!item::readMartList(endless, loaded, 0));
	Blob outside = code;
	test::put32(outside, table, loaded - 4);
	PT_CHECK(!item::readMartList(outside, loaded, 0));
	test::put32(outside, table, static_cast<std::uint32_t>(loaded + code.size()));
	PT_CHECK(!item::readMartList(outside, loaded, 0));
	test::put32(outside, table, static_cast<std::uint32_t>(loaded + items + 1));
	PT_CHECK(!item::readMartList(outside, loaded, 0));
}

Blob trainerRecord(std::uint8_t format, std::uint8_t count) {
	Blob b = {format, 7, 0, count};
	for (std::uint32_t k = 0; k < 4; ++k) {
		test::append16(b, k == 0 ? 23 : 0);
	}
	test::append32(b, 7);
	b.insert(b.end(), {2, 0, 0, 0});
	return b;
}

Blob member(bool withItem, bool withMoves, std::uint16_t species, std::uint16_t level = 30) {
	Blob b = {50, 0};
	test::append16(b, level);
	test::append16(b, species);
	if (withItem)
		test::append16(b, 23);
	if (withMoves)
		for (std::uint32_t k = 1; k <= 4; ++k)
			test::append16(b, k);
	test::append16(b, 0);
	return b;
}

void trainers() {
	auto t = trainer::readTrainer(trainerRecord(3, 3));
	PT_CHECK(t && t->partyMoves && t->partyItems && t->trainerClass == 7 && t->count == 3 && t->items[0] == 23 &&
			 t->aiFlags == 7 && t->battleKind == 2);
	if (!t)
		return;
	// Three entries of 18 bytes, padded to 56.
	Blob party;
	for (std::uint16_t s : {std::uint16_t{25}, std::uint16_t{1 | 2 << 10}, std::uint16_t{493}}) {
		Blob m = member(true, true, s);
		party.insert(party.end(), m.begin(), m.end());
	}
	party.resize(56, 0);
	auto p = trainer::readParty(party, *t);
	PT_CHECK(p && p->size() == 3 && (*p)[1].species == 1 && (*p)[1].form == 2 && (*p)[0].item == 23 &&
			 (*p)[2].moves && (*(*p)[2].moves)[3] == 4 && (*p)[0].level == 30);
	PT_CHECK(!trainer::readParty(Blob(party.begin(), party.end() - 4), *t).has_value());
	Blob badSpecies = party;
	badSpecies[4] = 0;
	badSpecies[5] = 0;
	PT_CHECK(!trainer::readParty(badSpecies, *t).has_value());
	// An empty party holds one empty entry.
	auto empty = trainer::readTrainer(trainerRecord(0, 0));
	PT_CHECK(empty && trainer::readParty(Blob(8, 0), *empty) && trainer::readParty(Blob(8, 0), *empty)->empty());
	PT_CHECK(!trainer::readTrainer(trainerRecord(4, 1)).has_value());
	PT_CHECK(!trainer::readTrainer(trainerRecord(0, 7)).has_value());
	PT_CHECK(!trainer::readTrainer(Blob(19, 0)).has_value());
}

Blob words(const std::vector<std::int64_t> &w) {
	Blob b;
	for (std::int64_t v : w)
		test::append32(b, static_cast<std::uint32_t>(v));
	return b;
}

void scripts() {
	// A message with tag 9 (two arguments), a jump forward over one command, and the end.
	const Blob good = words({21, 400, 9, 1, 2, 59, 2, 35, 5, 222});
	auto s = bs::read(good);
	PT_CHECK(s && s->commands.size() == 4 && s->commands[0].operands.size() == 4 && s->commands[1].id == 59 &&
			 s->commands[3].id == bs::command::end && s->targets == std::vector<std::size_t>{9});
	// Tag 0 takes no arguments; a tag past the table takes none either.
	PT_CHECK(bs::read(words({21, 400, 0, 222})).has_value());
	PT_CHECK(bs::read(words({21, 400, 100, 222})).has_value());
	PT_CHECK(!bs::read(words({223})).has_value());               // a command past the table
	PT_CHECK(!bs::read(words({21, 400, 9, 1})).has_value());     // arguments past the end
	PT_CHECK(!bs::read(words({59, 1, 35, 5, 222})).has_value()); // a jump into an operand
	PT_CHECK(!bs::read(words({59, -3, 222})).has_value());       // a jump before the start
	PT_CHECK(bs::read(words({222, 59, -3})).has_value());        // a jump back to the start
	PT_CHECK(!bs::read(Blob{1, 0, 0}).has_value());
	PT_CHECK(!bs::read(Blob{}).has_value());
	for (std::size_t n = 4; n < good.size(); n += 4) {
		// Only cuts after the message or after the jump's target read: elsewhere a command or the jump is cut off.
		auto cut = bs::read(Blob(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n)));
		PT_CHECK(cut.has_value() == (n == 20 || n == 36));
	}
}

Blob words(std::initializer_list<std::int32_t> list) {
	Blob b;
	for (const std::int32_t w : list) {
		test::append32(b, static_cast<std::uint32_t>(w));
	}
	return b;
}

// A move animation's sounds: when each comes, its pan turned for the foe's side, loops, calls, argument blocks, and
// errors (move-animations.md).
void animationSounds() {
	using Kind = anim::SoundKind;
	const Blob plain = words({22, 1833, 117, 0, 5, 5, 1500, 4});
	auto mine = anim::soundsOf(plain, false), foes = anim::soundsOf(plain, true);
	PT_CHECK((mine && mine->size() == 2 && (*mine)[0] == anim::Sound{0, Kind::Sequence, 1833, 0, 117, 0, {}} &&
			  (*mine)[1] == anim::Sound{14, Kind::Sequence, 1500, 0, 0, 0, {}}));
	PT_CHECK(foes && foes->size() == 2 && (*foes)[0].pan == -117);
	auto loop = anim::soundsOf(words({2, 3, 22, 10, 0, 0, 1, 3, 4}), false);
	PT_CHECK(loop && loop->size() == 3 && (*loop)[1].frame == 6 && (*loop)[2].frame == 12);
	// A call to word 3: the cry, its wait, and back to the end.
	auto call = anim::soundsOf(words({10, 2, 4, 65, 9, -117, 100, 66, 0, 11}), true);
	PT_CHECK((call && call->size() == 2 && (*call)[0] == anim::Sound{0, Kind::Cry, 0, 9, 117, 100, {}} &&
			  (*call)[1].kind == Kind::CryWait));
	// The same walk as steps, each with its word: a loop played out, and a block as a step of its own.
	auto steps = anim::stepsOf(words({2, 2, 0, 1, 3, 46, 0, 1, 17, 55, 2, 7, -8, 4}));
	PT_CHECK((steps && *steps == std::vector<anim::Step>{{2, {2}, 0}, {0, {1}, 2}, {3, {}, 4}, {0, {1}, 2}, {3, {}, 4},
														 {46, {0, 1, 17}, 5}, {55, {2, 7, -8}, 9}, {4, {}, 13}}));
	PT_CHECK(!anim::stepsOf(words({46, 0, 1, 17, 55, 9, 7, 4})) && !anim::stepsOf(words({46, 0, 1})));
	// 25 again and again, 26 later, 24 with its pan moving, and 44 (tools/harness/audio_move_sounds.py).
	auto again = anim::soundsOf(words({25, 1979, 117, 8, 3, 26, 1905, 117, 3, 44, 2120, 4}), false);
	PT_CHECK((again && *again == std::vector<anim::Sound>{{0, Kind::Stop, 2120, 0, 0, 0, {}},
														  {2, Kind::Sequence, 1979, 0, 117, 0, {}},
														  {8, Kind::Sequence, 1905, 0, 117, 0, {}},
														  {20, Kind::Sequence, 1979, 0, 117, 0, {}},
														  {38, Kind::Sequence, 1979, 0, 117, 0, {}}}));
	auto swept = anim::soundsOf(words({24, 1911, -117, 117, 4, 2, 4}), true);
	PT_CHECK((swept && *swept == std::vector<anim::Sound>{{0, Kind::Sequence, 1911, 0, 117, 0, {-117, 4, 6}}}));
	// 73 and 79 take eight words, whose last six would read as commands, waits among them.
	for (const int command : {73, 79}) {
		auto after = anim::soundsOf(words({command, 1, 2, 0, 0, 0, 0, 0, 0, 5, 1500, 4}), false);
		PT_CHECK((after && *after == std::vector<anim::Sound>{{0, Kind::Sequence, 1500, 0, 0, 0, {}}}));
	}
	// A wait for the pictures holds what follows as long as it is given to, and no time where it is not.
	for (const int command : {1, 20, 53}) {
		const bool operand = command == 53;
		const Blob held = operand ? words({5, 7, command, 0, 5, 8, 4}) : words({5, 7, command, 5, 8, 4});
		const std::array<anim::PictureWait, 1> there{{{2, 26}}}, elsewhere{{{3, 26}}};
		auto late = anim::soundsOf(held, false, anim::Form::First, there);
		PT_CHECK(late && late->size() == 2 && (*late)[0].frame == 0 && (*late)[1].frame == 26);
		for (const auto waits : {std::span<const anim::PictureWait>{}, std::span<const anim::PictureWait>{elsewhere}}) {
			auto early = anim::soundsOf(held, false, anim::Form::First, waits);
			PT_CHECK(early && early->size() == 2 && (*early)[1].frame == 0);
		}
	}
	auto block = anim::soundsOf(words({55, 2, 7, 7, 5, 9, 4}), false);
	PT_CHECK(block && block->size() == 1 && (*block)[0].number == 9);
	// 13 takes its first way for a two-turn move's first turn and its second for the strike, on either side.
	const Blob byForm = words({13, 2, 3, 4, 4, 5, 1, 4});
	for (const bool foe : {false, true}) {
		auto first = anim::soundsOf(byForm, foe), strike = anim::soundsOf(byForm, foe, anim::Form::Second);
		PT_CHECK(first && first->empty() && strike && strike->size() == 1);
	}
	// 64 asks for the side of the attacker (0) or the target: its first way for the player's, its second for the foe's.
	for (const int who : {0, 1}) {
		const Blob bySide = words({64, who, 2, 4, 5, 7, 4, 5, 8, 4});
		for (const bool foe : {false, true}) {
			auto heard = anim::soundsOf(bySide, foe);
			auto stepped = anim::stepsOf(bySide, anim::Form::First, foe);
			const std::int32_t number = foe == (who == 0) ? 8 : 7;
			PT_CHECK(heard && heard->size() == 1 && (*heard)[0].number == number);
			PT_CHECK(stepped && stepped->size() == 3 && (*stepped)[1].operands.front() == number);
		}
	}
	PT_CHECK(!anim::stepsOf(words({64, 0, 2, 100, 4}), anim::Form::First, true));  // a way outside
	// 72 goes its way at the user's own partner alone.
	const auto partner = words({72, 3, 1, 4, 20, 4});
	const auto across = anim::stepsOf(partner), beside = anim::stepsOf(partner, anim::Form::First, false, true);
	PT_CHECK(across && across->size() == 3 && (*across)[1].command == 1 && beside && beside->size() == 3 && (*beside)[1].command == 20);
	PT_CHECK(!anim::stepsOf(words({72, 9, 4}), anim::Form::First, false, true) && anim::stepsOf(words({72, 9, 4})));
	PT_CHECK(!anim::soundsOf(words({22, 1833}), false));          // operands past the end
	PT_CHECK(!anim::soundsOf(words({6, 4}), false));              // a command no script may reach
	PT_CHECK(!anim::soundsOf(words({15, 100}), false));           // a jump outside
	PT_CHECK(!anim::soundsOf(words({15, 0}), false));             // no end
	PT_CHECK(!anim::soundsOf(words({55, 100, 4}), false));        // a block past the end
	PT_CHECK(!anim::soundsOf(words({45, 1, 1000000, 4}), false));  // a count past the end
	PT_CHECK(!anim::soundsOf(Blob{4, 0, 0}, false));              // not whole words
	PT_CHECK(!anim::soundsOf(Blob{}, false));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("battledata_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	const fs::Tree tree(*image);
	std::size_t refused = 0, read = 0;
	auto each = [&](const char *archive, auto &&readOne) {
		auto a = tree.archive(archive);
		PT_CHECK(a.has_value());
		if (!a)
			return std::size_t{0};
		for (std::size_t i = 0; i < a->size(); ++i) {
			auto m = a->member(i);
			const bool ok = m && readOne(i, *m);
			refused += !ok;
			read += ok;
		}
		return a->size();
	};
	each("poketool/waza/pl_waza_tbl.narc", [](std::size_t i, rom::Bytes b) {
		return i == 0 || move::readMove(b).has_value();
	});
	each("itemtool/itemdata/pl_item_data.narc", [](std::size_t, rom::Bytes b) { return item::readItem(b).has_value(); });
	auto parties = tree.archive("poketool/trainer/trpoke.narc");
	PT_CHECK(parties.has_value());
	std::size_t members = 0;
	each("poketool/trainer/trdata.narc", [&](std::size_t i, rom::Bytes b) {
		auto t = trainer::readTrainer(b);
		auto p = parties ? parties->member(i) : rom::Result<rom::Bytes>(std::unexpected(rom::Error{"no parties"}));
		auto party = t && p ? trainer::readParty(*p, *t) : rom::Result<std::vector<trainer::Member>>(std::unexpected(rom::Error{""}));
		members += party ? party->size() : 0;
		return party.has_value();
	});
	std::size_t scripts = 0;
	for (const char *archive : {"battle/skill/waza_seq.narc", "battle/skill/sub_seq.narc", "battle/skill/be_seq.narc"})
		scripts += each(archive, [](std::size_t, rom::Bytes b) { return bs::read(b).has_value(); });
	const auto &overlays = image->overlays();
	const auto ov = std::find_if(overlays.begin(), overlays.end(),
								 [](const rom::Overlay &o) { return o.id == move::kTypeTableOverlay; });
	PT_CHECK(ov != overlays.end() && !ov->compressed);
	if (ov != overlays.end()) {
		auto code = image->file(ov->fileId);
		auto types = code ? move::readTypeTable(*code, move::kTypeTableOffset)
						  : rom::Result<move::TypeTable>(std::unexpected(code.error()));
		PT_CHECK(types && types->rows.size() == 110 && types->split == 108);
	}
	const auto &arm9 = image->header().arm9;
	PT_CHECK(std::size_t{arm9.romOffset} + arm9.size <= image->bytes().size());
	std::size_t sold = 0;
	if (std::size_t{arm9.romOffset} + arm9.size <= image->bytes().size()) {
		const rom::Bytes code = image->bytes().subspan(arm9.romOffset, arm9.size);
		for (std::size_t l = 0; l < item::martListCount; ++l) {
			auto list = item::readMartList(code, arm9.ramAddress, l);
			PT_CHECK(list && !list->empty());
			sold += list ? list->size() : 0;
		}
	}
	auto animations = tree.archive(anim::kArchive);
	PT_CHECK(animations.has_value());
	std::size_t animated = 0;
	for (std::size_t i = 0; animations && i < animations->size(); ++i) {
		auto m = animations->member(i);
		animated += m && anim::soundsOf(*m, false) && anim::soundsOf(*m, true);
	}
	PT_CHECK(animations && animated == animations->size());
	constexpr std::size_t tackle = 33, growl = 45;
	// Fly's strike is heard at its target, its first turn at its user.
	constexpr std::size_t fly = 19;
	auto f = animations ? animations->member(fly) : rom::Result<rom::Bytes>(std::unexpected(rom::Error{""}));
	auto up = f ? anim::soundsOf(*f, false) : std::unexpected(f.error());
	auto down = f ? anim::soundsOf(*f, false, anim::Form::Second) : std::unexpected(f.error());
	PT_CHECK(up && up->size() == 2 && (*up)[0].pan == -117 && down && down->size() == 3 && (*down)[0].pan == 117);
	// Two of the moves whose picture waits are measured: from the first sound to the last, as in the game
	// (tools/harness/audio_move_waits.py).
	for (const auto &[move, length] : {std::pair<std::size_t, std::uint32_t>{184, 46}, {207, 106}}) {
		auto m = animations ? animations->member(move) : rom::Result<rom::Bytes>(std::unexpected(rom::Error{""}));
		auto sounds = m ? anim::soundsOf(*m, false, anim::Form::First, anim::pictureWaitsOf(move))
						: std::unexpected(m.error());
		PT_CHECK(sounds && !sounds->empty() && sounds->back().frame - sounds->front().frame == length);
	}
	PT_CHECK(anim::pictureWaitsOf(tackle).empty());
	auto t = animations ? animations->member(tackle) : rom::Result<rom::Bytes>(std::unexpected(rom::Error{""}));
	auto g = animations ? animations->member(growl) : rom::Result<rom::Bytes>(std::unexpected(rom::Error{""}));
	auto tackled = t ? anim::soundsOf(*t, false) : std::unexpected(t.error());
	auto growled = g ? anim::soundsOf(*g, true) : std::unexpected(g.error());
	PT_CHECK(tackled && std::ranges::any_of(*tackled, [](const anim::Sound &s) { return s.number == 1833 && s.pan == 117; }));
	PT_CHECK(growled && growled->size() >= 3 && (*growled)[0].kind == anim::SoundKind::Cry && (*growled)[0].mode == 9 &&
			 (*growled)[0].pan == 117 && (*growled)[1].kind == anim::SoundKind::CryWait && (*growled)[2].mode == 10);
	std::printf("battledata_test: player's ROM: %zu move animations read for both sides\n", animated);
	PT_CHECK(refused == 0 && members == 1878 && scripts == 1075);
	std::printf("battledata_test: player's ROM: %zu mart lists, %zu items in them\n", item::martListCount, sold);
	std::printf("battledata_test: player's ROM: %zu records and scripts read, %zu party members, %zu refused\n", read,
				members, refused);
}

}  // namespace

int main() {
	moves();
	typeTable();
	items();
	martLists();
	trainers();
	scripts();
	animationSounds();
	playersRom();
	return test::finish("battledata_test");
}
