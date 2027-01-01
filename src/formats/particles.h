#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/model_texture.h"
#include "rom/bytes.h"
#include "rom/rom.h"

// Particle files: the emitters and textures of an effect (docs/re/particles.md, where every field is explained).
namespace pt::formats::particles {

using rom::Bytes;
using rom::Error;
using rom::Result;

// The archive of the moves' files; a move's script says which (move-animations.md, command 51).
inline constexpr const char *kMoveArchive = "wazaeffect/effectdata/waza_particle.narc";

using Fx = std::int32_t;  // 4096 is 1
inline constexpr Fx kOne = 4096;
using Vector = std::array<Fx, 3>;

enum class Shape : std::uint8_t {
	Point, OnBall, OnRing, AroundRing, InBall, OnDisc, OnTube, InTube, OnHalfBall, InHalfBall,
};
enum class Facing : std::uint8_t { Viewer, AlongWay, Flat, FlatAlongWay };
enum class Axis : std::uint8_t { Z, Y, X, Own };

// How often a picture repeats across and down its square, and whether every second one is mirrored.
struct Repeats {
	std::uint8_t across = 1, down = 1;
	bool mirrorAcross = false, mirrorDown = false;
};

struct SizeBlock {
	Fx start = 0, middle = 0, end = 0;
	std::uint8_t in = 0, out = 0;  // ages, of 255
	bool loops = false;
};
struct ColourBlock {
	std::uint16_t start = 0, end = 0;
	std::uint8_t a = 0, b = 0, c = 0;  // ages, of 255
	bool picked = false, loops = false, blends = false;
};
struct AlphaBlock {
	std::uint8_t start = 0, middle = 0, end = 0;  // 0-31
	std::uint8_t spread = 0;
	std::uint8_t in = 0, out = 0;
	bool loops = false;
};
struct PictureBlock {
	std::array<std::uint8_t, 8> textures{};
	std::uint8_t count = 0, length = 0;
	bool picked = false, loops = false;
};
struct ChildBlock {
	bool pushed = false, resized = false, fades = false, staysWithEmitter = false, ownColour = false;
	std::uint8_t takesAngle = 0;  // 0 nothing, 1 the angle, 2 the angle and its speed
	Facing facing = Facing::Viewer;
	Fx randomSpeed = 0, endSize = 0;
	std::uint16_t life = 0, colour = 0;
	std::uint8_t speedShare = 0, size = 0, count = 0, firstAt = 0, every = 0, texture = 0;
	Repeats repeats;
};
struct PullBlock {
	Vector push{};
};
struct RandomPushBlock {
	Vector most{};
	std::uint16_t every = 0;
};
struct MagnetBlock {
	Vector point{};
	Fx strength = 0;
};
struct OrbitBlock {
	std::uint16_t angle = 0;
	std::uint8_t axis = 0;  // 0 x, 1 y, 2 z
};
struct FloorBlock {
	Fx y = 0, bounce = 0;
	bool bounces = false;
};
struct GatherBlock {
	Vector point{};
	Fx share = 0;
};

struct Emitter {
	Shape shape = Shape::Point;
	Facing facing = Facing::Viewer;
	Axis axis = Axis::Z;
	bool turns = false, randomAngle = false, endsItself = false, particlesStay = false;
	bool randomPhase = false, childrenFirst = false, parentsHidden = false;
	bool flatTurnsDiagonal = false, flatInXZ = false, flatToMiddle = false;
	Vector offset{}, ownAxis{};
	Fx burst = 0, radius = 0, length = 0, outSpeed = 0, axisSpeed = 0, size = 0, widthRatio = 0, stretch = 0;
	std::uint16_t colour = 0, wait = 0, firstAngle = 0, emits = 0, life = 0;
	std::int16_t turnLeast = 0, turnMost = 0;
	std::uint8_t sizeSpread = 0, lifeSpread = 0, speedSpread = 0;
	std::uint8_t every = 1, alpha = 0, air = 0, texture = 0, round = 0;
	std::uint8_t sizeActsOn = 0;  // 0 both, 1 the width, 2 the height
	Repeats repeats;
	std::array<Fx, 2> middle{};  // moved by it, in half widths and half heights
	std::optional<SizeBlock> sizes;
	std::optional<ColourBlock> colours;
	std::optional<AlphaBlock> alphas;
	std::optional<PictureBlock> pictures;
	std::optional<ChildBlock> child;
	std::optional<PullBlock> pull;
	std::optional<RandomPushBlock> randomPush;
	std::optional<MagnetBlock> magnet;
	std::optional<OrbitBlock> orbit;
	std::optional<FloorBlock> floor;
	std::optional<GatherBlock> gather;
};

struct Picture {
	Image image;
	Repeats repeats;  // across and down 2 where the texture repeats past its edge, 1 where it does not
};

struct Effect {
	std::vector<Emitter> emitters;
	std::vector<Picture> pictures;
};

// An error for a wrong tag or size, a part outside the file, a shape or texture out of range, a wait of 0 steps between
// bursts, and a texture of a kind no file has.
[[nodiscard]] Result<Effect> read(Bytes file);

}  // namespace pt::formats::particles
