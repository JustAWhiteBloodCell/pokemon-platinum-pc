// The script state's sixth part: the Battle Frontier scene 708 started (frontier-scripts.md, The engine).

#include "script/state_parts.h"

#include <format>
#include <utility>

namespace pt::script::state_parts {

void saveFrontier(std::vector<std::uint8_t> &out, const ScriptState &s) {
	put(out, s.frontier ? 1 : 0, 1);
	if (!s.frontier) {
		return;
	}
	const frontier::State &f = *s.frontier;
	put(out, f.scene, 1);
	put(out, f.file, 2);
	put(out, f.messages, 2);
	put(out, f.started ? 1 : 0, 1);
	put(out, f.closed ? 1 : 0, 1);
	for (const std::uint16_t v : f.shared) {
		put(out, v, 2);
	}
	put(out, f.contexts.size(), 1);
	for (const frontier::Context &c : f.contexts) {
		put(out, c.pc, 4);
		put(out, c.calls.size(), 1);
		for (const std::uint32_t r : c.calls) {
			put(out, r, 4);
		}
		for (const std::uint16_t v : c.locals) {
			put(out, v, 2);
		}
		for (const std::uint16_t v : c.extras) {
			put(out, v, 2);
		}
		put(out, static_cast<std::uint8_t>(c.compared), 1);
		put(out, static_cast<std::uint8_t>(c.until), 1);
		put(out, c.ended ? 1 : 0, 1);
	}
}

Result<void> loadFrontier(Reader &r, ScriptState &s) {
	const auto has = r.get(1);
	if (has > 1) {
		return fail("the script state has a bad Frontier mark");
	}
	if (has == 0) {
		return {};
	}
	frontier::State f;
	f.scene = static_cast<std::uint8_t>(r.get(1));
	f.file = static_cast<std::uint16_t>(r.get(2));
	f.messages = static_cast<std::uint16_t>(r.get(2));
	const auto started = r.get(1), closed = r.get(1);
	for (std::uint16_t &v : f.shared) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	const auto count = r.get(1);
	if (f.scene >= frontier::kSceneCount || started > 1 || closed > 1 || count > frontier::kContextCount ||
		(started == 0 && count != 0)) {
		return fail("the script state has a bad Frontier scene");
	}
	f.started = started == 1;
	f.closed = closed == 1;
	for (std::uint64_t i = 0; i < count && !r.past; ++i) {
		frontier::Context c;
		c.pc = static_cast<std::uint32_t>(r.get(4));
		const auto calls = r.get(1);
		if (calls > frontier::kCallDepth) {
			return fail(std::format("the script state has a Frontier script {} calls deep", calls));
		}
		for (std::uint64_t k = 0; k < calls; ++k) {
			c.calls.push_back(static_cast<std::uint32_t>(r.get(4)));
		}
		for (std::uint16_t &v : c.locals) {
			v = static_cast<std::uint16_t>(r.get(2));
		}
		for (std::uint16_t &v : c.extras) {
			v = static_cast<std::uint16_t>(r.get(2));
		}
		const auto compared = r.get(1), until = r.get(1), ended = r.get(1);
		if (compared > static_cast<std::uint8_t>(frontier::Compared::Greater) ||
			until != static_cast<std::uint8_t>(frontier::Until::Nothing) || ended > 1) {
			return fail("the script state has a bad Frontier script");
		}
		c.compared = static_cast<frontier::Compared>(compared);
		c.until = static_cast<frontier::Until>(until);
		c.ended = ended == 1;
		f.contexts.push_back(std::move(c));
	}
	s.frontier = std::move(f);
	return {};
}

}  // namespace pt::script::state_parts
