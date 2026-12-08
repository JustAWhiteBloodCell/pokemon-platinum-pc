#version 450
// The DS's edge marking (types.h, EdgeMarking): a pixel whose polygon ID differs from a farther neighbour's, a DS pixel
// (`step` pixels) up, down, left or right within the screen, takes its ID's edge color mixed half and half with that
// neighbour's color, as the DS's anti-aliasing mixes it with the color behind (overworld-view.md, Edge marking); other
// pixels are left alone. The mix is in 5 bits a channel, as the DS's.
layout(set = 0, binding = 0) uniform sampler2D ids;  // polygon IDs / 255
layout(set = 0, binding = 1) uniform sampler2D depths;
layout(set = 0, binding = 2) uniform sampler2D colors;  // as drawn, before this pass
layout(push_constant) uniform Push {
	uint edgeColors[8];  // RGBA8, red in the low byte
	int step;
	int top, bottom;  // the screen's rows, bottom exclusive
};
layout(location = 0) out vec4 outColor;
uint idAt(ivec2 at) { return uint(texelFetch(ids, at, 0).r * 255.0 + 0.5); }
vec3 fiveBits(vec3 c) { return floor(c * 31.0 + 0.5); }
void main() {
	const ivec2 at = ivec2(gl_FragCoord.xy);
	const uint id = idAt(at);
	const float depth = texelFetch(depths, at, 0).r;
	const int width = textureSize(ids, 0).x;
	const ivec2 offsets[4] = ivec2[4](ivec2(step, 0), ivec2(-step, 0), ivec2(0, step), ivec2(0, -step));
	for (int i = 0; i < 4; ++i) {
		const ivec2 next = at + offsets[i];
		if (next.x < 0 || next.x >= width || next.y < top || next.y >= bottom) {
			continue;
		}
		if (idAt(next) != id && depth < texelFetch(depths, next, 0).r) {
			const vec3 mixed = floor((fiveBits(unpackUnorm4x8(edgeColors[id / 8u]).rgb) +
									  fiveBits(texelFetch(colors, next, 0).rgb)) / 2.0);
			outColor = vec4((mixed * 8.0 + floor(mixed / 4.0)) / 255.0, 1.0);
			return;
		}
	}
	discard;
}
