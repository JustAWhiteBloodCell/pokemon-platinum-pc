#include "apps/pt_play_notice.h"

#include <array>
#include <cstdio>
#include <format>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/naming_screen.h"
#include "apps/play_message.h"

namespace pt::play {

// Letters and spaces only: typedCode has no signs.
std::string_view noticeWords(WentOn how) {
	switch (how) {
	case WentOn::Here:
		return "Not made yet  Play goes on";
	case WentOn::Back:
		return "Not made yet  You are back";
	case WentOn::LeftBattle:
		return "Battle not made yet  It is over";
	case WentOn::LeftOut:
		return "Picture not made yet";
	}
	return {};
}

render::Picture noticePicture(const formats::Font &font, std::string_view words) {
	constexpr auto rgb15 = [](int r, int g, int b) { return static_cast<std::uint16_t>(r | g << 5 | b << 10); };
	constexpr std::uint16_t kBack = rgb15(3, 4, 6), kInk = rgb15(31, 31, 31), kShadow = rgb15(10, 10, 12);
	constexpr int kTextTop = 2;
	render::Picture out{kNoticeSize, {}};
	out.rgba.assign(std::size_t{kNoticeSize.width} * kNoticeSize.height * render::kRgbaBytes, 0);
	for (int y = 0; y < static_cast<int>(kNoticeSize.height); ++y) {
		for (int x = 0; x < static_cast<int>(kNoticeSize.width); ++x) {
			apps::putPixel15(out, x, y, kBack);
		}
	}
	std::vector<std::uint16_t> codes;
	for (const char c : words) {
		if (const auto code = apps::typedCode(static_cast<unsigned char>(c))) {
			codes.push_back(*code);
		}
	}
	const auto width = static_cast<int>(apps::lettersWidth(font, codes));
	apps::writeLetters(out, font, codes, (static_cast<int>(kNoticeSize.width) - width) / 2, kTextTop, kInk, kShadow);
	return out;
}

rom::Result<Notices> Notices::create(const fs::Tree &tree) {
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto bytes = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = bytes ? formats::readFont(*bytes) : std::unexpected(bytes.error());
	if (!font) {
		return std::unexpected(rom::Error{"the notice's font: " + font.error().message});
	}
	return Notices(std::move(*font));
}

bool Notices::tell(const std::string &error, WentOn how, std::uint64_t now) {
	const auto [last, first] = met_.try_emplace(error, now);
	const bool told = first || now - last->second >= kSameErrorNs;
	last->second = now;
	if (told) {
		std::fputs(std::format("pt_play: {}: {}\n", noticeWords(how), error).c_str(), stderr);
		words_ = noticeWords(how);
		until_ = now + kNoticeNs;
	}
	return told;
}

render::Scene Notices::over(render::Renderer &renderer, const render::Scene &scene, std::uint64_t now) {
	const auto undo = apps::inverse(scene.main.transform);
	if (!showing(now) || !undo) {
		return scene;
	}
	auto known = textureOf_.find(words_);
	if (known == textureOf_.end()) {
		auto texture = renderer.makeTexture(noticePicture(font_, words_), {render::Filter::Nearest, true});
		if (!texture) {
			return scene;
		}
		textures_.push_back(std::move(*texture));
		known = textureOf_.emplace(words_, textures_.size() - 1).first;
	}
	vertices_.assign(scene.vertices.begin(), scene.vertices.end());
	indices_.assign(scene.indices.begin(), scene.indices.end());
	batches_.assign(scene.main.batches.begin(), scene.main.batches.end());
	// Along the top of the screen: from clip space (y down, nearest depth) back through the view.
	constexpr float kNearest = 0.001f, kScreenHeight = 192;
	constexpr float kBottom = 2 * static_cast<float>(kNoticeSize.height) / kScreenHeight - 1;
	constexpr std::array<std::array<float, 2>, 4> kCorners{{{-1, -1}, {1, -1}, {1, kBottom}, {-1, kBottom}}};
	constexpr std::array<std::array<float, 2>, 4> kUv{{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	for (std::size_t corner = 0; corner < kCorners.size(); ++corner) {
		const std::array<float, 4> clip{kCorners[corner][0], kCorners[corner][1], kNearest, 1};
		std::array<float, 4> p{};
		for (std::size_t r = 0; r < p.size(); ++r) {
			for (std::size_t c = 0; c < clip.size(); ++c) {
				p[r] += (*undo)[c * p.size() + r] * clip[c];
			}
		}
		vertices_.push_back({{p[0] / p[3], p[1] / p[3], p[2] / p[3]},
							 {render::kOpaque, render::kOpaque, render::kOpaque, render::kOpaque},
							 kUv[corner]});
	}
	constexpr std::array<std::uint32_t, 6> kQuad{0, 1, 2, 0, 2, 3};
	for (const std::uint32_t i : kQuad) {
		indices_.push_back(base + i);
	}
	batches_.push_back({first, static_cast<std::uint32_t>(kQuad.size()), {&textures_[known->second], render::Blend::Mix}});
	render::Scene out = scene;
	out.vertices = vertices_;
	out.indices = indices_;
	out.main.batches = batches_;
	return out;
}

void Notices::forget() {
	textures_.clear();
	textureOf_.clear();
}

}  // namespace pt::play
