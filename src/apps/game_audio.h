#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "apps/play.h"
#include "audio/player.h"
#include "audio/recording.h"
#include "formats/move_animation.h"
#include "formats/sound.h"
#include "fs/tree.h"
#include "sim/battle.h"

// The audio of play (docs/design/play-audio.md): what the simulation's state asks to be heard, played through
// src/audio's player. It reads the state, as drawing does; the simulation never waits on it.
namespace pt::apps {

// A cry asked for: the species, how it is played (kCryModes) and the game's pan, -127 (left) to 127 (right).
struct Cry {
	// A species alone is its plain cry from the centre, as the field plays it.
	constexpr Cry(std::uint16_t of = 0, std::uint8_t played = 0, std::int8_t at = 0)  // NOLINT(google-explicit-constructor)
		: species(of), mode(played), pan(at) {}
	std::uint16_t species;
	std::uint8_t mode;
	std::int8_t pan;
	// The rate factor a Chatot's cry plays the recording of the cue at (audio::Recording); 0 for the ordinary cry.
	std::uint16_t recorded = 0;
	bool operator==(const Cry &) const = default;
};

// How a cry's mode plays it (play-audio.md, Cries): its pitch, 64 a semitone, and the frames after which it is cut
// off, 0 for none. Modes with a second copy or a wave form of their own play as mode 0 here.
struct CryMode {
	std::int16_t pitch = 0;
	std::uint16_t cutOff = 0;
};
inline constexpr std::array<CryMode, 15> kCryModes{{{0, 0},
												   {0, 20},
												   {64, 0},
												   {192, 30},
												   {0, 0},
												   {-224, 0},
												   {44, 0},
												   {-128, 11},
												   {60, 60},
												   {0, 0},
												   {-44, 100},
												   {-96, 0},
												   {-96, 20},
												   {0, 0},
												   {0, 0}}};
// Battle cries' modes and pans (play-audio.md, Cries).
inline constexpr std::uint8_t kCryPlain = 0, kCryFaint = 5, kCryWeak = 11;
inline constexpr std::int8_t kCryPanFoe = 117, kCryPanPlayer = -117;

// A sequence started at the game's pan, -127 (left) to 127 (right); played as half of it from the centre, as a cry's
// (play-audio.md, Pans).
struct PannedSound {
	std::uint16_t sequence = 0;
	std::int8_t pan = 0;
	formats::move_animation::Sweep sweep{};
	bool operator==(const PannedSound &) const = default;
};

// What one step asks to be heard.
struct AudioCue {
	std::optional<std::uint16_t> music;   // the field's music now; none: what plays goes on
	std::uint16_t fade = 0;               // frames the field's music before fades out over, when `music` is new
	std::optional<std::uint16_t> battle;  // the battle's music or its victory; while set the field's music is held
	std::vector<std::uint16_t> sounds;    // sequences started this step, in order
	bool paused = false;                  // a jingle holds the field's music (78 until 79)
	bool stopped = false;                 // a script stopped the field's music (81); a later `music` starts it anew
	std::uint8_t volume = script::fullVolume;  // the field music's volume from the scripts (84, 85 and 819), 0-127
	// The sequence 87 plays as the current music, and the volume 84 and 85 give it (play-audio.md, Command 87)
	std::optional<script::SequenceVolume> over{};
	bool restart = false;  // a script starts the field's music again from its beginning (82)
	std::uint16_t fadeOut = 0;  // frames the field's music fades out over, then stops; 0 for none
	// A volume 643 asked for since the last cue, for the player of its sequence (play-audio.md, Volume)
	std::optional<script::SequenceVolume> sequenceVolume{};
	std::vector<Cry> cries{};  // cries started this step, in order, after the sounds
	std::vector<PannedSound> panned{};  // sequences started this step with a pan, after the cries
	bool lowHp = false;        // the low HP alarm sounds, again and again
	bool mono = false;         // the options' sound is MONO: every voice at the centre
	std::vector<std::uint16_t> stoppedSounds{};  // sequences a script stopped this step (74), before the sounds start
	std::vector<std::uint8_t> recording{};  // Chatot's recorded cry, for a cry with a `recorded` rate
	bool operator==(const AudioCue &) const = default;
};

// Sequences of the sound archive (play-audio.md).
inline constexpr std::uint16_t kLowHpSound = 1796;
inline constexpr std::uint8_t kLowHpGap = 4;  // steps from the alarm's end to its next start
inline constexpr std::uint16_t kWildBattleMusic = 1116, kWildVictory = 1127, kBumpSound = 1537;
// A ledge's jump (field-movement.md, Ledges): its sound on the jump's frame 2, and the landing's as it ends.
inline constexpr std::uint16_t kJumpSound = 0x60B, kLandingSound = 0x647, kJumpSoundFrame = 2;
// A slope's sound, as each step on it begins (field-movement.md, Slopes).
inline constexpr std::uint16_t kSlopeSound = 0x654;
// A boulder's push, as it begins (boulder-holes.md, The push); its landing in a hole is sim::kFallSound.
inline constexpr std::uint16_t kPushSound = 0x627;
// A snowball breaking (ice-and-snow.md, Snowballs; tools/harness/field_snowballs.py).
inline constexpr std::uint16_t kSnowballSound = 0x65B;
// Push tiles, from the step onto the first until the way on is barred (field-movement.md, Push tiles).
inline constexpr std::uint16_t kSpinSound = 0x658;
// A wild battle's music, by the foe's species (play-audio.md, The battles' music).
[[nodiscard]] std::uint16_t wildBattleMusic(std::uint16_t species);
// A trainer class's battle music and victory (play-audio.md, The battles' music).
[[nodiscard]] std::uint16_t trainerBattleMusic(std::uint8_t trainerClass);
// Against two trainers, by the first one's class: fewer classes have music of their own.
[[nodiscard]] std::uint16_t twoTrainersMusic(std::uint8_t firstClass);
[[nodiscard]] std::uint16_t trainerVictory(std::uint8_t trainerClass);
// The options' Sound value for MONO; 0 is STEREO (options.md).
inline constexpr std::uint8_t kSoundMono = 1;
// Getting on the bicycle (play-audio.md, The bicycle), and the music of surfing (play-audio.md, Surfing).
inline constexpr std::uint16_t kBikeSound = 0x618, kSurfMusic = 0x47F;
// Frames the field's music fades out over before the next (play-audio.md, The field's music): across a border; after a
// warp, whose fade began before the zone changed; and on or off the bicycle or the water.
inline constexpr std::uint16_t kBorderFade = 122, kWarpFade = 74, kRideFade = 120;
// The hours the zones' night music is for: from 20:00 to 3:59.
inline constexpr std::uint8_t kNightFrom = 20, kNightUntil = 4;
// The music the story gives `zone` in place of its own, by the script flags; none for its own (play-audio.md, The
// story's music).
[[nodiscard]] std::optional<std::uint16_t> storyMusic(const script::ScriptState &scripts, std::uint16_t zone,
													  bool night);

// The music that plays as a trainer sees the player, by the trainer's class (play-audio.md, The trainers' music).
struct SightMusic {
	std::uint16_t trainerClass = 0, music = 0;
};
inline constexpr rom::CodeTable kSightMusicTable{std::nullopt, 0xEC3E0};
inline constexpr std::size_t kSightMusicPairs = 79;
inline constexpr std::uint16_t kOtherSightMusic = 1101;  // of a class the table does not have
[[nodiscard]] rom::Result<std::vector<SightMusic>> readSightMusic(const rom::Image &image);

// What the battle's screen shows as a cue is made: none, a battle, or one with its victory's music on. A battle is over in
// the game before its last lines are shown, so its screen says when its music changes and ends.
enum class BattleShown : std::uint8_t { None, Fighting, Won };

// Makes each step's cue from the game, remembering what the step before showed.
class AudioCues {
public:
	// `data` (the trainers' classes) outlives this. Without `sights` every trainer's music is kOtherSightMusic.
	AudioCues(std::vector<std::array<std::uint16_t, 2>> zones, const sim::battle::Data *data,
			  std::vector<SightMusic> sights = {})
		: zones_(std::move(zones)), sights_(std::move(sights)), data_(data) {}
	// The cue after a step of the game. `stepped` says whether the game itself stepped, so its heard sounds are this
	// step's; `more` are other sounds of the step (the menus').
	[[nodiscard]] AudioCue next(const Game &game, bool stepped, std::span<const std::uint16_t> more = {},
								BattleShown shown = BattleShown::None);

	// Adds a battle's cries: the player's Chatot cries as its recording, in the modes the game plays it in.
	static void addBattleCries(const Game &game, std::span<const Cry> cries, AudioCue &cue);

private:
	void chooseField(const Game &game, AudioCue &cue);
	void chooseHeld(const Game &game, BattleShown shown, AudioCue &cue);
	void movedSounds(const sim::FieldState &state, AudioCue &cue) const;
	[[nodiscard]] std::uint8_t classOf(std::uint16_t trainer) const;

	std::vector<std::array<std::uint16_t, 2>> zones_;  // each zone's music by day and by night
	std::vector<SightMusic> sights_;
	const sim::battle::Data *data_;
	std::optional<std::uint16_t> zone_;
	std::uint16_t zoneMusic_ = 0;  // the zone's, as last chosen
	bool fought_ = false;          // a battle was on at the last cue
	std::uint16_t battle_ = 0, victory_ = 0;  // the last battle's music and its victory's
	bool onWater_ = false;  // the player surfs, or gets on the Pokémon to
	bool surfing_ = false;  // they got on in play, with no warp since: its music plays
	std::optional<std::uint16_t> music_;  // the field's at the last cue
	sim::Ride ride_ = sim::Ride::Walk;
	std::optional<sim::Fall> fall_;
	std::optional<std::uint8_t> starts_;  // the scripts' `musicStarts` at the last cue
	std::optional<script::SequenceVolume> sequenceVolume_;  // the scripts' at the last cue
	std::int32_t x_ = 0, z_ = 0;
	sim::Motion motion_ = sim::Motion::Stand;
};

// The players of the sound archive, mixed. The field's music and the battle's have a player each; any other sequence
// starts on the player its record names, in place of what that player plays; a cry on its sequence's. Music asked again while it plays goes
// on. Deterministic: the same cues and render calls give the same samples.
class GameAudio {
public:
	// The archive's bytes are views into the tree's image, which must outlive this.
	[[nodiscard]] static rom::Result<GameAudio> create(const fs::Tree &tree);

	// A step's cue. A sequence that cannot be read is an error, and nothing of the cue after it starts.
	[[nodiscard]] rom::Result<void> hear(const AudioCue &cue);
	// The next samples of every player, added (left, right, left, ...).
	[[nodiscard]] rom::Result<void> render(std::span<std::int16_t> stereo);
	// The sequence a player plays, if any; the field's music is reported on its record's player, held or not.
	[[nodiscard]] std::optional<std::uint16_t> playing(std::uint8_t player) const;
	[[nodiscard]] bool recordedCry() const { return recorded_.has_value(); }
	[[nodiscard]] std::optional<std::uint16_t> music() const { return music_; }
	[[nodiscard]] std::optional<std::uint16_t> battle() const { return battle_ ? std::optional(battle_->sequence) : std::nullopt; }

private:
	struct Voice {
		std::uint16_t sequence = 0;
		std::uint8_t player = 0;
		std::unique_ptr<audio::Player> sound;
		double gain = 1;  // a volume set by 643, in place of the sequence's own
		std::uint8_t volume = 127;  // the sequence's own
		std::uint64_t cutOff = 0;   // samples left before it stops, 0 for none (a cry's mode)
		std::int32_t moved = 0;     // the pan `sweep` has moved to: the game counts it from 0, not from the first pan
		formats::move_animation::Sweep sweep{};
		std::uint64_t swept = 0;    // samples since the pan last moved
	};
	explicit GameAudio(formats::sound::Archive archive) : archive_(std::move(archive)) {}
	rom::Result<std::unique_ptr<Voice>> voice(std::uint16_t sequence);
	rom::Result<void> lowHpAlarm(bool on);
	rom::Result<std::unique_ptr<Voice>> cry(const Cry &cry);
	std::unique_ptr<Voice> voiceOf(std::uint16_t sequence, const audio::LoadedSong &song) const;
	static void movePan(Voice &voice, std::uint64_t samples);
	rom::Result<void> add(Voice &voice, std::span<std::int32_t> sum, double gain);

	formats::sound::Archive archive_;
	std::map<std::uint16_t, std::unique_ptr<const audio::LoadedSong>> songs_;  // by sequence, read once
	std::map<std::uint16_t, std::unique_ptr<const audio::LoadedSong>> cries_;  // by species, read once
	std::unique_ptr<Voice> field_, battle_;
	std::map<std::uint8_t, std::unique_ptr<Voice>> sounds_;  // by player
	std::optional<audio::Recording> recorded_;  // Chatot's cry, on no player
	std::optional<std::uint16_t> music_;    // the field's music asked for last
	std::optional<std::uint8_t> alarmQuiet_;  // steps the low HP alarm has been silent, while it is on
	bool paused_ = false;
	bool mono_ = false;
	std::uint8_t volume_ = script::fullVolume;
	std::optional<script::SequenceVolume> over_;  // the cue's
	std::uint64_t fadeLeft_ = 0, fadeTotal_ = 0;  // in samples, while the field's music fades out
	std::vector<std::int16_t> scratch_;
};

}  // namespace pt::apps
