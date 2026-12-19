#include "frontier/animations.h"

#include <format>

#include "formats/g2d.h"

namespace pt::frontier {

namespace {

constexpr const char *kObjectArchive = "resource/eng/frontier_graphic/frontier_obj.narc";
// The sprite library's play modes that start again at the end: forward and back and forth.
constexpr std::uint32_t kForwardLoop = 2, kReverseLoop = 4;

}  // namespace

std::optional<script::SceneAnimation> SceneAnimations::of(std::uint16_t set, std::uint16_t sequence) const {
	if (set >= sets.size() || sequence >= sets[set].size()) {
		return std::nullopt;
	}
	return sets[set][sequence];
}

rom::Result<SceneAnimations> readSceneAnimations(const rom::Image &image, const fs::Tree &tree) {
	auto table = rom::codeAt(image, kObjectSetTable, kObjectSetCount * kObjectSetStride);
	if (!table) {
		return std::unexpected(table.error());
	}
	SceneAnimations out;
	for (std::size_t set = 0; set < kObjectSetCount; ++set) {
		const std::uint32_t member = rom::le32(*table, set * kObjectSetStride + kObjectSetAnimation);
		auto bytes = tree.member(kObjectArchive, member);
		auto animations = bytes ? formats::g2d::readAnimations(*bytes) : std::unexpected(bytes.error());
		if (!animations) {
			return std::unexpected(rom::Error{std::format("graphics set {}: {}", set, animations.error().message)});
		}
		for (const formats::g2d::Sequence &q : animations->sequences) {
			script::SceneAnimation a;
			for (const formats::g2d::Frame &f : q.frames) {
				a.ticks += f.duration;
			}
			a.loops = q.mode == kForwardLoop || q.mode == kReverseLoop;
			out.sets[set].push_back(a);
		}
	}
	return out;
}

}  // namespace pt::frontier
