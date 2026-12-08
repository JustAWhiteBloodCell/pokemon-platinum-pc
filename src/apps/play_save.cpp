#include <algorithm>
#include <format>

#include "apps/play.h"
#include "formats/text.h"

namespace pt::apps {
namespace {

// Section A's friendship byte (saves.md, Party entry).
constexpr std::size_t kFriendshipAt = 0x0C;

rom::Result<std::vector<std::uint8_t>> fail(std::string message) {
	return std::unexpected(rom::Error{std::move(message)});
}

void put16(std::uint8_t *at, std::uint16_t v) {
	at[0] = static_cast<std::uint8_t>(v);
	at[1] = static_cast<std::uint8_t>(v >> 8);
}

// The battler's values that play changes, into its saved entry (saves.md, Party entry).
void update(formats::PartyMember &m, const sim::battle::Battler &b) {
	m.section(0)[kFriendshipAt] = b.friendship;
	m.battle[4] = b.level;
	put16(&m.battle[6], b.hp);
	put16(&m.battle[8], b.maxHp);
	const std::array<std::uint16_t, 5> stats{b.attack, b.defence, b.speed, b.spAttack, b.spDefence};
	for (std::size_t i = 0; i < stats.size(); ++i) {
		put16(&m.battle[0x0A + 2 * i], stats[i]);
	}
	auto &a = m.section(0);
	put16(&a[8], static_cast<std::uint16_t>(b.experience));
	put16(&a[10], static_cast<std::uint16_t>(b.experience >> 16));
	std::ranges::copy(b.effort, a.begin() + 0x10);
	auto &moves = m.section(1);
	for (std::size_t i = 0; i < 4; ++i) {
		put16(&moves[2 * i], b.moves[i]);
		moves[8 + i] = b.pp[i];
	}
}

// The battle values after the stats, as the game leaves them in a caught Pokémon's entry: an empty mail and seal
// places (saves.md, A caught Pokémon's entry).
constexpr std::array<std::uint8_t, 0x50> caughtTail{
	0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x0c, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0xff, 0xff, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x9c, 0x01, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
constexpr std::uint8_t englishLanguage = 2, platinumOrigin = 12;

}  // namespace

rom::Result<formats::PartyMember> Game::caughtEntry(const sim::battle::Battler &b, const sim::wild::Catch &k) const {
	const auto refuse = [&](std::string why) {
		return std::unexpected(rom::Error{std::format("species {} caught in play: {}", b.species, why)});
	};
	if (!k.terrain) {
		return refuse("its zone's background is past the terrain table (saves.md, A caught Pokémon's entry)");
	}
	const auto &species = wildWorld_->battle.species;
	if (b.species == 0 || b.species >= species.size()) {
		return refuse("no species record");
	}
	const formats::SpeciesRecord &record = species[b.species];
	auto bank = banks_(speciesNameBank);
	auto names = bank ? formats::readBank(*bank, glyphs_) : std::unexpected(rom::Error{bank.error().message});
	if (!names || b.species >= names->size()) {
		return refuse("its name is not in message bank " + std::to_string(speciesNameBank));
	}
	std::vector<std::uint16_t> name;
	for (const formats::Token &t : (*names)[b.species].tokens) {
		if (t.kind != formats::Token::Kind::Character) {
			return refuse("its name holds more than characters");
		}
		name.push_back(t.code);
	}
	if (name.size() > 10) {
		return refuse("its name is longer than 10 characters");
	}

	formats::PartyMember m;
	m.personality = b.personality;
	auto &a = m.section(0);
	put16(&a[0], b.species);
	put16(&a[4], static_cast<std::uint16_t>(b.trainerId));
	put16(&a[6], static_cast<std::uint16_t>(b.trainerId >> 16));
	a[0x0D] = b.ability;
	a[0x0F] = englishLanguage;
	auto &moves = m.section(1);
	for (std::size_t i = 0; i < 4; ++i) {
		const std::uint32_t iv = (b.ivs & 0x3FFFFFFFu) >> 8 * i;
		moves[0x10 + i] = static_cast<std::uint8_t>(iv);
	}
	const bool genderless = record.genderRatio == 255;
	const bool female = !genderless && (record.genderRatio == 254 || (record.genderRatio != 0 && (b.personality & 0xFF) < record.genderRatio));
	moves[0x18] = static_cast<std::uint8_t>((female ? 2 : 0) | (genderless ? 4 : 0));
	put16(&moves[0x1E], k.place);
	auto &c = m.section(2);
	for (std::size_t i = 0; i < 11; ++i) {
		put16(&c[2 * i], i < name.size() ? name[i] : i == name.size() ? 0xFFFF : 0);
	}
	c[0x17] = platinumOrigin;
	auto &d = m.section(3);
	for (std::size_t i = 0; i < startSave_->name.size(); ++i) {
		put16(&d[2 * i], startSave_->name[i]);
	}
	d[0x13] = date_[0];
	d[0x14] = date_[1];
	d[0x15] = date_[2];
	put16(&d[0x18], k.place);
	d[0x1B] = static_cast<std::uint8_t>(k.ball);
	d[0x1C] = static_cast<std::uint8_t>((k.level & 0x7F) | (startSave_->gender != 0 ? 0x80 : 0));
	d[0x1D] = *k.terrain;
	std::ranges::copy(caughtTail, m.battle.begin() + 0x14);
	update(m, b);
	return m;
}

rom::Result<formats::PartyMember> Game::tradedEntry(const sim::battle::Battler &b, const sim::trade::Traded &t) const {
	// As a catch in a Poké Ball on terrain 0 at the level it came at; then what the trade sets (trade.md, The swap).
	constexpr std::uint16_t kPokeBall = 4;
	constexpr std::uint8_t kTerrain = 0;
	auto m = caughtEntry(b, sim::wild::Catch{b.personality, kPokeBall, 0, kTerrain, t.level});
	if (!m) {
		return std::unexpected(m.error());
	}
	auto &a = m->section(0);
	put16(&a[2], b.item);
	a[0x0F] = t.language;
	std::ranges::copy(t.contest, a.begin() + 0x16);
	auto &moves = m->section(1);
	constexpr std::uint8_t kNicknamed = 0x80;  // bit 31 of the IV word
	moves[0x13] = static_cast<std::uint8_t>(moves[0x13] | kNicknamed);
	put16(&moves[0x1E], sim::trade::kMetPlace);
	auto &c = m->section(2);
	for (std::size_t i = 0; i < b.nickname.size(); ++i) {
		put16(&c[2 * i], b.nickname[i]);
	}
	auto &d = m->section(3);
	for (std::size_t i = 0; i < t.trainerName.size(); ++i) {
		put16(&d[2 * i], t.trainerName[i]);
	}
	put16(&d[0x18], sim::trade::kMetPlace);
	constexpr std::uint8_t kLevelBits = 0x7F, kFemaleTrainer = 0x80;
	d[0x1C] = static_cast<std::uint8_t>((t.level & kLevelBits) | (t.trainerGender != 0 ? kFemaleTrainer : 0));
	return m;
}

formats::Save Game::liveSave() const {
	formats::Save s = startSave_ ? *startSave_ : formats::Save{};
	s.name = playerName_;
	s.trainerId = wild_.trainerId;
	s.gender = scripts_.gender;
	s.look = scripts_.look;
	std::ranges::copy(scripts_.flags, s.flags.begin());
	s.money = wild_.money;
	s.badges = wild_.badges;
	s.dexCaught = wild_.dexCaught;
	s.dexSeen = wild_.dexSeen;
	s.dexGiven = scripts_.dexGiven ? 1 : 0;
	s.dexNational = scripts_.section7Mark;
	s.options = scripts_.options;
	s.playHours = wild_.playTime.hours;
	s.playMinutes = wild_.playTime.minutes;
	s.playSeconds = wild_.playTime.seconds;
	return s;
}

rom::Result<std::vector<std::uint8_t>> Game::saveBytes() const {
	if (!startSave_ || saveFile_.empty()) {
		return fail("saving needs the battery save play started from (--save): a new game has none");
	}
	if (wild_.battle) {
		return fail("a battle is on: it cannot be saved");
	}
	formats::Save s = *startSave_;
	s.zone = state_.zone;
	if (state_.x < 0 || state_.z < 0 || state_.x > 0xFFFF || state_.z > 0xFFFF) {
		return fail(std::format("the player's tile ({}, {}) cannot be saved", state_.x, state_.z));
	}
	s.x = static_cast<std::uint16_t>(state_.x);
	s.y = static_cast<std::uint16_t>(state_.z);
	s.facing = static_cast<std::uint32_t>(state_.facing);
	std::ranges::copy(scripts_.saved, s.variables.begin());
	std::ranges::copy(scripts_.flags, s.flags.begin());
	s.money = wild_.money;
	s.badges = wild_.badges;
	s.respawn = wild_.respawn;
	s.pockets = wild_.bag;
	s.currentBox = wild_.currentBox;
	s.dexCaught = wild_.dexCaught;
	s.dexSeen = wild_.dexSeen;
	s.dexGiven = scripts_.dexGiven ? 1 : 0;
	s.dexNational = scripts_.section7Mark;
	s.profileMark = scripts_.profileMark;
	s.options = scripts_.options;
	s.playHours = wild_.playTime.hours;
	s.playMinutes = wild_.playTime.minutes;
	s.playSeconds = wild_.playTime.seconds;
	const auto caughtOf = [&](std::uint32_t personality) -> const sim::wild::Catch * {
		const auto it = std::ranges::find(wild_.caught, personality, &sim::wild::Catch::personality);
		return it == wild_.caught.end() ? nullptr : &*it;
	};
	// Each battler is the saved entry with the same personality and trainer id, taken once.
	std::vector<bool> used(startSave_->party.size());
	s.party.clear();
	for (const sim::battle::Battler &b : wild_.party) {
		std::optional<std::size_t> found;
		for (std::size_t i = 0; i < used.size() && !found; ++i) {
			const formats::PartyMember &m = startSave_->party[i];
			if (!used[i] && m.personality == b.personality && m.trainerId() == b.trainerId && m.species() == b.species) {
				found = i;
			}
		}
		if (found) {
			used[*found] = true;
			formats::PartyMember m = startSave_->party[*found];
			update(m, b);
			s.party.push_back(m);
			continue;
		}
		const auto traded = std::ranges::find(wild_.traded, b.personality, &sim::trade::Traded::personality);
		const sim::wild::Catch *k = caughtOf(b.personality);
		if (!k && traded == wild_.traded.end()) {
			return fail(std::format("species {} is in neither the save, the catches nor the trades", b.species));
		}
		auto m = k ? caughtEntry(b, *k) : tradedEntry(b, *traded);
		if (!m) {
			return std::unexpected(m.error());
		}
		s.party.push_back(*m);
	}
	for (const sim::wild::Boxed &boxed : wild_.boxed) {
		const sim::wild::Catch *k = caughtOf(boxed.pokemon.personality);
		if (!k || boxed.slot >= s.boxes.size()) {
			return fail(std::format("the Pokémon in box slot {} is not a catch", boxed.slot));
		}
		auto m = caughtEntry(boxed.pokemon, *k);
		if (!m) {
			return std::unexpected(m.error());
		}
		m->battle = {};
		s.boxes[boxed.slot] = *m;
	}
	return formats::writeSave(saveFile_, s);
}

}  // namespace pt::apps
