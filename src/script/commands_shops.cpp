// Shops, and the screens that hold the script: what the engine does for each command (docs/design/script-runner.md).

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"
#include "script/score.h"

namespace pt::script {

namespace {

// 328 (script-commands/300-399.md, Command 328): waits until the shop is closed.
Result<Flow> onOpenShop(Machine &m) {
	auto list = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!list) {
		return std::unexpected(list.error());
	}
	if (*list >= kShopLists) {
		return fail(std::format("328: shop list {} is past the game's {}", *list, kShopLists));
	}
	m.state().shop = Shop{false, *list};
	m.context().until = Until::Shop;
	return Flow::Yield;
}

// 329 and 330 (script-commands/300-399.md, Commands 329 and 330): a shop of goods of the kind, its list a value; waits
// until the shop is closed.
Result<Flow> openGoodsShop(Machine &m, std::uint8_t kind) {
	auto list = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!list) {
		return std::unexpected(list.error());
	}
	const std::uint8_t lists = kGoodsLists[kind - kGoodsKind];
	if (*list >= lists) {
		return fail(std::format("shop of kind {}: list {} is past its {}", kind, *list, lists));
	}
	m.state().goodsShop = GoodsShop{kind, static_cast<std::uint8_t>(*list)};
	m.context().until = Until::GoodsShop;
	return Flow::Yield;
}

// 728 (script-commands/700-799.md, Command 728): a byte, the list as written; a shop of kind 3, paid in BP, waits until
// closed. The game does not check the list; one past the 2 lists is refused here.
Result<Flow> onOpenBattlePointsShop(Machine &m) {
	auto list = m.u8();
	if (!list) {
		return std::unexpected(list.error());
	}
	const std::uint8_t lists = kGoodsLists[kBattlePointsKind - kGoodsKind];
	if (*list >= lists) {
		return fail(std::format("728 with list {}: past its {}", *list, lists));
	}
	m.state().goodsShop = GoodsShop{kBattlePointsKind, *list};
	m.context().until = Until::GoodsShop;
	return Flow::Yield;
}

// The screen commands with no operands (game-scripts.md, Screens): each opens its screen and waits until it is left.
Commands::Meaning openScreen(Screen screen) {
	return [screen](Machine &m) -> Result<Flow> {
		m.state().screenFrames = 0;
		m.state().screen = screen;
		m.context().until = Until::Screen;
		return Flow::Yield;
	};
}

// 171 (script-commands/100-199.md, Command 171): a byte, the box app's mode. Opens the boxes and waits until they
// are left; nothing is written to a variable.
Result<Flow> onBoxes(Machine &m) {
	auto mode = m.u8();
	if (!mode) {
		return std::unexpected(mode.error());
	}
	m.state().screenWords[0] = *mode;
	m.state().screenFrames = 0;
	m.state().screen = Screen::Boxes;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 782 (script-commands/700-799.md, Command 782): a variable. Opens the phrase screen and waits until it is left; the
// variable gets 0 now, as quitting leaves it, and whoever runs the screen writes 1 there on CONFIRM.
Result<Flow> onPhraseScreen(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (auto set = setVariable(m.state(), *out, 0); !set) {
		return std::unexpected(set.error());
	}
	m.state().screenFrames = 0;
	m.state().screen = Screen::Phrase;
	m.state().screenVariable = *out;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 428 (script-commands/400-499.md, Command 428): no operands. Opens the hatch of the party's first egg whose counter is
// 0 and waits until it is over; the game halts where there is none, and so 428 fails.
Result<Flow> onHatch(Machine &m) {
	const auto &ready = m.input().eggReady;
	if (!ready) {
		return fail("428 asks whether an egg is ready to hatch, and no party is given here");
	}
	if (!*ready) {
		return fail("428 with no egg ready to hatch: the game halts");
	}
	m.state().screenFrames = 0;
	m.state().screen = Screen::Hatch;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 437 (script-commands/400-499.md, Command 437): a value picking the records screen, 0-5; waits until the screen is
// closed.
Result<Flow> onShowRecords(Machine &m) {
	auto screen = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!screen) {
		return std::unexpected(screen.error());
	}
	if (*screen >= kRecordScreens) {
		return fail(std::format("437 with {}: only 0-{} are known", *screen, kRecordScreens - 1));
	}
	m.state().recordsScreen = static_cast<std::uint8_t>(*screen);
	m.context().until = Until::Records;
	return Flow::Yield;
}

// 712 (script-commands/700-799.md, Command 712): three values, the first two cut to a byte as the game does; waits
// until the screen is closed.
Result<Flow> onShowFrontierRecord(Machine &m) {
	constexpr std::uint16_t kByte = 0xFF;
	auto v = values<3>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	m.state().frontierRecord = FrontierRecord{static_cast<std::uint8_t>((*v)[0] & kByte),
											  static_cast<std::uint8_t>((*v)[1] & kByte), (*v)[2]};
	m.context().until = Until::FrontierRecord;
	return Flow::Yield;
}

// 473 (script-commands/400-499.md, Command 473): two values; waits until the screen is closed.
Result<Flow> onShowTowerRecord(Machine &m) {
	auto v = values<2>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	m.state().towerRecord = TowerRecord{(*v)[0], (*v)[1]};
	m.context().until = Until::TowerRecord;
	return Flow::Yield;
}

// 327: its operand is read and not used.
Result<Flow> onOpenBadgeShop(Machine &m) {
	if (auto unused = m.u16(); !unused) {
		return std::unexpected(unused.error());
	}
	m.state().shop = Shop{true, 0};
	m.context().until = Until::Shop;
	return Flow::Yield;
}

// 615 (script-commands/600-699.md, Command 615): a machine (a value). Score event 5's points join the trainer score;
// the game then opens the slot machine and waits, and play, with no slot screen yet (O217), leaves it at once, as
// backing out does: the coins stay.
Result<Flow> onSlotMachine(Machine &m) {
	constexpr std::uint16_t kPlayedEvent = 5;
	auto machine = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	return machine ? addScoreEvent(m, 615, kPlayedEvent) : std::unexpected(machine.error());
}

// 471 (script-commands/400-499.md, Command 471): a byte, 0 to cook alone. The game opens the Poffin cooking screen on
// the berry pocket; play has none yet (O218), so the player closes the pocket at once and nothing changes.
Result<Flow> onPoffinCooking(Machine &m) {
	auto table = m.u8();
	return table ? Result<Flow>(Flow::Continue) : std::unexpected(table.error());
}

// 599 (script-commands/500-599.md, Command 599): no operands. The game opens the Flower Shop's exchange of berries for
// accessories over the field; play has none yet (O223), so the player backs out at once and nothing changes.
Result<Flow> onFlowerShop(Machine &) {
	return Flow::Continue;
}

// 518 (script-commands/500-599.md, Command 518): no operands. The game shows the view through Pastoria's binoculars
// over the Great Marsh and waits; play has none yet (O224) and goes on at once.
Result<Flow> onBinoculars(Machine &) {
	return Flow::Continue;
}

// 622 (script-commands/600-699.md, Command 622): a variable, which gets the kind of cartridge in the DS's second slot;
// play has none, so 0, and the script goes on a frame later, as the game's does with none.
Result<Flow> onCartridgeKind(Machine &m) {
	constexpr std::uint16_t kNoCartridge = 0;
	auto out = m.u16();
	auto set = out ? setVariable(m.state(), *out, kNoCartridge) : std::unexpected(out.error());
	return set ? Result<Flow>(Flow::Yield) : std::unexpected(set.error());
}

// 166 (script-commands/100-199.md, Command 166): a party slot (a value), a variable and a value. The game opens the
// dress-up photo screen and waits; play has none yet (O219), so the variable gets 0, as backing out leaves it.
Result<Flow> onDressUp(Machine &m) {
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto out = slot ? m.u16() : std::unexpected(slot.error());
	auto extra = out ? m.u16() : std::unexpected(out.error());
	if (!extra) {
		return std::unexpected(extra.error());
	}
	auto set = setVariable(m.state(), *out, 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 167 (script-commands/100-199.md, Command 167): a choice (a number), then a variable, which gets 1 when the save has
// nothing to show for it, as every save play makes (O219); the script goes on in the next frame.
Result<Flow> onTvRecord(Machine &m) {
	constexpr std::uint16_t kNothingToShow = 1;
	auto choice = m.u16();
	auto out = choice ? m.u16() : std::unexpected(choice.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	auto set = setVariable(m.state(), *out, kNothingToShow);
	return set ? Result<Flow>(Flow::Yield) : std::unexpected(set.error());
}

// 490 and 491 (script-commands/400-499.md, Commands 490 and 491): the Pokédex diplomas. The game opens the screen and
// waits; play has none yet (O220), and leaves it at once, as B does: nothing is written.
Result<Flow> onDexDiploma(Machine &) { return Flow::Continue; }

// 768 (script-commands/700-799.md, Command 768): the game records the lead's species, form and egg flag in a save
// record that nothing in play reads; play keeps none (O221).
Result<Flow> onRecordLead(Machine &) { return Flow::Continue; }

// 760 (script-commands/700-799.md, The Villa): no operands. The game stops the music and plays the Villa's
// performance, which here takes the field's music's place as 80's does.
Result<Flow> onVillaPerformance(Machine &m) {
	constexpr std::uint16_t kPerformance = 0x4C2;
	m.state().music = kPerformance;
	m.context().until = Until::Frames;
	return Flow::Yield;
}

// 761 (script-commands/700-799.md, The Villa): a sequence (a value), which plays again as the field's music in place of
// 760's performance.
Result<Flow> onVillaMusicBack(Machine &m) {
	auto sequence = values<1>(m);
	if (!sequence) {
		return std::unexpected(sequence.error());
	}
	m.state().music = (*sequence)[0];
	m.context().until = Until::Frames;
	return Flow::Yield;
}

// 762 (script-commands/700-799.md, The Villa): a variable, which gets the field's music (Input::fieldMusic).
Result<Flow> onMusicNow(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().fieldMusic) {
		return fail("762 asks for the field's music, and no field is given here");
	}
	auto set = setVariable(m.state(), *out, *m.input().fieldMusic);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 764 (script-commands/700-799.md, The Villa): a variable, which gets 1 when A or B is held, else 0.
Result<Flow> onAOrBHeld(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const bool held = (m.input().held & (pad::a | pad::b)) != 0;
	auto set = setVariable(m.state(), *out, held ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 781 (script-commands/700-799.md, The Villa): a value, whose low byte the game keeps in a TV record of save section
// 27; play keeps none (O227) and goes on.
Result<Flow> onVillaRecord(Machine &m) {
	auto picked = values<1>(m);
	return picked ? Result<Flow>(Flow::Continue) : std::unexpected(picked.error());
}

// 650 (script-commands/600-699.md, Command 650): a variable, which gets 1 when the Poffin case has an empty slot,
// with the Poffins made since counted, else 0.
Result<Flow> onPoffinCaseRoom(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().poffinsHeld) {
		return fail("650 asks for the Poffin case, and it is not given here");
	}
	const bool room = *m.input().poffinsHeld + m.state().poffinsMade.size() < kPoffinSlots;
	auto set = setVariable(m.state(), *out, room ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 248 (script-commands/200-299.md, The Contest Hall): a sync number (a value) the game sends to a link contest's
// players; off-link it does nothing, and the script goes on.
Result<Flow> onContestSync(Machine &m) {
	auto number = values<1>(m);
	return number ? Result<Flow>(Flow::Continue) : std::unexpected(number.error());
}

// 275, 276, 688 and 689 (script-commands/200-299.md, The Contest Hall): no operands. The game stops or starts the
// field's raster effect, or shows or removes the wireless icon; nothing the script reads, and the engine draws none.
Result<Flow> onContestDrawing(Machine &) { return Flow::Continue; }

}  // namespace

// 436 (script-commands/400-499.md, Command 436): a variable, which gets how many mails the PC's mailbox holds.
Result<Flow> onMailCount(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().mails) {
		return fail("436 counts the mailbox's mails, and no save gives them here");
	}
	if (auto set = setVariable(m.state(), *out, *m.input().mails); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 683 (script-commands/600-699.md, Command 683): a variable, which gets how many seal kinds the seal case holds one
// or more of.
Result<Flow> onSealKinds(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &sealCase = m.input().sealCase;
	if (!sealCase) {
		return fail("683 counts the seal case, and no save gives it here");
	}
	const auto kinds = std::ranges::count_if(sealCase->stored, [](std::uint8_t n) { return n != 0; });
	if (auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(kinds)); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 822 (script-commands/800-899.md, Command 822): a variable, which gets 1 when the Hall of Fame holds no record, else
// 0. A Hall of Fame the save does not give, or whose ring the game stops at, counts as none.
Result<Flow> onNoFameRecord(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &entries = m.input().fameEntries;
	const bool none = !entries || *entries == 0;
	if (auto set = setVariable(m.state(), *out, none ? 1 : 0); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 779 (script-commands/700-799.md, Command 779): after box storage, the game may add a television record of the
// party's first member (O251); the engine keeps no television, so nothing is written and the script goes on.
Result<Flow> onAfterBoxes(Machine &) {
	return Flow::Continue;
}

void addShopCommands(Commands &c) {
	c.set(Command::OpenShop, onOpenShop);
	c.set(Command::OpenBadgeShop, onOpenBadgeShop);
	c.set(Command::OpenGoodsShop, [](Machine &m) { return openGoodsShop(m, kGoodsKind); });
	c.set(Command::OpenShop330, [](Machine &m) { return openGoodsShop(m, kShop330Kind); });
	c.set(Command::OpenBattlePointsShop, onOpenBattlePointsShop);
	c.set(Command::ShowRecords, onShowRecords);
	c.set(Command::BallCapsules, openScreen(Screen::BallCapsules));
	c.set(Command::TownMapView, openScreen(Screen::TownMapView));
	c.set(Command::Boxes, onBoxes);
	c.set(Command::HallOfFame, openScreen(Screen::HallOfFame));
	c.set(Command::Mailbox, openScreen(Screen::Mailbox));
	c.set(Command::MailCount, onMailCount);
	c.set(Command::SealKinds, onSealKinds);
	c.set(Command::AfterBoxes, onAfterBoxes);
	c.set(Command::NoFameRecord, onNoFameRecord);
	c.set(Command::Overlay121, openScreen(Screen::Overlay121));
	c.set(Command::PhraseScreen, onPhraseScreen);
	c.set(Command::ContestRecord, openScreen(Screen::ContestRecord));
	c.set(Command::Unnamed634, openScreen(Screen::Unnamed634));
	c.set(Command::Geonet, openScreen(Screen::Geonet));
	c.set(Command::PhraseInterview, openScreen(Screen::PhraseInterview));
	c.set(Command::Hatch, onHatch);
	c.set(Command::Autograph, openScreen(Screen::Autograph));
	c.set(Command::Legend, openScreen(Screen::Legend));
	c.set(Command::ShowFrontierRecord, onShowFrontierRecord);
	c.set(Command::ShowTowerRecord, onShowTowerRecord);
	c.set(Command::SlotMachine, onSlotMachine);
	c.set(Command::PoffinCooking, onPoffinCooking);
	c.set(Command::FlowerShop, onFlowerShop);
	c.set(Command::VillaPerformance, onVillaPerformance);
	c.set(Command::VillaMusicBack, onVillaMusicBack);
	c.set(Command::MusicNow, onMusicNow);
	c.set(Command::AOrBHeld, onAOrBHeld);
	c.set(Command::VillaRecord, onVillaRecord);
	c.set(Command::Binoculars, onBinoculars);
	c.set(Command::CartridgeKind, onCartridgeKind);
	c.set(Command::DressUp, onDressUp);
	c.set(Command::TvRecord, onTvRecord);
	c.set(Command::ContestPhotos, onTvRecord);  // 167 with the save part's other test
	c.set(Command::PoffinCaseRoom, onPoffinCaseRoom);
	c.set(Command::ContestSync, onContestSync);
	c.set(Command::RasterOff, onContestDrawing);
	c.set(Command::RasterOn, onContestDrawing);
	c.set(Command::WirelessIconOn, onContestDrawing);
	c.set(Command::WirelessIconOff, onContestDrawing);
	c.set(Command::DexDiploma, onDexDiploma);
	c.set(Command::DexDiplomaToo, onDexDiploma);
	c.set(Command::RecordLead, onRecordLead);
}

}  // namespace pt::script
