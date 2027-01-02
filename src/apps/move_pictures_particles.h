#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <vector>

#include "apps/move_pictures_motion.h"
#include "formats/particles.h"

// An effect of a particle file as it plays over a battle (docs/re/particles.md, A particle's step; docs/design/
// move-pictures.md). Drawing only: nothing of it is in a saved state, and its random numbers are its own.
namespace pt::apps {

// The effects' random numbers, by the game's rule; a picture need not be the game's to the dot.
struct ParticleDice {
	std::uint32_t word = 1;
	std::uint32_t next();                       // 32 bits
	std::int32_t upTo(std::int32_t most);       // 0 to under `most`
	std::int32_t either(std::int32_t most);     // -most to most
};

// Where particles are seen from (docs/re/particles.md, Cameras): in front of the screen's middle, turned to a point of the
// screen, from the side and above, or from below.
struct ParticleEye {
	std::array<formats::particles::Fx, 2> looksAt{};
	bool aslant = false;
	bool fromBelow = false;	 // the flat view of a contest and of Bubble
};

// What a script gives an emitter in place of its file's own.
struct ParticleAim {
	using Vector = formats::particles::Vector;
	std::optional<Vector> way{};			   // of the speed along the axis, as long as it is
	std::optional<Vector> magnet{}, gather{};  // of those blocks' points, from the emitter's place; nothing without them
	ParticleEye eye{};
};

class ParticlePlay {
public:
	using Fx = formats::particles::Fx;
	using Vector = formats::particles::Vector;

	struct Child {
		Vector at{}, speed{}, home{};
		Fx size = 0;
		std::uint16_t angle = 0, age = 0, life = 0;
		std::int16_t turn = 0;
		std::uint8_t alpha = 0;
		std::uint16_t colour = 0;
	};
	struct Particle {
		Vector at{}, speed{}, home{};  // from the emitter's place `home`
		Fx size = 0, scale = 0;        // `scale` the size block's now
		std::uint16_t angle = 0, age = 0, life = 0, colour = 0;
		std::int16_t turn = 0;
		std::uint8_t alpha = 0, blockAlpha = 0, picture = 0, picked = 0, phase = 0;
	};
	struct Emitter {
		const formats::particles::Emitter *is = nullptr;
		std::uint32_t id = 0;
		Vector place{};  // where the script puts it; its own offset is added
		EmitterPath path{};  // its place from now on, a step each
		std::int32_t walked = 0;  // steps along it; under 0 until the first is shown
		std::optional<Vector> way{}, magnet{}, gather{};  // ParticleAim's
		ParticleEye eye{};
		std::uint32_t count = 0, waits = 0;
		Fx rest = 0;     // of a particle, kept for the next burst
		std::deque<Particle> particles;  // the newest first
		std::deque<Child> children;
	};

	// The effect's file, which must outlive the play.
	explicit ParticlePlay(const formats::particles::Effect &effect, std::uint32_t dice = 1) : effect_(&effect), dice_{dice} {}

	// Starts emitter `n` at `place`; a number the file does not have starts none. Gives its id, for `follow`.
	std::uint32_t start(std::size_t n, Vector place, const ParticleAim &aim = {});
	// Sends the emitter along a path, if it still plays.
	void follow(std::uint32_t id, EmitterPath path);
	void step();
	// Its particles are larger the nearer they are, from now on; flat before.
	void deepen() { deep_ = true; }
	[[nodiscard]] bool deep() const { return deep_; }
	// Steps the game's particles are ahead of what its screen shows, and so of these.
	static constexpr int kShownLate = 3;
	// Whether an emitter still plays in the game: a script's command 50 waits for none. What is to be seen of it lasts
	// kShownLate steps more.
	[[nodiscard]] bool plays() const;
	[[nodiscard]] const std::deque<Emitter> &emitters() const { return emitters_; }  // the last started first
	[[nodiscard]] const formats::particles::Effect &effect() const { return *effect_; }

	static constexpr std::size_t kMostParticles = 200, kMostEmitters = 20;  // the game's room

private:
	void bear(Emitter &e);
	void stepParticle(Emitter &e, Particle &p);
	static Vector drawnPlace(const Emitter &e);
	void bearChildren(Emitter &e, const Particle &p);
	[[nodiscard]] std::size_t alive() const;

	const formats::particles::Effect *effect_;
	ParticleDice dice_;
	std::deque<Emitter> emitters_;
	std::uint32_t ids_ = 0;
	bool deep_ = false;
};

// Draws what plays now over `out`, 256 x 192, the middle of which is the effects' origin.
void drawParticles(formats::Image &out, const ParticlePlay &play);

}  // namespace pt::apps
