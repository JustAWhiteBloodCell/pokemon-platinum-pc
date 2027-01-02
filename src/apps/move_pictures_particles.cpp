#include "apps/move_pictures_particles.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

namespace pt::apps {

namespace particles = formats::particles;

namespace {

using Fx = particles::Fx;
using Vector = particles::Vector;
using particles::kOne;

constexpr std::uint32_t kDiceTimes = 0x5EEDF715, kDicePlus = 0x1B0CB173;  // particles.md, A particle's step
constexpr int kOldest = 255, kOldestShare = 0xFFFF;	 // an age of 255, and in 256ths
// Steps from a script's command until the game's screen shows an emitter's first particles, less the first one's.
constexpr int kShownAfter = 2;
constexpr std::int32_t kAirless = 384, kAirBits = 9;  // the speed x (384 + air) / 512
constexpr std::uint8_t kAlphaMost = 31;
constexpr double kTurn = 65536.0;
constexpr double kUnitsADot = 4096.0 / 24;	 // as the game projects them (particles.md, Cameras)

Fx times(Fx a, Fx b) { return static_cast<Fx>((std::int64_t{a} * b) >> 12); }
Fx share(Fx value, std::int32_t of, std::int32_t whole) { return static_cast<Fx>(std::int64_t{value} * of / whole); }
// A step of the air's, rounded down.
Fx slowed(Fx speed, std::uint8_t air) { return static_cast<Fx>((std::int64_t{speed} * (kAirless + air)) >> kAirBits); }
Vector sum(const Vector &a, const Vector &b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Vector scaled(const Vector &v, Fx by) { return {times(v[0], by), times(v[1], by), times(v[2], by)}; }

Fx sine(std::uint32_t angle) { return static_cast<Fx>(std::lround(std::sin(angle * 2.0 * std::numbers::pi / kTurn) * kOne)); }
Fx cosine(std::uint32_t angle) { return sine(angle + 0x4000); }

Vector unit(const Vector &v) {
	const double x = v[0], y = v[1], z = v[2], length = std::sqrt(x * x + y * y + z * z);
	if (length == 0) {
		return {};
	}
	const auto part = [&](double c) { return static_cast<Fx>(std::lround(c / length * kOne)); };
	return {part(x), part(y), part(z)};
}

Vector cross(const Vector &a, const Vector &b) {
	return {times(a[1], b[2]) - times(a[2], b[1]), times(a[2], b[0]) - times(a[0], b[2]), times(a[0], b[1]) - times(a[1], b[0])};
}

Vector axisOf(const particles::Emitter &e) {
	switch (e.axis) {
	case particles::Axis::Z: return {0, 0, kOne};
	case particles::Axis::Y: return {0, kOne, 0};
	case particles::Axis::X: return {kOne, 0, 0};
	case particles::Axis::Own: break;
	}
	return unit(e.ownAxis);
}

// A value that goes from `start` to `middle` by `in`, stays until `out`, and goes to `end`.
Fx between(Fx start, Fx middle, Fx end, int in, int out, int age) {
	if (age < in) {
		return start + (middle - start) * age / in;
	}
	return age < out || out >= kOldest ? middle : end + (middle - end) * (kOldest - age) / (kOldest - out);
}

std::uint16_t blended(std::uint16_t from, std::uint16_t to, int at, int whole) {
	std::uint32_t out = 0;
	for (const int shift : {0, 5, 10}) {
		const int a = from >> shift & 31, b = to >> shift & 31;
		out |= static_cast<std::uint32_t>(whole > 0 ? a + (b - a) * at / whole : b) << shift;
	}
	return static_cast<std::uint16_t>(out);
}

std::uint16_t colourAt(const particles::ColourBlock &c, std::uint16_t own, int age) {
	if (age < c.a) {
		return c.start;
	}
	if (age < c.b) {
		return c.blends ? blended(c.start, own, age - c.a, c.b - c.a) : own;
	}
	if (age < c.c) {
		return c.blends ? blended(own, c.end, age - c.b, c.c - c.b) : c.end;
	}
	return c.end;
}

// `v` turned by `angle` about one axis.
Vector turned(Vector v, std::uint8_t axis, std::uint16_t angle) {
	const std::size_t a = (axis + 1u) % 3, b = (axis + 2u) % 3;
	const Fx s = sine(angle), c = cosine(angle), x = v[a], y = v[b];
	v[a] = times(x, c) - times(y, s);
	v[b] = times(x, s) + times(y, c);
	return v;
}

}  // namespace

std::uint32_t ParticleDice::next() { return word = word * kDiceTimes + kDicePlus; }
std::int32_t ParticleDice::upTo(std::int32_t most) {
	return static_cast<std::int32_t>(std::int64_t{most} * (next() >> 16) >> 16);
}
std::int32_t ParticleDice::either(std::int32_t most) { return upTo(2 * most + 1) - most; }

std::uint32_t ParticlePlay::start(std::size_t n, Vector place, const ParticleAim &aim) {
	const std::uint32_t id = ids_++;
	if (n >= effect_->emitters.size() || emitters_.size() >= kMostEmitters) {
		return id;
	}
	const particles::Emitter &e = effect_->emitters[n];
	Emitter started;
	started.is = &e;
	started.id = id;
	started.place = place;
	started.way = aim.way;
	started.magnet = aim.magnet;
	started.gather = aim.gather;
	started.eye = aim.eye;
	started.waits = static_cast<std::uint16_t>(e.wait + kShownAfter);
	emitters_.push_front(std::move(started));
	return id;
}

void ParticlePlay::follow(std::uint32_t id, EmitterPath path) {
	if (const auto e = std::ranges::find(emitters_, id, &Emitter::id); e != emitters_.end()) {
		if (path.empty()) {
			return;
		}
		e->place = {path.front()[0], path.front()[1], e->place[2]};
		e->path = std::move(path);
		e->walked = -kShownAfter - 1;  // its first step is made at the first place
	}
}

std::size_t ParticlePlay::alive() const {
	std::size_t out = 0;
	for (const Emitter &e : emitters_) {
		out += e.particles.size() + e.children.size();
	}
	return out;
}

void ParticlePlay::bear(Emitter &e) {
	using particles::Shape;
	const particles::Emitter &is = *e.is;
	// The speed goes along the script's way or the file's own vector, whatever axis the shape stands on.
	const Vector axis = axisOf(is), way = e.way ? *e.way : unit(is.ownAxis);
	const Vector across = unit(cross(axis, std::abs(axis[1]) < kOne ? Vector{0, kOne, 0} : Vector{kOne, 0, 0}));
	const Vector up = cross(axis, across);
	const auto random = [&] { return unit({dice_.either(kOne), dice_.either(kOne), dice_.either(kOne)}); };
	const auto ring = [&](std::uint32_t angle) { return sum(scaled(across, cosine(angle)), scaled(up, sine(angle))); };

	e.rest += is.burst;
	const Fx count = e.rest / kOne;
	e.rest %= kOne;
	for (Fx k = 0; k < count && alive() < kMostParticles; ++k) {
		Vector at{}, out{};
		switch (is.shape) {
		case Shape::Point: break;
		case Shape::OnBall:
		case Shape::OnHalfBall: at = scaled(random(), is.radius); break;
		case Shape::InBall:
		case Shape::InHalfBall: at = scaled(scaled(random(), is.radius), dice_.upTo(kOne)); break;
		case Shape::OnRing: at = scaled(ring(dice_.next() >> 16), is.radius); break;
		case Shape::AroundRing: at = scaled(ring(static_cast<std::uint32_t>(0x10000 * std::int64_t{k} / count)), is.radius); break;
		case Shape::OnDisc: at = scaled(scaled(ring(dice_.next() >> 16), is.radius), dice_.upTo(kOne)); break;
		case Shape::OnTube:
		case Shape::InTube:
			at = scaled(ring(dice_.next() >> 16), is.radius);
			if (is.shape == Shape::InTube) {
				at = scaled(at, dice_.upTo(kOne));
			}
			out = unit(at);
			at = sum(at, scaled(axis, dice_.either(is.length)));
			break;
		}
		if (is.shape == Shape::OnHalfBall || is.shape == Shape::InHalfBall) {
			const Fx along = times(at[0], axis[0]) + times(at[1], axis[1]) + times(at[2], axis[2]);
			if (along < 0) {
				at = {-at[0], -at[1], -at[2]};
			}
		}
		out = out == Vector{} ? unit(at) : out;
		out = out == Vector{} ? is.shape == Shape::OnTube ? ring(dice_.next() >> 16) : random() : out;
		// A value times 1 + S/256 down to 1 - S/256.
		const auto spread = [&](Fx value, int by) { return share(value, kOldest + by - dice_.upTo(2 * by + 1), 256); };
		Particle p;
		p.at = at;
		p.home = sum(e.place, is.offset);
		p.speed = sum(scaled(out, spread(is.outSpeed, is.speedSpread)), scaled(way, spread(is.axisSpeed, is.speedSpread)));
		p.size = spread(is.size, is.sizeSpread);
		p.scale = kOne;
		p.colour = is.colour;
		p.picture = is.texture;
		p.alpha = is.alpha;
		p.blockAlpha = kAlphaMost;
		if (is.colours && is.colours->picked) {
			p.picked = static_cast<std::uint8_t>(dice_.upTo(3));
			p.colour = std::array{is.colours->start, is.colour, is.colours->end}[p.picked];
		}
		p.angle = is.randomAngle ? static_cast<std::uint16_t>(dice_.next() >> 16) : is.firstAngle;
		p.turn = is.turns ? static_cast<std::int16_t>(is.turnLeast + dice_.upTo(is.turnMost - is.turnLeast + 1)) : std::int16_t{0};
		p.life = static_cast<std::uint16_t>(is.life - share(is.life, dice_.upTo(is.lifeSpread + 1), 256));
		if (is.pictures && is.pictures->picked) {
			p.picture = is.pictures->textures[static_cast<std::size_t>(dice_.upTo(is.pictures->count))];
		}
		p.phase = is.randomPhase ? static_cast<std::uint8_t>(dice_.upTo(256)) : std::uint8_t{0};
		e.particles.push_front(p);
	}
}

void ParticlePlay::stepParticle(Emitter &e, Particle &p) {
	const particles::Emitter &is = *e.is;
	const int lived = p.life > 0 ? std::min(kOldest, kOldestShare / p.life * p.age / 256) : kOldest;
	// It is at 255 at a round's end and not at 0 again: the next round goes on from there.
	const int round = is.round > 0 ? (kOldestShare / is.round * p.age / 256 + p.phase) & kOldest : lived;
	const auto ageOf = [&](bool loops) { return loops ? round : lived; };
	if (const auto &s = is.sizes) {
		p.scale = between(s->start, s->middle, s->end, s->in, s->out, ageOf(s->loops));
	}
	if (const auto &c = is.colours; c && !c->picked) {
		p.colour = colourAt(*c, is.colour, ageOf(c->loops));
	}
	if (const auto &a = is.alphas) {
		const Fx value = between(a->start, a->middle, a->end, a->in, a->out, ageOf(a->loops));
		p.blockAlpha = static_cast<std::uint8_t>(share(value, kOldest - dice_.upTo(a->spread + 1), 256));
	}
	if (const auto &t = is.pictures; t && !t->picked) {
		const int age = ageOf(t->loops);
		for (std::size_t n = 0; n < t->count; ++n) {
			if (age < static_cast<int>(n + 1) * t->length || n + 1 == t->count) {
				p.picture = t->textures[n];
				break;
			}
		}
	}
	if (is.particlesStay) {
		p.home = sum(drawnPlace(e), is.offset);
	}

	Vector push{};
	if (is.pull) {
		push = sum(push, is.pull->push);
	}
	if (is.randomPush && p.age % is.randomPush->every == 0) {
		for (std::size_t k = 0; k < push.size(); ++k) {
			push[k] += dice_.either(std::abs(is.randomPush->most[k]));
		}
	}
	if (is.magnet) {
		const Vector &to = e.magnet ? *e.magnet : is.magnet->point;
		for (std::size_t k = 0; k < push.size(); ++k) {
			push[k] += times(to[k] - p.at[k] - p.speed[k], is.magnet->strength);
		}
	}
	if (is.orbit) {
		p.at = turned(p.at, is.orbit->axis, is.orbit->angle);
	}
	if (is.gather) {
		const Vector &to = e.gather ? *e.gather : is.gather->point;
		for (std::size_t k = 0; k < p.at.size(); ++k) {
			p.at[k] += times(to[k] - p.at[k], is.gather->share);
		}
	}
	p.angle = static_cast<std::uint16_t>(p.angle + p.turn);
	for (std::size_t k = 0; k < p.speed.size(); ++k) {
		p.speed[k] = slowed(p.speed[k], is.air) + push[k];
		p.at[k] += p.speed[k];
	}
	if (is.floor && p.at[1] + p.home[1] < is.floor->y) {
		p.at[1] = is.floor->y - p.home[1];
		p.speed[1] = is.floor->bounces ? -times(p.speed[1], is.floor->bounce) : 0;
		p.age = is.floor->bounces ? p.age : p.life;
	}
	if (is.child) {
		const int first = p.life * is.child->firstAt / 256, since = p.age - first;
		if (since >= 0 && since % is.child->every == 0) {
			bearChildren(e, p);
		}
	}
	++p.age;
}

// Where it is once its path's task has run, after this step: the particles that stay with it are drawn there.
ParticlePlay::Vector ParticlePlay::drawnPlace(const Emitter &e) {
	if (e.path.empty() || e.walked < 0) {
		return e.place;
	}
	const auto &[x, y] = e.path[std::min(static_cast<std::size_t>(e.walked), e.path.size() - 1)];
	return {x, y, e.place[2]};
}

void ParticlePlay::bearChildren(Emitter &e, const Particle &p) {
	const particles::ChildBlock &is = *e.is->child;
	for (int k = 0; k < is.count && alive() < kMostParticles; ++k) {
		Child c;
		c.at = p.at;
		c.home = p.home;
		for (std::size_t n = 0; n < c.speed.size(); ++n) {
			c.speed[n] = share(p.speed[n], is.speedShare, 256) + dice_.either(std::abs(is.randomSpeed));
		}
		c.size = share(times(p.size, p.scale), is.size + 1, 64);
		c.angle = is.takesAngle != 0 ? p.angle : std::uint16_t{0};
		c.turn = is.takesAngle == 2 ? p.turn : std::int16_t{0};
		c.life = is.life;
		c.alpha = static_cast<std::uint8_t>(p.alpha * (p.blockAlpha + 1) / 32);
		c.colour = is.ownColour ? is.colour : p.colour;
		e.children.push_front(c);
	}
}

bool ParticlePlay::plays() const {
	return std::ranges::any_of(emitters_, [](const Emitter &e) {
		// Steps until one is gone: a particle's last children outlive it, and count a step longer than they are seen
		// (`confirmed` by the lengths of moves 33 and 84).
		const int children = e.is->child ? e.is->child->life + 1 : 0;
		return e.is->emits == 0 || e.count < e.is->emits || !e.is->endsItself ||
			   std::ranges::any_of(e.particles, [&](const Particle &p) { return p.life + 1 - p.age + children > kShownLate; }) ||
			   std::ranges::any_of(e.children, [](const Child &c) { return c.life + 2 - c.age > kShownLate; });
	});
}

void ParticlePlay::step() {
	for (Emitter &e : emitters_) {
		if (e.walked >= 0 && std::cmp_less(e.walked, e.path.size())) {
			const auto &[x, y] = e.path[static_cast<std::size_t>(e.walked)];
			e.place = {x, y, e.place[2]};
		}
		e.walked += std::cmp_less(e.walked, e.path.size()) ? 1 : 0;
		if (e.waits > 0) {
			--e.waits;
			continue;
		}
		if ((e.is->emits == 0 || e.count < e.is->emits) && e.count % e.is->every == 0) {
			bear(e);
		}
		for (Particle &p : e.particles) {
			stepParticle(e, p);
		}
		// Those just born with them: one of a single step is seen at its parent only.
		for (Child &c : e.children) {
			for (std::size_t k = 0; k < c.at.size(); ++k) {
				c.speed[k] = slowed(c.speed[k], e.is->air);
				c.at[k] += c.speed[k] + (e.is->child->pushed && e.is->pull ? e.is->pull->push[k] : 0);
			}
			c.angle = static_cast<std::uint16_t>(c.angle + c.turn);
			++c.age;
		}
		std::erase_if(e.children, [](const Child &c) { return c.age > c.life; });
		std::erase_if(e.particles, [](const Particle &p) { return p.age > p.life; });
		++e.count;
	}
	// One on a path goes with all its particles as its first one does (move-pictures.md, How an emitter travels).
	std::erase_if(emitters_, [](const Emitter &e) { return !e.path.empty() && e.count > e.is->life; });
	std::erase_if(emitters_, [](const Emitter &e) {
		return e.waits == 0 && e.is->endsItself && e.is->emits != 0 && e.count >= e.is->emits && e.particles.empty() &&
			   e.children.empty();
	});
}

namespace {

// A piece that lies in space: its middle and its half sides across and down, each right and down in dots and its depth
// against the screen's. A point of it is drawn at its right and down over its depth.
struct Lying {
	std::array<double, 3> middle, across, down;
};

// One square of an effect on the screen: its middle, its half sizes along its own two sides, and how it is coloured.
struct Square {
	double x, y, halfWidth, halfHeight, angle;
	const particles::Picture *picture;
	particles::Repeats repeats;
	std::uint16_t colour;
	std::uint8_t alpha;	 // 0-31
	std::optional<Lying> lies{};  // from the screen's middle at x and y; its sides and angle are not used then
};

// A picture's column or row at `at`, 0 to 1 across its square, repeated `times` and mirrored every second time.
std::uint32_t dotAt(double at, std::uint8_t repeats, bool mirror, bool repeatsPast, bool mirrorsPast, std::uint32_t size) {
	double where = at * repeats;
	if (mirror) {
		where = repeats - where;
	}
	double whole = std::floor(where);
	double rest = where - whole;
	if (whole > 0 && !repeatsPast) {
		return size - 1;
	}
	if (mirrorsPast && static_cast<int>(whole) % 2 != 0) {
		rest = 1 - rest;
	}
	return std::min(size - 1, static_cast<std::uint32_t>(rest * size));
}

// The least and the most right, and the least and the most down, of a piece's corners; none if one is too near the eye.
std::optional<std::array<double, 4>> reachOf(const Lying &l) {
	constexpr double kNear = 0.25;	// of the screen's depth: a unit from the eye
	std::array<double, 4> out{1e9, -1e9, 1e9, -1e9};
	for (int corner = 0; corner < 4; ++corner) {
		const int u = (corner & 1) != 0 ? 1 : -1, v = (corner & 2) != 0 ? 1 : -1;
		const auto at = [&](std::size_t k) { return l.middle[k] + u * l.across[k] + v * l.down[k]; };
		if (at(2) < kNear) {
			return std::nullopt;
		}
		out = {std::min(out[0], at(0) / at(2)), std::max(out[1], at(0) / at(2)), std::min(out[2], at(1) / at(2)), std::max(out[3], at(1) / at(2))};
	}
	return out;
}

void drawSquare(formats::Image &out, const Square &s) {
	if (s.alpha == 0 || s.halfWidth <= 0 || s.halfHeight <= 0) {
		return;
	}
	const double c = std::cos(s.angle), n = std::sin(s.angle);
	const double reachX = std::abs(s.halfWidth * c) + std::abs(s.halfHeight * n);
	const double reachY = std::abs(s.halfWidth * n) + std::abs(s.halfHeight * c);
	const auto reach = s.lies ? reachOf(*s.lies) : std::optional(std::array{-reachX, reachX, -reachY, reachY});
	if (!reach) {
		return;
	}
	const auto edge = [](double v, std::uint32_t most) { return static_cast<std::uint32_t>(std::clamp(v, 0.0, static_cast<double>(most))); };
	const std::uint32_t left = edge(std::floor(s.x + (*reach)[0]), out.width), right = edge(std::ceil(s.x + (*reach)[1]), out.width);
	const std::uint32_t top = edge(std::floor(s.y + (*reach)[2]), out.height), bottom = edge(std::ceil(s.y + (*reach)[3]), out.height);
	const formats::Image &picture = s.picture->image;
	const particles::Repeats &past = s.picture->repeats;
	const auto columnAt = [&](double u) {
		return dotAt((u + 1) / 2, s.repeats.across, s.repeats.mirrorAcross, past.across > 1, past.mirrorAcross, picture.width);
	};
	const auto rowAt = [&](double v) {
		return dotAt((v + 1) / 2, s.repeats.down, s.repeats.mirrorDown, past.down > 1, past.mirrorDown, picture.height);
	};
	const auto tint = formats::color(s.colour);
	const auto blend = [&](std::uint32_t x, std::uint32_t y, std::uint32_t px, std::uint32_t py) {
		const std::uint8_t *from = &picture.rgba[(std::size_t{py} * picture.width + px) * 4];
		const int alpha = from[3] * s.alpha / kAlphaMost;
		if (alpha == 0) {
			return;
		}
		std::uint8_t *to = &out.rgba[(std::size_t{y} * out.width + x) * 4];
		// On an empty dot of the layer a particle is not mixed, and the layer's alpha is the most of what was drawn there:
		// those over each other do not add up (particles.md, Drawing).
		const int mixed = to[3] == 0 ? 255 : alpha;
		for (std::size_t k = 0; k < 3; ++k) {
			const int colour = from[k] * tint[k] / 255;
			to[k] = static_cast<std::uint8_t>((colour * mixed + to[k] * (255 - mixed)) / 255);
		}
		to[3] = static_cast<std::uint8_t>(std::max<int>(to[3], alpha));
	};
	if (s.lies) {
		const auto &[middle, across, down] = *s.lies;
		for (std::uint32_t y = top; y < bottom; ++y) {
			for (std::uint32_t x = left; x < right; ++x) {
				// How far across and down the piece is the point seen here: middle + u across + v down, over its depth.
				const double dx = x + 0.5 - s.x, dy = y + 0.5 - s.y;
				const double ax = across[0] - dx * across[2], ay = across[1] - dy * across[2];
				const double bx = down[0] - dx * down[2], by = down[1] - dy * down[2];
				const double mx = dx * middle[2] - middle[0], my = dy * middle[2] - middle[1];
				const double whole = ax * by - ay * bx;
				const double u = (mx * by - my * bx) / whole, v = (ax * my - ay * mx) / whole;
				if (whole != 0 && std::abs(u) < 1 && std::abs(v) < 1) {
					blend(x, y, columnAt(u), rowAt(v));
				}
			}
		}
		return;
	}
	if (s.angle == 0) {
		// Most of the large ones: each column of the screen is one of the picture's.
		std::vector<std::uint32_t> columns;
		std::uint32_t first = right;
		for (std::uint32_t x = left; x < right; ++x) {
			if (const double u = (x + 0.5 - s.x) / s.halfWidth; std::abs(u) < 1) {
				first = std::min(first, x);
				columns.push_back(columnAt(u));
			}
		}
		for (std::uint32_t y = top; y < bottom; ++y) {
			if (const double v = (y + 0.5 - s.y) / s.halfHeight; std::abs(v) < 1) {
				const std::uint32_t row = rowAt(v);
				for (std::uint32_t k = 0; k < columns.size(); ++k) {
					blend(first + k, y, columns[k], row);
				}
			}
		}
		return;
	}
	for (std::uint32_t y = top; y < bottom; ++y) {
		for (std::uint32_t x = left; x < right; ++x) {
			const double dx = x + 0.5 - s.x, dy = y + 0.5 - s.y;
			const double u = (dx * c + dy * n) / s.halfWidth, v = (dy * c - dx * n) / s.halfHeight;
			if (std::abs(u) < 1 && std::abs(v) < 1) {
				blend(x, y, columnAt(u), rowAt(v));
			}
		}
	}
}

double dots(Fx units) { return units / kUnitsADot; }

// An eye's own right, up and way back from the screen, and how far back it stands.
constexpr Fx kEyeAway = 4 * kOne, kNearest = kOne;	// what is nearer to it is not seen in depth
struct Axes {
	Vector right{kOne, 0, 0}, up{0, kOne, 0}, back{0, 0, kOne};
	bool aslant = false, deep = false;
	bool ownLine = false;  // the eye stands on the line back from the screen's middle, and not in front of it
};

Axes axesOf(const ParticleEye &eye, bool deep) {
	Axes out{.aslant = eye.aslant, .deep = deep, .ownLine = eye.aslant};
	if (eye.aslant) {
		constexpr Fx kSlant = 2896, kHalf = kOne / 2;  // the sine of 45 degrees, and its square
		out.right = {kSlant, 0, -kSlant};
		out.up = {kHalf, kSlant, kHalf};
		out.back = {kHalf, -kSlant, kHalf};
	} else if (eye.fromBelow) {
		constexpr Vector kFrom{3638, -12696, 9696};	 // toward the middle
		out.back = unit(kFrom);
		out.right = unit(cross({0, kOne, 0}, out.back));
		out.up = cross(out.back, out.right);
		out.ownLine = true;
	} else if (eye.looksAt != std::array<Fx, 2>{}) {
		out.back = unit({-eye.looksAt[0], -eye.looksAt[1], kEyeAway});
		out.right = unit(cross({0, kOne, 0}, out.back));
		out.up = cross(out.back, out.right);
	}
	return out;
}

// A way as the eye has it: right, up and towards it.
Vector seenWay(const Vector &v, const Axes &axes) {
	const auto along = [&](const Vector &axis) {
		return static_cast<Fx>((std::int64_t{v[0]} * axis[0] + std::int64_t{v[1]} * axis[1] + std::int64_t{v[2]} * axis[2]) / kOne);
	};
	return {along(axes.right), along(axes.up), along(axes.back)};
}

// A place from the eye.
Vector seenPlace(Vector v, const Axes &axes) {
	if (!axes.ownLine) {
		v[2] -= kEyeAway;
	}
	Vector out = seenWay(v, axes);
	out[2] -= axes.ownLine ? kEyeAway : 0;
	return out;
}

struct Body {
	Vector at, home, speed;
	Fx size, scale;
	std::uint16_t angle, colour;
	std::uint8_t alpha, picture;
};

// A side of a flat piece, turned with it: about y, or about the diagonal.
std::array<double, 3> turnedSide(const std::array<double, 3> &side, double angle, bool diagonal) {
	const double c = std::cos(angle), n = std::sin(angle);
	if (!diagonal) {
		return {side[0] * c + side[2] * n, side[1], side[2] * c - side[0] * n};
	}
	const double along = (side[0] + side[1] + side[2]) / 3 * (1 - c), part = n / std::numbers::sqrt3;
	return {side[0] * c + (side[2] - side[1]) * part + along, side[1] * c + (side[0] - side[2]) * part + along,
			side[2] * c + (side[1] - side[0]) * part + along};
}

// `place` is its middle from the eye, its half sides are in units.
Lying lyingOf(const Vector &place, double halfWidth, double halfHeight, double angle, const particles::Emitter &e, const Axes &axes) {
	const auto seen = [&](const std::array<double, 3> &v) {
		const auto along = [&](const Vector &axis) { return (v[0] * axis[0] + v[1] * axis[1] + v[2] * axis[2]) / kOne; };
		return std::array{along(axes.right) / kUnitsADot, -along(axes.up) / kUnitsADot, axes.deep ? -along(axes.back) / kEyeAway : 0};
	};
	const auto flat = e.flatInXZ ? std::array<double, 3>{0, 0, halfHeight} : std::array<double, 3>{0, -halfHeight, 0};
	const std::array<double, 3> across = seen(turnedSide({halfWidth, 0, 0}, angle, e.flatTurnsDiagonal));
	const std::array<double, 3> down = seen(turnedSide(flat, angle, e.flatTurnsDiagonal));
	Lying out{.middle = {dots(place[0]), -dots(place[1]), axes.deep ? -static_cast<double>(place[2]) / kEyeAway : 1},
			  .across = across, .down = down};
	for (std::size_t k = 0; k < out.middle.size(); ++k) {
		out.middle[k] += (across[k] * e.middle[0] - down[k] * e.middle[1]) / kOne;
	}
	return out;
}

void drawBody(formats::Image &out, const particles::Effect &effect, const particles::Emitter &e, const Body &b, const Axes &axes,
			  particles::Facing facing, const particles::Repeats &repeats, std::uint8_t sizeActsOn) {
	const Fx full = times(b.size, b.scale);
	const Vector place = seenPlace(sum(b.at, b.home), axes);
	if (axes.deep && place[2] > -kNearest) {
		return;
	}
	const double grows = axes.deep ? -static_cast<double>(kEyeAway) / place[2] : 1;
	constexpr double kAslantRight = 5.3, kAslantDown = 5.7;	 // dots the slant view is off the screen's middle
	Square s{.x = out.width / 2.0 + dots(place[0]) * grows + (axes.aslant ? kAslantRight : 0),
			 .y = out.height / 2.0 - dots(place[1]) * grows + (axes.aslant ? kAslantDown : 0),
			 .halfWidth = dots(times(sizeActsOn == 2 ? b.size : full, e.widthRatio)) * grows,
			 .halfHeight = dots(sizeActsOn == 1 ? b.size : full) * grows, .angle = 0, .picture = &effect.pictures[b.picture],
			 .repeats = repeats, .colour = b.colour, .alpha = b.alpha};
	if (facing == particles::Facing::Flat) {
		s.lies = lyingOf(place, times(sizeActsOn == 2 ? b.size : full, e.widthRatio), sizeActsOn == 1 ? b.size : full,
						 -b.angle * 2 * std::numbers::pi / kTurn, e, axes);
		s.x = out.width / 2.0 + (axes.aslant ? kAslantRight : 0);
		s.y = out.height / 2.0 + (axes.aslant ? kAslantDown : 0);
		drawSquare(out, s);
		return;
	}
	if (facing == particles::Facing::AlongWay) {
		const Vector way = unit(seenWay(b.speed, axes));
		if (way[0] == 0 && way[1] == 0) {
			return;	 // it flies at the viewer
		}
		s.angle = std::atan2(static_cast<double>(way[0]), static_cast<double>(way[1]));
		s.halfHeight *= 1 + e.stretch / double{kOne} * (1 - std::abs(way[2]) / double{kOne});
	} else {
		s.angle = -b.angle * 2 * std::numbers::pi / kTurn;
	}
	// The middle is moved along the square's own sides, as they are turned.
	const double right = s.halfWidth * e.middle[0] / kOne, up = s.halfHeight * e.middle[1] / kOne;
	s.x += right * std::cos(s.angle) + up * std::sin(s.angle);
	s.y += right * std::sin(s.angle) - up * std::cos(s.angle);
	drawSquare(out, s);
}

void drawEmitter(formats::Image &out, const particles::Effect &effect, const ParticlePlay::Emitter &e, bool deep) {
	const particles::Emitter &is = *e.is;
	const Axes axes = axesOf(e.eye, deep);
	const auto parents = [&] {
		for (const ParticlePlay::Particle &p : e.particles) {
			drawBody(out, effect, is, {p.at, p.home, p.speed, p.size, p.scale, p.angle, p.colour,
									   static_cast<std::uint8_t>(p.alpha * (p.blockAlpha + 1) / 32), p.picture},
					 axes, is.facing, is.repeats, is.sizeActsOn);
		}
	};
	const auto children = [&] {
		for (const ParticlePlay::Child &c : e.children) {
			const particles::ChildBlock &child = *is.child;
			const int life = std::max<int>(c.life, 1);
			// By its age before its last step, so one of a single step is seen whole.
			const int left = kOldest - std::min(kOldest, 256 * std::max(c.age - 1, 0) / life);
			const Fx scale = child.resized ? child.endSize + (kOne - child.endSize) * left / kOldest : kOne;
			const int alpha = child.fades ? c.alpha * (kAlphaMost * left / kOldest + 1) / (kAlphaMost + 1) : c.alpha;
			drawBody(out, effect, is, {c.at, c.home, c.speed, c.size, scale, c.angle, c.colour, static_cast<std::uint8_t>(alpha), child.texture},
					 axes, child.facing, child.repeats, 0);
		}
	};
	if (is.childrenFirst) {
		children();
	}
	if (!is.parentsHidden) {
		parents();
	}
	if (!is.childrenFirst) {
		children();
	}
}

}  // namespace

void drawParticles(formats::Image &out, const ParticlePlay &play) {
	for (const ParticlePlay::Emitter &e : play.emitters()) {
		drawEmitter(out, play.effect(), e, play.deep());
	}
}

}  // namespace pt::apps
