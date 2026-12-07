#include "platform/window.h"

#include "platform/presenter.h"

#include <algorithm>
#include <array>

namespace pt::platform {

std::unexpected<Error> sdlError(const char *what) {
	return std::unexpected(Error{std::string(what) + " failed: " + SDL_GetError()});
}

std::expected<std::unique_ptr<Window>, Error> Window::create(const char *title, Extent size, render::Api api) {
	if (api == render::Api::Automatic) {
		const auto chosen = render::choose();
		if (!chosen) {
			return std::unexpected(chosen.error());
		}
		api = *chosen;
	}
	if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
		return sdlError("SDL_InitSubSystem");
	}
	std::unique_ptr<Window> window(new Window());
	auto presenter = api == render::Api::OpenGl ? makeGlPresenter(title, size) : makeVulkanPresenter(title, size);
	if (!presenter) {
		return std::unexpected(presenter.error());
	}
	window->presenter_ = std::move(*presenter);
	// Without gamepads the keyboard and mouse still work; gamepads plugged in are opened as SDL announces them.
	window->hasGamepads_ = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
	return window;
}

Window::Window() = default;

void Window::CloseGamepad::operator()(SDL_Gamepad *gamepad) const { SDL_CloseGamepad(gamepad); }

Window::~Window() {
	gamepads_.clear();
	if (hasGamepads_) {
		SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
	}
	presenter_.reset();
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

const render::Device &Window::device() const { return presenter_->device(); }

std::expected<void, Error> Window::present(render::Renderer &renderer) { return presenter_->present(renderer); }

void Window::setTitle(const std::string &title) { SDL_SetWindowTitle(presenter_->window(), title.c_str()); }

void Window::setTextInput(bool on) {
	if (on) {
		SDL_StartTextInput(presenter_->window());
	} else {
		SDL_StopTextInput(presenter_->window());
	}
}

namespace {

// The names input::Control uses, in SDL's order of buttons and axes.
constexpr std::array<const char *, 15> kPadButtons{"south",        "east",          "west",   "north",  "back",
												   "guide",        "start",         "leftstick", "rightstick", "leftshoulder",
												   "rightshoulder", "dpup",         "dpdown", "dpleft", "dpright"};
constexpr std::array<const char *, 6> kPadAxes{"leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger"};
constexpr std::array<const char *, 5> kMouseButtons{"left", "middle", "right", "x1", "x2"};

template <std::size_t N> const char *named(const std::array<const char *, N> &names, int index) {
	return index >= 0 && static_cast<std::size_t>(index) < N ? names[static_cast<std::size_t>(index)] : nullptr;
}

}  // namespace

std::vector<Event> Window::events() {
	std::vector<Event> out;
	SDL_Event event;
	while (SDL_PollEvent(&event)) {
		switch (event.type) {
		case SDL_EVENT_QUIT:
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			out.push_back({Event::Kind::Quit, {}, false});
			break;
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			out.push_back({Event::Kind::FocusLost, {}, false});
			break;
		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP:
			out.push_back({event.type == SDL_EVENT_KEY_DOWN ? Event::Kind::KeyDown : Event::Kind::KeyUp,
						   SDL_GetScancodeName(event.key.scancode),
						   event.key.repeat});
			break;
		case SDL_EVENT_TEXT_INPUT:
			out.push_back({Event::Kind::Text, event.text.text, false});
			break;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
			if (const char *name = named(kMouseButtons, event.button.button - SDL_BUTTON_LEFT)) {
				out.push_back({event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? Event::Kind::MouseDown : Event::Kind::MouseUp, name});
			}
			break;
		case SDL_EVENT_GAMEPAD_ADDED:
			if (SDL_Gamepad *gamepad = SDL_OpenGamepad(event.gdevice.which)) {
				gamepads_.emplace_back(gamepad);
			}
			break;
		case SDL_EVENT_GAMEPAD_REMOVED:
			std::erase_if(gamepads_, [&](const auto &g) { return SDL_GetGamepadID(g.get()) == event.gdevice.which; });
			break;
		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		case SDL_EVENT_GAMEPAD_BUTTON_UP:
			if (const char *name = named(kPadButtons, event.gbutton.button)) {
				out.push_back({event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? Event::Kind::PadDown : Event::Kind::PadUp, name});
			}
			break;
		case SDL_EVENT_GAMEPAD_AXIS_MOTION:
			if (const char *name = named(kPadAxes, event.gaxis.axis)) {
				out.push_back({Event::Kind::PadAxis, name, false, std::clamp(static_cast<float>(event.gaxis.value) / 32767.0f, -1.0f, 1.0f)});
			}
			break;
		default:
			break;
		}
	}
	return out;
}

std::optional<input::Change> change(const Event &event) {
	using Device = input::Control::Device;
	switch (event.kind) {
	case Event::Kind::KeyDown:
	case Event::Kind::KeyUp:
		if (event.repeat) {
			return std::nullopt;
		}
		return input::Change{{Device::Key, event.key, 0}, event.kind == Event::Kind::KeyDown ? 1.0f : 0.0f};
	case Event::Kind::MouseDown:
	case Event::Kind::MouseUp:
		return input::Change{{Device::Mouse, event.key, 0}, event.kind == Event::Kind::MouseDown ? 1.0f : 0.0f};
	case Event::Kind::PadDown:
	case Event::Kind::PadUp:
		return input::Change{{Device::Pad, event.key, 0}, event.kind == Event::Kind::PadDown ? 1.0f : 0.0f};
	case Event::Kind::PadAxis:
		return input::Change{{Device::Axis, event.key, 0}, event.value};
	case Event::Kind::Quit:
	case Event::Kind::FocusLost:
	case Event::Kind::Text:
		break;
	}
	return std::nullopt;
}

std::uint64_t Window::now() { return SDL_GetTicksNS(); }

}  // namespace pt::platform
