// The flat pictures of docs/design/move-pictures.md, against places, sizes and light read from the game's objects by frame.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

#include "apps/move_pictures.h"
#include "rom_fixture.h"

using namespace pt;
using apps::FlatAim;
using apps::FlatKind;
using apps::FlatLight;
using apps::FlatShown;
using apps::MovePictures;
using formats::move_animation::Step;

namespace {

using Dots = std::array<std::int32_t, 2>;
constexpr FlatAim kPlayers{{64, 112}, {192, 48}, false}, kFoes{{192, 48}, {64, 112}, true};

FlatShown one(FlatKind kind, const FlatAim &aim, std::int32_t pass) {
	const auto shown = apps::flatsAt(kind, aim, pass);
	return shown.size() == 1 ? shown.front() : FlatShown{.at = {-1, -1}};
}
Dots at(FlatKind kind, const FlatAim &aim, std::int32_t pass) { return one(kind, aim, pass).at; }

// Kinesis's spoon and its two white ones, and Trick's cups.
void spoonsAndCups() {
	const auto places = [](FlatKind kind, const FlatAim &aim, std::int32_t pass) {
		std::vector<Dots> out;
		for (const FlatShown &s : apps::flatsAt(kind, aim, pass)) {
			out.push_back(s.at);
		}
		return out;
	};
	using Places = std::vector<Dots>;
	PT_CHECK(places(FlatKind::Spoons, kPlayers, 0) == (Places{{32, 113}}) && places(FlatKind::Spoons, kFoes, 0) == (Places{{223, 49}}));
	PT_CHECK(places(FlatKind::Spoons, kPlayers, 41) == (Places{{32, 113}, {69, 119}}) && places(FlatKind::Spoons, kFoes, 41) == (Places{{223, 49}, {186, 55}}));
	PT_CHECK(places(FlatKind::Spoons, kPlayers, 52) == (Places{{79, 119}, {39, 116}, {96, 112}}) && places(FlatKind::Spoons, kFoes, 52) == (Places{{176, 55}, {216, 52}, {160, 48}}));
	PT_CHECK(places(FlatKind::Spoons, kFoes, 71).size() == 3 && places(FlatKind::Spoons, kFoes, 72).size() == 2 && places(FlatKind::Spoons, kFoes, 80) == (Places{{191, 56}}));
	PT_CHECK(one(FlatKind::Spoons, kFoes, 0).light == (FlatLight{1, 16}) && one(FlatKind::Spoons, kFoes, 15).light == (FlatLight{16, 15}) && one(FlatKind::Spoons, kFoes, 30).light == (FlatLight{16, 0}));
	PT_CHECK(one(FlatKind::Spoons, kFoes, 175).light == (FlatLight{16, 0}) && one(FlatKind::Spoons, kFoes, 191).light == (FlatLight{15, 16}) && one(FlatKind::Spoons, kFoes, 206).light == (FlatLight{0, 16}));
	PT_CHECK(one(FlatKind::Spoons, kFoes, 123).time == 43 && one(FlatKind::Spoons, kFoes, 124).time == 44);
	PT_CHECK(apps::flatsAt(FlatKind::Cups, kPlayers, 46).empty() && places(FlatKind::Cups, kPlayers, 50) == (Places{{100, 106}, {180, 91}}));
	PT_CHECK(places(FlatKind::Cups, kPlayers, 51) == (Places{{108, 91}, {172, 104}}) && places(FlatKind::Cups, kPlayers, 55) == (Places{{140, 58}, {140, 138}}));
	PT_CHECK(places(FlatKind::Cups, kPlayers, 61) == (Places{{180, 90}, {100, 106}}) && places(FlatKind::Cups, kPlayers, 67) == (Places{{140, 138}, {140, 57}}));
	PT_CHECK(places(FlatKind::Cups, kPlayers, 74) == (Places{{100, 106}, {180, 88}}) && places(FlatKind::Cups, kPlayers, 84) == (Places{{180, 86}, {100, 106}}));
	PT_CHECK(places(FlatKind::Cups, kPlayers, 91) == (Places{{140, 56}, {140, 136}}) && places(FlatKind::Cups, kPlayers, 108) == (Places{{180, 85}, {100, 104}}));
	PT_CHECK(apps::flatsAt(FlatKind::Cups, kPlayers, 109)[0].light == (FlatLight{14, 2}) && apps::flatsAt(FlatKind::Cups, kPlayers, 117)[1].light == (FlatLight{0, 16}));
	PT_CHECK(apps::flatsAt(FlatKind::Cups, kPlayers, 47)[0].time == 1 && apps::flatsAt(FlatKind::Cups, kPlayers, 118).empty());
	PT_CHECK(apps::userAt(FlatKind::Cups, 1).high == 246 && apps::userAt(FlatKind::Cups, 10).high == 179 && apps::userAt(FlatKind::Cups, 13).high == 307 && apps::userAt(FlatKind::Cups, 18) == apps::FlatUser{.onFoot = true});
}

void walks() {
	PT_CHECK(at(FlatKind::Searches, kPlayers, 4) == (Dots{192, 48}) && at(FlatKind::Searches, kPlayers, 5) == (Dots{197, 53}));
	PT_CHECK(at(FlatKind::Searches, kFoes, 12) == (Dots{104, 152}) && at(FlatKind::Searches, kFoes, 26) == (Dots{104, 72}));
	PT_CHECK(at(FlatKind::Searches, kFoes, 40) == (Dots{24, 152}) && at(FlatKind::Searches, kFoes, 82) == (Dots{64, 112}));
	PT_CHECK(one(FlatKind::Searches, kFoes, 83).light == (FlatLight{15, 1}) && one(FlatKind::Searches, kFoes, 98).light == (FlatLight{0, 16}));
	PT_CHECK(at(FlatKind::Aims, kFoes, 0) == (Dots{24, 72}) && at(FlatKind::Aims, kFoes, 21) == (Dots{104, 152}));
	PT_CHECK(at(FlatKind::Aims, kFoes, 28) == (Dots{104, 72}) && at(FlatKind::Aims, kFoes, 35) == (Dots{24, 152}) && at(FlatKind::Aims, kFoes, 42) == (Dots{64, 112}));
	PT_CHECK(apps::flatsAt(FlatKind::Aims, kFoes, 63).empty() && !apps::flatsAt(FlatKind::Aims, kFoes, 68).empty());
	// Bonemerang, each way by both sides.
	PT_CHECK(apps::flatsAt(FlatKind::Returns, kPlayers, 7).empty() && at(FlatKind::Returns, kPlayers, 8) == (Dots{76, 105}));
	PT_CHECK(at(FlatKind::Returns, kPlayers, 13) == (Dots{140, 59}) && at(FlatKind::Returns, kFoes, 9) == (Dots{166, 61}));
	PT_CHECK(at(FlatKind::Returns, kFoes, 17) == (Dots{64, 119}) && at(FlatKind::Returns, kFoes, 28) == (Dots{192, 70}) && apps::flatsAt(FlatKind::Returns, kFoes, 29).empty());
}

void sizes() {
	// Of 256, from the inverse the game gives its objects: 492 and 213.
	const auto near = [](std::uint32_t size, int inverse) { return std::abs(static_cast<int>(size) - 65536 / inverse) <= 2; };
	PT_CHECK(near(one(FlatKind::Eyes, kFoes, 0).size, 492) && near(one(FlatKind::Eyes, kFoes, 15).size, 302) && near(one(FlatKind::Eyes, kFoes, 40).size, 213));
	PT_CHECK(at(FlatKind::Eyes, kFoes, 31) == (Dots{160, 78}) && at(FlatKind::Eyes, kPlayers, 31) == (Dots{96, 96}));
	PT_CHECK(one(FlatKind::Eyes, kFoes, 31).light == (FlatLight{16, 16}) && one(FlatKind::Eyes, kFoes, 35).light == (FlatLight{8, 15}));
	PT_CHECK(one(FlatKind::Eyes, kFoes, 39).light == (FlatLight{0, 16}));
	PT_CHECK(near(one(FlatKind::Stares, kFoes, 0).size, 186) && near(one(FlatKind::Stares, kFoes, 20).size, 170) && near(one(FlatKind::Stares, kFoes, 22).size, 428));
	PT_CHECK(near(one(FlatKind::Stares, kFoes, 34).size, 642) && near(one(FlatKind::Stares, kFoes, 43).size, 1285) && one(FlatKind::Stares, kFoes, 51).size == 256);
	PT_CHECK(one(FlatKind::Stares, kFoes, 51).light == (FlatLight{4, 12}) && one(FlatKind::Stares, kFoes, 119).light == (FlatLight{0, 16}));
	// The user's height, as its record in memory has it.
	constexpr std::array<std::uint32_t, 27> kHigh{256, 266, 277, 288, 298, 309, 320, 330, 341, 352, 362, 373, 384, 384,
												  373, 362, 351, 341, 330, 319, 309, 298, 287, 277, 266, 255, 256};
	for (std::int32_t pass = 0; pass < static_cast<std::int32_t>(kHigh.size()); ++pass) {
		PT_CHECK(apps::userAt(FlatKind::Eyes, pass - 1).high == kHigh[static_cast<std::size_t>(pass)]);
	}
	PT_CHECK(apps::userAt(FlatKind::Eyes, -2) == apps::FlatUser{} && apps::userAt(FlatKind::Stares, 12) == apps::FlatUser{});
	PT_CHECK(apps::flashAt(FlatKind::Stares, 81) == 0 && apps::flashAt(FlatKind::Stares, 82) == 2 && apps::flashAt(FlatKind::Stares, 89) == 16);
	PT_CHECK(apps::flashAt(FlatKind::Stares, 96) == 2 && apps::flashAt(FlatKind::Stares, 97) == 0 && apps::flashAt(FlatKind::Eyes, 90) == 0);
	PT_CHECK(at(FlatKind::Swells, kPlayers, 0) == (Dots{216, 54}) && at(FlatKind::Swells, kPlayers, 13) == (Dots{168, 46}));
	PT_CHECK(at(FlatKind::Swells, kFoes, 0) == (Dots{40, 104}) && at(FlatKind::Swells, kFoes, 13) == (Dots{88, 96}) && one(FlatKind::Swells, kFoes, 10).size == 0);
}

// Fake Out's hands: their light; the sequence has the clap.
void claps() {
	PT_CHECK(one(FlatKind::Claps, kPlayers, 1).light == (FlatLight{2, 14}) && one(FlatKind::Claps, kPlayers, 8).light == (FlatLight{16, 0}));
	PT_CHECK(at(FlatKind::Claps, kPlayers, 15) == (Dots{192, 48}) && one(FlatKind::Claps, kPlayers, 16).time == 30);
	PT_CHECK(one(FlatKind::Claps, kFoes, 47).light == (FlatLight{14, 2}) && one(FlatKind::Claps, kFoes, 54).light == (FlatLight{0, 16}));
	PT_CHECK(at(FlatKind::Claps, kFoes, 20) == (Dots{64, 112}));
}

void wags() {
	PT_CHECK(at(FlatKind::Grows, kPlayers, 0) == (Dots{94, 121}) && at(FlatKind::Grows, kPlayers, 3) == (Dots{98, 117}) && at(FlatKind::Grows, kPlayers, 7) == (Dots{104, 112}));
	PT_CHECK(at(FlatKind::Grows, kFoes, 0) == (Dots{161, 57}) && at(FlatKind::Grows, kFoes, 9) == (Dots{154, 46}) && at(FlatKind::Grows, kFoes, 12) == (Dots{162, 43}));
	PT_CHECK(one(FlatKind::Grows, kFoes, 0).size == 53 && one(FlatKind::Grows, kFoes, 7).size == 256 && one(FlatKind::Grows, kFoes, 46).size == 24);
	PT_CHECK(one(FlatKind::Grows, kFoes, 12).turn == 7280 && one(FlatKind::Grows, kPlayers, 13).turn == -7280 && one(FlatKind::Grows, kFoes, 18).turn == 0);
}

void several() {
	const auto first = apps::flatsAt(FlatKind::Claws, kFoes, 9), both = apps::flatsAt(FlatKind::Claws, kFoes, 10);
	PT_CHECK(first.size() == 2 && first[0].mirrored && first[0].at == (Dots{32, 112}) && first[1].at == (Dots{32, 144}));
	PT_CHECK(both.size() == 4 && !both[2].mirrored && both[2].at == (Dots{96, 112}) && both[2].time == 1 && both[0].time == 11);
	const auto roots = apps::flatsAt(FlatKind::Roots, kFoes, 109);
	PT_CHECK(roots.size() == 4 && roots[0].at == (Dots{152, 88}) && roots[1].at == (Dots{224, 84}) && roots[2].at == (Dots{232, 88}) && roots[3].at == (Dots{160, 84}));
	PT_CHECK(roots[0].light == (FlatLight{13, 2}) && apps::flatsAt(FlatKind::Roots, kFoes, 107)[0].light == FlatLight{});
	PT_CHECK(one(FlatKind::Beckons, kFoes, 0).light == (FlatLight{2, 13}) && one(FlatKind::Beckons, kFoes, 13).light == (FlatLight{15, 0}));
	PT_CHECK(one(FlatKind::Beckons, kPlayers, 44).light == (FlatLight{14, 1}) && one(FlatKind::Beckons, kPlayers, 59).light == (FlatLight{0, 15}));
}

// Assist, Helping Hand, Baton Pass, String Shot and Follow Me.
void signs() {
	const auto all = [](FlatKind kind, std::int32_t pass) { return apps::flatsAt(kind, kPlayers, pass); };
	const auto has = [](const std::vector<FlatShown> &in, Dots at) { return std::ranges::contains(in, at, &FlatShown::at); };
	PT_CHECK(all(FlatKind::Paws, 2).empty() && all(FlatKind::Paws, 3).size() == 1 && one(FlatKind::Paws, kPlayers, 5).size == 308 && all(FlatKind::Paws, 20).size() == 12);
	PT_CHECK(all(FlatKind::Paws, 32) == apps::flatsAt(FlatKind::Paws, kFoes, 32) && has(all(FlatKind::Paws, 32), {48, 63}) && has(all(FlatKind::Paws, 32), {197, 111}));
	PT_CHECK(has(all(FlatKind::Paws, 33), {39, 65}) && has(all(FlatKind::Paws, 33), {65, 71}) && has(all(FlatKind::Paws, 34), {173, 97}) && has(all(FlatKind::Paws, 42), {221, 152}));
	PT_CHECK(has(all(FlatKind::Paws, 49), {0, 0}) && all(FlatKind::Paws, 50).empty());

	const auto hands = [&](std::int32_t pass) {
		const auto shown = all(FlatKind::Hands, pass);
		return shown.size() == 2 ? std::array{shown[0].at, shown[1].at} : std::array<Dots, 2>{};
	};
	using Two = std::array<Dots, 2>;
	PT_CHECK(hands(0) == (Two{{{80, 50}, {180, 100}}}) && hands(16) == (Two{{{88, 56}, {171, 96}}}) && hands(20) == (Two{{{120, 80}, {135, 80}}}) && hands(21) == Two{});
	PT_CHECK(hands(23) == (Two{{{168, 56}, {91, 96}}}) && hands(27) == (Two{{{120, 80}, {135, 80}}}) && hands(28) == Two{} && hands(34) == (Two{{{120, 80}, {135, 80}}}));
	PT_CHECK(hands(37) == (Two{{{109, 80}, {146, 80}}}) && hands(55) == (Two{{{87, 80}, {168, 80}}}) && all(FlatKind::Hands, 56).empty());
	PT_CHECK(all(FlatKind::Hands, 0)[0].light == (FlatLight{2, 13}) && all(FlatKind::Hands, 39)[1].light == (FlatLight{15, 0}) && all(FlatKind::Hands, 40)[1].light == (FlatLight{14, 1}));
	PT_CHECK(all(FlatKind::Hands, 6)[0].time == 0 && all(FlatKind::Hands, 7)[0].time == 22 && all(FlatKind::Hands, 0)[0].mirrored && !all(FlatKind::Hands, 22)[0].mirrored);

	PT_CHECK(one(FlatKind::Ball, kPlayers, 3).time == 6 && one(FlatKind::Ball, kPlayers, 43).sequence == 1 && one(FlatKind::Ball, kPlayers, 49).time == 6);
	PT_CHECK(at(FlatKind::Ball, kPlayers, 87) == (Dots{64, 112}) && at(FlatKind::Ball, kPlayers, 88) == (Dots{64, 98}) && at(FlatKind::Ball, kPlayers, 95) == (Dots{64, 0}));
	PT_CHECK(apps::userAt(FlatKind::Ball, 34) == apps::FlatUser{} && apps::userAt(FlatKind::Ball, 35) == (apps::FlatUser{.wide = 224, .high = 224, .up = 1}));
	PT_CHECK(!apps::userAt(FlatKind::Ball, 41).gone && apps::userAt(FlatKind::Ball, 42).gone);

	constexpr Dots kLow{64, 144}, kMid{64, 140}, kHigh{64, 136};
	const auto seen = [&](std::int32_t pass) {
		const auto shown = apps::flatsAt(FlatKind::String, kFoes, pass);
		return std::array{has(shown, kLow), has(shown, kMid), has(shown, kHigh)};
	};
	using Three = std::array<bool, 3>;
	PT_CHECK(seen(7) == Three{} && seen(8) == (Three{true, false, false}) && seen(10) == Three{} && seen(12) == (Three{true, true, false}) && seen(14) == (Three{false, true, false}));
	PT_CHECK(seen(19) == (Three{false, false, true}) && seen(20) == (Three{true, true, true}) && seen(25) == (Three{true, false, true}) && seen(35) == Three{} && seen(44) == (Three{true, true, true}));
	PT_CHECK(all(FlatKind::String, 45)[0].size == 256 && all(FlatKind::String, 46)[0].size == 246 && all(FlatKind::String, 60)[2].size == 152 && all(FlatKind::String, 60)[2].high == 256);
	PT_CHECK(all(FlatKind::String, 99)[0].light == (FlatLight{15, 0}) && all(FlatKind::String, 100)[0].light == (FlatLight{14, 1}) && all(FlatKind::String, 114)[0].light == (FlatLight{0, 15}));

	PT_CHECK(at(FlatKind::Points, kPlayers, 0) == (Dots{69, 124}) && at(FlatKind::Points, kPlayers, 9) == (Dots{105, 124}) && at(FlatKind::Points, kPlayers, 15) == (Dots{88, 124}));
	PT_CHECK(at(FlatKind::Points, kPlayers, 20) == (Dots{64, 124}) && at(FlatKind::Points, kPlayers, 30) == (Dots{23, 124}) && at(FlatKind::Points, kPlayers, 41) == (Dots{64, 124}));
	PT_CHECK(!one(FlatKind::Points, kPlayers, 9).behind && one(FlatKind::Points, kFoes, 10).behind && one(FlatKind::Points, kFoes, 30).behind && !one(FlatKind::Points, kPlayers, 31).behind);
	PT_CHECK(at(FlatKind::Points, kPlayers, 46) == (Dots{69, 128}) && one(FlatKind::Points, kPlayers, 46).turn == 3641 && at(FlatKind::Points, kPlayers, 51) == (Dots{58, 122}));
	PT_CHECK(at(FlatKind::Points, kFoes, 4) == (Dots{216, 60}) && one(FlatKind::Points, kFoes, 4).sequence == 1 && one(FlatKind::Points, kFoes, 71).turn == 0);
}

// Torment, Grudge and Fissure.
void rounds() {
	const auto all = [](FlatKind kind, std::int32_t pass) { return apps::flatsAt(kind, kPlayers, pass); };
	PT_CHECK(one(FlatKind::Bubbles, kPlayers, 0).at == (Dots{112, 120}) && one(FlatKind::Bubbles, kFoes, 0).at == (Dots{240, 70}) && one(FlatKind::Bubbles, kPlayers, 0).time == 55);
	const auto later = all(FlatKind::Bubbles, 75);
	PT_CHECK(later.size() == 6 && later[1].at == (Dots{16, 120}) && later[2].at == (Dots{105, 97}) && later[5].at == (Dots{40, 79}) && later[2].mirrored && !later[5].mirrored);
	PT_CHECK(one(FlatKind::Bubbles, kPlayers, 9).sequence == 1 && one(FlatKind::Bubbles, kPlayers, 11).time == 4 && later[5].time == 63 && later[0].sequence == 1);
	PT_CHECK(all(FlatKind::Bubbles, 82)[0].sequence == 0 && all(FlatKind::Bubbles, 82)[5].time == 55 && all(FlatKind::Bubbles, 88).empty());

	const auto user = [](std::int32_t pass) { return apps::userAt(FlatKind::Bubbles, pass); };
	PT_CHECK(user(-1) == apps::FlatUser{} && user(1) == (apps::FlatUser{.wide = 243, .high = 230, .onFoot = true}) && user(24).high == 384 && user(8) == apps::FlatUser{} && user(82) == apps::FlatUser{});

	const auto near = [&](std::int32_t pass, std::size_t n, Dots at, bool behind) {
		const auto shown = all(FlatKind::Flames, pass);
		return shown.size() == 6 && shown[n].at == at && shown[n].behind == behind;
	};
	const auto foes = apps::flatsAt(FlatKind::Flames, kFoes, 0);  // the other way round, lower under its middle
	constexpr std::array<Dots, 6> kFoesFlames{{{150, 60}, {195, 66}, {236, 76}, {233, 79}, {188, 73}, {147, 63}}};
	for (std::size_t n = 0; n < kFoesFlames.size(); ++n) {
		PT_CHECK(foes.size() == kFoesFlames.size() && foes[n].at == kFoesFlames[n] && foes[n].behind == (n >= 3));
	}
	PT_CHECK(near(0, 0, {105, 110}, false) && near(0, 1, {60, 116}, false) && near(0, 2, {19, 126}, false) && near(0, 3, {22, 129}, true) && near(0, 5, {108, 113}, true));
	PT_CHECK(near(10, 0, {80, 129}, false) && near(47, 0, {20, 128}, true) && near(51, 0, {20, 128}, true) && near(51, 5, {20, 128}, false));
	PT_CHECK(all(FlatKind::Flames, 0)[2].light == (FlatLight{2, 13}) && all(FlatKind::Flames, 30)[2].light == (FlatLight{16, 0}) && all(FlatKind::Flames, 49)[2].light == (FlatLight{1, 15}));
	PT_CHECK(at(FlatKind::Crack, kPlayers, 20) == (Dots{192, 32}) && one(FlatKind::Crack, kPlayers, 20).behind && all(FlatKind::Crack, 114).empty());
}

std::shared_ptr<const apps::FlatArt> art() {
	apps::FlatArt out;
	for (int n = 0; n < 2; ++n) {
		out.cells.push_back(std::make_shared<const formats::Image>(formats::Image{1, 1, {255, 0, 0, 255}}));
	}
	formats::g2d::Sequence held, round, empty;
	held.mode = 1;
	round.mode = 2;
	for (const std::uint16_t cell : std::array<std::uint16_t, 3>{0, 1, 9}) {
		held.frames.push_back({.element = {.cell = cell}, .duration = 2});
		round.frames.push_back({.element = {.cell = cell}, .duration = 1});
	}
	out.animations.sequences = {held, round, empty};
	return std::make_shared<const apps::FlatArt>(std::move(out));
}

void sequences() {
	const auto of = art();
	const auto cell = [&](std::size_t sequence, std::int32_t time) { return apps::cellAt(of->animations, sequence, time); };
	PT_CHECK(cell(0, 0) == 0u && cell(0, 1) == 0u && cell(0, 2) == 1u && cell(0, 5) == 9u && cell(0, 500) == 9u);
	PT_CHECK(cell(1, 2) == 9u && cell(1, 3) == 0u && !cell(2, 0) && !cell(3, 0) && !cell(0, -1));
}

// A script waits for its 78, whether or not its files are at hand, and a cell that is not there is not drawn.
void plays() {
	const std::vector<std::int32_t> words{0, 9, 1, 2, 3, 4, 1, 1, 0, 0, 0};
	const std::vector<Step> script{{73, {0, 1, 1, 1, 1, 1, 0, 0}}, {74, {0, 1}}, {78, words}, {1, {}}, {80, {0}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && MovePictures::flatsOf(script) == (std::vector<apps::FlatFiles>{{1, 2, 3, 4}}));
	for (const auto &[n, bad] : {std::pair{0, 1}, std::pair{1, 5}, std::pair{1, -9}, std::pair{2, -1}, std::pair{5, 65536}}) {
		auto other = script;
		other[2].operands[static_cast<std::size_t>(n)] = bad;
		PT_CHECK(!MovePictures::whole(other) && MovePictures::flatsOf(other).empty());
	}
	auto brief = script;
	brief[2].operands.resize(5);
	PT_CHECK(!MovePictures::whole(brief));
	for (const bool there : {false, true}) {
		apps::MoveUse use;
		use.middles = {{{64, 112}, {192, 48}}};
		if (there) {
			use.flats[{1, 2, 3, 4}] = art();
		}
		MovePictures p(script, {}, use);
		std::vector<std::size_t> seen;
		int frames = 0;
		for (; !p.ended() && frames < 400; ++frames) {
			p.frame();
			seen.push_back(p.flats().size());
		}
		PT_CHECK(frames / 2 >= apps::flatPasses(FlatKind::Aims) && frames / 2 <= apps::flatPasses(FlatKind::Aims) + 1);
		PT_CHECK(seen[3] == 0 && seen[6] == (there ? 1u : 0u) && seen[134] == 0 && seen.back() == 0);
	}
}

}  // namespace

// Task 49's wave: behind the player's Pokémon, before a foe's; no 78 has it.
void wave() {
	using apps::FlatKind;
	const auto at = [](bool foe, std::int32_t pass) { return apps::flatsAt(FlatKind::Wave, {.user = {64, 112}, .target = {192, 48}, .foe = foe}, pass).at(0); };
	PT_CHECK(!apps::flatKindOf(static_cast<std::int32_t>(FlatKind::Wave)));
	PT_CHECK(at(false, 0).size == 256 && at(false, 0).high == 12 && at(false, 0).light == (apps::FlatLight{1, 16}) && at(false, 0).behind);
	PT_CHECK(at(false, 12).size == 153 && at(false, 12).high == 384 && at(false, 12) == at(false, 16) && at(false, 16).light == (apps::FlatLight{12, 16}));
	PT_CHECK(at(false, 29).size == 385 && at(false, 29).high == 24 && at(false, 29).light.own == 0 && apps::flatsAt(FlatKind::Wave, {}, 31).empty());
	PT_CHECK(!at(true, 3).behind && at(false, 12).at == (std::array<std::int32_t, 2>{76, 108}) && at(true, 12).at == (std::array<std::int32_t, 2>{16, 116}) && at(true, 0).sequence == 1);
}

int main() {
	wave();
	walks();
	spoonsAndCups();
	sizes();
	wags();
	claps();
	several();
	signs();
	rounds();
	sequences();
	plays();
	return test::finish("move_pictures_flat_test");
}
