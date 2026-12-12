// A field menu's picture from the player's ROM (docs/design/field-menus.md), for comparing with the game's:
// magenta where it is clear.
//
// usage: pt_menu [--rom ROM] --picture OUT.ppm (--yes-no CURSOR | --board STYLE,PICTURE [--message BANK,ENTRY] |
//                --field CURSOR [--name NAME] | --party COUNT [--cursor N] [--icon-frame F] |
//                --bag P,S,R (--items COUNT | --item ITEM [--menu CURSOR | --trash N,STAGE]) | --shop STAGE,S,R --stock A,B,... [--money M] [--count N] |
//                --save-info ZONE,BADGES,HOURS,MINUTES[,SEEN] [--name NAME] | --records V,CURSOR[,PAGE] | --tower B | --frontier A,B |
//                --floor-box ENTRY |
//                --script-menu X,Y,CURSOR,COLUMNS,LIST,RIGHT,BOTTOM[,TOP] --entries A,B,... [--moves 1] |
//                --tutor-costs X,Y,A,B,C,D |
//                --hatch SPECIES,FRAME | --fame FRAME[,PRESS] | --clear-save FRAME | --credits FRAME[,GIRL])
//                [--font N]
//   --rom      the player's ROM; PT_ROM by default
//   --fame     176's Hall of Fame scene (field-menus.md, The Hall of Fame) as it is FRAME frames after 176, for
//              tools/harness/menu_fame.py's party (Turtwig at level 5 and Chimchar at 7, met in Twinleaf Town, of
//              AAAAAAA, id 29045, two minutes played), A pressed on frame PRESS: 256 x 192 at (0, 0)
//   --clear-save  176's save screen (field-menus.md, The game clear's save) FRAME frames after the scene ends, for
//              AAAAAAA at the mid text speed in frame style 0, the save written: 256 x 192 at (0, 0)
//   --credits  176's credits (field-menus.md, The credits) FRAME frames after they open, a girl's pictures if GIRL is
//              1: the lower screen, 256 x 192 at (0, 0)
//   --hatch    428's scene for SPECIES (field-menus.md, The hatch scene) as it is FRAME frames after 428, at the
//              mid text speed, with B held 2 frames in every 30 from frame 501, as tools/harness/menu_hatch.py's
//              pictures show its presses: 256 x 192 at (0, 0)
//   --yes-no   the YES/NO menu of command 62, its cursor on YES (0) or NO (1): 64 x 48, drawn at (192, 96)
//   --script-menu  a script's menu (field-menus.md, Script menus) at tile (X, Y) with bank 361's entries A, B, ... as
//              its options, the cursor on option CURSOR, in COLUMNS columns (72), a list (68-71) if LIST is 1, placed
//              by its right or bottom edge if RIGHT or BOTTOM is 1 (826, 827), a list's rows from TOP: 256 x 192 at
//              (0, 0); with --moves 1, all options but the last are moves, named from bank 647, in 742's list 11 tiles
//              wide
//   --tutor-costs  748's window of a move's costs A to D at tile (X, Y) (field-menus.md, Script menus): 256 x 192 at
//              (0, 0)
//   --floor-box  285's floor box with bank 361's entry ENTRY as its floor (field-menus.md, Floor box): 104 x 48, drawn
//              a tile up and left of the box's tile
//   --board    a signboard of commands 54-57: 256 x 48, drawn at (0, 144); with --message, the first page of that
//              message of pl_msg.narc on it, else no text
//   --field    the field menu on X with Pokémon, Bag, the player, Save, Options and Exit, the cursor on that row:
//              104 x 160, drawn at (152, 0); NAME, in capitals A-Z, is the player's
//   --party    the party screen with COUNT members at full HP, its cursor on member N (COUNT for CANCEL; 0 by
//              default) and the icons in frame F (0 or 1): 256 x 192 at (0, 0); with --held, the first member holds
//              item H; with --give, the screen in GIVE's mode for ITEM at STAGE (0 the prompt, 1 the answer printed,
//              2 and 3 the question's pages printed, 3 with YES/NO, 4 the swap's answer printed), the first member
//              holding OLD before (field-menus.md, Giving an item); with --medicine, the screen in USE's mode on
//              medicine with the first member's HP shown as HP, and bank 453's ENTRY printed whole for POINTS restored
//              (ENTRY 0: the prompt) (field-menus.md, Medicine)
//   --bag      the bag's screen on pocket P, its list scrolled by S with the cursor on row R (pocket-screen.md), with
//              COUNT items in pocket P: items 17 on, counts 1, 10, 19, ... as tools/harness/pockets_list.py gives them:
//              256 x 192 at (0, 0); with --item, the pocket holds 5 of ITEM alone, and with --menu its item menu is open
//              (pocket-screen.md, The item menu), the cursor on that entry, or with --trash TRASH at N of a stack of 15:
//              STAGE 0 the counter (as tools/harness/pockets_trash.py takes it, kCounterShot frames after it shows),
//              1 the question printed with YES/NO, 2 the answer printed, the N items gone (pocket-screen.md, Trash)
//   --shop     the mart's screen (shop-screen.md) at STAGE (0 the menu, 1 the list, 2 the quantity, 3 YES/NO), its
//              list of the items A, B, ... scrolled by S with the cursor on row R, the money M (3000 by default) and
//              the quantity N (1): 256 x 192 at (0, 0); with --goods KIND,LIST a shop of goods' list instead of
//              --stock (shop-screen.md, Shops of goods: 1 goods, 2 seals, 3 Battle Points; M the points for 3)
//   --save-info the save prompt's window (field-menus.md, Save) for a player NAME standing in ZONE, with that many
//              badges, that play time and, given SEEN, the Pokédex row: 120 x 96 (or 112) at (0, 0)
//   --records  437's records screen (records-screen.md) for operand V, its cursor on CURSOR, and with PAGE that
//              record's page, the player named NAME (or AAAAAAA) with every value 0: 256 x 192 at (0, 0)
//   --tower    473's Battle Tower record for A 0 and B (records-screen.md), every streak 0: 256 x 192 at (0, 0)
//   --frontier 712's Battle Frontier record for A and B, C 1 (records-screen.md), every number 0; with --values 1, the
//              records as tools/harness/records_frontier_values.py sets them: 256 x 192 at (0, 0)
//   --font     the member of graphic/pl_font.narc to write with; 0 by default
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sim/options.h"

#include "apps/field_menu.h"
#include "apps/credits_screen.h"
#include "apps/fame_screen.h"
#include "apps/fame_screen_save.h"
#include "apps/hatch_screen.h"
#include "apps/party_give.h"
#include "apps/party_medicine.h"
#include "apps/party_screen.h"
#include "apps/records_screen.h"
#include "apps/records_screen_frontier.h"
#include "apps/records_screen_tower.h"
#include "apps/shop_screen.h"
#include "apps/pocket_screen.h"
#include "apps/menu_draw.h"
#include "apps/pocket_screen_menu.h"
#include "script/state_requests.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_menu: %s\n", message.c_str());
	return 1;
}

// The species' names (text.md).
constexpr std::uint16_t kSpeciesNames = 412;

// As a PPM, magenta where clear.
int writePicture(const render::Picture &drawn, const std::string &path) {
	std::ofstream out(path, std::ios::binary);
	out << "P6\n" << drawn.extent.width << " " << drawn.extent.height << "\n255\n";
	for (std::size_t k = 0; k < drawn.rgba.size(); k += 4) {
		const char magenta[3] = {'\xff', 0, '\xff'};
		out.write(drawn.rgba[k + 3] == 0 ? magenta : reinterpret_cast<const char *>(&drawn.rgba[k]), 3);
	}
	return out ? 0 : fail("cannot write " + path);
}

// GIVE's picture (--give): the stage's message printed whole, its first letter shown, for the first member.
int givePicture(const fs::Tree &tree, const apps::PartyArt &art, std::vector<std::optional<apps::PartyMemberShown>> members,
				std::uint8_t cursor, std::span<const apps::PartyIcon *const> icons, std::array<std::uint8_t, 6> frames,
				std::array<std::uint16_t, 3> at, const std::string &path) {
	auto pocketArt = apps::readPocketArt(tree);
	auto items = pocketArt ? apps::readItemMenuArt(tree, pocketArt->colors, pocketArt->font.glyphs.size())
						   : std::unexpected(pocketArt.error());
	auto give = items ? apps::readGiveArt(tree, art.font.glyphs.size()) : std::unexpected(items.error());
	if (!give || !members[0]) {
		return fail(give ? "no member" : give.error().message);
	}
	using Stage = apps::GiveStage;
	constexpr std::array<Stage, 5> kStages{Stage::Choosing, Stage::Given, Stage::Holding, Stage::Switching,
										   Stage::Switched};
	const auto [item, stageAt, old] = at;
	apps::Give g;
	g.item = item;
	g.stage = kStages[std::min<std::size_t>(stageAt, kStages.size() - 1)];
	g.held = old;
	g.name = members[0]->name;
	const bool given = g.stage == Stage::Given || g.stage == Stage::Switched;
	members[0]->held = (given ? item : old) != 0 ? apps::HeldMark::Item : apps::HeldMark::None;
	if (g.stage != Stage::Choosing) {
		const formats::Message &m = g.stage == Stage::Given ? give->given : g.stage == Stage::Switched ? give->switched
																									: give->holding;
		g.print.box.page = g.stage == Stage::Switching ? 1 : 0;
		g.print.box.breaks = apps::lineBreaksOf(m, g.print.box.page, apps::giveBuffers(*give, *items, g));
		g.print.box.letters = static_cast<std::uint16_t>(g.print.box.breaks.size());
		g.print.frames = apps::kTrashShownFrom;
	}
	render::Picture out = apps::partyPicture(art, members, cursor, icons, frames, &give->prompt,
											 g.stage != Stage::Choosing);
	apps::drawGive(out, *give, *items, art.font, art.box, g);
	return writePicture(out, path);
}

// USE's picture on medicine (--medicine): the answer printed whole, its first letter shown, for the first member.
int medicinePicture(const fs::Tree &tree, const apps::PartyArt &art,
					std::vector<std::optional<apps::PartyMemberShown>> members, std::uint8_t cursor,
					std::span<const apps::PartyIcon *const> icons, std::array<std::uint8_t, 6> frames,
					std::array<std::uint16_t, 3> at, const std::string &path) {
	auto medicine = apps::readMedicineArt(tree, art.font.glyphs.size());
	if (!medicine || !members[0]) {
		return fail(medicine ? "no member" : medicine.error().message);
	}
	const auto [entry, hp, points] = at;
	members[0]->hp = hp;
	apps::Medicine m;
	m.name = members[0]->name;
	m.from = static_cast<std::uint16_t>(hp - std::min(hp, points));
	m.to = hp;
	if (entry != 0 && entry < medicine->entries.size()) {
		m.stage = apps::MedicineStage::Answer;
		m.entry = entry;
		m.print.box.breaks = apps::lineBreaksOf(medicine->entries[entry], 0, apps::medicineBuffers(m));
		m.print.box.letters = static_cast<std::uint16_t>(m.print.box.breaks.size());
		m.print.frames = apps::kTrashShownFrom;
	}
	render::Picture out = apps::partyPicture(art, members, cursor, icons, frames, &medicine->prompt,
											 m.stage != apps::MedicineStage::Choosing);
	apps::drawMedicine(out, *medicine, art.font, art.box, m);
	return writePicture(out, path);
}

}  // namespace

int main(int argc, char **argv) {
	std::string romPath = std::getenv("PT_ROM") != nullptr ? std::getenv("PT_ROM") : "";
	std::string picture;
	std::optional<std::uint8_t> yesNo, field, party;
	std::optional<std::uint16_t> floorEntry;
	std::uint8_t partyCursor = 0, iconFrame = 0;
	std::uint16_t held = 0;
	std::optional<std::array<std::uint16_t, 3>> giveAt;      // ITEM, STAGE, OLD
	std::optional<std::array<std::uint16_t, 3>> medicineAt;  // ENTRY, HP, POINTS
	std::string name;
	std::uint16_t fontMember = 0;
	std::optional<std::array<std::uint16_t, 2>> board, message;
	std::optional<std::array<std::uint8_t, 3>> bag;
	std::optional<std::uint16_t> bagItem;
	std::optional<std::uint8_t> menuCursor;
	std::optional<std::array<std::uint8_t, 2>> trashAt;
	std::uint16_t items = 0;
	std::optional<std::array<std::uint16_t, 2>> shopAt;
	std::vector<int> saveInfo;
	std::uint8_t shopStage = 0;
	std::optional<std::array<std::uint16_t, 2>> goodsShop;
	std::vector<int> recordsAt;
	std::optional<std::uint16_t> towerRooms;
	std::optional<std::array<std::uint16_t, 2>> frontierAt;
	std::optional<std::array<std::uint32_t, 2>> hatchAt;
	std::optional<std::array<std::uint32_t, 2>> fameAt, creditsAt;
	std::optional<std::uint32_t> clearSaveAt;
	bool frontierValues = false;
	std::vector<std::uint16_t> stock, scriptMenu, menuEntries, tutorCosts;
	bool moveEntries = false;
	std::uint32_t money = 3000;
	std::uint16_t count = 1;
	const auto pair = [](const std::string &value) {
		const std::size_t comma = value.find(',');
		return std::array<std::uint16_t, 2>{static_cast<std::uint16_t>(std::atoi(value.substr(0, comma).c_str())),
											comma == std::string::npos ? std::uint16_t{0}
																	   : static_cast<std::uint16_t>(std::atoi(value.substr(comma + 1).c_str()))};
	};
	for (int i = 1; i + 1 < argc; i += 2) {
		const std::string_view arg = argv[i];
		const std::string value = argv[i + 1];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--board") {
			board = pair(value);
		} else if (arg == "--message") {
			message = pair(value);
		} else if (arg == "--field") {
			field = static_cast<std::uint8_t>(std::atoi(value.c_str()));
		} else if (arg == "--party") {
			party = static_cast<std::uint8_t>(std::min(6, std::max(0, std::atoi(value.c_str()))));
		} else if (arg == "--held") {
			held = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--give" || arg == "--medicine") {
			std::array<std::uint16_t, 3> v{};
			std::size_t from = 0;
			for (std::uint16_t &x : v) {
				const std::size_t comma = value.find(',', from);
				x = static_cast<std::uint16_t>(std::atoi(value.substr(from, comma - from).c_str()));
				from = comma == std::string::npos ? value.size() : comma + 1;
			}
			(arg == "--give" ? giveAt : medicineAt) = v;
		} else if (arg == "--cursor") {
			partyCursor = static_cast<std::uint8_t>(std::min(6, std::max(0, std::atoi(value.c_str()))));
		} else if (arg == "--icon-frame") {
			iconFrame = static_cast<std::uint8_t>(std::atoi(value.c_str()) != 0);
		} else if (arg == "--name") {
			name = value;
		} else if (arg == "--font") {
			fontMember = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--bag") {
			std::array<std::uint8_t, 3> v{};
			std::size_t from = 0;
			for (std::uint8_t &x : v) {
				const std::size_t comma = value.find(',', from);
				x = static_cast<std::uint8_t>(std::atoi(value.substr(from, comma - from).c_str()));
				from = comma == std::string::npos ? value.size() : comma + 1;
			}
			bag = v;
		} else if (arg == "--item") {
			bagItem = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--trash") {
			const std::size_t comma = value.find(',');
			trashAt = std::array<std::uint8_t, 2>{static_cast<std::uint8_t>(std::atoi(value.substr(0, comma).c_str())),
												  static_cast<std::uint8_t>(comma == std::string::npos ? 0 : std::atoi(value.substr(comma + 1).c_str()))};
		} else if (arg == "--menu") {
			menuCursor = static_cast<std::uint8_t>(std::atoi(value.c_str()));
		} else if (arg == "--items") {
			items = static_cast<std::uint16_t>(std::min(165, std::max(0, std::atoi(value.c_str()))));
		} else if (arg == "--shop") {
			shopStage = static_cast<std::uint8_t>(std::atoi(value.c_str()));
			shopAt = pair(value.substr(value.find(',') == std::string::npos ? value.size() : value.find(',') + 1));
		} else if (arg == "--frontier") {
			frontierAt = pair(value);
		} else if (arg == "--values") {
			frontierValues = value == "1";
		} else if (arg == "--tower") {
			towerRooms = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--records") {
			for (std::size_t from = 0; from < value.size();) {
				const std::size_t comma = value.find(',', from);
				recordsAt.push_back(std::atoi(value.substr(from, comma - from).c_str()));
				from = comma == std::string::npos ? value.size() : comma + 1;
			}
		} else if (arg == "--goods") {
			goodsShop = pair(value);
		} else if (arg == "--hatch") {
			const std::size_t comma = value.find(',');
			if (comma == std::string::npos) {
				return fail("--hatch takes SPECIES,FRAME");
			}
			const auto number = [&](std::size_t from, std::size_t length) {
				return static_cast<std::uint32_t>(std::atoi(value.substr(from, length).c_str()));
			};
			hatchAt = std::array<std::uint32_t, 2>{number(0, comma), number(comma + 1, std::string::npos)};
		} else if (arg == "--fame" || arg == "--credits") {
			const std::size_t comma = value.find(',');
			const auto press = comma == std::string::npos ? 0 : std::atoi(value.c_str() + comma + 1);
			(arg == "--fame" ? fameAt : creditsAt) = std::array<std::uint32_t, 2>{
				static_cast<std::uint32_t>(std::atoi(value.c_str())), static_cast<std::uint32_t>(press)};
		} else if (arg == "--clear-save") {
			clearSaveAt = static_cast<std::uint32_t>(std::atoi(value.c_str()));
		} else if (arg == "--save-info") {
			for (std::size_t from = 0; from < value.size();) {
				const std::size_t comma = value.find(',', from);
				saveInfo.push_back(std::atoi(value.substr(from, comma - from).c_str()));
				from = comma == std::string::npos ? value.size() : comma + 1;
			}
		} else if (arg == "--moves") {
			moveEntries = std::atoi(value.c_str()) != 0;
		} else if (arg == "--script-menu" || arg == "--entries" || arg == "--tutor-costs") {
			auto &into = arg == "--entries" ? menuEntries : arg == "--tutor-costs" ? tutorCosts : scriptMenu;
			for (std::size_t from = 0; from < value.size();) {
				const std::size_t comma = value.find(',', from);
				into.push_back(static_cast<std::uint16_t>(std::atoi(value.substr(from, comma - from).c_str())));
				from = comma == std::string::npos ? value.size() : comma + 1;
			}
		} else if (arg == "--stock") {
			for (std::size_t from = 0; from < value.size();) {
				const std::size_t comma = value.find(',', from);
				stock.push_back(static_cast<std::uint16_t>(std::atoi(value.substr(from, comma - from).c_str())));
				from = comma == std::string::npos ? value.size() : comma + 1;
			}
		} else if (arg == "--money") {
			money = static_cast<std::uint32_t>(std::max(0, std::atoi(value.c_str())));
		} else if (arg == "--count") {
			count = static_cast<std::uint16_t>(std::max(1, std::atoi(value.c_str())));
		} else if (arg == "--floor-box") {
			floorEntry = static_cast<std::uint16_t>(std::max(0, std::atoi(value.c_str())));
		} else if (arg == "--yes-no") {
			yesNo = static_cast<std::uint8_t>(std::atoi(value.c_str()) != 0);
		} else {
			return fail("unknown option " + std::string(arg));
		}
	}
	if (romPath.empty() || picture.empty() ||
		int{yesNo.has_value()} + int{floorEntry.has_value()} + int{board.has_value()} + int{field.has_value()} + int{party.has_value()} + int{bag.has_value()} +
			int{shopAt.has_value()} + int{!saveInfo.empty()} + int{!recordsAt.empty()} + int{towerRooms.has_value()} +
			int{frontierAt.has_value()} + int{!scriptMenu.empty()} + int{!tutorCosts.empty()} + int{hatchAt.has_value()} +
				int{fameAt.has_value()} + int{creditsAt.has_value()} + int{clearSaveAt.has_value()} != 1) {
		return fail("give --rom ROM (or PT_ROM), --picture OUT.ppm and one of --yes-no CURSOR, --board STYLE,PICTURE, "
					"--field CURSOR, --party COUNT or --bag P,S,R");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	if (frontierAt) {
		auto art = apps::readFrontierArt(tree);
		const auto page = apps::frontierPage(static_cast<std::uint8_t>((*frontierAt)[0]),
											 static_cast<std::uint8_t>((*frontierAt)[1]), 1);
		if (!art || !page) {
			return fail(art ? "712 shows no page for that A and B" : art.error().message);
		}
		// The harness's records: each id's u16 1000 + the id, and the Hall's species record (0x24) C.
		std::array<std::uint16_t, formats::kFrontierRecords> records{};
		constexpr std::uint16_t kFirstValue = 1000, kHallSpeciesId = 0x24;
		for (std::size_t id = 0; id < records.size() && frontierValues; ++id) {
			records[id] = id == kHallSpeciesId ? 1 : static_cast<std::uint16_t>(kFirstValue + id);
		}
		return writePicture(apps::frontierPicture(*art, *page, apps::frontierShown(*page, records)), picture);
	}
	if (towerRooms) {
		auto art = apps::readTowerArt(tree);
		if (!art) {
			return fail(art.error().message);
		}
		return writePicture(apps::towerPicture(*art, {*towerRooms}, {}), picture);
	}
	if (!recordsAt.empty()) {
		auto art = apps::readRecordsArt(tree);
		if (!art) {
			return fail(art.error().message);
		}
		apps::RecordsScreen screen = apps::openRecords(static_cast<std::uint16_t>(recordsAt[0]));
		screen.cursor = recordsAt.size() > 1 ? static_cast<std::uint8_t>(recordsAt[1]) : 0;
		if (recordsAt.size() > 2) {
			screen.page = static_cast<std::uint8_t>(recordsAt[2]);
		}
		apps::RecordsShown shown;
		constexpr std::uint16_t kCapitalA = 0x12B, kEnd = 0xFFFF;
		shown.name = {kCapitalA, kCapitalA, kCapitalA, kCapitalA, kCapitalA, kCapitalA, kCapitalA, kEnd};
		return writePicture(apps::recordsPicture(*art, screen, shown), picture);
	}
	if (shopAt) {
		auto art = apps::readShopArt(tree);
		auto prices = art ? apps::readItemPrices(tree) : std::unexpected(art.error());
		if (!prices) {
			return fail(prices.error().message);
		}
		apps::ShopScreen screen = apps::openShopScreen(stock);
		if (goodsShop) {
			auto data = sim::mart::readGoods(*image);
			auto list = data ? apps::goodsStockOf(*data, static_cast<sim::mart::GoodsKind>((*goodsShop)[0]),
												  static_cast<std::size_t>((*goodsShop)[1]))
							 : std::unexpected(data.error());
			if (!list) {
				return fail(list.error().message);
			}
			screen = apps::openGoodsScreen(list->kind, std::move(list->numbers), std::move(list->rows));
		}
		screen.stage = std::array{apps::ShopStage::Menu, apps::ShopStage::List, apps::ShopStage::Count,
								  apps::ShopStage::Confirm}[shopStage % 4];
		screen.line.reset();
		screen.place = {static_cast<std::uint8_t>((*shopAt)[0]), static_cast<std::uint8_t>((*shopAt)[1])};
		const auto item = apps::shopShownItem(screen, {});
		screen.item = item.value_or(0);
		screen.count = count;
		const std::size_t row = apps::pocketIndex(screen.place);
		screen.unit = screen.goods ? (row < screen.rows.size() ? screen.rows[row].price : 0)
					  : item && *item < prices->size() ? (*prices)[*item]
													   : 0;
		if (screen.stage == apps::ShopStage::Count) {
			screen.line = apps::ShopLine{apps::kMartBank, apps::kMartHowMany};
		} else if (screen.stage == apps::ShopStage::Confirm) {
			screen.line = apps::ShopLine{apps::kMartBank, apps::kMartTotal};
		}
		std::optional<apps::ItemIcon> icon;
		if (item && (!screen.goods || screen.goods == sim::mart::GoodsKind::Points)) {
			auto read = apps::readItemIcon(tree, art->pockets, item);
			if (!read) {
				return fail(read.error().message);
			}
			icon = std::move(*read);
		}
		return writePicture(apps::shopPicture(*art, screen, {money, 0, nullptr, *prices, {}}, icon ? &*icon : nullptr), picture);
	}
	if (bag) {
		auto art = apps::readPocketArt(tree);
		if (!art) {
			return fail(art.error().message);
		}
		sim::bag::Bag shown;
		const std::uint8_t pocket = (*bag)[0] % apps::kPocketCount;
		for (std::uint16_t i = 0; i < items && !bagItem; ++i) {
			shown[pocket].push_back({static_cast<std::uint16_t>(17 + i), static_cast<std::uint16_t>(1 + 9 * i)});
		}
		if (bagItem) {
			constexpr std::uint16_t kCount = 5;
			shown[pocket].push_back({*bagItem, kCount});
		}
		apps::PocketScreen screen;
		screen.at.pocket = pocket;
		screen.at.places[pocket] = {(*bag)[1], (*bag)[2]};
		auto icon = apps::readItemIcon(tree, *art, apps::shownItem(shown, screen));
		if (!icon) {
			return fail(icon.error().message);
		}
		if (!bagItem || (!menuCursor && !trashAt)) {
			return writePicture(apps::pocketPicture(*art, shown, screen, &*icon), picture);
		}
		auto menuArt = apps::readItemMenuArt(tree, art->colors, art->font.glyphs.size());
		if (!menuArt) {
			return fail(menuArt.error().message);
		}
		if (*bagItem >= menuArt->records.size() || *bagItem >= art->names.size()) {
			return fail("no item " + std::to_string(*bagItem));
		}
		const auto kind = static_cast<formats::Pocket>(pocket);
		if (trashAt) {
			constexpr std::uint16_t kStack = 15, kCounterShot = 32;
			auto drawnIcon = apps::readItemIcon(tree, *art, *bagItem);
			constexpr std::uint8_t kMid = 4;
			apps::Trash trash = apps::openTrash(*menuArt, *bagItem, kStack, kMid);
			trash.count = std::clamp<std::uint16_t>((*trashAt)[0], 1, kStack);
			shown[pocket].back().count = (*trashAt)[1] == 2 ? kStack - trash.count : kStack;
			trash.stage = apps::TrashStage::Counting;
			trash.frames = kCounterShot;
			if ((*trashAt)[1] > 0) {
				trash.stage = (*trashAt)[1] == 1 ? apps::TrashStage::Choosing : apps::TrashStage::Thrown;
				const formats::Message &m = (*trashAt)[1] == 1 ? menuArt->ask : menuArt->thrown;
				trash.print.box.breaks = apps::lineBreaksOf(m, 0, apps::trashBuffers(*menuArt, trash));
				trash.print.box.letters = static_cast<std::uint16_t>(trash.print.box.breaks.size());
				trash.print.frames = apps::kTrashShownFrom;
			}
			render::Picture out = apps::pocketPicture(*art, shown, screen, drawnIcon ? &*drawnIcon : nullptr, false, true);
			apps::drawTrash(out, *menuArt, art->font, trash, kind);
			return writePicture(out, picture);
		}
		apps::ItemMenu menu{*bagItem, apps::itemChoices(menuArt->records[*bagItem], kind, *bagItem, 0), *menuCursor, {}};
		render::Picture out = apps::pocketPicture(*art, shown, screen, &*icon, false, true);
		apps::drawItemMenu(out, *menuArt, art->font, menu, kind, apps::characters(art->names[*bagItem]));
		return writePicture(out, picture);
	}
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(fontMember) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto banks = tree.archive("msgdata/pl_msg.narc");
	auto bankFile = banks ? banks->member(message ? (*message)[0] : field ? apps::kFieldMenuBank : apps::kYesNoBank) : std::unexpected(banks.error());
	auto bank = font && bankFile ? formats::readBank(*bankFile, font->glyphs.size())
								 : std::unexpected(font ? bankFile.error() : font.error());
	if (hatchAt) {
		const auto species = static_cast<std::uint16_t>((*hatchAt)[0]);
		auto art = apps::readHatchArt(*image, tree);
		auto namesFile = banks ? banks->member(kSpeciesNames) : std::unexpected(banks.error());
		auto names = namesFile && font ? formats::readBank(*namesFile, font->glyphs.size())
									   : std::unexpected(rom::Error{"the species names, bank 412"});
		auto hatchFile = banks ? banks->member(apps::kHatchBank) : std::unexpected(banks.error());
		auto lines = hatchFile && font ? formats::readBank(*hatchFile, font->glyphs.size())
									   : std::unexpected(rom::Error{"the hatch scene's bank"});
		auto sprite = assets::pokemonSprite(tree, {species});
		auto textArt = apps::readMessageArt(tree);
		auto menuArt = apps::readMenuArt(tree);
		if (!art || !names || !lines || !sprite || !textArt || !menuArt) {
			const rom::Error &error = !art ? art.error() : !names ? names.error() : !lines ? lines.error()
									 : !sprite ? sprite.error() : !textArt ? textArt.error() : menuArt.error();
			return fail(error.message);
		}
		if (species >= names->size() || lines->size() < apps::kHatchEntries.size()) {
			return fail("no species " + std::to_string(species) + ", or the hatch bank is short");
		}
		std::array<formats::Message, 4> entries;
		for (std::size_t i = 0; i < entries.size(); ++i) {
			entries[i] = (*lines)[apps::kHatchEntries[i]];
		}
		constexpr std::uint8_t kMidSpeed = 1;
		apps::HatchScreen screen(entries, apps::characters((*names)[species]), sim::options::letterFrames(kMidSpeed));
		constexpr std::uint32_t kPressFrom = 500, kPressEvery = 30, kPressFor = 2;
		input::Actions before{};
		for (std::uint32_t f = 1; f <= (*hatchAt)[1]; ++f) {
			input::Actions keys{};
			// The game's pictures show a press a frame after the harness holds the key.
			if (f > kPressFrom && (f - 1 - kPressFrom) % kPressEvery < kPressFor) {
				keys.set(static_cast<std::size_t>(input::Action::Cancel));
			}
			input::Actions pressed{};
			if (input::has(keys, input::Action::Cancel) && !input::has(before, input::Action::Cancel)) {
				pressed.set(static_cast<std::size_t>(input::Action::Cancel));
			}
			screen.step(pressed, keys);
			before = keys;
		}
		const apps::HatchLook look{&*art, &*sprite, &*font, &*textArt, &*menuArt};
		return writePicture(apps::hatchPicture(look, screen), picture);
	}
	if (creditsAt) {
		auto art = font ? apps::readCreditsArt(tree, (*creditsAt)[1] == 1, font->glyphs.size())
						: std::unexpected(font.error());
		if (!art) {
			return fail(art.error().message);
		}
		apps::CreditsScreen screen;
		for (std::uint32_t f = 1; f <= (*creditsAt)[0]; ++f) {
			screen.step({});
		}
		return writePicture(apps::creditsPicture(*art, *font, screen.shot()), picture);
	}
	if (clearSaveAt) {
		auto file = banks ? banks->member(apps::kClearSaveBank) : std::unexpected(banks.error());
		auto lines = file && font ? formats::readBank(*file, font->glyphs.size())
								  : std::unexpected(rom::Error{"the save's bank, 213"});
		constexpr std::uint16_t kLetterA = 0x12B;
		constexpr std::uint8_t kMidSpeed = 1;
		auto art = lines ? apps::readClearSaveArt(tree, *lines, 0, true, std::vector<std::uint16_t>(7, kLetterA))
						 : std::unexpected(lines.error());
		if (!art) {
			return fail(art.error().message);
		}
		apps::ClearSaveScreen screen(apps::lineBreaksOf(art->saving, 0, art->buffers),
									 apps::lineBreaksOf(art->result, 0, art->buffers), sim::options::letterFrames(kMidSpeed));
		for (std::uint32_t f = 0; f < *clearSaveAt; ++f) {
			screen.step();
		}
		return writePicture(apps::clearSavePicture(*art, *font, screen.shot()), picture);
	}
	if (fameAt) {
		auto art = apps::readFameArt(tree);
		auto namesFile = banks ? banks->member(kSpeciesNames) : std::unexpected(banks.error());
		auto names = namesFile && font ? formats::readBank(*namesFile, font->glyphs.size())
									   : std::unexpected(rom::Error{"the species names, bank 412"});
		auto fameFile = banks ? banks->member(apps::kFameBank) : std::unexpected(banks.error());
		auto lines = fameFile && font ? formats::readBank(*fameFile, font->glyphs.size())
									  : std::unexpected(rom::Error{"the Hall of Fame's bank"});
		auto placeFile = banks ? banks->member(apps::kPlaceBank) : std::unexpected(banks.error());
		auto places = placeFile && font ? formats::readBank(*placeFile, font->glyphs.size())
										: std::unexpected(rom::Error{"the place names, bank 433"});
		auto trainer = apps::trainerFront(tree, 0);
		if (!art || !names || !lines || !places || !trainer) {
			return fail((!art ? art.error() : !names ? names.error() : !lines ? lines.error()
						 : !places ? places.error() : trainer.error()).message);
		}
		if (lines->size() < apps::kFameEntries) {
			return fail("the Hall of Fame's bank is short");
		}
		std::array<formats::Message, apps::kFameEntries> entries;
		std::copy_n(lines->begin(), entries.size(), entries.begin());
		constexpr std::uint16_t kLetterA = 0x12B;
		constexpr std::uint8_t kMetAt = 5, kTwinleaf = 1;
		const std::vector<std::uint16_t> playerName(7, kLetterA);
		std::vector<apps::FameMember> members;
		std::vector<assets::PokemonSprite> sprites;
		for (const auto &[species, level] : {std::pair<std::uint16_t, std::uint8_t>{387, 5}, {390, 7}}) {
			auto sprite = assets::pokemonSprite(tree, {species});
			if (!sprite) {
				return fail(sprite.error().message);
			}
			sprites.push_back(std::move(*sprite));
			const auto speciesName = apps::characters((*names)[species]);
			const auto twinleaf = apps::characters((*places)[kTwinleaf]);
			members.push_back({species, speciesName, speciesName, level, 0, kMetAt, twinleaf});
		}
		constexpr apps::FameTrainer kHarnessTrainer{{}, 29045, 0, 2};
		apps::FameTrainer player = kHarnessTrainer;
		player.name = playerName;
		apps::FameScreen screen(entries, members, playerName, player);
		for (std::uint32_t f = 1; f <= (*fameAt)[0]; ++f) {
			input::Actions pressed{};
			if (f == (*fameAt)[1]) {
				pressed.set(static_cast<std::size_t>(input::Action::Confirm));
			}
			screen.step(pressed);
		}
		apps::FameLook look{&*art, {}, &*trainer, &*font};
		for (const assets::PokemonSprite &s : sprites) {
			look.pokemon.push_back(&s.picture);
		}
		return writePicture(apps::famePicture(look, screen), picture);
	}
	if (party) {
		auto art = apps::readPartyArt(tree);
		if (!art) {
			return fail(art.error().message);
		}
		// The harness's party: one level-6 Turtwig at full HP, its name in the ROM's species names.
		std::vector<std::optional<apps::PartyMemberShown>> members(6);
		auto names = banks->member(412);
		auto species = names && font ? formats::readBank(*names, font->glyphs.size()) : std::unexpected(rom::Error{"no names"});
		if (!species || species->size() <= 387) {
			return fail("the species names, bank 412");
		}
		auto icon = apps::readPartyIcon(tree, *art, 387);
		if (!icon) {
			return fail(icon.error().message);
		}
		std::array<const apps::PartyIcon *, 6> icons{};
		for (std::size_t n = 0; n < *party; ++n) {
			members[n] = apps::PartyMemberShown{apps::characters((*species)[387]), false, 6, 23, 23};
			icons[n] = &*icon;
		}
		std::array<std::uint8_t, 6> frames{};
		frames.fill(iconFrame);
		if (members[0] && held != 0) {
			members[0]->held = apps::HeldMark::Item;
		}
		if (medicineAt) {
			return medicinePicture(tree, *art, members, partyCursor, icons, frames, *medicineAt, picture);
		}
		if (!giveAt) {
			return writePicture(apps::partyPicture(*art, members, partyCursor, icons, frames), picture);
		}
		return givePicture(tree, *art, members, partyCursor, icons, frames, *giveAt, picture);
	}
	auto art = apps::readMenuArt(tree, field ? apps::MenuStyle::List : apps::MenuStyle::Plain);
	if (!bank || !art) {
		return fail(!bank ? bank.error().message : art.error().message);
	}
	render::Picture drawn;
	if (!scriptMenu.empty()) {
		constexpr std::size_t kMenuNumbers = 7;
		if (scriptMenu.size() < kMenuNumbers || scriptMenu.size() > kMenuNumbers + 1 || menuEntries.empty()) {
			return fail("--script-menu takes X,Y,CURSOR,COLUMNS,LIST,RIGHT,BOTTOM[,TOP], and --entries the options");
		}
		std::vector<formats::Message> moves;
		if (moveEntries) {
			auto file = banks->member(script::moveNameBank);
			auto read = file ? formats::readBank(*file, font->glyphs.size()) : std::unexpected(file.error());
			if (!read) {
				return fail("the moves' names: " + read.error().message);
			}
			moves = std::move(*read);
		}
		std::vector<std::vector<std::uint16_t>> texts;
		for (std::size_t i = 0; i < menuEntries.size(); ++i) {
			// With --moves all but the last (742's quit) are moves.
			const bool move = moveEntries && i + 1 < menuEntries.size();
			const std::vector<formats::Message> &from = move ? moves : *bank;
			const std::uint16_t e = menuEntries[i];
			if (e >= from.size()) {
				return fail("bank " + std::to_string(move ? script::moveNameBank : apps::kYesNoBank) + " has no entry " +
							std::to_string(e));
			}
			texts.push_back(apps::characters(from[e]));
		}
		const render::Picture menu = apps::scriptMenuPicture(
			*art, *font, texts,
			{static_cast<std::uint8_t>(scriptMenu[3]), scriptMenu[2], scriptMenu[4] != 0,
			 scriptMenu.size() > kMenuNumbers ? scriptMenu[kMenuNumbers] : std::size_t{0},
			 moveEntries ? apps::kTutorListColumns : 0});
		const auto at = apps::scriptMenuAt(static_cast<std::uint8_t>(scriptMenu[0]), static_cast<std::uint8_t>(scriptMenu[1]),
										   scriptMenu[5] != 0, scriptMenu[6] != 0, menu.extent);
		drawn = render::Picture{{256, 192}, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4, 0)};
		apps::pasteOpaque(drawn, menu, at[0], at[1]);
	} else if (!tutorCosts.empty()) {
		constexpr std::size_t kCostNumbers = 2 + apps::kTutorShards;
		if (tutorCosts.size() != kCostNumbers) {
			return fail("--tutor-costs takes X,Y and the four costs");
		}
		auto window = apps::tutorCostsPicture(
			*art, *font, *bank,
			{static_cast<std::uint8_t>(tutorCosts[2]), static_cast<std::uint8_t>(tutorCosts[3]),
			 static_cast<std::uint8_t>(tutorCosts[4]), static_cast<std::uint8_t>(tutorCosts[5])});
		if (!window) {
			return fail(window.error().message);
		}
		const auto at = apps::scriptMenuAt(static_cast<std::uint8_t>(tutorCosts[0]), static_cast<std::uint8_t>(tutorCosts[1]),
										   false, false, window->extent);
		drawn = render::Picture{{256, 192}, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4, 0)};
		apps::pasteOpaque(drawn, *window, at[0], at[1]);
	} else if (board) {
		const auto [style, number] = *board;
		auto boardArt = apps::readBoardArt(tree);
		auto textArt = boardArt ? apps::readMessageArt(tree) : std::unexpected(boardArt.error());
		if (!textArt) {
			return fail(textArt.error().message);
		}
		std::optional<formats::g2d::Tiles> shown;
		if (style < 2) {
			auto tiles = apps::readBoardPicture(tree, static_cast<std::uint8_t>(style), number);
			if (!tiles) {
				return fail(tiles.error().message);
			}
			shown = std::move(*tiles);
		}
		render::Picture text{apps::kMessageBox, std::vector<std::uint8_t>(std::size_t{256} * 48 * 4, 0)};
		if (message) {
			if ((*message)[1] >= bank->size()) {
				return fail("no message " + std::to_string((*message)[1]) + " in bank " + std::to_string((*message)[0]));
			}
			text = apps::messagePicture((*bank)[(*message)[1]], 0, *font, *textArt);
		}
		drawn = apps::boardPicture(*boardArt, shown ? &*shown : nullptr, static_cast<std::uint8_t>(style), text, *textArt);
	} else if (!saveInfo.empty()) {
		if (saveInfo.size() < 4) {
			return fail("--save-info takes ZONE,BADGES,HOURS,MINUTES[,SEEN]");
		}
		auto infoFile = banks->member(apps::kSaveInfoBank);
		auto info = infoFile ? formats::readBank(*infoFile, font->glyphs.size()) : std::unexpected(infoFile.error());
		auto placeFile = banks->member(apps::kPlaceBank);
		auto names = placeFile ? formats::readBank(*placeFile, font->glyphs.size()) : std::unexpected(placeFile.error());
		auto places = apps::placesOfZones(tree);
		if (!info || !names || !places) {
			return fail(!info ? info.error().message : !names ? names.error().message : places.error().message);
		}
		const auto zone = static_cast<std::size_t>(saveInfo[0]);
		if (zone >= places->size() || (*places)[zone] >= names->size()) {
			return fail("zone " + std::to_string(zone) + " has no place name");
		}
		apps::SaveInfo shown;
		shown.place = apps::characters((*names)[(*places)[zone]]);
		for (const char c : name.empty() ? std::string("AAAAAAA") : name) {
			if (c < 'A' || c > 'Z') {
				return fail("--name takes capitals A-Z");
			}
			shown.player.push_back(static_cast<std::uint16_t>(0x12B + (c - 'A')));  // text.md, Characters
		}
		shown.badges = static_cast<std::uint8_t>(saveInfo[1]);
		shown.hours = static_cast<std::uint16_t>(saveInfo[2]);
		shown.minutes = static_cast<std::uint8_t>(saveInfo[3]);
		if (saveInfo.size() > 4) {
			shown.seen = static_cast<std::uint16_t>(saveInfo[4]);
		}
		drawn = apps::saveInfoPicture(*art, *font, *info, shown);
	} else if (field) {
		using apps::FieldEntry;
		std::vector<std::vector<std::uint16_t>> rows;
		for (const FieldEntry e : {FieldEntry::Pokemon, FieldEntry::Bag, FieldEntry::Player, FieldEntry::Save,
								   FieldEntry::Options, FieldEntry::Exit}) {
			const auto entry = static_cast<std::size_t>(e);
			if (entry >= bank->size()) {
				return fail("bank " + std::to_string(apps::kFieldMenuBank) + " has no entry " + std::to_string(entry));
			}
			rows.push_back(apps::characters((*bank)[entry]));
		}
		rows[2].clear();
		for (const char c : name) {
			if (c < 'A' || c > 'Z') {
				return fail("--name takes capitals A-Z");
			}
			rows[2].push_back(static_cast<std::uint16_t>(0x12B + (c - 'A')));  // text.md, Characters
		}
		drawn = apps::fieldMenuPicture(*art, *font, rows, *field);
	} else if (floorEntry) {
		if (bank->size() <= std::max(*floorEntry, apps::kFloorTitleEntry)) {
			return fail("bank " + std::to_string(apps::kYesNoBank) + " has no entry " + std::to_string(*floorEntry));
		}
		drawn = apps::floorBoxPicture(*art, *font, apps::characters((*bank)[apps::kFloorTitleEntry]),
									  apps::characters((*bank)[*floorEntry]));
	} else {
		if (bank->size() <= apps::kNoEntry) {
			return fail("bank " + std::to_string(apps::kYesNoBank) + " has no entry " + std::to_string(apps::kNoEntry));
		}
		drawn = apps::yesNoPicture(*art, *font, apps::characters((*bank)[apps::kYesEntry]), apps::characters((*bank)[apps::kNoEntry]),
								   *yesNo);
	}
	return writePicture(drawn, picture);
}
