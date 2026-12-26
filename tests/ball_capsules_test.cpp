// The Ball Capsules' rules (docs/design/ball-capsules.md) and their part of the saved script state, on made capsules:
// the cases tools/harness/ball_capsules.py runs in the game.
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "apps/ball_capsules.h"
#include "apps/menu_draw.h"
#include "rom_fixture.h"
#include "script/state.h"
#include "sim/ball_capsules.h"

using namespace pt;

namespace {

namespace capsules = sim::capsules;
using capsules::Taken;
using formats::CapsuleDesign, formats::HeldCapsule;

constexpr CapsuleDesign kTwo{1, 190, 70, 50, 170, 60}, kOne{5, 200, 90};

struct Bench {
	std::array<std::uint8_t, formats::kBallCapsules * formats::kDesignBytes> capsules{};
	std::array<std::uint8_t, formats::kSealKinds> counts{};
	std::vector<sim::battle::Battler> party{{.personality = 10}, {.personality = 11}, {.personality = 12}};
	std::vector<HeldCapsule> held;

	Bench() {
		std::ranges::copy(kTwo, capsules.begin());
		std::ranges::copy(kOne, capsules.begin() + 3 * formats::kDesignBytes);
		counts[0] = 3;
		counts[4] = 99;
	}
	[[nodiscard]] CapsuleDesign design(std::size_t n) const { return capsules::designOf(capsules, n); }
	[[nodiscard]] std::optional<std::size_t> holder(std::size_t n) const { return capsules::holderOf(held, party, n); }
};

void members() {
	Bench b;
	capsules::set(b.held, b.party, 2, b.capsules, 0);
	PT_CHECK(b.holder(0) == 2u && b.held == std::vector<HeldCapsule>({{12, 1, kTwo}}));
	capsules::set(b.held, b.party, 1, b.capsules, 3);
	// SHIFT: the designs and the numbers change places, the members' own designs do not.
	capsules::shift(b.capsules, b.held, b.party, 0, 3);
	PT_CHECK(b.design(0) == kOne && b.design(3) == kTwo && b.holder(0) == 1u && b.holder(3) == 2u);
	PT_CHECK(b.held[0].design == kTwo && b.held[1].design == kOne);
	capsules::shift(b.capsules, b.held, b.party, 0, 0);
	PT_CHECK(b.design(0) == kOne && b.holder(0) == 1u);
	// Another capsule for a member that has one; REMOVE keeps the design.
	capsules::set(b.held, b.party, 1, b.capsules, 3);
	PT_CHECK(!b.holder(0) && b.holder(3) == 2u);  // the later of two
	capsules::remove(b.held, b.party, 3);
	PT_CHECK(b.held[0].number == 0 && b.held[0].design == kTwo && b.holder(3) == 1u);
	// One that left the party takes its entry with it.
	b.party[1].personality = 13;
	capsules::set(b.held, b.party, 0, b.capsules, 0);
	PT_CHECK(b.held.size() == 2 && !b.holder(3));
	// A capsule without seals has no member once the editor opens.
	std::ranges::fill(b.capsules, std::uint8_t{0});
	capsules::tidy(b.capsules, b.held);
	PT_CHECK(!b.holder(0));
}

void seals() {
	Bench b;
	capsules::set(b.held, b.party, 0, b.capsules, 0);
	capsules::Edit e = capsules::edit(b.capsules, 0);
	PT_CHECK(capsules::takeNew(e, b.counts, 2, {20, 20}) == Taken::NoneLeft);
	PT_CHECK(capsules::takeNew(e, b.counts, 0, {20, 20}) == Taken::NoneLeft);
	PT_CHECK(capsules::takeNew(e, b.counts, 255, {20, 20}) == Taken::NoneLeft);
	PT_CHECK(capsules::takeNew(e, b.counts, 5, {76, 23}) == Taken::Yes && b.counts[4] == 98);
	capsules::move(e, 2, {201, 81});
	PT_CHECK(capsules::letGo(e, b.counts, 2) && b.counts[4] == 98);
	// CONFIRM leaves the places as they are; the grid's next step sorts them, the member's own stays.
	const CapsuleDesign placed{1, 190, 70, 50, 170, 60, 5, 201, 81}, sorted{5, 201, 81, 1, 190, 70, 50, 170, 60};
	capsules::confirm(e, b.capsules, b.held, b.party);
	PT_CHECK(b.design(0) == placed && b.held[0].design == placed);
	capsules::sort(e, b.capsules);
	PT_CHECK(b.design(0) == sorted && b.held[0].design == placed);
	// The seal in front is taken where two overlap; 60 pixels from the middle stays, 61 goes back.
	e = capsules::edit(b.capsules, 0);
	PT_CHECK(capsules::takePlaced(e, {195, 75}) == 0u && capsules::takePlaced(e, {185, 65}) == 1u);
	PT_CHECK(capsules::takePlaced(e, {195, 75}) == 1u && !capsules::takePlaced(e, {10, 10}));
	capsules::move(e, 1, {250, 70});
	PT_CHECK(capsules::letGo(e, b.counts, 1) && b.counts[0] == 3);
	capsules::move(e, 1, {251, 70});
	PT_CHECK(!capsules::letGo(e, b.counts, 1) && b.counts[0] == 4);
	// Off the screen's edges a place still fits its bytes.
	capsules::move(e, 0, {-5, 500});
	PT_CHECK(!capsules::letGo(e, b.counts, 0) && b.counts[4] == 99);
	PT_CHECK(capsules::takePlaced(e, {170, 60}) == 2u);
	capsules::move(e, 2, {0, 0});
	PT_CHECK(!capsules::letGo(e, b.counts, 2) && capsules::bare(e.design));
	capsules::confirm(e, b.capsules, b.held, b.party);
	PT_CHECK(!b.holder(0) && capsules::bare(b.design(0)));
	// Eight seals and no more; a full case takes no hundredth.
	b.counts[4] = 9;
	for (std::size_t n = 0; n < formats::kCapsuleSeals; ++n) {
		PT_CHECK(capsules::takeNew(e, b.counts, 5, {190, 70}) == Taken::Yes);
	}
	PT_CHECK(capsules::takeNew(e, b.counts, 5, {190, 70}) == Taken::NoRoom && b.counts[4] == 1);
	b.counts[4] = 99;
	capsules::move(e, 0, {0, 0});
	PT_CHECK(!capsules::letGo(e, b.counts, 0) && b.counts[4] == 99);
}

void saved() {
	formats::PartyMember with, strange, none;
	with.personality = 10;
	with.battle[formats::kHeldCapsuleAt] = 4;
	std::ranges::copy(kOne, with.battle.begin() + formats::kHeldDesignAt);
	strange.personality = 11;
	strange.battle[formats::kHeldCapsuleAt] = 13;
	none.personality = 12;
	PT_CHECK(capsules::startHeld(std::vector{with, strange, none}) == std::vector<HeldCapsule>({{10, 4, kOne}}));

	script::ScriptState s;
	s.heldCapsules = {{10, 4, kOne}, {11, 0, kTwo}};
	const auto back = script::load(script::save(s));
	PT_CHECK(back && back->heldCapsules == s.heldCapsules);
	s.heldCapsules[0].number = 13;
	PT_CHECK(!script::load(script::save(s)));
	s.heldCapsules.assign(formats::kMostHeldCapsules + 1, {});
	PT_CHECK(!script::load(script::save(s)));
}

// With the player's ROM: every picture reads and draws; into PT_CAPSULE_PICTURES as PPMs, to compare with the game's.
void pictures(const rom::Image &image) {
	const fs::Tree tree(image);
	auto party = apps::readPartyArt(tree);
	auto menu = apps::readMenuArt(tree);
	auto art = party ? apps::readCapsuleArt(tree, party->font.glyphs.size()) : std::unexpected(party.error());
	PT_CHECK(menu && art);
	if (!menu || !art)
		return;
	const std::vector<std::uint16_t> yes{0x143, 0x12F, 0x13D}, no{0x138, 0x139};
	const apps::CapsuleLook look{&*art, &*party, &*menu, &yes, &no};
	const Bench b;
	const capsules::Edit edit = capsules::edit(b.capsules, 0);
	apps::CapsuleGrid grid;
	grid.sealed[0] = true;
	grid.says = apps::CapsuleEntry::Which;
	apps::CapsuleGrid open = grid;
	open.sealed[3] = true;
	open.says = apps::CapsuleEntry::What;
	open.rows = {apps::CapsuleEntry::Set, apps::CapsuleEntry::Edit, apps::CapsuleEntry::Shift, apps::CapsuleEntry::Quit};
	apps::CapsuleEditor editor;
	editor.edit = &edit;
	editor.cells = {1, 5, 50};
	editor.counts = {3, 99, 0};
	apps::CapsuleEditor asks = editor;
	asks.asks = std::uint8_t{0};
	const char *folder = std::getenv("PT_CAPSULE_PICTURES");
	std::vector<std::pair<std::string, render::Picture>> shown;
	constexpr std::uint32_t kCornerPictures = 9;
	for (std::uint32_t frames = 0; frames < kCornerPictures; ++frames) {  // the corners' marks, on their way out
		editor.frames = frames;
		shown.emplace_back("editor-" + std::to_string(frames), apps::capsuleEditorPicture(look, editor));
	}
	shown.emplace_back("grid", apps::capsuleGridPicture(look, grid));
	shown.emplace_back("menu", apps::capsuleGridPicture(look, open));
	shown.emplace_back("quit", apps::capsuleEditorPicture(look, asks));
	shown.emplace_back("stage", apps::capsuleStagePicture(look, nullptr, 0));
	for (const auto &[name, out] : shown) {
		PT_CHECK(out.extent.width == apps::kScreenWidth && out.extent.height == apps::kScreenHeight);
		if (folder == nullptr)
			continue;
		std::ofstream file(std::string(folder) + "/" + name + ".ppm", std::ios::binary);
		file << "P6 " << out.extent.width << " " << out.extent.height << " 255\n";
		for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes)
			file.write(reinterpret_cast<const char *>(&out.rgba[i]), render::kColorChannels);
	}
}

}  // namespace

int main() {
	members();
	seals();
	saved();
	if (const char *path = std::getenv("PT_ROM")) {
		const auto image = rom::Image::load(path);
		PT_CHECK(image.has_value());
		if (image)
			pictures(*image);
	}
	return test::finish("ball_capsules_test");
}
