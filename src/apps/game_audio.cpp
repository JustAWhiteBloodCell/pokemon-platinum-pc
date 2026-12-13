#include "apps/game_audio.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>

#include "formats/encounters.h"
#include "sim/options.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

std::size_t members(const fs::Tree &tree, std::string_view path) {
	auto archive = tree.archive(path);
	return archive ? archive->size() : 0;
}

bool in(std::uint8_t c, std::uint8_t first, std::uint8_t last) { return c >= first && c <= last; }

// The DS's pictures a second (O9), for frames counted in samples.
constexpr double kFramesPerSecond = 33'513'982.0 / 560'190.0;

}  // namespace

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

Result<std::vector<std::array<std::uint16_t, 2>>> zoneMusic(const fs::Tree &tree) {
	const rom::Image &image = tree.image();
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return std::unexpected(Error{"the zones' music: the ARM9 code lies outside the ROM"});
	}
	const formats::ZoneLimits limits{members(tree, "fielddata/areadata/area_data.narc"),
									 members(tree, "fielddata/mapmatrix/map_matrix.narc"),
									 members(tree, "fielddata/script/scr_seq.narc"), members(tree, "msgdata/pl_msg.narc"),
									 members(tree, "fielddata/encountdata/pl_enc_data.narc"),
									 members(tree, "fielddata/eventdata/zone_event.narc")};
	auto zones = formats::readZones(image.bytes().subspan(arm9.romOffset, arm9.size), limits);
	if (!zones) {
		return std::unexpected(Error{"the zones' music: " + zones.error().message});
	}
	std::vector<std::array<std::uint16_t, 2>> out;
	out.reserve(zones->size());
	for (const formats::Zone &z : *zones) {
		out.push_back(z.music);
	}
	return out;
}

AudioCue AudioCues::next(const Game &game, bool stepped, std::span<const std::uint16_t> more) {
	AudioCue cue;
	const sim::FieldState &s = game.state();
	cue.stopped = game.scripts().musicStopped;
	cue.restart = starts_ && *starts_ != game.scripts().musicStarts;
	starts_ = game.scripts().musicStarts;
	if (s.zone < zones_.size() && !cue.stopped) {
		const std::uint16_t held = game.scripts().heldMusic;  // 703's (script-commands/700-799.md, Command 703)
		cue.music = game.scripts().music.value_or(held != 0 ? held : zones_[s.zone][0]);
		if (zone_ && *zone_ < zones_.size() && zones_[*zone_][0] != *cue.music) {
			const bool warped = std::abs(s.x - x_) + std::abs(s.z - z_) > 1;
			cue.fade = warped ? kWarpFade : kBorderFade;
		}
	}
	if (const auto &battle = game.battle()) {
		const bool trainer = game.wild().trainer != 0 && data_ != nullptr && game.wild().trainer < data_->trainers.size();
		const std::uint8_t c = trainer ? data_->trainers[game.wild().trainer].trainerClass : 0;
		const bool won = battle->over && !battle->ran && battle->battlers[1].hp == 0;
		cue.battle = won ? (trainer ? trainerVictory(c) : kWildVictory) : (trainer ? trainerBattleMusic(c) : kWildBattleMusic);
	}
	if (stepped) {
		cue.sounds = game.heard().sounds;
		cue.stoppedSounds = game.heard().stopped;
		for (const std::uint16_t species : game.heard().cries) {
			cue.cries.push_back({species});
		}
		if (s.motion == sim::Motion::Bump && motion_ != sim::Motion::Bump) {
			cue.sounds.push_back(kBumpSound);
		}
		if ((s.motion == sim::Motion::Slide || s.motion == sim::Motion::Slope) && s.frame == 0) {
			cue.sounds.push_back(kSlopeSound);
		}
		if (s.motion == sim::Motion::Jump && s.frame == kJumpSoundFrame) {
			cue.sounds.push_back(kJumpSound);
		}
		if (motion_ == sim::Motion::Jump && s.motion != sim::Motion::Jump) {
			cue.sounds.push_back(kLandingSound);
		}
	}
	cue.sounds.insert(cue.sounds.end(), more.begin(), more.end());
	cue.paused = game.scripts().musicPaused;
	cue.mono = sim::options::fromWord(game.scripts().options).at(sim::options::Row::Sound) == kSoundMono;
	cue.volume = script::volumeNow(game.scripts().musicVolume);
	if (game.scripts().sequenceVolume != sequenceVolume_) {
		sequenceVolume_ = game.scripts().sequenceVolume;
		cue.sequenceVolume = sequenceVolume_;
	}
	zone_ = s.zone;
	x_ = s.x;
	z_ = s.z;
	motion_ = s.motion;
	return cue;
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
		// The music before fades out, then the new one starts from the render that ends the fade.
		fadeTotal_ = field_ ? static_cast<std::uint64_t>(cue.fade * audio::kSampleRate / kFramesPerSecond) : 0;
		fadeLeft_ = fadeTotal_;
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
	for (const std::uint16_t s : cue.sounds) {
		if (auto started = start(voice(s)); !started) {
			return started;
		}
	}
	for (const Cry &c : cue.cries) {
		if (auto started = start(cry(c)); !started) {
			return started;
		}
	}
	for (const PannedSound &p : cue.panned) {
		auto made = voice(p.sequence);
		if (made) {
			(*made)->sound->tune(0, static_cast<std::int8_t>(p.pan / 2));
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
		out = add(v, sum, 1.0);
		const std::uint64_t rendered = stereo.size() / 2;
		const bool cut = v.cutOff != 0 && v.cutOff <= rendered;
		v.cutOff = v.cutOff == 0 ? 0 : v.cutOff - std::min(v.cutOff, rendered);
		it = v.sound->finished() || cut || !out ? sounds_.erase(it) : std::next(it);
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
