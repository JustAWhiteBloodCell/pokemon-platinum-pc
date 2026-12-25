#pragma once

#include <GL/glcorearb.h>

#include <functional>

#include "render/backend.h"

namespace pt::render {

// The functions of OpenGL 3.3 that are used. They are found at run time.
struct GlFunctions {
#define PT_GL(type, name) type name = nullptr;
#include "render/gl_functions.h"
#undef PT_GL
};

// An OpenGL 3.3 core context. Everything made from a device must be destroyed before it, on the thread it was made on.
class GlDevice final : public Device {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	explicit GlDevice(Made) {}
	// What a context needs of whoever made it.
	struct Context {
		std::function<bool()> makeCurrent;
		std::function<void()> destroy;
		std::function<void *(const char *)> find;  // a function by its name
	};
	[[nodiscard]] static std::expected<std::unique_ptr<GlDevice>, Error> make(Context context);
	// Draws only into its own images, through EGL. One of these at a time. Software: not on a graphics card.
	[[nodiscard]] static std::expected<std::unique_ptr<GlDevice>, Error> withoutWindow(bool software);
	~GlDevice() override;

	const std::string &name() const override { return name_; }
	Api api() const override { return Api::OpenGl; }
	bool hardware() const override { return hardware_; }
	[[nodiscard]] std::expected<std::unique_ptr<Backend>, Error> makeBackend(const Settings &settings) const override;

	// Only one context of a thread is in use at a time.
	[[nodiscard]] std::expected<void, Error> use() const;
	const GlFunctions &gl() const { return gl_; }

private:
	Context context_;
	GlFunctions gl_;
	std::string name_;
	bool hardware_ = false;
};

class GlRenderer final : public Backend {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	GlRenderer(Made, const GlDevice &device) : device_(&device) {}
	[[nodiscard]] static std::expected<std::unique_ptr<GlRenderer>, Error> make(const GlDevice &device,
																			  const Settings &settings);
	~GlRenderer() override;

	[[nodiscard]] std::expected<std::unique_ptr<TextureData>, Error> makeTexture(const Picture &picture,
																				 const Sampling &sampling) override;
	[[nodiscard]] std::expected<void, Error> draw(const Scene &scene) override;
	[[nodiscard]] std::expected<Picture, Error> read() override;
	[[nodiscard]] std::expected<void, Error> wait() override;
	[[nodiscard]] std::expected<void, Error> endPicture() override;

	// Holds what was drawn last, its first row the uppermost.
	GLuint framebuffer() const { return frame_; }
	bool drawn() const { return drawn_; }

private:
	[[nodiscard]] std::expected<void, Error> makeImages();
	[[nodiscard]] std::expected<void, Error> makeProgram();
	// A program of the two shaders.
	[[nodiscard]] std::expected<GLuint, Error> link(const char *vertex, const char *fragment);
	// Edge marking, fog and the shake (types.h), over what was drawn, for the screens that have one.
	void drawBatches(std::span<const Batch> batches);
	void drawEdges(const Scene &scene);
	void drawOver(const Scene &scene);

	const GlDevice *device_;
	Settings settings_;
	Extent extent_;
	GLuint frame_ = 0, color_ = 0, depth_ = 0, ids_ = 0, fogs_ = 0;  // color_ a renderbuffer, the others textures
	GLuint edgeFrame_ = 0;                               // color_ alone
	GLuint behind_ = 0, behindFrame_ = 0;  // a copy of color_ before edge marking, and the frame it is copied into
	GLuint program_ = 0, edgeProgram_ = 0;
	GLint transform_ = -1, polygonId_ = -1, fogged_ = -1;
	GLint edgeColors_ = -1, edgeStep_ = -1, edgeTop_ = -1, edgeBottom_ = -1;
	GLint marksEdges_ = -1, hasFog_ = -1, fogDensity_ = -1, fogOffset_ = -1, fogSlope_ = -1, fogColor_ = -1;
	GLint laidOver_ = -1, shakeLines_ = -1, shakePixels_ = -1;
	GLuint array_ = 0, vertices_ = 0, indices_ = 0;
	bool drawn_ = false;
	GLsync pictured_ = nullptr;  // signalled when the last picture ended is done
	std::unique_ptr<TextureData> white_;
};

}  // namespace pt::render
