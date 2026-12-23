// The Frontier's saving, battle points and battle videos (frontier-scripts.md, Saves): commands 109, 112, 113, 115
// and 130. The engine keeps no battle videos, so the scripts' video offers are passed by (O244).

#include <format>

#include "frontier/commands.h"
#include "script/tower_records.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

namespace id {
inline constexpr std::uint16_t kSaveVideo = 109, kVideoStored = 112, kVideoState = 113, kSave = 115,
							   kAddPoints = 130;
}  // namespace id

// 113 (v R): R := whether a battle video can be offered (a `guess` from the scripts: 0 passes the offer by); 112
// (v R): R := whether a video is stored. The engine keeps none, so both give 0.
Result<Flow> onVideoAnswer(Machine &m) {
	auto out = m.variable();
	if (!out) {
		return std::unexpected(out.error());
	}
	**out = 0;
	return Flow::Continue;
}

// 109 (h K, x A, x B, v R): saves the battle video of kind K with A and B, then R := 1 when saved, 0 when not. The
// engine keeps no videos: R := 0 at once.
Result<Flow> onSaveVideo(Machine &m) {
	auto kind = m.u16();
	auto a = kind ? m.value() : std::unexpected(kind.error());
	auto b = a ? m.value() : std::unexpected(a.error());
	auto out = b ? m.variable() : std::unexpected(b.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	**out = 0;
	return Flow::Continue;
}

// 115 (v R): the field's save is written, as 301's, and the script waits until it is; R is not written (the
// explainer's reading).
Result<Flow> onSave(Machine &m) {
	if (auto out = m.variable(); !out) {
		return std::unexpected(out.error());
	}
	m.field().saveAsked = true;
	m.field().saveWritten = false;
	m.context().until = Until::Save;
	return Flow::Yield;
}

// 130 (x N): N battle points to the player's, and to game record 0x44.
Result<Flow> onAddPoints(Machine &m) {
	auto points = m.value();
	if (!points) {
		return std::unexpected(points.error());
	}
	if (m.input() == nullptr) {
		return fail("130 needs the battle points");
	}
	if (auto added = script::addBattlePoints(m.field(), *m.input(), *points, "130"); !added) {
		return std::unexpected(Error{added.error().message});
	}
	return Flow::Continue;
}

}  // namespace

void addSaves(Commands &c) {
	c.set(id::kSaveVideo, onSaveVideo);
	c.set(id::kVideoStored, onVideoAnswer);
	c.set(id::kVideoState, onVideoAnswer);
	c.set(id::kSave, onSave);
	c.set(id::kAddPoints, onAddPoints);
}

}  // namespace pt::frontier
