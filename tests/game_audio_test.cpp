// The audio of play (docs/design/play-audio.md): with PT_ROM, the zones' music, music that goes on when asked again,
// an effect on its own player that ends and lets the music go on, a cry, and samples that depend only on cues and calls.
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "apps/game_audio.h"
#include "apps/game_audio_speaker.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

std::size_t loud(const std::vector<std::int16_t> &samples) {
	return static_cast<std::size_t>(std::ranges::count_if(samples, [](std::int16_t s) { return s != 0; }));
}

// The wild species' and the trainer classes' music and victories (play-audio.md, The battles' music).
void classes() {
	PT_CHECK(apps::wildBattleMusic(144) == 1126 && apps::wildBattleMusic(379) == 1204 && apps::wildBattleMusic(481) == 1118 &&
			 apps::wildBattleMusic(484) == 1121 && apps::wildBattleMusic(487) == 1201 && apps::wildBattleMusic(493) == 1125 &&
			 apps::wildBattleMusic(150) == 1116 && apps::wildBattleMusic(492) == 1116);
	PT_CHECK(apps::trainerBattleMusic(0x3E) == 0x45D && apps::trainerBattleMusic(0x3F) == 0x464 &&
			 apps::trainerBattleMusic(0x43) == 0x470 && apps::trainerBattleMusic(0x45) == 0x462 &&
			 apps::trainerBattleMusic(0x58) == 0x46E && apps::trainerBattleMusic(0x59) == 0x463 &&
			 apps::trainerBattleMusic(0x56) == 0x460 && apps::trainerBattleMusic(0x65) == 0x4B2 &&
			 apps::trainerBattleMusic(2) == 0x45F && apps::trainerBattleMusic(0x62) == 0x45F);
	PT_CHECK(apps::twoTrainersMusic(0x3E) == 0x45F && apps::twoTrainersMusic(0x45) == 0x45F && apps::twoTrainersMusic(2) == 0x45F &&
			 apps::twoTrainersMusic(0x4F) == 0x45D && apps::twoTrainersMusic(0x59) == 0x463 && apps::twoTrainersMusic(0x56) == 0x460);
	PT_CHECK(apps::trainerVictory(0x4F) == 0x469 && apps::trainerVictory(0x41) == 0x46D && apps::trainerVictory(0x45) == 0x46A &&
			 apps::trainerVictory(0x49) == 0x46B && apps::trainerVictory(0x56) == 0x46C && apps::trainerVictory(0x61) == 0x4B3 &&
			 apps::trainerVictory(2) == 0x468 && apps::trainerVictory(0x3F) == 0x468);
}

// A zone's music fading to the next one's; a battle or a jingle holding the field's music, which goes on after it.
void music2(const fs::Tree &tree, std::uint16_t first, std::uint16_t second) {
	auto a = apps::GameAudio::create(tree);
	auto b = apps::GameAudio::create(tree);
	if (!a || !b) {
		PT_CHECK(false);
		return;
	}
	const std::size_t second1 = 2 * audio::kSampleRate;
	std::vector<std::int16_t> x(second1), y(second1);
	PT_CHECK(a->hear({first, 0, std::nullopt, {}}) && a->render(x));
	PT_CHECK(a->hear({second, apps::kBorderFade, std::nullopt, {}}) && a->music() == second && a->playing(1) == first);
	std::vector<std::int16_t> half(audio::kSampleRate / 2 * 2);  // half a second: the 122 frames are not over
	PT_CHECK(a->render(half) && a->playing(1) == first);
	PT_CHECK(a->hear({second, 0, std::nullopt, {}}) && a->render(x) && a->playing(1) == first);
	PT_CHECK(a->render(x) && a->playing(1) == second);
	// A battle holds the field's music: after it, the music goes on as if it had not been.
	PT_CHECK(b->hear({first, 0, std::nullopt, {}}) && b->render(x));
	std::vector<std::int16_t> after(second1), plain(second1), during(second1);
	PT_CHECK(b->hear({first, 0, apps::kWildBattleMusic, {}}) && b->battle() == apps::kWildBattleMusic && b->render(during));
	PT_CHECK(b->hear({first, 0, std::nullopt, {}}) && !b->battle() && b->render(after));
	auto c = apps::GameAudio::create(tree);
	PT_CHECK(c && c->hear({first, 0, std::nullopt, {}}) && c->render(x) && c->render(plain) && plain == after && during != plain);
	// A jingle (78 until 79) holds it the same way.
	auto d = apps::GameAudio::create(tree);
	std::vector<std::int16_t> jingle(second1), resumed(second1);
	PT_CHECK(d && d->hear({first, 0, std::nullopt, {}}) && d->render(x));
	PT_CHECK(d->hear({first, 0, std::nullopt, {apps::kPageSound}, true}) && d->render(jingle) && jingle != plain);
	PT_CHECK(d->hear({first, 0, std::nullopt, {}}) && d->render(resumed) && resumed == plain);
	// A script's stop (81) silences it; the music heard after starts from its beginning.
	auto e = apps::GameAudio::create(tree);
	auto fresh = apps::GameAudio::create(tree);
	std::vector<std::int16_t> quiet(second1), begun(second1), start(second1);
	PT_CHECK(e && fresh && e->hear({first, 0, std::nullopt, {}}) && e->render(x));
	PT_CHECK(e->hear({std::nullopt, 0, std::nullopt, {}, false, true}) && !e->music() && e->render(quiet));
	PT_CHECK(std::ranges::all_of(quiet, [](std::int16_t v) { return v == 0; }));
	PT_CHECK(e->hear({first, 0, std::nullopt, {}}) && e->music() == first && e->render(begun));
	PT_CHECK(fresh->hear({first, 0, std::nullopt, {}}) && fresh->render(start) && begun == start);
	// The scripts' volume (84 and 85) scales the field's music: 0 is silent, and it plays on beneath.
	auto f = apps::GameAudio::create(tree);
	std::vector<std::int16_t> faded(second1), back(second1), along(second1);
	apps::AudioCue silent{first, 0, std::nullopt, {}};
	silent.volume = 0;
	PT_CHECK(f && f->hear(silent) && f->render(faded) && std::ranges::all_of(faded, [](std::int16_t v) { return v == 0; }));
	PT_CHECK(f->hear({first, 0, std::nullopt, {}}) && f->render(back) && fresh->render(along) && back == along);
	// 87's sequence takes that volume in place of the field's music, which plays on.
	{
		constexpr std::uint16_t kOver = 1200;
		auto both = apps::GameAudio::create(tree), alone = apps::GameAudio::create(tree);
		std::vector<std::int16_t> mixed(second1), field(second1), louder(second1);
		apps::AudioCue on{first, 0, std::nullopt, {kOver}};
		on.over = script::SequenceVolume{kOver, 0};
		PT_CHECK(both && alone && both->hear(on) && both->render(mixed));
		PT_CHECK(alone->hear({first, 0, std::nullopt, {}}) && alone->render(field) && mixed == field);
		on.sounds.clear();
		on.over->volume = script::fullVolume;
		PT_CHECK(both->hear(on) && both->render(louder) && alone->render(field) && louder != field);
		PT_CHECK(both->playing(script::kMusicOverPlayer) == kOver);
	}
	// A restart (82) plays the music from its beginning again.
	apps::AudioCue again{first, 0, std::nullopt, {}};
	again.restart = true;
	std::vector<std::int16_t> restarted(second1);
	PT_CHECK(f->hear(again) && f->music() == first && f->render(restarted) && restarted == start);
	// A fade out (the intro's) plays the music quieter over its frames, then stops it.
	auto g = apps::GameAudio::create(tree);
	std::vector<std::int16_t> fading(audio::kSampleRate * 2), gone(second1);
	apps::AudioCue out;
	out.fadeOut = 50;
	PT_CHECK(g && g->hear({first, 0, std::nullopt, {}}) && g->render(x) && g->hear(out) && !g->music());
	PT_CHECK(g->render(fading) && !g->playing(1) && g->render(gone));
	PT_CHECK(std::ranges::all_of(gone, [](std::int16_t v) { return v == 0; }) && fading != gone);
}

// 643's volume scales the voice on its sequence's player by the square of the new volume over the sequence's own;
// one for a sequence whose player plays nothing changes nothing.
void volume643(const fs::Tree &tree, std::uint16_t music) {
	auto full = apps::GameAudio::create(tree), quiet = apps::GameAudio::create(tree), other = apps::GameAudio::create(tree);
	PT_CHECK(full && quiet && other);
	if (!full || !quiet || !other) {
		return;
	}
	apps::AudioCue cue{music, 0, std::nullopt, {}};
	PT_CHECK(full->hear(cue) && quiet->hear(cue) && other->hear(cue));
	apps::AudioCue set;
	set.sequenceVolume = script::SequenceVolume{music, 50};
	PT_CHECK(quiet->hear(set));
	set.sequenceVolume = script::SequenceVolume{apps::kPageSound, 50};
	PT_CHECK(other->hear(set));
	std::vector<std::int16_t> a(2 * audio::kSampleRate), b(a.size()), c(a.size());
	PT_CHECK(full->render(a) && quiet->render(b) && other->render(c));
	PT_CHECK(a == c);
	double sumA = 0, sumB = 0;
	for (std::size_t i = 0; i < a.size(); ++i) {
		sumA += std::abs(a[i]);
		sumB += std::abs(b[i]);
	}
	std::printf("game_audio_test: 643 at 50 leaves %.3f of the music\n", sumB / sumA);
	PT_CHECK(sumA > 0 && sumB / sumA > 0.1 && sumB / sumA < 0.2);  // (50 / 127)^2 = 0.155, for a sequence at 127
}

// A species' cry plays on its sequence's player, is heard, and ends (sound.md, Cries).
void cries(const fs::Tree &tree) {
	auto a = apps::GameAudio::create(tree);
	PT_CHECK(a.has_value());
	if (!a) {
		return;
	}
	const auto player = formats::sound::crySequence;
	apps::AudioCue cue;
	cue.cries = {427};
	PT_CHECK(a->hear(cue));
	const auto on = [&] {
		for (unsigned p = 0; p < 256; ++p) {
			if (a->playing(static_cast<std::uint8_t>(p)) == player) {
				return true;
			}
		}
		return false;
	};
	PT_CHECK(on());
	std::vector<std::int16_t> samples(2 * audio::kSampleRate / 4);
	PT_CHECK(a->render(samples) && loud(samples) > samples.size() / 4);
	std::vector<std::int16_t> rest(2 * 4 * audio::kSampleRate);
	PT_CHECK(a->render(rest) && !on());
}

// A sequence with the game's pan of 117 sounds on the right (play-audio.md, Pans).
void pannedSound(const fs::Tree &tree) {
	auto a = apps::GameAudio::create(tree);
	PT_CHECK(a.has_value());
	if (!a) {
		return;
	}
	apps::AudioCue cue;
	cue.panned = {{apps::kPageSound, apps::kCryPanFoe}};
	PT_CHECK(a->hear(cue));
	std::vector<std::int16_t> samples(2 * audio::kSampleRate / 4);
	PT_CHECK(a->render(samples));
	double left = 0, right = 0;
	for (std::size_t i = 0; i < samples.size(); i += 2) {
		left += std::abs(samples[i]);
		right += std::abs(samples[i + 1]);
	}
	PT_CHECK(right > 0 && right > 4 * left);
}

// A sweep moves a sound's pan as it plays (play-audio.md, Move sounds), here 1911:
// louder on the left at first, then on the right. A stop ends the sound.
void sweptSound(const fs::Tree &tree) {
	constexpr std::uint16_t kPound = 1911, kEvery = 1;
	constexpr std::int16_t kSide = 117;
	auto a = apps::GameAudio::create(tree);
	PT_CHECK(a.has_value());
	if (!a) {
		return;
	}
	apps::AudioCue cue;
	cue.panned = {{kPound, -kSide, {kSide, 2 * kSide, kEvery}}};
	PT_CHECK(a->hear(cue));
	std::vector<std::int16_t> samples(2 * audio::kSampleRate / 60);
	const auto leftMinusRight = [&] {
		PT_CHECK(a->render(samples));
		double out = 0;
		for (std::size_t i = 0; i < samples.size(); i += 2) {
			out += std::abs(samples[i]) - std::abs(samples[i + 1]);
		}
		return out;
	};
	const double first = leftMinusRight();
	double later = 0;
	for (int frame = 0; frame < 5; ++frame) {
		later = leftMinusRight();
	}
	PT_CHECK(first > 0 && later < 0);
	apps::AudioCue stop;
	stop.stoppedSounds = {kPound};
	PT_CHECK(a->hear(stop));
	PT_CHECK(leftMinusRight() == 0);
}

// Chatot's recorded cry (play-audio.md, Cries): a second long, higher and shorter at a higher rate, on the player's side,
// and not started again while it plays; without a rate the ordinary cry plays.
void recordedCry(const fs::Tree &tree) {
	constexpr std::size_t kFrame = audio::kSampleRate / 60;
	constexpr std::uint16_t kHigher = 0xA000;  // 1.25 times
	const auto frames = [&](std::uint16_t rate, bool again) {
		auto a = apps::GameAudio::create(tree);
		PT_CHECK(a.has_value());
		std::size_t out = 0;
		if (!a) {
			return out;
		}
		apps::Cry cry{441, apps::kCryPlain, apps::kCryPanPlayer};
		cry.recorded = rate;
		apps::AudioCue cue;
		cue.cries = {cry};
		cue.recording.assign(1000, 0xF0);
		PT_CHECK(a->hear(cue));
		PT_CHECK(a->recordedCry() && !a->playing(0));
		std::vector<std::int16_t> samples(2 * kFrame);
		double left = 0, right = 0;
		for (; a->recordedCry() && out < 600; ++out) {
			PT_CHECK(a->render(samples));
			if (again && out == 10) {
				PT_CHECK(a->hear(cue));
			}
			for (std::size_t i = 0; i < samples.size(); i += 2) {
				left += std::abs(samples[i]);
				right += std::abs(samples[i + 1]);
			}
		}
		PT_CHECK(left > 2 * right);
		return out;
	};
	const std::size_t plain = frames(audio::kPlainRate, false);
	PT_CHECK(plain >= 60 && plain <= 62 && frames(audio::kPlainRate, true) == plain);
	const std::size_t higher = frames(kHigher, false);
	PT_CHECK(higher >= 48 && higher <= 50);
}

// A cry's mode and pan (play-audio.md, Cries): the faint's lower pitch makes it longer, mode 1 cuts it off after 20
// frames, and the foe's pan puts it to the right, but to the centre in mono. Samples are rendered a frame at a time.
// The alarm starts again every 32 to 35 frames while it is on, and ends with it (tools/harness/audio_low_hp.py).
void lowHpAlarm(const fs::Tree &tree) {
	auto a = apps::GameAudio::create(tree);
	PT_CHECK(a.has_value());
	if (!a) {
		return;
	}
	const auto plays = [&a] {
		for (std::uint8_t player = 0; player < 16; ++player) {
			if (a->playing(player) == apps::kLowHpSound) {
				return true;
			}
		}
		return false;
	};
	std::vector<std::int16_t> frame(2 * (audio::kSampleRate / 60));
	apps::AudioCue cue;
	cue.lowHp = true;
	std::vector<int> starts;
	bool on = false;
	for (int k = 0; k < 200; ++k) {
		PT_CHECK(a->hear(cue));
		if (plays() && !on) {
			starts.push_back(k);
		}
		PT_CHECK(a->render(frame));
		on = plays();
	}
	PT_CHECK(starts.size() >= 5 && starts[0] == 0);
	for (std::size_t i = 1; i < starts.size(); ++i) {
		PT_CHECK(starts[i] - starts[i - 1] >= 31 && starts[i] - starts[i - 1] <= 36);
	}
	cue.lowHp = false;
	PT_CHECK(a->hear(cue) && !plays());
}

void cryModes(const fs::Tree &tree) {
	constexpr std::uint16_t starly = 396;
	constexpr std::size_t frame = audio::kSampleRate / 60;
	struct Heard {
		std::size_t frames = 0;
		double left = 0, right = 0;
	};
	bool mono = false;
	const auto hear = [&](apps::Cry cry) {
		Heard out;
		auto a = apps::GameAudio::create(tree);
		PT_CHECK(a.has_value());
		apps::AudioCue cue;
		cue.cries = {cry};
		cue.mono = mono;
		if (!a || !a->hear(cue)) {
			return out;
		}
		const auto on = [&] {
			for (unsigned p = 0; p < 256; ++p) {
				if (a->playing(static_cast<std::uint8_t>(p)) == formats::sound::crySequence) {
					return true;
				}
			}
			return false;
		};
		std::vector<std::int16_t> samples(2 * frame);
		while (on() && out.frames < 600) {
			PT_CHECK(a->render(samples));
			for (std::size_t i = 0; i < samples.size(); i += 2) {
				out.left += std::abs(samples[i]);
				out.right += std::abs(samples[i + 1]);
			}
			++out.frames;
		}
		return out;
	};
	const Heard plain = hear({starly}), faint = hear({starly, apps::kCryFaint}), cut = hear({starly, 1});
	// The Sky form's own cry (tools/harness/audio_form_cry.py): shorter than the Land form's.
	const Heard land = hear({formats::sound::cryNumber(492, 0)}), sky = hear({formats::sound::cryNumber(492, 1)});
	PT_CHECK(sky.frames > 0 && sky.frames < land.frames);
	PT_CHECK(formats::sound::cryNumber(386, 1) == 386 && formats::sound::cryNumber(487, 1) == 487);
	const Heard foe = hear({starly, apps::kCryPlain, apps::kCryPanFoe});
	mono = true;
	const Heard centred = hear({starly, apps::kCryPlain, apps::kCryPanFoe});
	std::printf("game_audio_test: Starly's cry lasts %zu frames, %zu fainting, %zu in mode 1\n", plain.frames, faint.frames,
				cut.frames);
	// 3.5 semitones down plays the wave 1.22 times as long.
	PT_CHECK(faint.frames * 10 > plain.frames * 11 && faint.frames * 10 < plain.frames * 14);
	PT_CHECK(cut.frames >= 20 && cut.frames <= 21 && cut.frames < plain.frames);
	PT_CHECK(plain.left > 0 && foe.right > 4 * foe.left);
	// In mono the foe's cry is at the centre (play-audio.md, Mono).
	PT_CHECK(centred.left > 0 && centred.right > 0.95 * centred.left && centred.right < 1.05 * centred.left);
}

// pt_play's speaker starts SDL's audio and quits it when it goes, so no audio thread runs at exit; a muted one, as the
// runs without a window make, starts none (play-audio.md, The device). SDL's dummy driver stands in for a device.
void speakerQuitsAudio(const fs::Tree &tree) {
	SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");  // false when SDL_AUDIODRIVER already names one
	{
		const play::Speaker muted(tree, true);
		PT_CHECK(!muted.on() && SDL_WasInit(SDL_INIT_AUDIO) == 0);
	}
	{
		play::Speaker speaker(tree, false);
		PT_CHECK(speaker.on() && SDL_WasInit(SDL_INIT_AUDIO) != 0);
		// The device takes its samples itself: a sound plays to its end with nothing done here.
		constexpr std::uint16_t kPage = 1500;
		constexpr std::uint8_t kPagePlayer = 4;
		apps::AudioCue cue;
		cue.sounds = {kPage};
		speaker.hear(cue);
		int waited = 0;
		for (; speaker.playing(kPagePlayer) == kPage && waited < 1000; ++waited) {
			SDL_Delay(10);
		}
		PT_CHECK(waited < 1000 && !speaker.playing(kPagePlayer));
	}
	PT_CHECK(SDL_WasInit(SDL_INIT_AUDIO) == 0);
	std::printf("game_audio_test: the speaker quits SDL's audio as it goes; a muted one starts none\n");
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("game_audio_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto zones = apps::zoneMusic(tree);
	PT_CHECK(zones && zones->size() == formats::zoneCount);
	auto a = apps::GameAudio::create(tree);
	auto b = apps::GameAudio::create(tree);
	PT_CHECK(a && b && zones);
	if (!a || !b || !zones) {
		return;
	}
	const std::uint16_t music = (*zones)[342][0];  // Route 201 by day
	std::printf("game_audio_test: Route 201's music is sequence %u by day, %u by night\n", music, (*zones)[342][1]);
	std::vector<std::int16_t> first(2 * audio::kSampleRate), again(first.size()), other(first.size());
	PT_CHECK(a->hear({music, 0, std::nullopt, {}}) && a->render(first) && loud(first) > first.size() / 4);
	// Asked again, the music goes on: the same samples as music never asked again.
	PT_CHECK(a->hear({music, 0, std::nullopt, {}}) && a->render(again));
	PT_CHECK(b->hear({music, 0, std::nullopt, {}}) && b->render(other) && b->render(other));
	PT_CHECK(again == other);
	// The page sound plays on its own player, ends, and the music goes on.
	const auto player = [&](std::uint16_t s) {
		for (unsigned p = 0; p < 256; ++p) {
			if (a->playing(static_cast<std::uint8_t>(p)) == s) {
				std::printf("game_audio_test: sequence %u on player %u\n", s, p);
				return true;
			}
		}
		return false;
	};
	PT_CHECK(a->hear({std::nullopt, 0, std::nullopt, {apps::kPageSound}}) && player(apps::kPageSound) && player(music));
	PT_CHECK(a->render(first) && !player(apps::kPageSound) && player(music) && a->music() == music);
	PT_CHECK(b->render(other) && first != other);  // the sound was heard
	// 74 stops a sound that plays: the music goes on (script-commands/000-099.md, Command 74).
	apps::AudioCue stop;
	PT_CHECK(a->hear({std::nullopt, 0, std::nullopt, {apps::kPageSound}}) && player(apps::kPageSound));
	stop.stoppedSounds = {apps::kPageSound};
	PT_CHECK(a->hear(stop) && !player(apps::kPageSound) && player(music));
	PT_CHECK(!a->hear({std::uint16_t{0xFFF0}, 0, std::nullopt, {}}));  // no such sequence
	music2(tree, music, (*zones)[412][0]);
	speakerQuitsAudio(tree);
	volume643(tree, music);
	cries(tree);
	sweptSound(tree);
	recordedCry(tree);
	lowHpAlarm(tree);
	cryModes(tree);
	pannedSound(tree);
}

}  // namespace

int main() {
	classes();
	playersRom();
	return test::finish("game_audio_test");
}
