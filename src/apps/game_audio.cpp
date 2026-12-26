#include "apps/game_audio.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>

#include "sim/battle/constants.h"
#include "sim/options.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

bool in(std::uint8_t c, std::uint8_t first, std::uint8_t last) { return c >= first && c <= last; }

// The DS's pictures a second (O9), for frames counted in samples.
constexpr double kFramesPerSecond = 33'513'982.0 / 560'190.0;

}  // namespace

std::uint16_t wildBattleMusic(std::uint16_t species) {
	struct Special {
		std::uint16_t species;
		std::uint16_t music;
	};
	constexpr std::array kSpecial{
		Special{144, 0x466}, Special{145, 0x466}, Special{146, 0x466}, Special{377, 0x4B4}, Special{378, 0x4B4},
		Special{379, 0x4B4}, Special{479, 0x466}, Special{480, 0x45E}, Special{481, 0x45E}, Special{482, 0x45E},
		Special{483, 0x461}, Special{484, 0x461}, Special{485, 0x466}, Special{486, 0x466}, Special{487, 0x4B1},
		Special{491, 0x466}, Special{493, 0x465},
	};
	const auto *found = std::ranges::find(kSpecial, species, &Special::species);
	return found == kSpecial.end() ? kWildBattleMusic : found->music;
}

std::optional<std::uint16_t> storyMusic(const script::ScriptState &scripts, std::uint16_t zone, bool night) {
	struct Row {
		std::uint16_t first, last;  // zones
		std::uint16_t flag;
		std::uint16_t day, night;
	};
	constexpr std::array kRows{
		Row{72, 75, 0x987, 0x3F5, 0x412},   Row{185, 185, 0x98B, 0x3E9, 0x3E9}, Row{201, 201, 0x988, 0x3FF, 0x41C},
		Row{251, 251, 0x995, 0x42D, 0x42D}, Row{256, 256, 0x989, 0x3EE, 0x40B}, Row{305, 310, 0x985, 0x3F8, 0x415},
		Row{494, 494, 0x985, 0x3F8, 0x415}, Row{497, 497, 0x985, 0x3F8, 0x415}, Row{305, 305, 0x986, 0x42B, 0x42B},
		Row{312, 312, 0x98E, 0x42E, 0x42E}, Row{314, 314, 0x984, 0x42E, 0x42E}, Row{316, 316, 0x984, 0x429, 0x429},
		Row{318, 318, 0x98F, 0x42E, 0x42E}, Row{399, 399, 0x98A, 0x3EE, 0x40B}, Row{422, 422, 0x993, 0x44A, 0x44A},
	};
	const auto *row = std::ranges::find_if(kRows, [&](const Row &r) {
		return zone >= r.first && zone <= r.last && script::flag(scripts, r.flag).value_or(false);
	});
	return row == kRows.end() ? std::nullopt : std::optional{night ? row->night : row->day};
}

std::uint16_t trainerBattleMusic(std::uint8_t c) {
	if (c == 0x3E || c == 0x40 || in(c, 0x4A, 0x4F)) {
		return 0x45D;
	}
	if (c == 0x3F) {
		return 0x464;
	}
	if (in(c, 0x41, 0x44)) {
		return 0x470;
	}
	if (c == 0x45) {
		return 0x462;
	}
	if (c == 0x48 || c == 0x57 || c == 0x58) {
		return 0x46E;
	}
	if (c == 0x49 || c == 0x59) {
		return 0x463;
	}
	if (c == 0x56) {
		return 0x460;
	}
	if (c == 0x61 || in(c, 0x63, 0x66)) {
		return 0x4B2;
	}
	return 0x45F;
}

std::uint16_t twoTrainersMusic(std::uint8_t first) {
	constexpr std::array<std::uint8_t, 7> kKept{0x48, 0x49, 0x4F, 0x56, 0x57, 0x58, 0x59};
	constexpr std::uint8_t kPlainClass = 2;
	return trainerBattleMusic(std::ranges::contains(kKept, first) ? first : kPlainClass);
}

std::uint16_t trainerVictory(std::uint8_t c) {
	if (c == 0x3E || c == 0x40 || in(c, 0x4A, 0x4F)) {
		return 0x469;
	}
	if (in(c, 0x41, 0x44)) {
		return 0x46D;
	}
	if (c == 0x45) {
		return 0x46A;
	}
	if (c == 0x48 || c == 0x49 || in(c, 0x57, 0x59)) {
		return 0x46B;
	}
	if (c == 0x56) {
		return 0x46C;
	}
	if (c == 0x61 || in(c, 0x63, 0x66)) {
		return 0x4B3;
	}
	return 0x468;
}

Result<std::vector<SightMusic>> readSightMusic(const rom::Image &image) {
	constexpr std::size_t kPairSize = 4, kMusicAt = 2;
	auto table = rom::codeAt(image, kSightMusicTable, kPairSize * kSightMusicPairs);
	if (!table) {
		return std::unexpected(Error{"the trainers' music: " + table.error().message});
	}
	std::vector<SightMusic> out;
	out.reserve(kSightMusicPairs);
	for (std::size_t i = 0; i < kSightMusicPairs; ++i) {
		out.push_back({rom::le16(*table, kPairSize * i), rom::le16(*table, kPairSize * i + kMusicAt)});
	}
	return out;
}

std::uint8_t AudioCues::classOf(std::uint16_t trainer) const {
	return data_ != nullptr && trainer < data_->trainers.size() ? data_->trainers[trainer].trainerClass : std::uint8_t{0};
}

constexpr std::uint16_t kRadarMusic = 0x47E;  // while the Poké Radar's patches are there

// The field's music: chosen as the player enters the zone, as 82 starts it again, as a battle ends and as they leave
// the bicycle or the water, and changed there by the scripts, the bicycle and the water (play-audio.md, The field's
// music).
void AudioCues::chooseField(const Game &game, AudioCue &cue) {
	const sim::FieldState &s = game.state();
	const script::ScriptState &scripts = game.scripts();
	const bool entered = zone_ != s.zone;
	const bool warped = std::abs(s.x - x_) + std::abs(s.z - z_) > 1;
	const bool onWater = s.ride == sim::Ride::Surf || (scripts.mount && scripts.mount->kind == script::MountKind::Surf);
	const bool fights = game.battle() || game.doubles();
	const bool returned = std::exchange(fought_, fights) && !fights;
	const bool gotOff = (ride_ == sim::Ride::Bike && s.ride != sim::Ride::Bike) || (onWater_ && !onWater);
	if ((entered || cue.restart || returned || gotOff) && s.zone < zones_.size()) {
		const bool night = game.hour() >= kNightFrom || game.hour() < kNightUntil;
		zoneMusic_ = storyMusic(scripts, s.zone, night).value_or(zones_[s.zone][night ? 1 : 0]);
	}
	surfing_ = onWater && (entered ? surfing_ && !warped : surfing_ || !onWater_);
	onWater_ = onWater;
	if (s.zone >= zones_.size() || cue.stopped) {
		music_.reset();
		return;
	}
	if (scripts.legend) {  // 763's scene has music of its own (play-audio.md, The Spear Pillar scene)
		using Plays = sim::LegendMusic::Plays;
		const sim::LegendMusic scene = sim::legendMusic(*scripts.legend);
		if (scene.plays == Plays::Own) {
			cue.music = music_ = scene.sequence;
			return;
		}
		if (scene.plays == Plays::None) {
			if (std::exchange(music_, std::nullopt)) {
				cue.fadeOut = scene.fade;
				cue.stopped = scene.fade == 0;
			}
			return;
		}
	}
	const std::uint16_t held = scripts.heldMusic;  // 703's (script-commands/700-799.md, Command 703)
	const std::uint16_t zones = held != 0 ? held : zoneMusic_;
	cue.music = game.wild().radar.active ? kRadarMusic : surfing_ ? kSurfMusic : scripts.music.value_or(zones);
	if (music_ && music_ != cue.music) {
		const auto rides = [](std::uint16_t m) { return m == script::kBikeMusic || m == kSurfMusic; };
		if (entered) {
			cue.fade = warped ? kWarpFade : kBorderFade;
		} else if (rides(*music_) || rides(*cue.music)) {
			cue.fade = kRideFade;
		}
	}
	music_ = cue.music;
}

// The music that holds the field's: a trainer's as they see the player (234), then the battle's, then its victory's.
void AudioCues::chooseHeld(const Game &game, BattleShown shown, AudioCue &cue) {
	if (const auto &battle = game.battle() ? game.battle() : game.doubles()) {
		const std::uint16_t trainer = game.wild().trainer;
		battle_ = trainer == 0 ? wildBattleMusic(battle->battlers[1].species)
				  : game.wild().secondTrainer != 0 ? twoTrainersMusic(classOf(trainer))
												   : trainerBattleMusic(classOf(trainer));
		victory_ = trainer == 0 ? kWildVictory : trainerVictory(classOf(trainer));
		cue.battle = battle_;
	} else if (shown != BattleShown::None) {
		cue.battle = shown == BattleShown::Won ? victory_ : battle_;
	} else if (const auto &seen = game.scripts().trainerMusic) {
		const auto pair = std::ranges::find(sights_, std::uint16_t{classOf(*seen)}, &SightMusic::trainerClass);
		cue.battle = pair == sights_.end() ? kOtherSightMusic : pair->music;
	}
}

void AudioCues::movedSounds(const sim::FieldState &s, AudioCue &cue) const {
	using sim::Motion;
	const auto hops = [](Motion m) { return m == Motion::Jump || m == Motion::Hop; };
	if (s.motion == Motion::Bump && motion_ != Motion::Bump) {
		cue.sounds.push_back(kBumpSound);
	}
	if ((s.motion == Motion::Slide || s.motion == Motion::Slope) && s.frame == 0) {
		cue.sounds.push_back(kSlopeSound);
	}
	if (s.push && s.push->elapsed == 0) {
		cue.sounds.push_back(kPushSound);
	}
	// A pit's fall is over as the boulder lands; a filled hole's goes on, for the boulder to settle.
	const int filled = sim::kFallFrom + sim::kFallEvery * (sim::updatesOf(sim::kFillStages) - 1);
	const bool sank = fall_ && fall_->kind == sim::FallKind::Sink && !s.fall && zone_ == s.zone;
	if (sank || (s.fall && s.fall->kind == sim::FallKind::Fill && s.fall->elapsed == filled)) {
		cue.sounds.push_back(sim::kFallSound);
	}
	if (s.motion == Motion::Caught && s.frame == 0) {
		cue.sounds.push_back(kSpinSound);
	}
	const bool lastTile = s.motion == Motion::Spin && !s.sliding && s.frame == sim::kSpinLooks;
	if (lastTile || (motion_ == Motion::Spin && s.motion != Motion::Spin)) {
		cue.stoppedSounds.push_back(kSpinSound);
	}
	for (const sim::BrokenSnowball &ball : s.brokenSnowballs) {
		if (ball.elapsed == 0) {
			cue.sounds.push_back(kSnowballSound);
		}
	}
	if (hops(s.motion) && s.frame == kJumpSoundFrame) {
		cue.sounds.push_back(kJumpSound);
	}
	// The hop over 0x5A-0x5D has only the landing's (distortion-world.md, The hop on 0x5A-0x5D).
	if ((hops(motion_) && !hops(s.motion)) || (motion_ == Motion::Leap && s.motion != Motion::Leap)) {
		cue.sounds.push_back(kLandingSound);
	}
	if (zone_ && s.ride == sim::Ride::Bike && ride_ != sim::Ride::Bike) {
		cue.sounds.push_back(kBikeSound);
	}
}

AudioCue AudioCues::next(const Game &game, bool stepped, std::span<const std::uint16_t> more, BattleShown shown) {
	AudioCue cue;
	const sim::FieldState &s = game.state();
	cue.stopped = game.scripts().musicStopped;
	cue.restart = starts_ && *starts_ != game.scripts().musicStarts;
	starts_ = game.scripts().musicStarts;
	chooseField(game, cue);
	chooseHeld(game, shown, cue);
	if (stepped) {
		cue.sounds = game.heard().sounds;
		cue.stoppedSounds = game.heard().stopped;
		for (const std::uint16_t species : game.heard().cries) {
			cue.cries.push_back({species});
			if (species == sim::battle::kChatot && !game.scripts().chatter.empty()) {
				cue.cries.back().recorded = game.scripts().chatterRate;
				cue.recording = game.scripts().chatter;
			}
		}
		if (game.scripts().legend) {
			for (const auto &[sequence, pan] : sim::legendSounds(*game.scripts().legend)) {
				cue.panned.push_back({sequence, pan});
			}
		}
		movedSounds(s, cue);
	}
	cue.sounds.insert(cue.sounds.end(), more.begin(), more.end());
	cue.paused = game.scripts().musicPaused;
	cue.mono = sim::options::fromWord(game.scripts().options).at(sim::options::Row::Sound) == kSoundMono;
	const std::uint8_t faded = script::volumeNow(game.scripts().musicVolume);
	cue.volume = game.scripts().fieldVolume;
	if (const auto over = game.scripts().musicOver) {
		cue.over = script::SequenceVolume{*over, faded};
	} else {
		cue.volume = static_cast<std::uint8_t>(faded * cue.volume / script::fullVolume);
	}
	if (game.scripts().sequenceVolume != sequenceVolume_) {
		sequenceVolume_ = game.scripts().sequenceVolume;
		cue.sequenceVolume = sequenceVolume_;
	}
	zone_ = s.zone;
	x_ = s.x;
	z_ = s.z;
	motion_ = s.motion;
	ride_ = s.ride;
	fall_ = s.fall;
	return cue;
}

void AudioCues::addBattleCries(const Game &game, std::span<const Cry> cries, AudioCue &cue) {
	constexpr std::array<std::uint8_t, 5> kRecordedModes{0, 1, 5, 11, 12};
	for (Cry cry : cries) {
		if (cry.species == sim::battle::kChatot && cry.pan == kCryPanPlayer && !game.scripts().chatter.empty() &&
			std::ranges::contains(kRecordedModes, cry.mode)) {
			cry.recorded = audio::kPlainRate;
			cue.recording = game.scripts().chatter;
		}
		cue.cries.push_back(cry);
	}
}

Result<GameAudio> GameAudio::create(const fs::Tree &tree) {
	auto data = tree.file("data/sound/pl_sound_data.sdat");
	if (!data) {
		return std::unexpected(Error{"the sound archive: " + data.error().message});
	}
	auto archive = formats::sound::Archive::read(*data);
	if (!archive) {
		return std::unexpected(Error{"the sound archive: " + archive.error().message});
	}
	return GameAudio(std::move(*archive));
}

Result<std::unique_ptr<GameAudio::Voice>> GameAudio::voice(std::uint16_t sequence) {
	auto song = songs_.find(sequence);
	if (song == songs_.end()) {
		auto loaded = audio::loadSong(archive_, sequence);
		if (!loaded) {
			return std::unexpected(Error{"sequence " + std::to_string(sequence) + ": " + loaded.error().message});
		}
		song = songs_.emplace(sequence, std::make_unique<const audio::LoadedSong>(std::move(*loaded))).first;
	}
	return voiceOf(sequence, *song->second);
}

Result<std::unique_ptr<GameAudio::Voice>> GameAudio::cry(const Cry &asked) {
	const std::uint16_t species = asked.species;
	auto song = cries_.find(species);
	if (song == cries_.end()) {
		auto loaded = audio::loadCry(archive_, species);
		if (!loaded) {
			return std::unexpected(Error{"the cry of " + std::to_string(species) + ": " + loaded.error().message});
		}
		song = cries_.emplace(species, std::make_unique<const audio::LoadedSong>(std::move(*loaded))).first;
	}
	auto voice = voiceOf(formats::sound::crySequence, *song->second);
	const CryMode mode = asked.mode < kCryModes.size() ? kCryModes[asked.mode] : CryMode{};
	// The game plays the pan given as half of it from the centre (play-audio.md, Cries).
	voice->sound->tune(mode.pitch, static_cast<std::int8_t>(asked.pan / 2));
	voice->cutOff = static_cast<std::uint64_t>(std::llround(mode.cutOff * audio::kSampleRate / kFramesPerSecond));
	return voice;
}

std::unique_ptr<GameAudio::Voice> GameAudio::voiceOf(std::uint16_t sequence, const audio::LoadedSong &song) const {
	auto voice = std::make_unique<Voice>(
		Voice{sequence, archive_.sequences()[sequence]->player, std::make_unique<audio::Player>(song.song()), 1, song.volume});
	voice->sound->setMono(mono_);
	return voice;
}

// While on, the alarm starts again kLowHpGap steps after it ends; off, it stops at once.
Result<void> GameAudio::lowHpAlarm(bool on) {
	const auto isAlarm = [](const auto &s) { return s.second->sequence == kLowHpSound; };
	if (!on) {
		if (alarmQuiet_) {
			std::erase_if(sounds_, isAlarm);
		}
		alarmQuiet_.reset();
		return {};
	}
	if (std::ranges::any_of(sounds_, isAlarm)) {
		alarmQuiet_ = 0;
		return {};
	}
	if (alarmQuiet_ && ++*alarmQuiet_ < kLowHpGap) {
		return {};
	}
	auto made = voice(kLowHpSound);
	if (!made) {
		return std::unexpected(made.error());
	}
	alarmQuiet_ = 0;
	const std::uint8_t player = (*made)->player;
	sounds_[player] = std::move(*made);
	return {};
}

Result<void> GameAudio::hear(const AudioCue &cue) {
	paused_ = cue.paused;
	if (cue.mono != mono_) {
		mono_ = cue.mono;
		for (Voice *v : {field_.get(), battle_.get()}) {
			if (v != nullptr) {
				v->sound->setMono(mono_);
			}
		}
		for (auto &[player, v] : sounds_) {
			v->sound->setMono(mono_);
		}
	}
	volume_ = cue.volume;
	over_ = cue.over;
	if (cue.stopped || cue.restart) {
		field_.reset();
		music_.reset();
		fadeTotal_ = fadeLeft_ = 0;
	}
	if (cue.fadeOut != 0 && field_) {
		music_.reset();
		fadeTotal_ = static_cast<std::uint64_t>(cue.fadeOut * audio::kSampleRate / kFramesPerSecond);
		fadeLeft_ = fadeTotal_;
	}
	if (cue.music && cue.music != music_) {
		music_ = cue.music;
		// The music before fades out, then the new one starts from the render that ends the fade. A change while it
		// fades goes on with that fade.
		if (fadeLeft_ == 0 || cue.fade == 0) {
			fadeTotal_ = field_ ? static_cast<std::uint64_t>(cue.fade * audio::kSampleRate / kFramesPerSecond) : 0;
			fadeLeft_ = fadeTotal_;
		}
		if (fadeTotal_ == 0) {
			auto made = voice(*cue.music);
			if (!made) {
				return std::unexpected(made.error());
			}
			field_ = std::move(*made);
		}
	}
	if (cue.battle && (!battle_ || battle_->sequence != *cue.battle)) {
		auto made = voice(*cue.battle);
		if (!made) {
			return std::unexpected(made.error());
		}
		battle_ = std::move(*made);
	} else if (!cue.battle) {
		battle_.reset();
	}
	// Each starts on its player, in place of what plays there.
	const auto start = [&](Result<std::unique_ptr<Voice>> made) -> Result<void> {
		if (!made) {
			return std::unexpected(made.error());
		}
		const std::uint8_t player = (*made)->player;
		sounds_[player] = std::move(*made);
		return {};
	};
	// 74 stops its sequence wherever it plays (script-commands/000-099.md, Command 74).
	for (const std::uint16_t s : cue.stoppedSounds) {
		std::erase_if(sounds_, [s](const auto &on) { return on.second && on.second->sequence == s; });
	}
	if (auto alarm = lowHpAlarm(cue.lowHp); !alarm) {
		return alarm;
	}
	for (const std::uint16_t s : cue.sounds) {
		if (auto started = start(voice(s)); !started) {
			return started;
		}
	}
	for (const Cry &c : cue.cries) {
		if (c.recorded != 0) {
			if (!recorded_) {
				recorded_.emplace(cue.recording, c.recorded, static_cast<std::int8_t>(c.pan / 2));
			}
			continue;
		}
		if (auto started = start(cry(c)); !started) {
			return started;
		}
	}
	for (const PannedSound &p : cue.panned) {
		auto made = voice(p.sequence);
		if (made) {
			(*made)->sound->tune(0, static_cast<std::int8_t>(p.pan / 2));
			(*made)->sweep = p.sweep;
		}
		if (auto started = start(std::move(made)); !started) {
			return started;
		}
	}
	if (cue.sequenceVolume) {
		// The voice on the sequence's player takes it; with none playing there, nothing changes.
		const auto &[sequence, volume] = *cue.sequenceVolume;
		const auto &records = archive_.sequences();
		if (sequence < records.size() && records[sequence]) {
			const std::uint8_t player = records[sequence]->player;
			auto sound = sounds_.find(player);
			Voice *on = sound != sounds_.end() ? sound->second.get() : field_ && field_->player == player ? field_.get() : nullptr;
			if (on != nullptr) {
				// The player squares its volume (sound.md); this stands in for the sequence's own.
				const double own = on->volume;
				on->gain = own == 0 ? 0 : (volume / own) * (volume / own);
			}
		}
	}
	return {};
}

// A sweep's pan after `samples` more: its steps come at the end of the render that passes their time.
void GameAudio::movePan(Voice &v, std::uint64_t samples) {
	if (v.sweep.every == 0) {
		return;
	}
	const auto every = static_cast<std::uint64_t>(v.sweep.every * audio::kSampleRate / kFramesPerSecond);
	v.swept += samples;
	const auto steps = static_cast<std::int32_t>(v.swept / every);
	v.swept %= every;
	if (steps == 0) {
		return;
	}
	const std::int32_t way = v.sweep.to - v.moved, most = steps * std::int32_t{v.sweep.step};
	v.moved += std::clamp(way, -most, most);
	v.sound->tune(0, static_cast<std::int8_t>(v.moved / 2));
}

Result<void> GameAudio::add(Voice &v, std::span<std::int32_t> sum, double gain) {
	scratch_.resize(sum.size());
	if (auto rendered = v.sound->render(scratch_); !rendered) {
		return std::unexpected(Error{"sequence " + std::to_string(v.sequence) + ": " + rendered.error().message});
	}
	gain *= v.gain;
	for (std::size_t i = 0; i < sum.size(); ++i) {
		sum[i] += static_cast<std::int32_t>(scratch_[i] * gain);
	}
	return {};
}

Result<void> GameAudio::render(std::span<std::int16_t> stereo) {
	std::vector<std::int32_t> sum(stereo.size(), 0);
	Result<void> out;
	if (field_ && !battle_ && !paused_) {
		// A linear fade over the samples of this render, by its first sample's place (play-audio.md, Field music).
		const double gain = fadeTotal_ == 0 ? 1.0 : static_cast<double>(fadeLeft_) / static_cast<double>(fadeTotal_);
		out = add(*field_, sum, gain * volume_ / script::fullVolume);
		if (fadeTotal_ != 0) {
			fadeLeft_ -= std::min<std::uint64_t>(fadeLeft_, stereo.size() / 2);
			if (fadeLeft_ == 0 && !music_) {
				fadeTotal_ = 0;
				field_.reset();
			} else if (fadeLeft_ == 0 && music_) {
				fadeTotal_ = 0;
				auto made = voice(*music_);
				field_.reset();
				if (!made) {
					out = std::unexpected(made.error());
				} else {
					field_ = std::move(*made);
				}
			}
		}
	}
	if (battle_ && out) {
		out = add(*battle_, sum, 1.0);
	}
	for (auto it = sounds_.begin(); it != sounds_.end() && out;) {
		Voice &v = *it->second;
		const bool faded = over_ && over_->sequence == v.sequence;
		out = add(v, sum, faded ? static_cast<double>(over_->volume) / script::fullVolume : 1.0);
		const std::uint64_t rendered = stereo.size() / 2;
		movePan(v, rendered);
		const bool cut = v.cutOff != 0 && v.cutOff <= rendered;
		v.cutOff = v.cutOff == 0 ? 0 : v.cutOff - std::min(v.cutOff, rendered);
		it = v.sound->finished() || cut || !out ? sounds_.erase(it) : std::next(it);
	}
	if (recorded_) {
		recorded_->setMono(mono_);
		recorded_->add(sum);
		if (recorded_->finished()) {
			recorded_.reset();
		}
	}
	for (std::size_t i = 0; i < sum.size(); ++i) {
		stereo[i] = static_cast<std::int16_t>(std::clamp<std::int32_t>(sum[i], std::numeric_limits<std::int16_t>::min(),
																	  std::numeric_limits<std::int16_t>::max()));
	}
	return out;
}

std::optional<std::uint16_t> GameAudio::playing(std::uint8_t player) const {
	if (field_ && field_->player == player) {
		return field_->sequence;
	}
	if (battle_ && battle_->player == player) {
		return battle_->sequence;
	}
	const auto it = sounds_.find(player);
	return it == sounds_.end() ? std::nullopt : std::optional<std::uint16_t>(it->second->sequence);
}

}  // namespace pt::apps
