#include "render/gl.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>

#include <algorithm>
#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

namespace pt::render {

namespace {

// As shaders/, for OpenGL 3.3. Its depth goes from -1 to 1. Its rows go upwards, and so do its clip coordinates, so
// the picture's first row in memory is the uppermost of Vulkan's without turning anything: it is only seen from behind.
// The OpenGL version needed, and the room for a shader's log.
constexpr GLint kGlMajor = 3, kGlMinor = 3;
constexpr std::size_t kLogSize = 512;

constexpr const char *kVertexCode = R"(#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 color;
layout(location = 2) in vec2 uv;
uniform mat4 transform;
out vec4 passedColor;
out vec2 passedUv;
void main() {
	gl_Position = transform * vec4(position, 1.0);
	gl_Position.z = 2.0 * gl_Position.z - gl_Position.w;
	passedColor = color;
	passedUv = uv;
}
)";
constexpr const char *kFragmentCode = R"(#version 330 core
in vec4 passedColor;
in vec2 passedUv;
uniform sampler2D image;
uniform uint polygonId, fogged;
layout(location = 0) out vec4 outColor;
// For edge marking, the polygon ID / 255, blended over what is drawn by its alpha: 1 where the pixel is opaque, else
// 0, which keeps the ID beneath (the DS keeps a translucent pixel's).
layout(location = 1) out vec4 outId;
// Whether the pixel has fog, blended the same way: one that is not opaque keeps the flag beneath only if it is fogged.
layout(location = 2) out vec4 outFogged;
// The DS's modulation (open-items.md O21): texture and vertex colours as 6-bit values, a 5-bit one doubled and 1
// added if not 0, multiplied as ((t + 1)(v + 1) - 1) / 64, rounding down. The pictures keep 5 bits a colour,
// widened to 8 as the pictures' own are (c << 3 | c >> 2).
vec3 six(vec3 c) {
	vec3 five = floor(c * 31.0 + 0.5);
	return five * 2.0 + step(0.5, five);
}
void main() {
	vec4 texel = texture(image, passedUv);
	vec3 product = floor(((six(texel.rgb) + 1.0) * (six(passedColor.rgb) + 1.0) - 1.0) / 64.0);
	vec3 five = floor(product / 2.0);
	outColor = vec4((five * 8.0 + floor(five / 4.0)) / 255.0, passedColor.a * texel.a);
	bool opaque = outColor.a * 31.0 >= 30.5;  // alpha 31 of 31
	outId = vec4(float(polygonId) / 255.0, 0.0, 0.0, opaque ? 1.0 : 0.0);
	outFogged = vec4(float(fogged), 0.0, 0.0, opaque || fogged == 0u ? 1.0 : 0.0);
	// The DS draws nothing for a texel of alpha 0, not even depth, so what lies behind it still shows.
	if (outColor.a <= 0.0) {
		discard;
	}
}
)";

// As shaders/edge.vert and edge.frag. The screen's rows count upwards here; the test is the same both ways.
constexpr const char *kEdgeVertexCode = R"(#version 330 core
void main() {
	vec2 corner = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
)";
constexpr const char *kEdgeFragmentCode = R"(#version 330 core
uniform sampler2D ids;  // polygon IDs / 255
uniform sampler2D depths;
uniform sampler2D colors;  // as drawn, before this pass
uniform sampler2D fogs;  // 1 where a pixel has fog
uniform uint edgeColors[8];
uniform int dsPixel, top, bottom;
uniform uint marksEdges, hasFog;
uniform uint fogDensity[8];
uniform int fogOffset, fogSlope;
uniform uint fogColor;
uniform uint laidOver;
uniform int shakeLines, shakePixels;
out vec4 outColor;
uint idAt(ivec2 at) { return uint(texelFetch(ids, at, 0).r * 255.0 + 0.5); }
vec3 fiveBits(vec3 c) { return floor(c * 31.0 + 0.5); }
vec3 bytes(uint c) { return vec3(float(c & 255u), float(c >> 8 & 255u), float(c >> 16 & 255u)) / 255.0; }
// The fog's share of a pixel at a depth, in 128ths.
float densityAt(int entry) {
	uint i = uint(clamp(entry, 0, 31));
	uint density = fogDensity[i / 4u] >> (8u * (i % 4u)) & 255u;
	return density == 127u ? 128.0 : float(density);
}
float fogAt(float depth) {
	float at = (depth * 32767.0 - float(fogOffset)) / float(0x400 >> fogSlope) - 1.0;
	float low = floor(at);
	int entry = int(clamp(low, -1.0, 32.0));
	return mix(densityAt(entry), densityAt(entry + 1), at - low);
}
// Colours in 6 bits a channel, as the DS mixes them: a 5-bit one doubled and 1 added if not 0.
vec3 sixBits(vec3 c) {
	vec3 five = fiveBits(c);
	return five * 2.0 + step(vec3(0.5), five);
}
vec3 widened(vec3 five) { return (five * 8.0 + floor(five / 4.0)) / 255.0; }
// A color under the fog of the pixel at `at`, if it has any, and the picture's share there over what is under it.
vec4 underFog(vec3 color, ivec2 at) {
	if (hasFog == 0u || texelFetch(fogs, at, 0).r <= 0.5) {
		return vec4(color, 1.0);
	}
	float density = floor(fogAt(texelFetch(depths, at, 0).r));
	vec3 fog = sixBits(bytes(fogColor));
	float alpha = floor((31.0 * (128.0 - density) + float(fogColor >> 24) * density) / 128.0);
	return vec4(widened(floor(floor((sixBits(color) * (128.0 - density) + fog * density) / 128.0) / 2.0)),
				alpha > 0.5 ? (alpha + 1.0) / 32.0 : 0.0);
}
// The color of an edge at a pixel, if it is one: the edge and what is behind it, each under its own fog, half and half.
bool edgeAt(ivec2 at, out vec4 color) {
	uint id = idAt(at);
	float depth = texelFetch(depths, at, 0).r;
	int width = textureSize(ids, 0).x;
	ivec2 offsets[4] = ivec2[4](ivec2(dsPixel, 0), ivec2(-dsPixel, 0), ivec2(0, dsPixel), ivec2(0, -dsPixel));
	for (int i = 0; i < 4; ++i) {
		ivec2 next = at + offsets[i];
		if (next.x < 0 || next.x >= width || next.y < top || next.y >= bottom) {
			continue;
		}
		if (idAt(next) != id && depth < texelFetch(depths, next, 0).r) {
			vec4 edge = underFog(bytes(edgeColors[id / 8u]), at);
			vec4 behind = underFog(texelFetch(colors, next, 0).rgb, next);
			color = vec4(widened(floor((fiveBits(edge.rgb) + fiveBits(behind.rgb)) / 2.0)), (edge.a + behind.a) / 2.0);
			return true;
		}
	}
	return false;
}
void main() {
	ivec2 at = ivec2(gl_FragCoord.xy);
	if (shakeLines != 0) {
		int band = (at.y - top) / (shakeLines * dsPixel);
		at.x -= (band % 2 == 0 ? shakePixels : -shakePixels) * dsPixel;
		if (at.x < 0 || at.x >= textureSize(ids, 0).x) {
			discard;
		}
	}
	vec4 color;
	if (marksEdges == 0u || !edgeAt(at, color)) {
		// What is left alone is there already, unless the picture is laid over what is under it.
		if (laidOver == 0u && (hasFog == 0u || texelFetch(fogs, at, 0).r <= 0.5)) {
			discard;
		}
		color = underFog(texelFetch(colors, at, 0).rgb, at);
	}
	outColor = color;
}
)";
// The texture units the edge pass reads the IDs, the depth and the colors from, and its triangle's corners.
constexpr GLint kIdUnit = 1, kDepthUnit = 2, kBehindUnit = 3, kFogUnit = 4;
constexpr GLsizei kEdgeCorners = 3;
// What the batches draw into: the color and the IDs, and fog's flags only for a scene with fog.
constexpr std::array<GLenum, 3> kDrawn{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
constexpr GLfloat kIdScale = 255;  // a polygon ID is kept as ID / 255

struct GlTexture final : TextureData {
	explicit GlTexture(const GlDevice &made) : device(&made) {}
	GlTexture(const GlTexture &) = delete;
	GlTexture &operator=(const GlTexture &) = delete;
	~GlTexture() override {
		if (device->use()) {
			device->gl().DeleteTextures(1, &name);
		}
	}
	const GlDevice *device;
	GLuint name = 0;
};

std::unexpected<Error> failed(const std::string &what) { return std::unexpected(Error{"OpenGL: " + what}); }

// Errors stay until they are asked for, so all of them are.
std::expected<void, Error> noErrors(const GlFunctions &gl, const char *what) {
	const GLenum first = gl.GetError();
	for (GLenum next = first; next != GL_NO_ERROR;) {
		next = gl.GetError();
		if (next == GL_OUT_OF_MEMORY || next == first) {
			break;  // a lost context says so for ever
		}
	}
	return first == GL_NO_ERROR ? std::expected<void, Error>{}
								: failed(std::string(what) + ": error " + std::to_string(first));
}

}  // namespace

std::expected<std::unique_ptr<GlDevice>, Error> GlDevice::make(Context context) {
	auto device = std::make_unique<GlDevice>(Made{});
	device->context_ = std::move(context);
	if (auto done = device->use(); !done) {
		return std::unexpected(done.error());
	}
	GlFunctions &gl = device->gl_;
#define PT_GL(type, name)                                                                                              \
	gl.name = reinterpret_cast<type>(device->context_.find("gl" #name));                                               \
	if (gl.name == nullptr) {                                                                                          \
		return failed("no gl" #name);                                                                                  \
	}
#include "render/gl_functions.h"
#undef PT_GL
	GLint major = 0, minor = 0;
	gl.GetIntegerv(GL_MAJOR_VERSION, &major);
	gl.GetIntegerv(GL_MINOR_VERSION, &minor);
	const GLubyte *name = gl.GetString(GL_RENDERER);
	if (std::pair{major, minor} < std::pair{kGlMajor, kGlMinor} || name == nullptr) {
		return failed(std::to_string(kGlMajor) + "." + std::to_string(kGlMinor) + " is needed, this is " +
					  std::to_string(major) + "." + std::to_string(minor));
	}
	device->name_ = std::string("OpenGL: ") + reinterpret_cast<const char *>(name);
	device->hardware_ = std::ranges::none_of(std::array{"llvmpipe", "softpipe", "swrast", "SWR"},
											 [&](const char *software) { return device->name_.contains(software); });
	return device;
}

std::expected<std::unique_ptr<GlDevice>, Error> GlDevice::withoutWindow(bool software) {
	const auto getDisplay =
		reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
	const EGLDisplay display =
		getDisplay != nullptr ? getDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr) : EGL_NO_DISPLAY;
	if (display == EGL_NO_DISPLAY || eglInitialize(display, nullptr, nullptr) != EGL_TRUE) {
		return failed("no display without a window");
	}
	// The display is one for the whole program, and closed with the device: there is one device without a window at
	// a time.
	if (eglBindAPI(EGL_OPENGL_API) != EGL_TRUE) {
		eglTerminate(display);
		return failed("eglBindAPI");
	}
	const std::array<EGLint, 5> wanted{EGL_SURFACE_TYPE, 0, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE};
	EGLConfig config = nullptr;
	EGLint count = 0;
	eglChooseConfig(display, wanted.data(), &config, 1, &count);
	const std::array<EGLint, 7> version{EGL_CONTEXT_MAJOR_VERSION,        kGlMajor, EGL_CONTEXT_MINOR_VERSION, kGlMinor,
									   EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
									   EGL_NONE};
	const EGLContext context =
		eglCreateContext(display, count > 0 ? config : EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, version.data());
	if (context == EGL_NO_CONTEXT) {
		const EGLint error = eglGetError();
		eglTerminate(display);
		return failed("no context of " + std::to_string(kGlMajor) + "." + std::to_string(kGlMinor) + ": EGL error " +
					  std::to_string(error));
	}
	auto device = make({[=] {
							eglBindAPI(EGL_OPENGL_API);
							return eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context) == EGL_TRUE;
						},
						[=] {
							eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
							eglDestroyContext(display, context);
							eglTerminate(display);
							eglReleaseThread();
						},
						[](const char *name) { return reinterpret_cast<void *>(eglGetProcAddress(name)); }});
	if (device && software && (*device)->hardware()) {
		return failed("no device without a graphics card: set LIBGL_ALWAYS_SOFTWARE=1");
	}
	return device;
}

GlDevice::~GlDevice() {
	if (context_.destroy) {
		context_.destroy();
	}
}

std::expected<void, Error> GlDevice::use() const {
	return context_.makeCurrent() ? std::expected<void, Error>{} : failed("its context cannot be used");
}

std::expected<std::unique_ptr<Backend>, Error> GlDevice::makeBackend(const Settings &settings) const {
	return GlRenderer::make(*this, settings);
}

std::expected<std::unique_ptr<GlRenderer>, Error> GlRenderer::make(const GlDevice &device, const Settings &settings) {
	if (auto done = device.use(); !done) {
		return std::unexpected(done.error());
	}
	auto made = std::make_unique<GlRenderer>(Made{}, device);
	made->settings_ = settings;
	made->extent_ = extentOf(settings);
	if (auto done = made->makeImages(); !done) {
		return std::unexpected(done.error());
	}
	if (auto done = made->makeProgram(); !done) {
		return std::unexpected(done.error());
	}
	const GlFunctions &gl = device.gl();
	gl.GenVertexArrays(1, &made->array_);
	gl.GenBuffers(1, &made->vertices_);
	gl.GenBuffers(1, &made->indices_);
	gl.BindVertexArray(made->array_);
	gl.BindBuffer(GL_ARRAY_BUFFER, made->vertices_);
	gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, made->indices_);
	const auto attribute = [&](GLuint place, GLint count, GLenum type, GLboolean scaled, std::size_t offset) {
		gl.EnableVertexAttribArray(place);
		gl.VertexAttribPointer(place, count, type, scaled, sizeof(Vertex), reinterpret_cast<const void *>(offset));
	};
	const auto size = [](const auto &field) {
		return static_cast<GLint>(std::tuple_size_v<std::remove_cvref_t<decltype(field)>>);
	};
	const Vertex v{};
	attribute(kPositionInput, size(v.position), GL_FLOAT, GL_FALSE, offsetof(Vertex, position));
	attribute(kColorInput, size(v.color), GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Vertex, color));
	attribute(kUvInput, size(v.uv), GL_FLOAT, GL_FALSE, offsetof(Vertex, uv));
	auto white = made->makeTexture({{1, 1}, {kOpaque, kOpaque, kOpaque, kOpaque}}, {});
	if (!white) {
		return std::unexpected(white.error());
	}
	made->white_ = std::move(*white);
	return made;
}

std::expected<void, Error> GlRenderer::makeImages() {
	const GlFunctions &gl = device_->gl();
	const auto width = static_cast<GLsizei>(extent_.width), height = static_cast<GLsizei>(extent_.height);
	const auto image = [&](GLuint &name, GLenum format) {
		gl.GenRenderbuffers(1, &name);
		gl.BindRenderbuffer(GL_RENDERBUFFER, name);
		gl.RenderbufferStorage(GL_RENDERBUFFER, format, width, height);
	};
	// The polygon IDs, the depth and the copy of the colors are textures, which edge marking reads.
	const auto texture = [&](GLuint &name, GLint inside, GLenum format, GLenum type) {
		gl.GenTextures(1, &name);
		gl.BindTexture(GL_TEXTURE_2D, name);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		gl.TexImage2D(GL_TEXTURE_2D, 0, inside, width, height, 0, format, type, nullptr);
	};
	// Plain 8 bits, as in Vulkan: values are blended and stored as they are, without gamma.
	image(color_, GL_RGBA8);
	texture(ids_, GL_R8, GL_RED, GL_UNSIGNED_BYTE);
	texture(fogs_, GL_R8, GL_RED, GL_UNSIGNED_BYTE);
	texture(depth_, GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT);
	texture(behind_, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
	gl.GenFramebuffers(1, &frame_);
	gl.BindFramebuffer(GL_FRAMEBUFFER, frame_);
	gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color_);
	gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, ids_, 0);
	gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2, GL_TEXTURE_2D, fogs_, 0);
	gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth_, 0);
	gl.DrawBuffers(static_cast<GLsizei>(kDrawn.size()), kDrawn.data());
	if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		return failed("images that cannot be drawn into");
	}
	// The edge pass draws into the color alone, as it reads the others.
	gl.GenFramebuffers(1, &edgeFrame_);
	gl.BindFramebuffer(GL_FRAMEBUFFER, edgeFrame_);
	gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color_);
	if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		return failed("an edge image that cannot be drawn into");
	}
	gl.GenFramebuffers(1, &behindFrame_);
	gl.BindFramebuffer(GL_FRAMEBUFFER, behindFrame_);
	gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, behind_, 0);
	if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		return failed("a copy of the colors that cannot be drawn into");
	}
	return noErrors(gl, "images");
}

std::expected<GLuint, Error> GlRenderer::link(const char *vertex, const char *fragment) {
	const GlFunctions &gl = device_->gl();
	const GLuint program = gl.CreateProgram();
	for (const auto &[kind, code] : {std::pair{GL_VERTEX_SHADER, vertex}, std::pair{GL_FRAGMENT_SHADER, fragment}}) {
		const GLuint shader = gl.CreateShader(static_cast<GLenum>(kind));
		gl.ShaderSource(shader, 1, &code, nullptr);
		gl.CompileShader(shader);
		GLint good = GL_FALSE;
		gl.GetShaderiv(shader, GL_COMPILE_STATUS, &good);
		std::array<char, kLogSize> log{};
		gl.GetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
		gl.AttachShader(program, shader);
		gl.DeleteShader(shader);  // when the program goes
		if (good != GL_TRUE) {
			gl.DeleteProgram(program);
			return failed(std::string("shader: ") + log.data());
		}
	}
	gl.LinkProgram(program);
	GLint linked = GL_FALSE;
	gl.GetProgramiv(program, GL_LINK_STATUS, &linked);
	if (linked != GL_TRUE) {
		gl.DeleteProgram(program);
		return failed("the shaders do not fit together");
	}
	return program;
}

std::expected<void, Error> GlRenderer::makeProgram() {
	const GlFunctions &gl = device_->gl();
	auto colors = link(kVertexCode, kFragmentCode);
	if (!colors) {
		return std::unexpected(colors.error());
	}
	program_ = *colors;
	transform_ = gl.GetUniformLocation(program_, "transform");
	polygonId_ = gl.GetUniformLocation(program_, "polygonId");
	fogged_ = gl.GetUniformLocation(program_, "fogged");
	gl.UseProgram(program_);
	gl.Uniform1i(gl.GetUniformLocation(program_, "image"), 0);
	auto edges = link(kEdgeVertexCode, kEdgeFragmentCode);
	if (!edges) {
		return std::unexpected(edges.error());
	}
	edgeProgram_ = *edges;
	gl.UseProgram(edgeProgram_);
	gl.Uniform1i(gl.GetUniformLocation(edgeProgram_, "ids"), kIdUnit);
	gl.Uniform1i(gl.GetUniformLocation(edgeProgram_, "depths"), kDepthUnit);
	gl.Uniform1i(gl.GetUniformLocation(edgeProgram_, "colors"), kBehindUnit);
	gl.Uniform1i(gl.GetUniformLocation(edgeProgram_, "fogs"), kFogUnit);
	edgeColors_ = gl.GetUniformLocation(edgeProgram_, "edgeColors");
	edgeStep_ = gl.GetUniformLocation(edgeProgram_, "dsPixel");
	edgeTop_ = gl.GetUniformLocation(edgeProgram_, "top");
	edgeBottom_ = gl.GetUniformLocation(edgeProgram_, "bottom");
	marksEdges_ = gl.GetUniformLocation(edgeProgram_, "marksEdges");
	hasFog_ = gl.GetUniformLocation(edgeProgram_, "hasFog");
	fogDensity_ = gl.GetUniformLocation(edgeProgram_, "fogDensity");
	fogOffset_ = gl.GetUniformLocation(edgeProgram_, "fogOffset");
	fogSlope_ = gl.GetUniformLocation(edgeProgram_, "fogSlope");
	fogColor_ = gl.GetUniformLocation(edgeProgram_, "fogColor");
	laidOver_ = gl.GetUniformLocation(edgeProgram_, "laidOver");
	shakeLines_ = gl.GetUniformLocation(edgeProgram_, "shakeLines");
	shakePixels_ = gl.GetUniformLocation(edgeProgram_, "shakePixels");
	return noErrors(gl, "program");
}

GlRenderer::~GlRenderer() {
	white_.reset();
	if (!device_->use()) {
		return;
	}
	// Zero is no object, and is passed over.
	const GlFunctions &gl = device_->gl();
	if (pictured_ != nullptr) {
		gl.DeleteSync(pictured_);
	}
	gl.DeleteProgram(program_);
	gl.DeleteProgram(edgeProgram_);
	gl.DeleteVertexArrays(1, &array_);
	for (const GLuint buffer : {vertices_, indices_}) {
		gl.DeleteBuffers(1, &buffer);
	}
	for (const GLuint frame : {frame_, edgeFrame_, behindFrame_}) {
		gl.DeleteFramebuffers(1, &frame);
	}
	gl.DeleteRenderbuffers(1, &color_);
	for (const GLuint texture : {ids_, fogs_, depth_, behind_}) {
		gl.DeleteTextures(1, &texture);
	}
}

std::expected<std::unique_ptr<TextureData>, Error> GlRenderer::makeTexture(const Picture &picture,
																		   const Sampling &sampling) {
	if (auto done = device_->use(); !done) {
		return std::unexpected(done.error());
	}
	const GlFunctions &gl = device_->gl();
	auto made = std::make_unique<GlTexture>(*device_);
	gl.GenTextures(1, &made->name);
	gl.BindTexture(GL_TEXTURE_2D, made->name);
	const GLint filter = sampling.filter == Filter::Linear ? GL_LINEAR : GL_NEAREST;
	const GLint wrap = sampling.clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT;
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
	gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(picture.extent.width),
				  static_cast<GLsizei>(picture.extent.height), 0, GL_RGBA, GL_UNSIGNED_BYTE, picture.rgba.data());
	if (auto done = noErrors(gl, "texture"); !done) {
		return std::unexpected(done.error());
	}
	return made;
}

std::expected<void, Error> GlRenderer::draw(const Scene &scene) {
	if (auto done = device_->use(); !done) {
		return done;
	}
	const GlFunctions &gl = device_->gl();
	gl.BindFramebuffer(GL_FRAMEBUFFER, frame_);
	const bool fog = hasFog(scene, settings_.layout);
	gl.DrawBuffers(static_cast<GLsizei>(fog ? kDrawn.size() : kDrawn.size() - 1), kDrawn.data());
	gl.Disable(GL_DITHER);
	gl.Enable(GL_DEPTH_TEST);
	gl.Enable(GL_SCISSOR_TEST);
	gl.DepthFunc(GL_LEQUAL);
	gl.UseProgram(program_);
	gl.ActiveTexture(GL_TEXTURE0);
	gl.BindVertexArray(array_);
	if (!scene.indices.empty()) {
		// Into new storage each time, so that nothing waits for pictures that are still drawn from the old.
		gl.BindBuffer(GL_ARRAY_BUFFER, vertices_);
		gl.BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(scene.vertices.size_bytes()), scene.vertices.data(),
					  GL_STREAM_DRAW);
		gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(scene.indices.size_bytes()),
					  scene.indices.data(), GL_STREAM_DRAW);
	}
	// Blending leaves the picture's alpha alone.
	gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
	// The polygon IDs and the fog's flags: the shader's alpha tells which are kept beneath.
	gl.Enablei(GL_BLEND, 1);
	gl.Enablei(GL_BLEND, 2);
	const auto width = static_cast<GLsizei>(extent_.width);
	const auto height = static_cast<GLsizei>(kDsScreen.height * settings_.scale);
	const std::size_t screens = screensOf(settings_.layout);
	const GLfloat farthest = 1;
	constexpr std::array<GLfloat, 4> kNoFog{};
	for (std::size_t s = 0; s < screens; ++s) {
		const Screen &screen = s == 0 ? scene.main : scene.other;
		const auto bottom = static_cast<GLint>(static_cast<std::size_t>(height) * s);
		gl.Viewport(0, bottom, width, height);
		gl.Scissor(0, bottom, width, height);
		gl.ClearBufferfv(GL_COLOR, 0, screen.clear.data());
		gl.ClearBufferfv(GL_DEPTH, 0, &farthest);
		const std::array<GLfloat, 4> clearId{screen.edges ? screen.edges->clearId / kIdScale : 0, 0, 0, 0};
		gl.ClearBufferfv(GL_COLOR, 1, clearId.data());
		if (fog) {
			gl.ClearBufferfv(GL_COLOR, 2, kNoFog.data());
		}
		gl.UniformMatrix4fv(transform_, 1, GL_FALSE, screen.transform.data());
		drawBatches(screen.batches);
	}
	gl.Disablei(GL_BLEND, 0);
	gl.Disablei(GL_BLEND, 1);
	gl.Disablei(GL_BLEND, 2);
	drawEdges(scene);
	drawOver(scene);
	gl.Disable(GL_SCISSOR_TEST);
	drawn_ = true;
	return noErrors(gl, "drawing");
}

namespace {

// Whether what is drawn writes its polygon ID and its fog's flag.
void writeFlags(const GlFunctions &gl, bool writes) {
	const GLboolean mask = writes ? GL_TRUE : GL_FALSE;
	for (const GLuint target : {1u, 2u}) {
		gl.ColorMaski(target, mask, mask, mask, mask);
	}
}

}  // namespace

void GlRenderer::drawBatches(std::span<const Batch> batches) {
	const GlFunctions &gl = device_->gl();
	// Only what is not as in the batch before.
	const Material *last = nullptr;
	for (const Batch &batch : batches) {
		if (batch.count == 0) {
			continue;
		}
		const Material &material = batch.material;
		if (last == nullptr || last->texture != material.texture) {
			const TextureData &texture = material.texture != nullptr ? material.texture->data() : *white_;
			gl.BindTexture(GL_TEXTURE_2D, static_cast<const GlTexture &>(texture).name);
		}
		if (last == nullptr || last->blend != material.blend) {
			(material.blend == Blend::None ? gl.Disablei : gl.Enablei)(GL_BLEND, 0);
			// The color added leaves the ID and the fog's flag beneath: OpenGL 3.3 has one blending for all targets.
			const bool adds = material.blend == Blend::Add;
			gl.BlendFuncSeparate(GL_SRC_ALPHA, adds ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
			writeFlags(gl, !adds);
		}
		if (last == nullptr || last->polygonId != material.polygonId) {
			gl.Uniform1ui(polygonId_, material.polygonId);
		}
		if (last == nullptr || last->fogged != material.fogged) {
			gl.Uniform1ui(fogged_, material.fogged ? 1 : 0);
		}
		gl.DrawElements(GL_TRIANGLES, static_cast<GLsizei>(batch.count), GL_UNSIGNED_INT,
						reinterpret_cast<const void *>(std::size_t{batch.first} * sizeof(std::uint32_t)));
		last = &material;
	}
	writeFlags(gl, true);
}

void GlRenderer::drawOver(const Scene &scene) {
	if (!hasOver(scene, settings_.layout)) {
		return;
	}
	const GlFunctions &gl = device_->gl();
	gl.BindFramebuffer(GL_FRAMEBUFFER, edgeFrame_);
	gl.Disable(GL_DEPTH_TEST);
	gl.UseProgram(program_);
	gl.ActiveTexture(GL_TEXTURE0);
	const auto width = static_cast<GLsizei>(extent_.width);
	const auto height = static_cast<GLsizei>(kDsScreen.height * settings_.scale);
	for (std::size_t s = 0; s < screensOf(settings_.layout); ++s) {
		const Screen &screen = s == 0 ? scene.main : scene.other;
		const auto bottom = static_cast<GLint>(static_cast<std::size_t>(height) * s);
		gl.Viewport(0, bottom, width, height);
		gl.Scissor(0, bottom, width, height);
		gl.UniformMatrix4fv(transform_, 1, GL_FALSE, screen.transform.data());
		drawBatches(screen.over);
	}
	gl.Disablei(GL_BLEND, 0);
}

void GlRenderer::drawEdges(const Scene &scene) {
	const GlFunctions &gl = device_->gl();
	const std::size_t screens = screensOf(settings_.layout);
	if (!isFinished(scene.main) && (screens < 2 || !isFinished(scene.other))) {
		return;
	}
	// The pass reads the colors drawn from a copy, as it writes over them.
	const auto width = static_cast<GLsizei>(extent_.width), all = static_cast<GLsizei>(extent_.height);
	gl.Disable(GL_SCISSOR_TEST);
	gl.BindFramebuffer(GL_READ_FRAMEBUFFER, frame_);
	gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, behindFrame_);
	gl.BlitFramebuffer(0, 0, width, all, 0, 0, width, all, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	gl.Enable(GL_SCISSOR_TEST);
	gl.BindFramebuffer(GL_FRAMEBUFFER, edgeFrame_);
	gl.Disable(GL_DEPTH_TEST);
	gl.ActiveTexture(GL_TEXTURE0 + kIdUnit);
	gl.BindTexture(GL_TEXTURE_2D, ids_);
	gl.ActiveTexture(GL_TEXTURE0 + kDepthUnit);
	gl.BindTexture(GL_TEXTURE_2D, depth_);
	gl.ActiveTexture(GL_TEXTURE0 + kBehindUnit);
	gl.BindTexture(GL_TEXTURE_2D, behind_);
	gl.ActiveTexture(GL_TEXTURE0 + kFogUnit);
	gl.BindTexture(GL_TEXTURE_2D, fogs_);
	gl.ActiveTexture(GL_TEXTURE0);
	const auto height = static_cast<GLsizei>(kDsScreen.height * settings_.scale);
	for (std::size_t s = 0; s < screens; ++s) {
		const Screen &screen = s == 0 ? scene.main : scene.other;
		if (!isFinished(screen)) {
			continue;
		}
		const auto bottom = static_cast<GLint>(static_cast<std::size_t>(height) * s);
		gl.Viewport(0, bottom, width, height);
		gl.Scissor(0, bottom, width, height);
		const bool laidOver = isLaidOver(screen);
		if (laidOver) {
			// The picture is in the copy: what is under it takes its place, and the pass blends it over that.
			gl.UseProgram(program_);
			gl.ClearBufferfv(GL_COLOR, 0, screen.clear.data());
			gl.UniformMatrix4fv(transform_, 1, GL_FALSE, screen.transform.data());
			drawBatches(screen.under);
			gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
		}
		(laidOver ? gl.Enablei : gl.Disablei)(GL_BLEND, 0);
		gl.UseProgram(edgeProgram_);
		gl.Uniform1ui(laidOver_, laidOver ? 1 : 0);
		gl.Uniform1i(shakeLines_, isShaken(screen) ? screen.shake.lines : 0);
		gl.Uniform1i(shakePixels_, screen.shake.pixels);
		gl.Uniform1ui(marksEdges_, screen.edges ? 1 : 0);
		if (screen.edges) {
			std::array<GLuint, kEdgeColors> colors{};
			std::ranges::transform(screen.edges->colors, colors.begin(), packed);
			gl.Uniform1uiv(edgeColors_, static_cast<GLsizei>(colors.size()), colors.data());
		}
		gl.Uniform1ui(hasFog_, screen.fog ? 1 : 0);
		if (screen.fog) {
			const auto density = packedDensity(*screen.fog);
			gl.Uniform1uiv(fogDensity_, static_cast<GLsizei>(density.size()), density.data());
			gl.Uniform1i(fogOffset_, screen.fog->offset);
			gl.Uniform1i(fogSlope_, screen.fog->slope);
			gl.Uniform1ui(fogColor_, packedColor(*screen.fog));
		}
		gl.Uniform1i(edgeStep_, static_cast<GLint>(settings_.scale));
		gl.Uniform1i(edgeTop_, bottom);
		gl.Uniform1i(edgeBottom_, bottom + height);
		gl.DrawArrays(GL_TRIANGLES, 0, kEdgeCorners);
	}
	gl.Disablei(GL_BLEND, 0);
	gl.Enable(GL_DEPTH_TEST);
	gl.BindFramebuffer(GL_FRAMEBUFFER, frame_);
}

std::expected<void, Error> GlRenderer::wait() {
	if (auto done = device_->use(); !done) {
		return done;
	}
	device_->gl().Finish();
	return noErrors(device_->gl(), "waiting");
}

std::expected<void, Error> GlRenderer::endPicture() {
	if (auto done = device_->use(); !done) {
		return done;
	}
	const GlFunctions &gl = device_->gl();
	if (pictured_ != nullptr) {
		const GLenum waited = gl.ClientWaitSync(pictured_, GL_SYNC_FLUSH_COMMANDS_BIT, GL_TIMEOUT_IGNORED);
		gl.DeleteSync(pictured_);
		pictured_ = nullptr;
		if (waited == GL_WAIT_FAILED) {
			return noErrors(gl, "waiting for a picture");
		}
	}
	pictured_ = gl.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	// Sent now, so that it is under way while the next picture is drawn.
	gl.Flush();
	return noErrors(gl, "ending a picture");
}

std::expected<Picture, Error> GlRenderer::read() {
	if (!drawn_) {
		return std::unexpected(Error{"nothing has been drawn to read"});
	}
	if (auto done = device_->use(); !done) {
		return std::unexpected(done.error());
	}
	const GlFunctions &gl = device_->gl();
	Picture picture{extent_, std::vector<std::uint8_t>(std::size_t{extent_.width} * extent_.height * kRgbaBytes)};
	gl.BindFramebuffer(GL_READ_FRAMEBUFFER, frame_);
	gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
	gl.ReadPixels(0, 0, static_cast<GLsizei>(extent_.width), static_cast<GLsizei>(extent_.height), GL_RGBA,
				  GL_UNSIGNED_BYTE, picture.rgba.data());
	if (auto done = noErrors(gl, "reading the picture"); !done) {
		return std::unexpected(done.error());
	}
	return picture;
}

}  // namespace pt::render
