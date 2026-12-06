#include "platform/window.h"

#include "platform/presenter.h"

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
	return window;
}

Window::Window() = default;

Window::~Window() {
	presenter_.reset();
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

const render::Device &Window::device() const { return presenter_->device(); }

std::expected<void, Error> Window::present(render::Renderer &renderer) { return presenter_->present(renderer); }

void Window::setTitle(const std::string &title) { SDL_SetWindowTitle(presenter_->window(), title.c_str()); }

std::vector<Event> Window::events() {
	std::vector<Event> out;
	SDL_Event event;
	while (SDL_PollEvent(&event)) {
		switch (event.type) {
		case SDL_EVENT_QUIT:
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			out.push_back({Event::Kind::Quit, {}, false});
			break;
		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP:
			out.push_back({event.type == SDL_EVENT_KEY_DOWN ? Event::Kind::KeyDown : Event::Kind::KeyUp,
						   SDL_GetScancodeName(event.key.scancode),
						   event.key.repeat});
			break;
		default:
			break;
		}
	}
	return out;
}

std::uint64_t Window::now() { return SDL_GetTicksNS(); }

}  // namespace pt::platform
