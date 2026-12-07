#pragma once

#include "render/backend.h"

namespace pt::render {

// Draws a scene into its own image at 256x192 times the scale. Knows nothing about windows.
class Renderer {
public:
	// The device must outlive the renderer.
	[[nodiscard]] static std::expected<Renderer, Error> create(const Device &device, const Settings &settings);

	const Settings &settings() const { return settings_; }
	Extent extent() const { return extentOf(settings_); }

	// Copies the picture to the device and waits for it.
	[[nodiscard]] std::expected<Texture, Error> makeTexture(const Picture &picture, const Sampling &sampling);

	// Draws without waiting: one simulation step's picture. A window shows the last one drawn.
	[[nodiscard]] std::expected<void, Error> draw(const Scene &scene);
	// Draws and reads the picture back. Waits for the device.
	[[nodiscard]] std::expected<Picture, Error> render(const Scene &scene);
	// Waits until everything drawn is done.
	[[nodiscard]] std::expected<void, Error> wait() { return backend_->wait(); }
	// Ends the picture shown: waits until what was drawn before the picture before it is done. A full wait costs a
	// fixed 10 ms through a virtual GPU, a step's whole budget (play.md); this one is under way meanwhile.
	[[nodiscard]] std::expected<void, Error> endPicture() { return backend_->endPicture(); }

	// For who shows the picture in a window.
	Backend &backend() { return *backend_; }

private:
	Renderer(const Settings &settings, std::unique_ptr<Backend> backend)
		: settings_(settings), backend_(std::move(backend)) {}

	Settings settings_;
	std::unique_ptr<Backend> backend_;
};

}  // namespace pt::render
