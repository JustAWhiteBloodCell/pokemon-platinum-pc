// Sounds' lengths and the party's, the bag's and the save's values the scripts and the field read.

#include "apps/play.h"
#include "apps/play_frontier.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <numeric>
#include <set>

#include "apps/pt_zone_draw.h"
#include "assets/zone_people.h"
#include "formats/gamescript.h"
#include "formats/sound.h"
#include "formats/species.h"
#include "rom/bytes.h"
#include "script/looks.h"
#include "script/score.h"
#include "script/shop.h"
#include "sim/battle/party.h"
#include "sim/eggs.h"
#include "sim/mart.h"
#include "sim/medicine.h"
#include "sim/new_game.h"
#include "sim/options.h"
#include "sim/trade.h"
#include "apps/play_parts.h"

namespace pt::apps {

using rom::Error;
using rom::Result;
using namespace parts;

rom::Result<SoundLengths> soundLengths(const fs::Tree &tree) {
	auto data = tree.file("data/sound/pl_sound_data.sdat");
	if (!data) {
		return std::unexpected(Error{"the sound archive: " + data.error().message});
	}
	auto archive = formats::sound::Archive::read(*data);
	if (!archive) {
		return std::unexpected(Error{"the sound archive: " + archive.error().message});
	}
	// Each sound and cry is walked once, when first asked for: a sequence that loops takes a while to be found endless.
	struct Lengths {
		formats::sound::Archive archive;
		std::map<std::uint16_t, std::optional<script::SoundLength>> sounds, cries;
	};
	auto lengths = std::make_shared<Lengths>(Lengths{std::move(*archive), {}, {}});
	const auto measure = [lengths](std::size_t n, const formats::sound::NoteCycles &waves)
		-> rom::Result<std::optional<script::SoundLength>> {
		const auto &infos = lengths->archive.sequences();
		if (n >= infos.size() || !infos[n]) {
			return std::nullopt;
		}
		auto file = lengths->archive.file(infos[n]->file);
		auto sequence = file ? formats::sound::readSequence(*file) : std::unexpected(file.error());
		auto updates = sequence ? formats::sound::updatesToEnd(*sequence, waves) : std::unexpected(sequence.error());
		if (!updates) {
			return std::unexpected(Error{std::format("sound {}: {}", n, updates.error().message)});
		}
		return script::SoundLength{infos[n]->player, *updates};
	};
	const auto cached = [](auto &known, std::uint16_t key, auto &&make) -> rom::Result<std::optional<script::SoundLength>> {
		if (auto found = known.find(key); found != known.end()) {
			return found->second;
		}
		auto made = make();
		if (made) {
			known.emplace(key, *made);
		}
		return made;
	};
	SoundLengths out;
	out.sounds = [lengths, measure, cached](std::uint16_t n) {
		return cached(lengths->sounds, n, [&] { return measure(n, {}); });
	};
	out.cries = [lengths, measure, cached](std::uint16_t species) {
		return cached(lengths->cries, species, [&] {
			return measure(formats::sound::crySequence,
						   formats::sound::waveCycles(lengths->archive, formats::sound::cryBank(species)));
		});
	};
	return out;
}

namespace {

// Bit X when party member X is in `saved` by personality and `marked` says so of its entry.
template <class Marked>
std::uint8_t savedSlots(std::span<const sim::battle::Battler> party, std::span<const formats::PartyMember> saved,
						Marked marked) {
	std::uint8_t out = 0;
	for (std::size_t slot = 0; slot < party.size(); ++slot) {
		const auto found = std::ranges::find(saved, party[slot].personality, &formats::PartyMember::personality);
		if (found != saved.end() && marked(*found)) {
			out = static_cast<std::uint8_t>(out | 1u << slot);
		}
	}
	return out;
}

}  // namespace

MemberOrigin memberOrigin(const sim::battle::Battler &member, std::span<const sim::wild::Catch> caught,
						  std::span<const formats::PartyMember> saved) {
	// Section D's egg place and ball, and section B's own egg place where D's is "far away" (saves.md, Party entry).
	constexpr std::size_t kEggPlaceAt = 0x16, kBallAt = 0x1B, kOwnEggPlaceAt = 0x1C;
	constexpr std::uint16_t kFarAwayPlace = 3002;
	if (const auto k = std::ranges::find(caught, member.personality, &sim::wild::Catch::personality);
		k != caught.end()) {
		return {k->ball, k->eggPlace.value_or(0)};
	}
	const auto found = std::ranges::find(saved, member.personality, &formats::PartyMember::personality);
	if (found == saved.end()) {
		return {};
	}
	const auto &d = found->section(3);
	const auto &b = found->section(1);
	std::uint16_t eggPlace = rom::le16(d, kEggPlaceAt);
	if (const std::uint16_t own = rom::le16(b, kOwnEggPlaceAt); eggPlace == kFarAwayPlace && own != 0) {
		eggPlace = own;
	}
	return {d[kBallAt], eggPlace};
}

std::uint8_t friendshipAfter(const sim::battle::Battler &member, std::uint8_t amount, MemberOrigin origin,
							 std::uint8_t place, std::span<const std::array<std::uint8_t, 2>> holds) {
	constexpr std::uint8_t kSootheBell = 0x35;  // its hold effect (script-commands/400-499.md, Command 442)
	constexpr unsigned kSoothePercent = 150, kPercent = 100;
	constexpr std::uint16_t kLuxuryBall = 11;
	unsigned gain = amount;
	if (member.item < holds.size() && holds[member.item][0] == kSootheBell) {
		gain = gain * kSoothePercent / kPercent;
	}
	gain += origin.ball == kLuxuryBall ? 1 : 0;
	gain += origin.eggPlace != 0 && origin.eggPlace == place ? 1 : 0;
	return static_cast<std::uint8_t>(
		std::min<unsigned>(member.friendship + gain, std::numeric_limits<std::uint8_t>::max()));
}

std::uint8_t partyEventSlots(std::span<const sim::battle::Battler> party, std::span<const formats::PartyMember> saved) {
	constexpr std::size_t kEventAt = 0x18;  // section B (script-commands/800-899.md, Command 811)
	constexpr std::uint8_t kEventBit = 0x01;
	return savedSlots(party, saved,
					  [](const formats::PartyMember &m) { return (m.section(1)[kEventAt] & kEventBit) != 0; });
}

std::vector<std::array<std::uint32_t, 3>> partyRibbonWords(std::span<const sim::battle::Battler> party,
															 std::span<const formats::PartyMember> saved,
															 std::span<const script::RibbonKept> kept) {
	std::vector<std::array<std::uint32_t, 3>> out;
	for (const sim::battle::Battler &member : party) {
		std::array<std::uint32_t, 3> words{};
		const auto found = std::ranges::find(saved, member.personality, &formats::PartyMember::personality);
		for (std::size_t r = 0; r < kRibbonWords.size() && found != saved.end(); ++r) {
			const auto &bytes = found->section(kRibbonWords[r].first);
			for (std::size_t b = 0; b < sizeof(std::uint32_t); ++b) {
				words[r] |= static_cast<std::uint32_t>(bytes[kRibbonWords[r].second + b]) << (8 * b);
			}
		}
		for (const script::RibbonKept &k : kept) {
			if (const auto bit = script::ribbonBit(k.field); bit && k.personality == member.personality) {
				words[bit->run] |= 1u << bit->bit;
			}
		}
		out.push_back(words);
	}
	return out;
}

std::uint8_t partyRibbonCount(std::span<const sim::battle::Battler> party, std::span<const formats::PartyMember> saved) {
	// Each run of ribbon bits: the section (A 0, B 1, C 2), the u32's offset in it, and the bits that are ribbons.
	struct Ribbons {
		std::size_t section;
		std::size_t at;
		std::uint32_t bits;
	};
	constexpr std::array<Ribbons, 3> kRibbons{{{0, 0x1C, 0x0FFFFFFFu}, {1, 0x14, 0xFFFFFFFFu}, {2, 0x18, 0x000FFFFFu}}};
	std::array<std::uint32_t, kRibbons.size()> held{};
	for (const sim::battle::Battler &member : party) {
		const auto found = std::ranges::find(saved, member.personality, &formats::PartyMember::personality);
		if (member.egg || found == saved.end()) {
			continue;
		}
		for (std::size_t r = 0; r < kRibbons.size(); ++r) {
			const auto &bytes = found->section(kRibbons[r].section);
			std::uint32_t word = 0;
			for (std::size_t b = 0; b < sizeof word; ++b) {
				word |= static_cast<std::uint32_t>(bytes[kRibbons[r].at + b]) << (8 * b);
			}
			held[r] |= word & kRibbons[r].bits;
		}
	}
	int count = 0;
	for (const std::uint32_t h : held) {
		count += std::popcount(h);
	}
	return static_cast<std::uint8_t>(count);
}

std::uint8_t partyBadSlots(std::span<const sim::battle::Battler> party, std::span<const formats::PartyMember> saved) {
	constexpr std::uint16_t kBadBit = 0x04;  // the entry's word at + 4 (script-commands/600-699.md, Command 695)
	return savedSlots(party, saved, [](const formats::PartyMember &m) { return (m.flags & kBadBit) != 0; });
}

std::vector<std::uint16_t> paddedDigits(const script::BufferNumber &number) {
	constexpr std::uint16_t kDigitZero = 0x121, kSpace = 0x1E2;  // the font's '0' and space (text.md, Characters)
	constexpr std::uint32_t kBase = 10;
	std::vector<std::uint16_t> out;
	std::uint32_t value = number.value;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(kDigitZero + value % kBase));
		value /= kBase;
	} while (value != 0);
	if (number.pad != script::NumberPad::None && out.size() < number.digits) {
		const std::uint16_t fill = number.pad == script::NumberPad::Spaces ? kSpace : kDigitZero;
		out.insert(out.begin(), number.digits - out.size(), fill);
	}
	return out;
}

namespace {

// 634's trip (script-commands/200-299.md, Commands 278 and 634), as measured in tools/harness/menu_lighthouse_view.py:
// the view's zone, tile and flag, the lighthouse's zone it goes back to, and the sound of each wipe.
constexpr std::uint16_t kViewZone = 172, kViewX = 847, kViewZ = 561, kLighthouseZone = 164, kViewFlag = 0x97C;
constexpr std::uint16_t kWipeSound = 0x679;
// Frames since the screen opened: the flag set, the warp, the wipe in, and from when A or B is taken.
constexpr std::uint16_t kViewFlagSet = 20, kViewWarp = 24, kViewWipeIn = 83, kViewKeyFrom = 98;
// Frames since the key: the wipe out, the flag cleared, the warp back, the fade in and the close.
constexpr std::uint16_t kViewWipeOut = 3, kViewFlagCleared = 27, kViewWarpBack = 29, kViewFadeIn = 94, kViewEnd = 104;
// The fades go in 6 steps of 2 frames; the wipes (a pattern, drawn as a fade) take 16 frames.
constexpr std::uint16_t kViewFadeSteps = 6, kViewWipeSteps = 8, kViewStepFrames = 1;

script::Fade viewFade(bool in, std::uint16_t steps) { return script::Fade{in, false, steps, kViewStepFrames, 0}; }

}  // namespace

rom::Result<void> stepLighthouseView(const sim::FieldState &state, script::ScriptState &scripts, std::uint16_t pressed) {
	if (scripts.screen != script::Screen::Unnamed634) {
		scripts.lighthouseView.reset();
		return {};
	}
	if (!scripts.lighthouseView) {
		scripts.lighthouseView = script::LighthouseView{static_cast<std::uint16_t>(state.x), static_cast<std::uint16_t>(state.z)};
		scripts.fade = viewFade(false, kViewFadeSteps);
		return {};
	}
	script::LighthouseView &view = *scripts.lighthouseView;
	const std::uint16_t frame = scripts.screenFrames;
	auto flag = [&](bool on) -> rom::Result<void> {
		if (auto set = script::setFlag(scripts, kViewFlag, on); !set) {
			return std::unexpected(Error{set.error().message});
		}
		return {};
	};
	if (!view.keyTaken) {
		if (frame == kViewFlagSet) {
			return flag(true);
		}
		if (frame == kViewWarp) {
			scripts.warpTo = script::WarpTo{kViewZone, kViewX, kViewZ, static_cast<std::uint8_t>(sim::Facing::Down)};
		} else if (frame == kViewWipeIn) {
			scripts.sounds.push_back(kWipeSound);
			scripts.fade = viewFade(true, kViewWipeSteps);
		} else if (frame >= kViewKeyFrom) {
			// From here screenFrames counts from the key; until it, it is held.
			view.keyTaken = (pressed & (script::pad::a | script::pad::b)) != 0;
			scripts.screenFrames = view.keyTaken ? 0 : kViewKeyFrom;
		}
		return {};
	}
	if (frame == kViewWipeOut) {
		scripts.sounds.push_back(kWipeSound);
		scripts.fade = viewFade(false, kViewWipeSteps);
	} else if (frame == kViewFlagCleared) {
		return flag(false);
	} else if (frame == kViewWarpBack) {
		scripts.warpTo = script::WarpTo{kLighthouseZone, view.x, view.z, static_cast<std::uint8_t>(sim::Facing::Up)};
	} else if (frame == kViewFadeIn) {
		scripts.fade = viewFade(true, kViewFadeSteps);
	} else if (frame >= kViewEnd) {
		scripts.screen.reset();
		scripts.lighthouseView.reset();
	}
	return {};
}

void stepLegendScene(script::ScriptState &scripts, const sim::LegendTargets &targets, std::uint32_t fieldSeed, bool taken) {
	if (scripts.screen != script::Screen::Legend) {
		scripts.legend.reset();
		return;
	}
	if (!scripts.legend) {
		scripts.legend.emplace();
	}
	const std::uint32_t before = scripts.fieldSeed.value_or(fieldSeed);
	sim::Lcg rng{before};
	const sim::LegendMusic music = sim::legendMusic(*scripts.legend);
	sim::LegendFrame now = sim::stepLegend(*scripts.legend, targets, rng, taken);
	const sim::LegendMusic next = sim::legendMusic(*scripts.legend);
	if (next != music && next.plays == sim::LegendMusic::Plays::Field) {
		script::zoneMusicStarts(scripts);  // the zone's, not 80's from before the scene
	}
	if (rng.state != before) {
		scripts.fieldSeed = rng.state;
	}
	if (now.closes) {
		scripts.message.reset();
		scripts.windowOpen = false;
	}
	if (now.prints) {
		scripts.message = script::Message{sim::kLegendBank, *now.prints};
		scripts.windowOpen = true;
	}
	scripts.cries.insert(scripts.cries.end(), now.cries.begin(), now.cries.end());
	if (now.ended) {
		scripts.screen.reset();
		scripts.legend.reset();
	}
}

bool resetToTitle(const script::ScriptState &scripts) { return scripts.screen == script::Screen::Reset; }

bool serveAtOnce(script::ScriptState &scripts) {
	if (scripts.towerRecord && scripts.towerRecord->a != 0) {
		scripts.towerRecord.reset();
	}
	using script::Screen;
	constexpr std::array kServed{Screen::Overlay121, Screen::Phrase,	Screen::PhraseWord, Screen::PhraseWords,
								 Screen::Autograph,	 Screen::GameClear, Screen::Hatch,		Screen::MoveLearn,
								 Screen::ContestStage, Screen::Boxes,	   Screen::Reset,		Screen::TownMapView,
								 Screen::MulchBag,	   Screen::BerryBag,	Screen::GroupName,
								 Screen::Geonet,	   Screen::ContestRecord, Screen::Unnamed634,
								 Screen::Legend,	   Screen::CardPick,	Screen::PhraseInterview,
								 Screen::Mailbox,	   Screen::HallOfFame, Screen::BallCapsules};
	// 171's screen is made for its five modes (docs/design/boxes.md); a mode past them closes at once.
	const bool boxesNotMade = scripts.screen == Screen::Boxes &&
							  scripts.screenWords[0] > static_cast<std::uint16_t>(apps::BoxMode::Compare);
	if (scripts.screen && (!std::ranges::contains(kServed, *scripts.screen) || boxesNotMade)) {
		// 800's swirl is drawn and the runner ends it; 782's, 579's, 580's, 299's, 428's and 548's are served
		// (closePhrase, closeAutograph, closeHatch, closeMoveLearn), 171's (closeBoxes), 170's (closeTownMapView) and
		// 376's (closeBagPick), 541's group name (nameGroup), 517's Geonet (closeGeonet) and 278's
		// contest record (closeContestRecord), 634's view (stepLighthouseView), 763's scene (stepLegendScene),
		// 738's scratch cards (closeScratchCards) and 165's interview (script::interview::step), 435's mailbox (closeMailbox) and
		// 177's records (closeHall), 169's capsules (Game::capsules);
		// 257's is played at once (Game::runScripts); 176's game clear and 477 2's reset are never left (Game::step;
		// the window goes to the title).
		scripts.screen.reset();
	}
	// 176's game clear (script-commands/100-199.md, Command 176): as its screen opens, the party is healed and the game
	// saved; that save adds the Hall of Fame entry (Game::saveBytes).
	if (scripts.screen == script::Screen::GameClear && scripts.screenFrames == 0) {
		scripts.heal = true;
		scripts.saveAsked = true;
	}
	return std::exchange(scripts.extraSaveAsked, false);
}

rom::Result<void> Game::closeScratchCards(const sim::scratch::Played &end) {
	if (scripts_.screen != script::Screen::CardPick || !scripts_.cardPrizes) {
		return std::unexpected(Error{"no scratch cards are open"});
	}
	for (std::size_t card = 0; card < end.prizes.size(); ++card) {
		scripts_.cardPrizes->items.at(card) = end.prizes[card].item;
		scripts_.cardPrizes->counts.at(card) = end.prizes[card].count;
	}
	wild_.field.state = end.seed;
	scripts_.screen.reset();
	return {};
}

std::uint16_t filledBoxSlots(const sim::wild::State &wild) {
	return static_cast<std::uint16_t>(std::ranges::count_if(wild.boxes.slots, sim::boxes::filled));
}

rom::Result<std::vector<script::FacilityMember>> facilityParty(std::span<const sim::battle::Battler> party,
																 const sim::battle::Data &data) {
	std::vector<script::FacilityMember> out;
	for (const sim::battle::Battler &member : party) {
		auto b = facilityCopy(member, data);
		if (!b) {
			return std::unexpected(b.error());
		}
		script::FacilityMember m{.species = b->species, .form = b->form, .level = b->level, .hp = b->hp,
								 .maxHp = b->maxHp, .moves = b->moves, .pp = b->pp, .status = b->status,
								 .item = b->item, .ability = b->ability, .egg = b->egg};
		for (std::size_t k = 0; k < m.moves.size(); ++k) {
			m.maxPp[k] = m.moves[k] != 0 && m.moves[k] < data.moves.size() ? sim::battle::mostPp(data.moves[m.moves[k]].pp, b->ppUps[k]) : 0;
		}
		out.push_back(m);
	}
	return out;
}

std::vector<std::array<std::uint8_t, script::kConditions>> partyConditions(const sim::wild::State &wild) {
	std::vector<std::array<std::uint8_t, script::kConditions>> out;
	for (const sim::battle::Battler &member : wild.party) {
		const auto traded = std::ranges::find(wild.traded, member.personality, &sim::trade::Traded::personality);
		out.push_back(traded == wild.traded.end() ? std::array<std::uint8_t, script::kConditions>{} : traded->contest);
	}
	return out;
}

rom::Result<std::vector<std::uint32_t>> doorModels(const rom::Image &image) {
	auto bytes = rom::codeAt(image, kDoorModelTable, kDoorModelCount * sizeof(std::uint32_t));
	if (!bytes) {
		return std::unexpected(Error{"the door models: " + bytes.error().message});
	}
	std::vector<std::uint32_t> out;
	for (std::uint32_t i = 0; i < kDoorModelCount; ++i) {
		out.push_back(rom::le32(*bytes, i * sizeof(std::uint32_t)));
	}
	return out;
}

std::uint32_t battleResult(sim::wild::Outcome outcome) {
	switch (outcome) {
	case sim::wild::Outcome::Won:
		return script::battleEnd::kWon;
	case sim::wild::Outcome::Lost:
		return script::battleEnd::kLost;
	case sim::wild::Outcome::Ran:
		return script::battleEnd::kRan;
	case sim::wild::Outcome::Caught:
		return script::battleEnd::kCaught;
	}
	return script::battleEnd::kWon;
}

WalkwayPlace walkwayPlace(const sim::WalkwayProp &prop, float rotation) {
	constexpr float kTile = 16, kHalfTile = kTile / 2;
	constexpr float kQuarterTurn = std::numbers::pi_v<float> / 2;
	const bool aboutX = (prop.flags & kWalkwayAboutX) != 0;
	const float turns = (prop.flags & kWalkwayBack) != 0 ? -rotation : rotation;
	return {{static_cast<float>(prop.x) * kTile + kHalfTile, static_cast<float>(prop.y) * kTile + (aboutX ? kHalfTile : 0),
			 static_cast<float>(prop.z) * kTile + kHalfTile},
			(static_cast<float>(prop.flags & kWalkwayQuarters) + turns) * kQuarterTurn,
			aboutX};
}

float walkwayQuarters(const script::Walkways &walkways) {
	const auto rotation = static_cast<float>(walkways.rotation);
	if (!walkways.turn || walkways.turn->kind >= script::kWalkwayTurns) {
		return rotation;
	}
	// By 374's kind of turn: a quarter on, a quarter back, a half (script-commands/300-399.md, Command 374).
	constexpr std::array<int, script::kWalkwayTurns> kQuartersByTurn{1, -1, 2};
	const int quarters = kQuartersByTurn[walkways.turn->kind];
	const int steps = std::abs(quarters) * kWalkwayStepsPerQuarter;
	const int elapsed = walkways.turn->elapsed;
	const int done =
		elapsed < kWalkwayFirstStep ? 0 : std::min<int>((elapsed - kWalkwayFirstStep) / kWalkwayStepFrames + 1, steps);
	const int direction = quarters < 0 ? -1 : 1;
	return rotation - static_cast<float>(direction * (steps - done)) / static_cast<float>(kWalkwayStepsPerQuarter);
}

rom::Result<std::optional<std::uint16_t>> marshStep(script::ScriptState &scripts) {
	auto visiting = script::flag(scripts, script::kMarshFlag);
	if (!visiting) {
		return std::unexpected(Error{"the Great Marsh flag: " + visiting.error().message});
	}
	if (!*visiting) {
		return std::optional<std::uint16_t>{};
	}
	script::Marsh &marsh = scripts.marsh;
	if (marsh.balls == 0) {
		return std::optional{kMarshNoBallsScript};
	}
	marsh.steps = static_cast<std::uint16_t>(marsh.steps + 1);
	if (marsh.steps >= kMarshStepLimit) {
		return std::optional{kMarshTimeUpScript};
	}
	return std::optional<std::uint16_t>{};
}

rom::Result<script::TrainerKind> trainerKinds(const fs::Tree &tree) {
	auto trainers = tree.archive("poketool/trainer/trdata.narc");
	if (!trainers) {
		return std::unexpected(Error{"the trainers: " + trainers.error().message});
	}
	return [trainers = std::move(*trainers)](std::uint16_t index) -> std::optional<std::uint32_t> {
		auto m = trainers.member(index);
		if (!m || !rom::fits(*m, 0x10, 4)) {
			return std::nullopt;
		}
		return rom::le32(*m, 0x10);
	};
}

void Game::healParty(std::vector<sim::battle::Battler> &party) const {
	const auto &moves = wildWorld_->battle.moves;
	for (sim::battle::Battler &b : party) {
		b.hp = b.maxHp;
		b.status = 0;
		for (std::size_t m = 0; m < b.moves.size(); ++m) {
			const std::uint16_t id = b.moves[m];
			b.pp[m] = id != 0 && id < moves.size() ? sim::battle::mostPp(moves[id].pp, b.ppUps[m]) : std::uint8_t{0};
		}
	}
}

}  // namespace pt::apps
