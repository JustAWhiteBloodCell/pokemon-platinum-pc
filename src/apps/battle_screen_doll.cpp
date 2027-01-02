#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

#include "apps/battle_screen_parts.h"

// A substitute's doll in a battler's place: it stands there from the end of Substitute, steps aside for each move of its
// owner, and goes when it breaks (docs/design/battle-view.md, A substitute's doll).
namespace pt::apps::battle_parts {

namespace {

// The battle's own scripts that slide a battler in and out and let the doll fade, and the sounds they ask for.
constexpr std::uint32_t kSlidesIn = 15, kSlidesOut = 16, kFades = 26;
constexpr std::uint16_t kSlideSound = 1983, kFadeSound = 1984;
// Frames: from a slide out to the one in, the place changing hands a little before; from that to a move; to what follows
// the doll's return; and from the doll's fade to its being gone and to the slide in.
constexpr std::uint8_t kEndToOut = 4;  // from a move's last command
constexpr std::uint32_t kOutToIn = 33, kChanges = 31, kInToMove = 32, kInToNext = 39, kFaded = 20, kFadeToIn = 72;

Beat scene(std::uint32_t number, std::uint8_t b) { return {.kind = Beat::Kind::Scene, .side = b, .number = number}; }
Beat doll(std::uint8_t b, Doll state) { return {.kind = Beat::Kind::Doll, .side = b, .number = std::to_underlying(state)}; }
Beat away(std::uint8_t b, bool gone) { return {.kind = Beat::Kind::Away, .side = b, .number = gone ? 1u : 0u}; }

// One slides out and the other in: the doll for its owner, or back.
std::array<Beat, 8> changes(std::uint8_t b, Doll to, std::uint32_t after) {
	return {scene(kSlidesOut, b), sound(kSlideSound, panOf(b)), wait(kChanges), doll(b, to), wait(kOutToIn - kChanges),
			scene(kSlidesIn, b), sound(kSlideSound, panOf(b)), wait(after)};
}

constexpr std::uint32_t kSubstituteMove = 164;

}  // namespace

void fadeDoll(std::deque<Beat> &beats, std::uint8_t b, std::uint32_t after) {
	for (const Beat &beat : {scene(kFades, b), sound(kFadeSound, panOf(b)), wait(kFaded), away(b, true), wait(kFadeToIn - kFaded), doll(b, Doll::None),
							 away(b, false), scene(kSlidesIn, b), sound(kSlideSound, panOf(b)), wait(after)}) {
		beats.push_back(beat);
	}
}

void standDolls(std::span<assets::PokemonSprite> sprites, std::span<const Doll> dolls, const std::optional<MovePictures> &moving,
				const std::array<assets::PokemonSprite, 2> &pictures) {
	for (std::size_t b = 0; b < std::min(sprites.size(), dolls.size()); ++b) {
		if (dolls[b] != Doll::Stands && !(moving && moving->bringsDoll() && moving->use().attacker == b)) {
			continue;
		}
		const assets::PokemonSprite &doll = pictures[b % pictures.size()];
		if (doll.picture.rgba.empty()) {
			continue;  // it can't be read: the battler stays in sight
		}
		sprites[b].picture = doll.picture;	// over the battler's own shadow
		sprites[b].height = doll.height;
		sprites[b].rise = doll.rise;
		sprites[b].shadowShift = 0;
	}
}

void playDolls(std::deque<Beat> &beats, std::span<const Doll> dolls, const std::optional<BattleState> &after) {
	std::array<Doll, 4> now{};
	std::ranges::copy(dolls.first(std::min(dolls.size(), now.size())), now.begin());
	std::deque<Beat> out;
	std::optional<Beat> playing;  // the Pictures beat whose end is to come
	for (std::size_t n = 0; n < beats.size(); ++n) {
		const Beat &beat = beats[n];
		const std::uint8_t b = beat.side % now.size();
		if (beat.kind == Beat::Kind::Doll) {
			now[b] = static_cast<Doll>(beat.number);
		} else if (beat.kind == Beat::Kind::Enter) {
			now[b] = Doll::None;
		} else if (beat.kind == Beat::Kind::Pictures) {
			playing = beat;
			if (now[b] == Doll::Stands && beat.number != kSubstituteMove) {
				std::ranges::copy(changes(b, Doll::Aside, kInToMove), std::back_inserter(out));
				now[b] = Doll::Aside;
			}
		}
		out.push_back(beat);
		if (beat.kind != Beat::Kind::PicturesEnd || !playing) {
			continue;
		}
		if (now[playing->side % now.size()] == Doll::Aside) {
			// The hold after the last sound is the time until the target blinks, which comes after the doll's return here.
			const auto held = std::prev(out.end(), 2);
			if (held->kind == Beat::Kind::Wait) {
				out.erase(held);
			}
			out.back().entry = kEndToOut;
		}
		const Beat played = *std::exchange(playing, std::nullopt);
		const std::uint8_t user = played.side % now.size();
		const bool leaves = n + 1 < beats.size() && beats[n + 1].kind == Beat::Kind::Away && beats[n + 1].side == user && beats[n + 1].number != 0;
		if (played.number == kSubstituteMove) {
			out.push_back(doll(user, now[user] = Doll::Stands));
		} else if (now[user] == Doll::Aside && !leaves) {
			std::ranges::copy(changes(user, Doll::Stands, kInToNext), std::back_inserter(out));
			now[user] = Doll::Stands;
		}
	}
	beats = std::move(out);
	for (std::uint8_t b = 0; after && b < std::min<std::size_t>(after->count, dolls.size()); ++b) {
		const bool has = (after->battlers[b].condition & sim::battle::kSubstitute) != 0;
		if (has != (now[b] != Doll::None)) {
			beats.push_back(doll(b, has ? Doll::Stands : Doll::None));
		}
	}
}

}  // namespace pt::apps::battle_parts
