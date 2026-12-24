// script_test's pass over the player's ROM (docs/design/script-runner.md, Coverage).

#include "script_test_parts.h"

// Every entry of every command file, on a fresh state, until it ends or stops; which commands stop the most.
void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("script_test: PT_ROM not set, the player's ROM is not run\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	// The badge mart's lists by badge count, and every list of 328 read (tools/harness/script_badgemart.py).
	{
		const auto &arm9 = image->header().arm9;
		PT_CHECK(std::size_t{arm9.romOffset} + arm9.size <= image->bytes().size());
		const rom::Bytes code = image->bytes().subspan(arm9.romOffset, arm9.size);
		const auto none = script::shopItems(code, arm9.ramAddress, script::Shop{true, 0}, 0);
		const auto all = script::shopItems(code, arm9.ramAddress, script::Shop{true, 0}, 0xFF);
		PT_CHECK(none == std::vector<std::uint16_t>({4, 17, 18, 22}) && all && all->size() == 19);
		for (std::uint16_t k = 0; k < formats::item::martListCount; ++k) {
			const auto items = script::shopItems(code, arm9.ramAddress, script::Shop{false, k}, 0);
			PT_CHECK(items && !items->empty());
		}
	}
	// 608's points (tools/harness/script_score.py): events 0, 23 and 26 give 1, 30 and 500.
	std::vector<std::uint16_t> points;
	{
		const auto &arm9 = image->header().arm9;
		auto read = script::scorePoints(image->bytes().subspan(arm9.romOffset, arm9.size));
		PT_CHECK(read && read->size() == script::kScoreEvents);
		if (read) {
			points = std::move(*read);
			PT_CHECK(points[0] == 1 && points[23] == 30 && points[26] == 500);
		}
	}
	// 485's caps (tools/harness/script_records.py): 999,999 for records 0x31 and 0x46, 999,999,999 for 0x3A and 1,
	// 9,999 for 0x73-0x75.
	std::vector<std::uint32_t> caps;
	{
		const auto &arm9 = image->header().arm9;
		auto read = script::recordCaps(image->bytes().subspan(arm9.romOffset, arm9.size));
		PT_CHECK(read && read->size() == script::kRecordCount);
		if (read) {
			caps = std::move(*read);
			PT_CHECK(caps[0x31] == 999'999 && caps[0x46] == 999'999 && caps[0x3A] == 999'999'999 && caps[1] == 999'999'999);
			PT_CHECK(caps[0x73] == 9'999 && caps[0x74] == 9'999 && caps[0x75] == 9'999);
		}
	}
	// 678's table (tools/harness/script_coins.py): entry 0 is item 251 for 1,000 coins, entry 18 item 395 for 20,000.
	std::vector<std::uint16_t> prizeTable;
	{
		const auto &arm9 = image->header().arm9;
		auto read = script::prizes(image->bytes().subspan(arm9.romOffset, arm9.size));
		PT_CHECK(read && read->size() == script::kPrizeEntries * script::kPrizeHalfwords);
		if (read) {
			prizeTable = std::move(*read);
			PT_CHECK(prizeTable[0] == 251 && prizeTable[1] == 1000 && prizeTable[36] == 395 && prizeTable[37] == 20000);
		}
	}
	// 737's table (tools/harness/script_small_reads.py): 176, 175, 177-183, 11, 7, 10.
	std::vector<std::uint16_t> strollTable;
	{
		const auto &arm9 = image->header().arm9;
		auto read = script::strollTable(image->bytes().subspan(arm9.romOffset, arm9.size));
		PT_CHECK(read && read->size() == script::kStrollEntries);
		if (read) {
			strollTable = std::move(*read);
			PT_CHECK(strollTable[0] == 176 && strollTable[1] == 175 && strollTable[8] == 183 && strollTable[11] == 10);
		}
	}
	// 371's table as bits: 0xAD0DC0, as the table in RAM reads (the house state).
	{
		const auto &arm9 = image->header().arm9;
		auto bits = script::mapBlockBits(image->bytes().subspan(arm9.romOffset, arm9.size));
		PT_CHECK(bits && *bits == 0xAD0DC0);
		PT_CHECK(!script::mapBlockBits(image->bytes().subspan(arm9.romOffset, script::kMapBlockTable.offset)));
	}
	// 560's table (tools/harness/script_ribbon_give.py): ribbon 0 is field 98, 24 field 102, 32 field 25, 79 field 52.
	std::vector<std::uint16_t> ribbonTable;
	{
		const auto &arm9 = image->header().arm9;
		auto read = script::ribbonFields(image->bytes().subspan(arm9.romOffset, arm9.size));
		PT_CHECK(read && read->size() == script::kRibbonCount);
		if (read) {
			ribbonTable = std::move(*read);
			PT_CHECK(ribbonTable[0] == 98 && ribbonTable[24] == 102 && ribbonTable[32] == 25 && ribbonTable[79] == 52);
			PT_CHECK(std::ranges::all_of(ribbonTable, [](std::uint16_t f) { return script::ribbonBit(f).has_value(); }));
		}
	}
	// 742's table (tools/harness/script_tutor_list.py): groups of 13, 17 and 8 moves; 291 costs 2, 4, 2 and 0.
	std::vector<script::TutorMove> tutorTable;
	{
		auto bytes = rom::codeAt(*image, script::kTutorTable, script::kTutorRows * script::kTutorRowBytes);
		auto read = bytes ? script::tutorMoves(*bytes) : std::unexpected(script::Error{bytes.error().message});
		PT_CHECK(read && read->size() == script::kTutorRows);
		if (read) {
			tutorTable = std::move(*read);
			const auto in = [&](std::uint8_t g) { return std::ranges::count(tutorTable, g, &script::TutorMove::group); };
			PT_CHECK(in(0) == 13 && in(1) == 17 && in(2) == 8 && tutorTable[0].move == 291);
			PT_CHECK((tutorTable[0].costs == std::array<std::uint8_t, 4>{2, 4, 2, 0}));
		}
	}
	// 570's table (tools/harness/script_footstep.py): Bulbasaur (1, leaves), Magikarp (4, none), Unown (5, none).
	{
		auto bytes = rom::codeAt(*image, script::kFootprintTable, script::kFootprintRows * script::kFootprintRowBytes);
		auto read = bytes ? script::footprints(*bytes) : std::unexpected(script::Error{bytes.error().message});
		PT_CHECK(read && read->size() == script::kFootprintRows);
		if (read) {
			PT_CHECK(((*read)[1] == script::Footprint{1, true}) && ((*read)[129] == script::Footprint{4, false}));
			PT_CHECK(((*read)[201] == script::Footprint{5, false}));
		}
	}
	script::LookTables romLooks;
	// The looks (tools/harness/script_looks.py): trainer id 0 offers the boy looks 3, 5, 11 and 31 (classes 60, 6, 24
	// and 57); id 5 offers the girl looks 37, 13, 63 and 6 (classes 35, 36, 33 and 3).
	{
		const auto &arm9 = image->header().arm9;
		auto looks = script::readLooks(image->bytes().subspan(arm9.romOffset, arm9.size));
		PT_CHECK(looks.has_value());
		if (looks) {
			romLooks = *looks;
			const auto boy = script::offeredLooks(*looks, 0, 0), girl = script::offeredLooks(*looks, 5, 1);
			PT_CHECK(boy[0].id == 3 && boy[1].id == 5 && boy[2].id == 11 && boy[3].id == 31 && boy[0].trainerClass == 60 &&
					 boy[3].trainerClass == 57);
			PT_CHECK(girl[0].id == 37 && girl[1].id == 13 && girl[2].id == 63 && girl[3].id == 6 &&
					 girl[0].trainerClass == 35 && girl[3].trainerClass == 3);
		}
	}
	fs::Tree tree(*image);
	// The species each trade's trainer wants (trade.md, The records), for 550 and 552.
	std::vector<std::uint16_t> wanted;
	if (auto records = formats::trade::readRecords(tree); records) {
		for (const formats::trade::Record &record : *records) {
			wanted.push_back(record.wanted);
		}
	}
	PT_CHECK((wanted == std::vector<std::uint16_t>{66, 418, 308, 456}));
	auto archive = tree.archive("fielddata/script/scr_seq.narc");
	PT_CHECK(archive.has_value());
	if (!archive)
		return;
	auto trainers = tree.archive("poketool/trainer/trdata.narc");
	PT_CHECK(trainers.has_value());
	if (!trainers)
		return;
	// 233's answer: the word at +0x10 of the trainer's 20-byte record (docs/re/game-scripts.md).
	const script::TrainerKind kindOf = [&](std::uint16_t index) -> std::optional<std::uint32_t> {
		auto m = trainers->member(index);
		if (!m || !rom::fits(*m, 0x10, 4))
			return std::nullopt;
		return rom::le32(*m, 0x10);
	};
	// 230's answer: the trainer message tables (docs/re/game-scripts.md).
	auto offsets = tree.member("poketool/trmsg/trtblofs.narc", 0);
	auto pairs = tree.member("poketool/trmsg/trtbl.narc", 0);
	PT_CHECK(offsets.has_value() && pairs.has_value());
	if (!offsets || !pairs)
		return;
	const script::TrainerText lineOf = [&](std::uint16_t trainer, std::uint16_t kind) -> std::optional<std::uint16_t> {
		auto line = formats::trainerLine(*offsets, *pairs, trainer, kind);
		return line ? *line : std::nullopt;
	};
	// 73, 75 and 78's answer: the sound archive's player and length of each sound.
	auto soundData = tree.file("data/sound/pl_sound_data.sdat");
	PT_CHECK(soundData.has_value());
	if (!soundData)
		return;
	auto sounds = formats::sound::Archive::read(*soundData);
	PT_CHECK(sounds.has_value());
	if (!sounds)
		return;
	std::map<std::uint16_t, std::optional<script::SoundLength>> lengths;
	const script::SoundOf soundOf = [&](std::uint16_t n) -> rom::Result<std::optional<script::SoundLength>> {
		if (auto known = lengths.find(n); known != lengths.end())
			return known->second;
		std::optional<script::SoundLength> length;
		if (n < sounds->sequences().size() && sounds->sequences()[n]) {
			const auto &info = *sounds->sequences()[n];
			auto file = sounds->file(info.file);
			auto sequence = file ? formats::sound::readSequence(*file) : std::unexpected(file.error());
			auto updates = sequence ? formats::sound::updatesToEnd(*sequence) : std::unexpected(sequence.error());
			if (!updates)
				return std::unexpected(updates.error());
			length = script::SoundLength{info.player, *updates};
		}
		lengths.emplace(n, length);
		return length;
	};
	const script::SoundOf cryOf = [&](std::uint16_t species) -> rom::Result<std::optional<script::SoundLength>> {
		const auto &info = *sounds->sequences()[formats::sound::crySequence];
		auto file = sounds->file(info.file);
		auto sequence = file ? formats::sound::readSequence(*file) : std::unexpected(file.error());
		auto updates = sequence ? formats::sound::updatesToEnd(
									  *sequence, formats::sound::waveCycles(*sounds, formats::sound::cryBank(species)))
								: std::unexpected(sequence.error());
		if (!updates)
			return std::unexpected(updates.error());
		return script::SoundLength{info.player, *updates};
	};
	const script::ItemCount noItem = [](std::uint16_t, std::span<const script::ItemChange>)
		-> rom::Result<std::optional<std::uint16_t>> { return std::nullopt; };
	const script::ItemRoom room = [](std::uint16_t, std::uint16_t, std::span<const script::ItemChange>)
		-> rom::Result<bool> { return true; };
	const script::ItemPocket firstPocket = [](std::uint16_t) -> rom::Result<std::uint8_t> { return 0; };
	const script::FlagOf nobody = [](std::uint16_t) { return std::optional<std::uint16_t>{}; };
	const script::Files files = [&](std::uint16_t n) -> rom::Result<rom::Bytes> {
		auto m = archive->member(n);
		if (!m) {
			return std::unexpected(rom::Error{m.error().message});
		}
		return *m;
	};
	const auto commands = script::Commands::engine();
	// The lowest number that starts each common script, for 228; a zone's own entry e is started as e + 1.
	std::map<std::pair<std::uint16_t, std::uint16_t>, std::uint16_t> numbers;
	for (std::uint16_t n = 10999; n >= 2000; --n) {
		const auto ref = formats::resolveScript(n, 0, 0);
		numbers[{ref.file, ref.entry}] = n;
	}
	std::map<std::uint16_t, std::size_t> blocking;  // command -> scripts it stopped
	std::map<std::string, std::size_t> otherErrors;
	std::size_t scripts = 0, ended = 0, running = 0;
	// With PT_SCRIPT_STOPS naming a file, each entry's outcome goes there, a line each: file, entry, and "end",
	// "runs", "command N" or the error.
	const char *stopsPath = std::getenv("PT_SCRIPT_STOPS");
	std::FILE *stops = stopsPath ? std::fopen(stopsPath, "w") : nullptr;
	for (std::size_t i = 0; i < archive->size(); ++i) {
		auto m = archive->member(i);
		if (!m)
			continue;
		auto file = formats::readScriptFile(*m);
		if (!file)
			continue;  // a level script file, or empty
		for (std::size_t e = 0; e < file->entries.size(); ++e) {
			++scripts;
			script::ScriptState s;
			s.coins = 0;
			s.trendyWords = 0;
			s.groups = script::newGroupRecords();  // a new game's: none in use
			const auto common = numbers.find({static_cast<std::uint16_t>(i), static_cast<std::uint16_t>(e)});
			s.number = common != numbers.end() ? common->second : static_cast<std::uint16_t>(e + 1);
			PT_CHECK(script::start(s, files, {static_cast<std::uint16_t>(i), 0, static_cast<std::uint16_t>(e)}));
			script::Result<void> r;
			// The menus shown so far in this entry, by variable, bank and options: a menu shown again gets its last
			// option (most often the way out), so a script that brings its menu back after each choice ends.
			std::vector<script::Menu> menusShown;
			bool menuAnswered = false;
			// Every frame, as if:
			// - each message came out at once, A were pressed, no one were mid-step and no one present (685 gives 0);
			// - the party had no Pokémon (238 and 410 give 0, 408 finds no member);
			// - the Pokédex had seen nothing (286 gives 0);
			// - the player stood on tile (0, 0) of zone 0, faced down, had no badge, no money, no coins and no trendy
			//   word;
			// - no record of save section 14 was in use, in either group;
			// - the bag was empty with room for anything, every item going in pocket 0;
			// - the clock showed Monday 1 January 2024, 12 o'clock;
			// - the zone's place was 0, and everyone had ground;
			// - none of 702's saved counts held, and the field generator was at 0;
			// - a save existed, and each save asked for ended at once, not written;
			// - a door stood wherever 360 looked;
			// - the trades' records, the records' caps and the prize, ribbon and tutor tables were the ROM's;
			// - save section 12 was a new game's (an empty store, a count of 0).
			script::Input every{true, true, true, [](std::uint16_t) { return std::optional<std::uint16_t>{}; },
									  kindOf, 0, 0, lineOf, script::pad::a,
									  std::array<std::uint16_t, 2>{0, 0}, 0, 0, 0, soundOf, cryOf, noItem, room, nobody, firstPocket,
									  std::array<std::uint8_t, 4>{1, 1, 1, 24}, 0, 1, 0, 0, 12, 0, false, 0, 3,
									  [](std::uint16_t, std::uint16_t) { return std::optional<std::uint16_t>{66}; },
									  std::vector<std::uint16_t>{}, 0,
									  std::vector<std::array<std::uint16_t, 4>>{}, points,
									  romLooks.looks[0], script::offeredLooks(romLooks, 0, 0), wanted, std::nullopt,
									  true, 0};
			every.recordCaps = caps;
			every.prizes = prizeTable;
			every.ribbonFields = ribbonTable;
			every.strollTable = strollTable;
			every.birthday = std::array<std::uint8_t, 2>{1, 1};  // a new game's (sim::new_game::Firmware)
			every.dexSeen = std::array<std::uint8_t, script::kDexBytes>{};
			every.tutorMoves = tutorTable;
			every.partyRibbons = std::vector<std::array<std::uint32_t, 3>>{};
			every.partyEffort = std::vector<std::uint16_t>{};
			every.partyForms = std::vector<std::uint8_t>{};
			every.partyLevels = std::vector<std::uint8_t>{};
			every.partyNatures = std::vector<std::uint8_t>{};
			every.partyHeldSpecies = std::vector<std::uint16_t>{};
			every.playerName = script::GroupText{0xFFFF};  // no name
			every.groupId = 0;
			every.caught = 0;
			every.storeFree = static_cast<std::uint8_t>(script::kStoreSlots);
			every.friendCount = 0;
			every.storeListsFree = std::array<std::uint8_t, 2>{script::kStoreListSlots, script::kStoreListSlots};
			every.ratedCaught = 0;
			every.partyTrainerIds = std::vector<std::uint16_t>{};
			every.boxMembers = std::vector<std::optional<script::BoxMember>>(script::kBoxSlots);
			every.seen = 0;
			every.money = 0;
			every.usedPhotos = 0;
			every.waterSwitch = 0;
			every.eggWaiting = false;
			every.filledBoxSlots = 0;
			every.extraSaveMade = false;
			every.partyEventSlots = 0;
			every.partyBadSlots = 0;
			every.sailProps = 0xFF;  // each trip's prop near the player
			every.unownSeen = 0;
			static const script::HallCells kNoWins{};
			every.hallCells = &kNoWins;
			every.transferFull = false;
			every.playerAt = std::array<std::uint16_t, 2>{0, 0};
			every.playerGridHeight = 0;
			every.mysteryGift = script::MysteryGift{};
			every.partyHeldItems = std::vector<std::uint16_t>{};
			every.talkerKind = 0;
			every.eggReady = true;
			every.mapBlockBits = 0;
			every.frontierByte = 0;
			every.towerBest = 0;
			every.frontierMarks = 0;
			every.sealCase.emplace();
			every.ribbonCount = 0;
			every.clockSeconds = 820584411;  // 2026-01-01 12:06:51, the harness's clock
			for (int frame = 0; frame < 64 && r && !s.contexts.empty(); ++frame) {
				r = script::step(s, commands, files, every);
				if (s.menu && s.menu->shown && !s.menu->options.empty()) {
					if (!menuAnswered) {
						menuAnswered = true;
						const auto same = [&](const script::Menu &seen) {
							return seen.variable == s.menu->variable && seen.bank == s.menu->bank && seen.options == s.menu->options;
						};
						if (std::ranges::any_of(menusShown, same)) {
							s.menu->cursor = static_cast<std::uint8_t>(s.menu->options.size() - 1);
						} else {
							menusShown.push_back(*s.menu);
						}
					}
				} else {
					menuAnswered = false;
				}
				// No field here: every movement 94 gives ends at once.
				s.moving = static_cast<std::uint8_t>(s.moving - s.moves.size());
				s.moves.clear();
				// No time here: each count down (3) is at its last frame.
				for (const script::Context &c : s.contexts) {
					if (c.until == script::Until::Count) {
						PT_CHECK(script::setVariable(s, c.answer, 1));
					}
				}
				// Nor a healing machine: its animation (571) is over at once.
				if (s.healMachine) {
					s.healMachine.reset();
					for (script::Context &c : s.contexts) {
						c.wait = 0;
					}
				}
				// No time here: each sound and volume fade is over at once.
				s.playing.fill(0);
				s.musicVolume.left = 0;
				s.saveAsked = false;
				s.extraSaveAsked = false;  // the extra save data is made at once
				s.tramRide.reset();  // and each tram ride
				s.sail.reset();  // and each trip of 573
				// No screen here: each fade is over at once.
				if (s.fade) {
					s.fade->elapsed = script::fadeFrames(*s.fade);
				}
				// No shops here: each one is closed at once; no field: each warp is made at once.
				s.shop.reset();
				s.goodsShop.reset();
				s.recordsScreen.reset();
				s.frontierRecord.reset();
				s.towerRecord.reset();
				s.screen.reset();
				s.warpTo.reset();
				// No party here: each Pokémon given (150) is taken at once.
				if (s.gift) {
					PT_CHECK(script::giftTaken(s, true).has_value());
				}
				// No map here: each restart (161) is over at once.
				for (script::Context &c : s.contexts) {
					if (c.until == script::Until::Field) {
						c.wait = 0;
					}
				}
				// No starter screen here: the first starter is picked at once.
				if (s.starterScreen) {
					PT_CHECK(script::chooseStarter(s, 0).has_value());
				}
				// No party screen here: it is left with no member picked. A trade asked for is made and over at once.
				if (s.partyScreen) {
					PT_CHECK(script::choosePartyMember(s, std::nullopt).has_value());
				}
				// No naming screen here: the name is kept.
				if (s.naming && !s.naming->closed) {
					PT_CHECK(script::nameChosen(s, false).has_value());
				}
				if (s.tradeDemo) {
					PT_CHECK(script::tradeMade(s, 0, 0, {}, {}).has_value());
					s.tradeDemo.reset();
				}
				// No field here: each gym turn is shown at once.
				s.gymTurn.reset();
				// No battles here: each one asked for is won at once.
				if (s.battle) {
					s.battle.reset();
					s.battleResult = 1;
				}
			}
			if (stops) {
				std::fprintf(stops, "%zu %zu %s\n", i, e,
							 r ? (s.contexts.empty() ? "end" : "runs")
							   : (r.error().unknown ? std::format("command {}", r.error().command)
												   : r.error().message).c_str());
			}
			if (r && !s.contexts.empty()) {
				++running;
			} else if (r) {
				++ended;
			} else if (!r && r.error().unknown) {
				++blocking[r.error().command];
			} else if (!r) {
				// Keep the kind of error, not where it happened.
				const auto &msg = r.error().message;
				const auto colon = msg.rfind(": ");
				++otherErrors[colon == std::string::npos ? msg : msg.substr(colon + 2)];
			}
		}
	}
	if (stops) {
		std::fclose(stops);
	}
	std::vector<std::pair<std::size_t, std::uint16_t>> order;
	for (const auto &[command, n] : blocking)
		order.emplace_back(n, command);
	std::ranges::sort(order, [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });

	std::size_t blocked = 0;
	for (const auto &[n, command] : order)
		blocked += n;
	std::size_t others = 0;
	for (const auto &[what, n] : otherErrors)
		others += n;
	PT_CHECK(scripts > 0 && ended + blocked + others + running == scripts);
	std::printf("script_test: player's ROM: %zu scripts, %zu end, %zu stop on an unknown command (%zu commands), "
				"%zu stop on another error, %zu still run after 64 frames\n",
				scripts, ended, blocked, order.size(), others, running);
	std::printf("script_test: commands that stop the most scripts:");
	for (std::size_t k = 0; k < order.size() && k < 25; ++k)
		std::printf(" %u (%zu)", order[k].second, order[k].first);
	std::printf("\n");
	for (const auto &[what, n] : otherErrors)
		std::printf("script_test: %zu stop with: %s\n", n, what.c_str());

	// Home's white-out script (0x7E4; game-scripts.md, Home's white-out script), each message out at once, A pressed
	// every frame and each movement over at once: the game's commands in the game's order, and 79 lets the script go
	// on within 2 frames of the game's 150 after 78: the sound clock's phase moves it by one, and the game sees the
	// jingle end on even frames only (O54).
	script::Commands traced = commands;
	std::vector<std::pair<int, std::uint16_t>> ran;
	int frame = 0;
	for (const std::uint16_t id : commands.known()) {
		traced.set(id, [&, meaning = *commands.find(id)](script::Machine &m) {
			ran.emplace_back(frame, m.command());
			return meaning(m);
		});
	}
	script::ScriptState home;
	home.number = 0x7E4;
	const script::Input atHome{true, true, true, {}, kindOf, 0, 0, lineOf, script::pad::a, std::nullopt, 0, 1, 414,
							   soundOf, cryOf};
	PT_CHECK(script::start(home, files, formats::resolveScript(0x7E4, 0, 0)));
	script::Result<void> r = {};
	for (; frame < 600 && r && !home.contexts.empty(); ++frame) {
		r = script::step(home, traced, files, atHome);
		home.moving = static_cast<std::uint8_t>(home.moving - home.moves.size());
		home.moves.clear();
	}
	std::vector<std::uint16_t> homeOrder;
	std::map<std::uint16_t, int> first;
	for (const auto &[f, c] : ran) {
		homeOrder.push_back(c);
		first.emplace(c, f);
	}
	const std::vector<std::uint16_t> game{96, 94, 94, 95, 188, 189, 205, 44, 188, 189, 52, 78, 79, 334, 188, 189,
										  32, 29, 32, 29, 44, 27, 49, 52, 97, 2};
	PT_CHECK(r && home.contexts.empty() && home.heal && homeOrder == game);
	PT_CHECK(first.contains(334) && first.contains(78) && std::abs(first[334] - first[78] - 150) <= 2);
	std::printf("script_test: home's white-out script: %zu commands%s, 334 %d frames after 78\n", homeOrder.size(),
				homeOrder == game ? " as the game runs them" : ", not the game's", first[334] - first[78]);
}
