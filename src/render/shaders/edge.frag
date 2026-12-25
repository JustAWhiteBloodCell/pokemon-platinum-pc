#version 450
// What the DS does to the finished picture: edge marking and fog (types.h, EdgeMarking and Fog).
// Edge marking: a pixel whose polygon ID differs from a farther neighbour's, a DS pixel (`dsPixel` pixels) up, down,
// left or right within the screen, takes its ID's edge color mixed half and half with that neighbour's color, as the
// DS's anti-aliasing mixes it with the color behind (overworld-view.md, Edge marking). The mix is in 5 bits a channel,
// as the DS's, and each of the two has its own fog first. Pixels with neither an edge nor fog are left alone.
layout(set = 0, binding = 0) uniform sampler2D ids;  // polygon IDs / 255
layout(set = 0, binding = 1) uniform sampler2D depths;
layout(set = 0, binding = 2) uniform sampler2D colors;  // as drawn, before this pass
layout(set = 0, binding = 3) uniform sampler2D fogs;  // 1 where a pixel has fog
layout(push_constant) uniform Push {
	uint edgeColors[8];  // RGBA8, red in the low byte
	int dsPixel;
	int top, bottom;  // the screen's rows, bottom exclusive
	uint marksEdges, hasFog;
	uint fogDensity[8];  // 32 entries of 8 bits, the first in the low byte
	int fogOffset, fogSlope;
	uint fogColor;  // RGBA8
};
layout(location = 0) out vec4 outColor;
uint idAt(ivec2 at) { return uint(texelFetch(ids, at, 0).r * 255.0 + 0.5); }
vec3 fiveBits(vec3 c) { return floor(c * 31.0 + 0.5); }
// The fog's share of a pixel at a depth, in 128ths.
float densityAt(int entry) {
	const uint i = uint(clamp(entry, 0, 31));
	const uint density = fogDensity[i / 4u] >> (8u * (i % 4u)) & 255u;
	return density == 127u ? 128.0 : float(density);
}
float fogAt(float depth) {
	const float at = (depth * 32767.0 - float(fogOffset)) / float(0x400 >> fogSlope) - 1.0;
	const float low = floor(at);
	const int entry = int(clamp(low, -1.0, 32.0));
	return mix(densityAt(entry), densityAt(entry + 1), at - low);
}
// Colours in 6 bits a channel, as the DS mixes them: a 5-bit one doubled and 1 added if not 0.
vec3 sixBits(vec3 c) {
	const vec3 five = fiveBits(c);
	return five * 2.0 + step(vec3(0.5), five);
}
vec3 widened(vec3 five) { return (five * 8.0 + floor(five / 4.0)) / 255.0; }
// A color under the fog of the pixel at `at`, if it has any.
vec3 underFog(vec3 color, ivec2 at) {
	if (hasFog == 0u || texelFetch(fogs, at, 0).r <= 0.5) {
		return color;
	}
	const float density = floor(fogAt(texelFetch(depths, at, 0).r));
	const vec3 fog = sixBits(unpackUnorm4x8(fogColor).rgb);
	return widened(floor(floor((sixBits(color) * (128.0 - density) + fog * density) / 128.0) / 2.0));
}
// The color of an edge at a pixel, if it is one: the edge and what is behind it, each under its own fog, half and half.
bool edgeAt(ivec2 at, out vec3 color) {
	const uint id = idAt(at);
	const float depth = texelFetch(depths, at, 0).r;
	const int width = textureSize(ids, 0).x;
	const ivec2 offsets[4] = ivec2[4](ivec2(dsPixel, 0), ivec2(-dsPixel, 0), ivec2(0, dsPixel), ivec2(0, -dsPixel));
	for (int i = 0; i < 4; ++i) {
		const ivec2 next = at + offsets[i];
		if (next.x < 0 || next.x >= width || next.y < top || next.y >= bottom) {
			continue;
		}
		if (idAt(next) != id && depth < texelFetch(depths, next, 0).r) {
			const vec3 edge = underFog(unpackUnorm4x8(edgeColors[id / 8u]).rgb, at);
			const vec3 behind = underFog(texelFetch(colors, next, 0).rgb, next);
			color = widened(floor((fiveBits(edge) + fiveBits(behind)) / 2.0));
			return true;
		}
	}
	return false;
}
void main() {
	const ivec2 at = ivec2(gl_FragCoord.xy);
	vec3 color;
	if (marksEdges == 0u || !edgeAt(at, color)) {
		if (hasFog == 0u || texelFetch(fogs, at, 0).r <= 0.5) {
			discard;
		}
		color = underFog(texelFetch(colors, at, 0).rgb, at);
	}
	outColor = vec4(color, 1.0);
}
