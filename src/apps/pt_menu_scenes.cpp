#include "apps/pt_menu_scenes.h"

#include <cstdio>
#include <fstream>
#include <map>
#include <vector>

#include "apps/credits_screen.h"
#include "apps/fame_screen.h"
#include "apps/fame_screen_save.h"
#include "apps/hatch_screen.h"
#include "apps/move_learn_view.h"
#include "apps/menu_draw.h"
#include "apps/field_menu.h"
#include "apps/menu_window.h"
#include "apps/party_screen_contest.h"
#include "assets/battle_art.h"
#include "input/controls.h"
#include "sim/battle/data.h"
#include "sim/options.h"

namespace pt::menu_tool {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_menu: %s\n", message.c_str());
	return 1;
}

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

int hatchScene(const rom::Image &image, const fs::Tree &tree, const formats::Font &font, std::array<std::uint32_t, 2> at,
			const std::string &picture) {
	auto banks = tree.archive(apps::kBankArchive);
	const auto species = static_cast<std::uint16_t>(at[0]);
	auto art = apps::readHatchArt(image, tree);
	auto namesFile = banks ? banks->member(kSpeciesNames) : std::unexpected(banks.error());
	auto names = namesFile ? formats::readBank(*namesFile, font.glyphs.size())
								   : std::unexpected(rom::Error{"the species names, bank 412"});
	auto hatchFile = banks ? banks->member(apps::kHatchBank) : std::unexpected(banks.error());
	auto lines = hatchFile ? formats::readBank(*hatchFile, font.glyphs.size())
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
	for (std::uint32_t f = 1; f <= at[1]; ++f) {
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
	const apps::HatchLook look{&*art, &*sprite, &font, &*textArt, &*menuArt};
	return writePicture(apps::hatchPicture(look, screen), picture);
}

int learnScene(const rom::Image &image, const fs::Tree &tree, const formats::Font &font, std::uint32_t frame,
			   const std::string &keys, const std::string &picture) {
	constexpr std::uint16_t kTurtwig = 387, kSwordsDance = 14, kTackle = 33, kWithdraw = 110;
	auto banks = tree.archive(apps::kBankArchive);
	auto art = apps::readMoveLearnArt(image, tree, font.glyphs.size());
	auto namesFile = banks ? banks->member(kSpeciesNames) : std::unexpected(banks.error());
	auto names = namesFile ? formats::readBank(*namesFile, font.glyphs.size())
						   : std::unexpected(rom::Error{"the species names, bank 412"});
	auto data = sim::battle::readData(image);
	auto textArt = apps::readMessageArt(tree);
	auto menuArt = apps::readMenuArt(tree);
	auto yesNoFile = banks ? banks->member(apps::kYesNoBank) : std::unexpected(banks.error());
	auto yesNo = yesNoFile ? formats::readBank(*yesNoFile, font.glyphs.size()) : std::unexpected(yesNoFile.error());
	if (!art || !names || !data || !textArt || !menuArt || !yesNo) {
		const rom::Error &error = !art ? art.error() : !names ? names.error() : !data ? data.error()
								 : !textArt ? textArt.error() : !menuArt ? menuArt.error() : yesNo.error();
		return fail(error.message);
	}
	apps::MoveLearnSetup setup;
	setup.moves = {kSwordsDance};
	setup.known = {kTackle, kWithdraw, 0, 0};
	for (std::size_t i = 0; i < setup.messages.size(); ++i) {
		setup.messages[i] = art->labels.at(i);
	}
	setup.nickname = apps::characters((*names)[kTurtwig]);
	setup.moveNames = {apps::characters(art->names.at(kSwordsDance))};
	setup.knownNames = {apps::characters(art->names.at(kTackle)), apps::characters(art->names.at(kWithdraw)), {}, {}};
	constexpr std::uint8_t kMidSpeed = 1;
	setup.letterFrames = sim::options::letterFrames(kMidSpeed);
	apps::MoveLearnScreen screen(std::move(setup));
	std::map<std::uint32_t, input::Action> pressedAt;
	const std::map<std::string, input::Action> named{{"up", input::Action::Up},       {"down", input::Action::Down},
													 {"left", input::Action::Left},   {"right", input::Action::Right},
													 {"a", input::Action::Confirm}, {"b", input::Action::Cancel}};
	for (std::size_t at = 0; at < keys.size();) {
		const std::size_t comma = std::min(keys.find(',', at), keys.size());
		const std::string item = keys.substr(at, comma - at);
		const std::size_t colon = item.find(':');
		const auto key = colon == std::string::npos ? named.end() : named.find(item.substr(colon + 1));
		if (key == named.end()) {
			return fail("--learn keys are FRAME:KEY, KEY up, down, left, right, a or b: " + item);
		}
		pressedAt[static_cast<std::uint32_t>(std::stoul(item.substr(0, colon)))] = key->second;
		at = comma + 1;
	}
	// The harness holds each key for 2 frames.
	constexpr std::uint32_t kHeldFrames = 2;
	for (std::uint32_t f = 1; f <= frame; ++f) {
		input::Actions pressed{}, held{};
		for (std::uint32_t back = 0; back < kHeldFrames && back < f; ++back) {
			if (const auto k = pressedAt.find(f - back); k != pressedAt.end()) {
				held.set(static_cast<std::size_t>(k->second));
				if (back == 0) {
					pressed.set(static_cast<std::size_t>(k->second));
				}
			}
		}
		screen.step(pressed, held);
	}
	apps::MoveLearnLook look;
	look.art = &*art;
	look.font = look.message = &font;
	look.text = &*textArt;
	look.menu = &*menuArt;
	look.yes = apps::characters(yesNo->at(apps::kYesEntry));
	look.no = apps::characters(yesNo->at(apps::kNoEntry));
	look.moves = &data->moves;
	return writePicture(apps::moveLearnPicture(look, screen), picture);
}

int creditsScene(const fs::Tree &tree, const formats::Font &font, std::array<std::uint32_t, 2> at,
			const std::string &picture) {
	auto art = apps::readCreditsArt(tree, at[1] == 1, font.glyphs.size());
	if (!art) {
		return fail(art.error().message);
	}
	apps::CreditsScreen screen;
	for (std::uint32_t f = 1; f <= at[0]; ++f) {
		screen.step({});
	}
	return writePicture(apps::creditsPicture(*art, font, screen.shot()), picture);
}

int clearSaveScene(const fs::Tree &tree, const formats::Font &font, std::uint32_t at, const std::string &picture) {
	auto banks = tree.archive(apps::kBankArchive);
	auto file = banks ? banks->member(apps::kClearSaveBank) : std::unexpected(banks.error());
	auto lines = file ? formats::readBank(*file, font.glyphs.size())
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
	for (std::uint32_t f = 0; f < at; ++f) {
		screen.step();
	}
	return writePicture(apps::clearSavePicture(*art, font, screen.shot()), picture);
}

int fameScene(const fs::Tree &tree, const formats::Font &font, std::array<std::uint32_t, 2> at,
			const std::string &picture) {
	auto banks = tree.archive(apps::kBankArchive);
	auto art = apps::readFameArt(tree);
	auto namesFile = banks ? banks->member(kSpeciesNames) : std::unexpected(banks.error());
	auto names = namesFile ? formats::readBank(*namesFile, font.glyphs.size())
								   : std::unexpected(rom::Error{"the species names, bank 412"});
	auto fameFile = banks ? banks->member(apps::kFameBank) : std::unexpected(banks.error());
	auto lines = fameFile ? formats::readBank(*fameFile, font.glyphs.size())
								  : std::unexpected(rom::Error{"the Hall of Fame's bank"});
	auto placeFile = banks ? banks->member(apps::kPlaceBank) : std::unexpected(banks.error());
	auto places = placeFile ? formats::readBank(*placeFile, font.glyphs.size())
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
	for (std::uint32_t f = 1; f <= at[0]; ++f) {
		input::Actions pressed{};
		if (f == at[1]) {
			pressed.set(static_cast<std::size_t>(input::Action::Confirm));
		}
		screen.step(pressed);
	}
	apps::FameLook look{&*art, {}, &*trainer, &font};
	for (const assets::PokemonSprite &s : sprites) {
		look.pokemon.push_back(&s.picture);
	}
	return writePicture(apps::famePicture(look, screen), picture);
}

int contestScene(const fs::Tree &tree, const formats::Font &font, std::uint8_t able, std::uint8_t cursor,
				 std::uint8_t iconFrame, std::optional<std::array<std::uint8_t, 2>> menu, const std::string &picture) {
	auto party = apps::readPartyArt(tree);
	auto contest = party ? apps::readContestArt(tree, party->font) : std::unexpected(party.error());
	auto names = tree.member(apps::kBankArchive, kSpeciesNames);
	auto species = names ? formats::readBank(*names, font.glyphs.size()) : std::unexpected(rom::Error{"no names"});
	auto menuArt = apps::readMenuArt(tree, apps::MenuStyle::Plain);
	if (!party || !contest || !species || !menuArt) {
		return fail((!party ? party.error() : !contest ? contest.error() : !species ? species.error() : menuArt.error())
						.message);
	}
	constexpr std::array<std::uint16_t, 2> kMembers{387, 390};
	constexpr std::uint8_t kLevel = 5;
	std::vector<std::optional<apps::PartyMemberShown>> members(6);
	std::vector<apps::PartyIcon> icons;
	std::array<const apps::PartyIcon *, 6> iconsShown{};
	std::array<std::uint8_t, 6> frames{};
	for (std::size_t n = 0; n < kMembers.size(); ++n) {
		auto icon = apps::readPartyIcon(tree, *party, kMembers[n]);
		if (!icon || kMembers[n] >= species->size()) {
			return fail("the icon or name of species " + std::to_string(kMembers[n]));
		}
		icons.push_back(std::move(*icon));
		members[n] = apps::PartyMemberShown{apps::characters((*species)[kMembers[n]]), false, kLevel, 1, 1, kMembers[n]};
		members[n]->able = (able >> n & 1) != 0;
		frames[n] = iconFrame;
	}
	for (std::size_t n = 0; n < icons.size(); ++n) {
		iconsShown[n] = &icons[n];
	}
	render::Picture out = apps::partyPicture(*party, members, cursor, iconsShown, frames, nullptr, menu.has_value(),
											 menu.has_value());
	apps::drawContestLabels(out, *party, *contest, members);
	if (menu && (*menu)[0] < kMembers.size()) {
		const apps::PartyMemberShown &m = *members[(*menu)[0]];
		apps::drawContestQuestion(out, *party, *contest, m.name);
		const auto rows = apps::contestRows(*contest, *m.able);
		const render::Picture window = apps::contestMenuPicture(*menuArt, *party, rows, (*menu)[1]);
		apps::pasteOpaque(out, window, apps::kScreenWidth - window.extent.width,
						  apps::kScreenHeight - window.extent.height);
	}
	return writePicture(out, picture);
}

}  // namespace pt::menu_tool
