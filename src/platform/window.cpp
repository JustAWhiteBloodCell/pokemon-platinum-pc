#include "platform/window.h"

#include "platform/presenter.h"

#include <algorithm>
#include <array>
#include <utility>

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
	auto window = std::make_unique<Window>(Made{});
	auto presenter = api == render::Api::OpenGl ? makeGlPresenter(title, size) : makeVulkanPresenter(title, size);
	if (!presenter) {
		return std::unexpected(presenter.error());
	}
	window->presenter_ = std::move(*presenter);
	// A display smaller than the size asked for (a laptop, the Steam Deck's 1280 x 800) gets a window that fits its
	// usable part, the same shape.
	SDL_Window *made = window->presenter_->window();
	SDL_Rect usable{};
	if (const SDL_DisplayID display = SDL_GetDisplayForWindow(made); display != 0 &&
		SDL_GetDisplayUsableBounds(display, &usable) && usable.w > 0 && usable.h > 0 &&
		(static_cast<std::uint32_t>(usable.w) < size.width || static_cast<std::uint32_t>(usable.h) < size.height)) {
		const double shrink = std::min(static_cast<double>(usable.w) / size.width, static_cast<double>(usable.h) / size.height);
		SDL_SetWindowSize(made, static_cast<int>(size.width * shrink), static_cast<int>(size.height * shrink));
	}
	// On a Steam Deck (Steam sets SteamDeck=1) the game starts filling the screen.
	if (const char *deck = SDL_getenv("SteamDeck"); deck != nullptr && std::string_view(deck) == "1") {
		SDL_SetWindowFullscreen(made, true);
	}
	// Without gamepads the keyboard and mouse still work; gamepads plugged in are opened as SDL announces them.
	window->hasGamepads_ = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
	return window;
}

Window::Window(Made) {}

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

std::expected<void, Error> Window::present(render::Renderer &renderer) {
	shown_ = renderer.extent();
	return presenter_->present(renderer);
}

input::Pointer Window::pointer() {
	input::Pointer out;
	out.clicked = std::exchange(clicked_, false) && mouse_.has_value();
	out.moved = std::exchange(moved_, false);
	int width = 0, height = 0;
	if (!mouse_ || !SDL_GetWindowSize(presenter_->window(), &width, &height) || width <= 0 || height <= 0) {
		out.clicked = out.moved = false;
		return out;
	}
	const Rect box = letterbox({static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}, shown_);
	if (box.width <= 0 || box.height <= 0) {
		out.clicked = out.moved = false;
		return out;
	}
	const float across = ((*mouse_)[0] - static_cast<float>(box.x)) / static_cast<float>(box.width);
	const float down = ((*mouse_)[1] - static_cast<float>(box.y)) / static_cast<float>(box.height);
	if (across < 0 || across >= 1 || down < 0 || down >= 1) {
		out.clicked = out.moved = false;
		return out;
	}
	out.at = std::array<float, 2>{across, down};
	out.held = held_;
	return out;
}

void Window::setTitle(const std::string &title) { SDL_SetWindowTitle(presenter_->window(), title.c_str()); }

void Window::toggleFullscreen() {
	SDL_Window *window = presenter_->window();
	SDL_SetWindowFullscreen(window, (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) == 0);
}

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

void Window::CloseJoystick::operator()(SDL_Joystick *joystick) const {
	const SDL_JoystickID id = SDL_GetJoystickID(joystick);
	SDL_CloseJoystick(joystick);
	SDL_DetachVirtualJoystick(id);
}

std::expected<void, Error> Window::playPad(std::vector<PadPress> presses) {
	if (!hasGamepads_) {
		return std::unexpected(Error{"no gamepad subsystem for a virtual gamepad"});
	}
	std::vector<std::pair<PadPress, int>> with;
	for (PadPress &p : presses) {
		const auto found = std::ranges::find_if(kPadButtons, [&](const char *n) { return p.button == n; });
		if (found == kPadButtons.end()) {
			return std::unexpected(Error{"no gamepad button named " + p.button});
		}
		with.emplace_back(std::move(p), static_cast<int>(found - kPadButtons.begin()));
	}
	SDL_VirtualJoystickDesc desc;
	SDL_INIT_INTERFACE(&desc);
	desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
	desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
	desc.name = "pt_play --pad";
	const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
	if (id == 0) {
		return sdlError("SDL_AttachVirtualJoystick");
	}
	virtualPad_.reset(SDL_OpenJoystick(id));
	if (!virtualPad_) {
		SDL_DetachVirtualJoystick(id);
		return sdlError("SDL_OpenJoystick");
	}
	padPresses_ = std::move(with);
	return {};
}

std::vector<Event> Window::events() {
	std::vector<Event> out;
	if (virtualPad_) {
		for (const auto &[press, button] : padPresses_) {
			if (polls_ == press.first || polls_ == press.last + 1) {
				SDL_SetJoystickVirtualButton(virtualPad_.get(), button, polls_ == press.first);
			}
		}
		SDL_UpdateJoysticks();
	}
	++polls_;
	SDL_Event event;
	while (SDL_PollEvent(&event)) {
		switch (event.type) {
		case SDL_EVENT_QUIT:
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			out.push_back({Event::Kind::Quit, {}, false});
			break;
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			mouse_.reset();
			held_ = false;
			out.push_back({Event::Kind::FocusLost, {}, false});
			break;
		case SDL_EVENT_WINDOW_MOUSE_LEAVE:
			mouse_.reset();
			break;
		case SDL_EVENT_MOUSE_MOTION:
			mouse_ = std::array<float, 2>{event.motion.x, event.motion.y};
			moved_ = true;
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
			mouse_ = std::array<float, 2>{event.button.x, event.button.y};
			if (event.button.button == SDL_BUTTON_LEFT) {
				clicked_ = clicked_ || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
				held_ = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
			}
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
