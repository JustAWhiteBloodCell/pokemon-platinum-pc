#version 450
layout(location = 0) in vec4 color;
layout(location = 1) in vec2 uv;
layout(set = 0, binding = 0) uniform sampler2D image;
layout(location = 0) out vec4 outColor;
void main() {
	outColor = color * texture(image, uv);
	// The DS draws nothing for a texel of alpha 0, not even depth, so what lies behind it still shows.
	if (outColor.a <= 0.0) {
		discard;
	}
}
