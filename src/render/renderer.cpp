#include "render/renderer.h"

#include <cstdlib>
#include <string_view>

#include "render/gl.h"
#include "render/vulkan.h"

namespace pt::render {

std::expected<Api, Error> apiOfEnvironment() {
	const char *text = std::getenv("PT_RENDERER");
	const std::string_view name = text != nullptr ? text : "";
	if (name.empty() || name == "auto") {
		return Api::Automatic;
	}
	if (name == "vulkan") {
		return Api::Vulkan;
	}
	if (name == "opengl") {
		return Api::OpenGl;
	}
	return std::unexpected(Error{"PT_RENDERER is neither auto, vulkan nor opengl"});
}

const char *nameOf(Api api) {
	switch (api) {
	case Api::Vulkan:
		return "Vulkan";
	case Api::OpenGl:
		return "OpenGL";
	case Api::Automatic:
		break;
	}
	return "automatic";
}

std::expected<Api, Error> choose() {
	const auto asked = apiOfEnvironment();
	if (!asked || *asked != Api::Automatic) {
		return asked;
	}
	const auto vulkan = VulkanDevice::make({}, false);
	if (vulkan && (*vulkan)->hardware()) {
		return Api::Vulkan;
	}
	const auto gl = GlDevice::withoutWindow(false);
	if (gl && ((*gl)->hardware() || !vulkan)) {
		return Api::OpenGl;
	}
	if (vulkan) {
		return Api::Vulkan;
	}
	return std::unexpected(Error{vulkan.error().message + "; " + gl.error().message});
}

std::expected<std::unique_ptr<Device>, Error> Device::create(const Options &options) {
	Api api = options.api;
	if (api == Api::Automatic) {
		const auto chosen = choose();
		if (!chosen) {
			return std::unexpected(chosen.error());
		}
		api = *chosen;
	}
	if (api == Api::OpenGl) {
		return GlDevice::withoutWindow(options.software);
	}
	return VulkanDevice::make({}, options.software);
}

namespace {

std::expected<void, Error> checkBatches(std::span<const Batch> batches, std::size_t indices) {
	for (const Batch &batch : batches) {
		if (batch.first > indices || batch.count > indices - batch.first || batch.count % kTriangleCorners != 0) {
			return std::unexpected(Error{"batch is not whole triangles of the scene"});
		}
	}
	return {};
}

}  // namespace

std::expected<void, Error> checkScene(const Scene &scene) {
	if (scene.indices.size() % kTriangleCorners != 0) {
		return std::unexpected(Error{"indices are not whole triangles"});
	}
	for (const std::uint32_t index : scene.indices) {
		if (index >= scene.vertices.size()) {
			return std::unexpected(Error{"index past the last vertex"});
		}
	}
	if (auto fine = checkBatches(scene.main.batches, scene.indices.size()); !fine) {
		return fine;
	}
	return checkBatches(scene.other.batches, scene.indices.size());
}

std::expected<Renderer, Error> Renderer::create(const Device &device, const Settings &settings) {
	if (settings.scale < kMinScale || settings.scale > kMaxScale) {
		return std::unexpected(Error{"scale must be " + std::to_string(kMinScale) + " to " + std::to_string(kMaxScale)});
	}
	auto backend = device.makeBackend(settings);
	if (!backend) {
		return std::unexpected(backend.error());
	}
	return Renderer(settings, std::move(*backend));
}

std::expected<Texture, Error> Renderer::makeTexture(const Picture &picture, const Sampling &sampling) {
	const auto [width, height] = picture.extent;
	if (width == 0 || height == 0 || width > kMaxTextureSide || height > kMaxTextureSide ||
		picture.rgba.size() != std::size_t{width} * height * kRgbaBytes) {
		return std::unexpected(Error{"texture size"});
	}
	auto data = backend_->makeTexture(picture, sampling);
	if (!data) {
		return std::unexpected(data.error());
	}
	return Texture(std::move(*data));
}

std::expected<void, Error> Renderer::draw(const Scene &scene) {
	if (auto fine = checkScene(scene); !fine) {
		return fine;
	}
	return backend_->draw(scene);
}

std::expected<Picture, Error> Renderer::render(const Scene &scene) {
	if (auto drawn = draw(scene); !drawn) {
		return std::unexpected(drawn.error());
	}
	return backend_->read();
}

}  // namespace pt::render
