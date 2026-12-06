#pragma once

#include <memory>
#include <string>
#include <vector>

#include "render/renderer.h"

namespace pt::platform {

using render::Error;
using render::Extent;

class Presenter;

// What the player did, as the window saw it.
struct Event {
	enum class Kind { Quit, KeyDown, KeyUp };
	Kind kind = Kind::Quit;
	std::string key;      // SDL's name of the key's place, as the US layout has it: "Tab", "F2", "]"
	bool repeat = false;  // a key held down that says so again
};

// An SDL3 window that shows a renderer's picture, letterboxed. Platform is the only module that uses SDL.
class Window {
public:
	// With the graphics interface asked for; Automatic is what render::choose picks.
	[[nodiscard]] static std::expected<std::unique_ptr<Window>, Error> create(const char *title, Extent size,
																			   render::Api api);
	Window(const Window &) = delete;
	Window &operator=(const Window &) = delete;
	~Window();

	const render::Device &device() const;

	// Shows what the renderer drew last, letterboxed to its shape. Waits for the display if the driver does. A frame
	// that cannot be shown (minimized, resizing) is skipped.
	[[nodiscard]] std::expected<void, Error> present(render::Renderer &renderer);
	void setTitle(const std::string &title);
	// What happened since the last call.
	[[nodiscard]] std::vector<Event> events();
	// Nanoseconds since some point, only ever growing: for pacing what is shown, never read by the simulation.
	[[nodiscard]] static std::uint64_t now();

private:
	Window();
	std::unique_ptr<Presenter> presenter_;
};

// The largest centered rectangle with the picture's shape that fits in outer.
struct Rect {
	std::int32_t x, y, width, height;
	bool operator==(const Rect &) const = default;
};
[[nodiscard]] Rect letterbox(Extent outer, Extent picture);

}  // namespace pt::platform
