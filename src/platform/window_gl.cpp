#include "platform/presenter.h"
#include "render/gl.h"

namespace pt::platform {

namespace {

class GlPresenter final : public Presenter {
public:
	GlPresenter() = default;
	~GlPresenter() override;
	[[nodiscard]] std::expected<void, Error> open(const char *title, Extent size);

	const render::Device &device() const override { return *device_; }
	SDL_Window *window() const override { return window_; }
	[[nodiscard]] std::expected<void, Error> present(render::Renderer &renderer) override;

private:
	SDL_Window *window_ = nullptr;
	std::unique_ptr<render::GlDevice> device_;
};

std::expected<void, Error> GlPresenter::open(const char *title, Extent size) {
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	// The picture is drawn elsewhere and only copied to the window.
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
	window_ = SDL_CreateWindow(title, static_cast<int>(size.width), static_cast<int>(size.height),
							   SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
	if (window_ == nullptr) {
		return sdlError("SDL_CreateWindow");
	}
	const SDL_GLContext context = SDL_GL_CreateContext(window_);
	if (context == nullptr) {
		return sdlError("SDL_GL_CreateContext");
	}
	auto device = render::GlDevice::make({[window = window_, context] { return SDL_GL_MakeCurrent(window, context); },
										  [context] { SDL_GL_DestroyContext(context); },
										  [](const char *name) {
											  return reinterpret_cast<void *>(SDL_GL_GetProcAddress(name));
										  }});
	if (!device) {
		return std::unexpected(device.error());
	}
	device_ = std::move(*device);
	// As the display shows pictures. A driver that cannot wait for it shows more of them.
	SDL_GL_SetSwapInterval(1);
	return {};
}

GlPresenter::~GlPresenter() {
	device_.reset();
	if (window_ != nullptr) {
		SDL_DestroyWindow(window_);
	}
}

std::expected<void, Error> GlPresenter::present(render::Renderer &renderer) {
	int width = 0, height = 0;
	SDL_GetWindowSizeInPixels(window_, &width, &height);
	if (width <= 0 || height <= 0 || (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED) != 0) {
		return {};
	}
	if (auto done = device_->use(); !done) {
		return done;
	}
	auto &backend = static_cast<render::GlRenderer &>(renderer.backend());
	const render::GlFunctions &gl = device_->gl();
	gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	gl.Viewport(0, 0, width, height);
	const std::array<float, 4> black{0, 0, 0, 1};
	gl.ClearBufferfv(GL_COLOR, 0, black.data());
	if (backend.drawn()) {
		const Extent picture = renderer.extent();
		const Rect box = letterbox({static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}, picture);
		gl.BindFramebuffer(GL_READ_FRAMEBUFFER, backend.framebuffer());
		// The picture's first row is the uppermost; a window's rows go upwards.
		gl.BlitFramebuffer(0, 0, static_cast<GLint>(picture.width), static_cast<GLint>(picture.height), box.x,
						   height - box.y, box.x + box.width, height - box.y - box.height, GL_COLOR_BUFFER_BIT,
						   renderer.settings().smooth ? GL_LINEAR : GL_NEAREST);
	}
	if (!SDL_GL_SwapWindow(window_)) {
		return sdlError("SDL_GL_SwapWindow");
	}
	return {};
}

}  // namespace

std::expected<std::unique_ptr<Presenter>, Error> makeGlPresenter(const char *title, Extent size) {
	auto presenter = std::make_unique<GlPresenter>();
	if (auto done = presenter->open(title, size); !done) {
		return std::unexpected(done.error());
	}
	return presenter;
}

}  // namespace pt::platform
