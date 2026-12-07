#pragma once

#include <expected>
#include <memory>

#include "render/types.h"

namespace pt::render {

// What a texture is to the backend that made it.
struct TextureData {
	virtual ~TextureData() = default;
};

// An image on the device. Must be destroyed before its renderer.
class Texture {
public:
	explicit Texture(std::unique_ptr<TextureData> data) : data_(std::move(data)) {}
	const TextureData &data() const { return *data_; }

private:
	std::unique_ptr<TextureData> data_;
};

// Draws scenes into its own image, with one graphics interface.
class Backend {
public:
	Backend() = default;
	Backend(const Backend &) = delete;
	Backend &operator=(const Backend &) = delete;
	virtual ~Backend() = default;
	// The picture's size has been checked.
	[[nodiscard]] virtual std::expected<std::unique_ptr<TextureData>, Error> makeTexture(const Picture &picture,
																						 const Sampling &sampling) = 0;
	// The scene has been checked. Draws into the image without waiting for the device; the next draw, present or
	// read sees it.
	[[nodiscard]] virtual std::expected<void, Error> draw(const Scene &scene) = 0;
	// Waits for what was drawn and reads it back.
	[[nodiscard]] virtual std::expected<Picture, Error> read() = 0;
	// Waits until everything drawn is done.
	[[nodiscard]] virtual std::expected<void, Error> wait() = 0;
	// Ends a picture: waits until everything drawn for the pictures before it is done, not this one's own draws, as
	// a swap chain lets one picture be under way while the next is drawn.
	[[nodiscard]] virtual std::expected<void, Error> endPicture() = 0;
};

enum class Api {
	Automatic,  // Vulkan on a graphics card, or OpenGL on one, or Vulkan without one
	Vulkan,
	OpenGl,
};

// A graphics card, or a program that stands in for one, through one graphics interface.
class Device {
public:
	struct Options {
		Api api = Api::Automatic;
		bool software = false;  // no graphics card: for tests
	};
	// Without a window. Automatic is what PT_RENDERER says, if it says anything.
	[[nodiscard]] static std::expected<std::unique_ptr<Device>, Error> create(const Options &options);
	Device(const Device &) = delete;
	Device &operator=(const Device &) = delete;
	virtual ~Device() = default;

	virtual const std::string &name() const = 0;
	virtual Api api() const = 0;
	virtual bool hardware() const = 0;
	// The settings have been checked.
	[[nodiscard]] virtual std::expected<std::unique_ptr<Backend>, Error> makeBackend(const Settings &settings) const = 0;

protected:
	Device() = default;
};

// What PT_RENDERER says: auto, vulkan or opengl.
[[nodiscard]] std::expected<Api, Error> apiOfEnvironment();
// What Automatic comes to here.
[[nodiscard]] std::expected<Api, Error> choose();
[[nodiscard]] const char *nameOf(Api api);

// The picture: one screen, or two one above the other.
[[nodiscard]] constexpr Extent extentOf(const Settings &settings) {
	const std::uint32_t screens = settings.layout == Layout::Both ? 2 : 1;
	return {kDsScreen.width * settings.scale, kDsScreen.height * settings.scale * screens};
}
// Whether every index and batch of the scene is within it, in whole triangles.
[[nodiscard]] std::expected<void, Error> checkScene(const Scene &scene);

}  // namespace pt::render
