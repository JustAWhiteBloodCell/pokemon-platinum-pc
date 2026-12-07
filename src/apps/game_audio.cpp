#include "apps/game_audio.h"

#include <algorithm>
#include <limits>
#include <string>

#include "formats/encounters.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

std::size_t members(const fs::Tree &tree, std::string_view path) {
	auto archive = tree.archive(path);
	return archive ? archive->size() : 0;
}

}  // namespace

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
	auto zones = formats::readZones(image.bytes().subspan(arm9.romOffset, arm9.size), arm9.ramAddress, limits);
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

AudioCue cueOf(const Game &game, std::span<const std::array<std::uint16_t, 2>> zones) {
	AudioCue cue;
	if (!game.battle() && game.state().zone < zones.size()) {
		cue.music = zones[game.state().zone][0];
	}
	cue.sounds = game.heard().sounds;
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

Result<void> GameAudio::start(std::uint16_t sequence) {
	auto song = songs_.find(sequence);
	if (song == songs_.end()) {
		auto loaded = audio::loadSong(archive_, sequence);
		if (!loaded) {
			return std::unexpected(Error{"sequence " + std::to_string(sequence) + ": " + loaded.error().message});
		}
		song = songs_.emplace(sequence, std::make_unique<const audio::LoadedSong>(std::move(*loaded))).first;
	}
	const std::uint8_t player = archive_.sequences()[sequence]->player;
	voices_[player] = Voice{sequence, std::make_unique<audio::Player>(song->second->song())};
	return {};
}

Result<void> GameAudio::hear(const AudioCue &cue) {
	if (cue.music && cue.music != music_) {
		music_ = cue.music;
		if (auto started = start(*cue.music); !started) {
			return started;
		}
	}
	for (const std::uint16_t s : cue.sounds) {
		if (auto started = start(s); !started) {
			return started;
		}
	}
	return {};
}

Result<void> GameAudio::render(std::span<std::int16_t> stereo) {
	std::ranges::fill(stereo, std::int16_t{0});
	scratch_.resize(stereo.size());
	std::vector<std::int32_t> sum(stereo.size(), 0);
	for (auto it = voices_.begin(); it != voices_.end();) {
		if (auto rendered = it->second.player->render(scratch_); !rendered) {
			const std::uint16_t sequence = it->second.sequence;
			voices_.erase(it);
			return std::unexpected(Error{"sequence " + std::to_string(sequence) + ": " + rendered.error().message});
		}
		for (std::size_t i = 0; i < sum.size(); ++i) {
			sum[i] += scratch_[i];
		}
		// A finished sequence lets its player go; music that ends is not started again.
		it = it->second.player->finished() ? voices_.erase(it) : std::next(it);
	}
	for (std::size_t i = 0; i < sum.size(); ++i) {
		stereo[i] = static_cast<std::int16_t>(std::clamp<std::int32_t>(sum[i], std::numeric_limits<std::int16_t>::min(),
																	  std::numeric_limits<std::int16_t>::max()));
	}
	return {};
}

std::optional<std::uint16_t> GameAudio::playing(std::uint8_t player) const {
	const auto it = voices_.find(player);
	return it == voices_.end() ? std::nullopt : std::optional<std::uint16_t>(it->second.sequence);
}

}  // namespace pt::apps
