#version 450
layout(location = 0) in vec4 color;
layout(location = 1) in vec2 uv;
layout(set = 0, binding = 0) uniform sampler2D image;
layout(location = 0) out vec4 outColor;
// The DS's modulation (open-items.md O21): texture and vertex colours as 6-bit values, a 5-bit one doubled and 1
// added if not 0, multiplied as ((t + 1)(v + 1) - 1) / 64, rounding down. The pictures keep 5 bits a colour,
// widened to 8 as the pictures' own are (c << 3 | c >> 2).
vec3 six(vec3 c) {
	vec3 five = floor(c * 31.0 + 0.5);
	return five * 2.0 + step(0.5, five);
}
void main() {
	vec4 texel = texture(image, uv);
	vec3 product = floor(((six(texel.rgb) + 1.0) * (six(color.rgb) + 1.0) - 1.0) / 64.0);
	vec3 five = floor(product / 2.0);
	outColor = vec4((five * 8.0 + floor(five / 4.0)) / 255.0, color.a * texel.a);
	// The DS draws nothing for a texel of alpha 0, not even depth, so what lies behind it still shows.
	if (outColor.a <= 0.0) {
		discard;
	}
}
