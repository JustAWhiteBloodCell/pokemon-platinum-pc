// 165's interview in play: its menus with the keys, its phrase screen with the keys and the mouse, and what it saves.

#include <array>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "formats/gamescript.h"
#include "fs/tree.h"
#include "rom_fixture.h"
#include "script/interview.h"

using namespace pt;
#include "play.h"

namespace pt::play_test {

// 165's interview (script-commands/100-199.md, Command 165) from a new game's phrases: the topic menu wraps to the
// fourth topic, whose phrase gets another word and is saved at once; YES, the first topic left on the phrase screen by
// the mouse, which changes nothing; then the third topic, its phrase confirmed as it was by the mouse, NO, and the
// thanks with the word. The save written after has the four phrases.
void interviewAnswered(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kThirdStatus = 1058, kNone = 0xFFFF;
	constexpr script::InterviewPhrases kNew{{{0, 0, 1113, kNone}, {1, 0, 1139, kNone}, {2, 0, 1403, kNone},
											 {1, 4, 1107, kNone}}};
	auto blank = formats::readSave(blankChip());
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(blank && menus);
	if (!blank || !menus)
		return;
	blank->zone = 415;
	blank->x = 6;
	blank->y = 6;
	blank->name.fill(kNone);
	apps::PlayOptions o = base;
	PT_CHECK(apps::startFromSave(*blank, o).has_value());
	o.saveFile = blankChip();
	// The person's script (2033) as it stands at 165, which holds the player as in play.
	constexpr std::uint16_t kScript = 2033;
	const formats::ScriptRef ref = formats::resolveScript(kScript, 0, 0);
	const auto file = tree.member("fielddata/script/scr_seq.narc", ref.file);
	PT_CHECK(file.has_value());
	if (!file)
		return;
	const script::Files files = [&file](std::uint16_t) -> rom::Result<rom::Bytes> { return rom::Bytes(*file); };
	const auto atInterview = [&files, &ref](script::ScriptState &scripts) {
		constexpr std::uint32_t kAt165 = 0x13A5;  // in its file, 211
		PT_CHECK(script::start(scripts, files, ref).has_value());
		if (!scripts.contexts.empty())
			scripts.contexts.front().position = kAt165;
	};
	atInterview(o.scripts);
	auto made = apps::Game::create(image, o);
	PT_CHECK(made.has_value());
	if (!made)
		return;
	PT_CHECK((*made)->scripts().interviewPhrases == kNew);  // the blank save has none
	using input::Action;
	using script::InterviewPart;
	std::vector<std::string> errors;
	int frame = 0;
	std::optional<InterviewPart> last;
	const auto step = [&](std::optional<Action> key = std::nullopt, const input::Pointer &pointer = {}) {
		input::Actions pressed;
		if (key)
			pressed.set(static_cast<std::size_t>(*key));
		if (!apps::stepMenusInPlay(*menus, **made, pressed, {}, errors, pointer)) {
			sim::FieldInput in;
			in.dz = key == Action::Up ? -1 : key == Action::Down ? 1 : 0;
			in.run = key == Action::Cancel;
			PT_CHECK((*made)->step(in, key == Action::Confirm).has_value());
		}
		++frame;
		const auto part = (*made)->scripts().interview.transform([](const auto &run) { return run.part; });
		if (part != last) {
			std::printf("play_test: 165's part %d at frame %d\n", part ? static_cast<int>(*part) : -1, frame);
			last = part;
		}
	};
	const auto keys = [&](std::initializer_list<Action> list) {
		constexpr int kGap = 48;
		for (const Action a : list) {
			step(a);
			for (int k = 1; k < kGap; ++k)
				step();
		}
	};
	const auto menuOpen = [&] { return (*made)->scripts().menu.has_value(); };
	const auto phraseOpen = [&] { return menus->phrase().has_value(); };
	const auto asksAgain = [&] { return (*made)->scripts().choice.has_value(); };
	const auto click = [&](float x, float y) {
		step(std::nullopt, input::Pointer{.at = std::array{x / 256, y / 192}, .moved = true, .clicked = true});
		for (int k = 0; k < 48; ++k)
			step();
	};
	// A key every 48 frames until `done`.
	const auto reach = [&](auto done) {
		for (int k = 0; k < 3000 && !done(); ++k)
			step(k % 48 == 47 && !done() ? std::optional(Action::Confirm) : std::nullopt);
		PT_CHECK(done());
	};
	reach(menuOpen);
	PT_CHECK(menuOpen() && (*made)->scripts().menu->options.size() == 5 && (*made)->scripts().menu->cursor == 0);
	keys({Action::Up});
	PT_CHECK((*made)->scripts().menu->cursor == 4);
	keys({Action::Down});
	PT_CHECK((*made)->scripts().menu->cursor == 0);
	keys({Action::Up, Action::Up, Action::Confirm});
	reach(phraseOpen);
	if (!phraseOpen())
		return;
	PT_CHECK(menus->phrase()->view.sentenceKind == 1 && menus->phrase()->view.sentence == 4);
	PT_CHECK(menus->phrase()->view.words[0] == 1107);
	auto kept = script::load(script::save((*made)->scripts()));
	PT_CHECK(kept && kept->interview == (*made)->scripts().interview && kept->interviewPhrases == kNew);
	keys({Action::Confirm, Action::Down, Action::Right, Action::Confirm, Action::Down, Action::Confirm, Action::Down,
		  Action::Confirm, Action::Confirm});
	reach(asksAgain);
	script::InterviewPhrases now = kNew;
	now[3][2] = kThirdStatus;
	PT_CHECK((*made)->scripts().interviewPhrases == now);
	keys({Action::Up});
	PT_CHECK(asksAgain() && (*made)->scripts().choice == std::uint8_t{0});
	keys({Action::Confirm});
	PT_CHECK(menuOpen());
	keys({Action::Confirm});
	reach(phraseOpen);
	for (int k = 0; k < 40; ++k)
		step();
	click(190, 56);  // CANCEL
	PT_CHECK(phraseOpen() && menus->phrase()->view.cursor == apps::PhraseCursor::Question);
	click(200, 128);  // YES
	PT_CHECK(!phraseOpen());
	for (int k = 0; k < 600 && !((*made)->scripts().message && (*made)->scripts().message->index == 5); ++k)
		step();
	PT_CHECK((*made)->scripts().message && (*made)->scripts().message->index == 5);
	reach([&] { return (*made)->scripts().contexts.empty(); });
	PT_CHECK(!(*made)->scripts().message && !(*made)->scripts().interview && (*made)->scripts().interviewPhrases == now);
	auto bytes = (*made)->saveBytes();
	auto back = bytes ? formats::readSave(*bytes) : std::unexpected(bytes.error());
	PT_CHECK(back && back->interviewPhrases == now);
	if (!back)
		return;
	// Again from that save: the third topic, confirmed as it was, then NO.
	apps::PlayOptions again = base;
	PT_CHECK(apps::startFromSave(*back, again).has_value());
	again.saveFile = *bytes;
	atInterview(again.scripts);
	auto second = apps::Game::create(image, again);
	PT_CHECK(second && (*second)->scripts().interviewPhrases == now);
	if (!second)
		return;
	*made = std::move(*second);
	reach(menuOpen);
	keys({Action::Down, Action::Down, Action::Confirm});
	reach(phraseOpen);
	if (!phraseOpen())
		return;
	PT_CHECK(menus->phrase()->view.sentenceKind == 2 && menus->phrase()->view.words[0] == 1403);
	for (int k = 0; k < 40; ++k)
		step();
	click(60, 56);  // CONFIRM
	click(200, 128);  // YES
	reach(asksAgain);
	PT_CHECK((*made)->scripts().interviewPhrases == now);
	keys({Action::Down, Action::Confirm});
	PT_CHECK((*made)->scripts().message && (*made)->scripts().message->index == 8 && (*made)->box().buffers[0].size() > 1);
	reach([&] { return (*made)->scripts().contexts.empty(); });
	PT_CHECK(errors.empty());
}

}  // namespace pt::play_test
