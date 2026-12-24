#pragma once

// Synthetic models, texture sets and joint animations for the model and texture tests, laid out as docs/re/models.md,
// textures.md and animations-3d.md say. No game data: every byte is made here. Also the walk over the player's ROM
// that finds every such file, when PT_ROM names it.

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "fs/archive.h"
#include "rom_fixture.h"

namespace pt::test {

inline void append(Blob &out, const Blob &more) { out.insert(out.end(), more.begin(), more.end()); }

inline void align4(Blob &b, std::uint8_t fill = 0) {
	while (b.size() % 4 != 0)
		b.push_back(fill);
}

// A name dictionary: names, and an entry of entrySize bytes for each.
inline Blob dictionary(const std::vector<std::string> &names, const std::vector<Blob> &entries, std::size_t entrySize) {
	const std::size_t n = names.size(), lookup = 12 + 4 * n, data = 4 + entrySize * n;
	Blob b;
	b.push_back(0);
	b.push_back(static_cast<std::uint8_t>(n));
	append16(b, static_cast<std::uint32_t>(lookup + data + 16 * n));
	append16(b, 8);
	append16(b, static_cast<std::uint32_t>(lookup));
	append32(b, n == 0 ? 0x7F : 0x17F);
	for (std::size_t i = 0; i < n; ++i)
		append32(b, 0);
	append16(b, static_cast<std::uint32_t>(entrySize));
	append16(b, static_cast<std::uint32_t>(data));
	for (const Blob &e : entries)
		append(b, e);
	for (const std::string &name : names) {
		Blob padded(16, 0);
		std::copy(name.begin(), name.end(), padded.begin());
		append(b, padded);
	}
	return b;
}

inline Blob word(std::uint32_t v) {
	Blob b;
	append32(b, v);
	return b;
}

// A tagged block: tag, size, payload.
inline Blob block(std::string_view tag, const Blob &payload) {
	Blob b;
	b.reserve(tag.size() + 4 + payload.size());
	b.assign(tag.begin(), tag.end());
	append32(b, static_cast<std::uint32_t>(8 + payload.size()));
	append(b, payload);
	return b;
}

// The container: header and blocks.
inline Blob container(std::string_view tag, std::uint16_t version, const std::vector<Blob> &blocks) {
	std::size_t total = 16 + 4 * blocks.size();
	for (const Blob &x : blocks)
		total += x.size();
	Blob b;
	b.reserve(total);
	b.assign(tag.begin(), tag.end());
	b.push_back(0xFF);
	b.push_back(0xFE);
	append16(b, version);
	append32(b, 0);
	append16(b, 16);
	append16(b, static_cast<std::uint32_t>(blocks.size()));
	std::size_t at = 16 + 4 * blocks.size();
	for (const Blob &x : blocks) {
		append32(b, static_cast<std::uint32_t>(at));
		at += x.size();
	}
	for (const Blob &x : blocks)
		append(b, x);
	put32(b, 8, static_cast<std::uint32_t>(b.size()));
	return b;
}

struct SyntheticTexture {
	std::string name;
	std::uint32_t format = 3, widthShift = 0, heightShift = 0;  // 8 << shift
	bool color0Transparent = false;
	Blob texels;
};

// A TEX0 block's payload (after tag and size) with these textures and palettes (each palette: name, four-color, colors).
inline Blob texturePayload(const std::vector<SyntheticTexture> &textures,
						   const std::vector<std::tuple<std::string, bool, std::vector<std::uint16_t>>> &palettes) {
	Blob texels, colors;
	std::vector<std::string> tnames, pnames;
	std::vector<Blob> tentries, pentries;
	for (const auto &t : textures) {
		const auto offset = static_cast<std::uint32_t>(texels.size() / 8);
		const std::uint32_t width = 8u << t.widthShift;
		append(texels, t.texels);
		while (texels.size() % 8 != 0)
			texels.push_back(0);
		Blob e;
		append32(e, offset | t.widthShift << 20 | t.heightShift << 23 | t.format << 26 | (t.color0Transparent ? 1u << 29 : 0));
		append32(e, width | 1u << 31);
		tnames.push_back(t.name);
		tentries.push_back(e);
	}
	bool fourColor = false;
	for (const auto &[name, four, values] : palettes) {
		Blob e;
		append16(e, static_cast<std::uint32_t>(colors.size() / 8));
		append16(e, four ? 1 : 0);
		fourColor |= four;
		for (std::uint16_t v : values)
			append16(colors, v);
		while (colors.size() % 8 != 0)
			colors.push_back(0);
		pnames.push_back(name);
		pentries.push_back(e);
	}
	const Blob tdict = dictionary(tnames, tentries, 8), pdict = dictionary(pnames, pentries, 4);
	// Offsets are from the block's start, 8 bytes before this payload.
	const std::size_t texelsAt = 60 + tdict.size() + pdict.size(), palettesAt = texelsAt + texels.size();
	Blob b(52, 0);
	put16(b, 12 - 8, static_cast<std::uint32_t>(texels.size() / 8));
	put16(b, 14 - 8, 60);
	put32(b, 20 - 8, static_cast<std::uint32_t>(texelsAt));
	put16(b, 30 - 8, 60);
	put32(b, 36 - 8, static_cast<std::uint32_t>(palettesAt));
	put32(b, 40 - 8, static_cast<std::uint32_t>(palettesAt));
	put32(b, 48 - 8, static_cast<std::uint32_t>(colors.size() / 8) | (fourColor ? 1u << 31 : 0));
	put32(b, 52 - 8, static_cast<std::uint32_t>(60 + tdict.size()));
	put32(b, 56 - 8, static_cast<std::uint32_t>(palettesAt));
	append(b, tdict);
	append(b, pdict);
	append(b, texels);
	append(b, colors);
	return b;
}

// A model with one node (translated, and pivot-rotated), one material paired with texture "tex" and palette "pal",
// and one shape: a textured triangle and a colored quad.
inline Blob modelPayload() {
	// Node: translation and a pivot rotation (index 4, B flipped into C), no scale.
	Blob node;
	append16(node, 0xF800 | 4 | 8 | 4u << 4 | 1u << 9);
	append16(node, 0);
	for (std::uint32_t v : {0x1000u, 0x2000u, 0xFFFFF000u})
		append32(node, v);
	append16(node, 0);       // A = 0
	append16(node, 0x1000);  // B = 1
	Blob nodes = dictionary({"root"}, {word(0)}, 4);
	const auto nodeAt = static_cast<std::uint32_t>(nodes.size());
	nodes = dictionary({"root"}, {word(nodeAt)}, 4);
	append(nodes, node);

	Blob commands{0x06, 0, 0, 0, 0x0B, 0x04, 0, 0x05, 0, 0x2B, 0x01};
	align4(commands);

	// Materials: pairing offsets, dictionary, texture and palette pairings, id lists, the material.
	Blob material(44, 0);
	put16(material, 2, 44);
	put32(material, 12, 31u << 16 | 0xC0);
	put32(material, 20, 1u << 16 | 1u << 17);
	put16(material, 30, 0x1FCE);
	const Blob firstDict = dictionary({"mat"}, {word(0)}, 4);
	const Blob pairing = dictionary({"x"}, {word(0)}, 4);
	const std::size_t texPairs = 4 + firstDict.size(), palPairs = texPairs + pairing.size(), ids = palPairs + pairing.size();
	const std::size_t materialAt = ids + 4;
	Blob pair;
	append16(pair, static_cast<std::uint32_t>(ids));
	pair.push_back(1);
	pair.push_back(0);
	Blob materials;
	append16(materials, static_cast<std::uint32_t>(texPairs));
	append16(materials, static_cast<std::uint32_t>(palPairs));
	append(materials, dictionary({"mat"}, {word(static_cast<std::uint32_t>(materialAt))}, 4));
	append(materials, dictionary({"tex"}, {pair}, 4));
	append(materials, dictionary({"pal"}, {pair}, 4));
	append(materials, Blob{0, 0, 0, 0});  // material 0, and padding
	append(materials, material);

	// Shape: begin triangles, texcoord, three 16-bit vertices; begin quads, color, a 10-bit vertex, three differences.
	Blob list;
	const auto packed = [&](std::uint8_t a, std::uint8_t b, std::uint8_t c, std::uint8_t d) {
		list.push_back(a);
		list.push_back(b);
		list.push_back(c);
		list.push_back(d);
	};
	packed(0x40, 0x22, 0x23, 0x23);
	append32(list, 0);
	append32(list, 16u << 4 | 16u << 20);  // texel (16, 16)
	append32(list, 0x1000);
	append32(list, 0);
	append32(list, 0x1000u << 16);
	append32(list, 0);
	packed(0x23, 0x41, 0x40, 0x20);
	append32(list, 0);
	append32(list, 0x1000);
	append32(list, 1);
	append32(list, 0x7FFF);
	packed(0x24, 0x28, 0x28, 0x28);
	append32(list, 1u | 2u << 10 | 3u << 20);
	append32(list, 0x3FF);      // x - 1
	append32(list, 0x3FFu << 10);  // y - 1
	append32(list, 1u << 20);   // z + 1
	packed(0x41, 0, 0, 0);
	Blob shapes = dictionary({"shape"}, {word(0)}, 4);
	const auto shapeAt = static_cast<std::uint32_t>(shapes.size());
	shapes = dictionary({"shape"}, {word(shapeAt)}, 4);
	Blob shape(16, 0);
	put16(shape, 2, 16);
	put32(shape, 4, 2 | 4);
	put32(shape, 8, 16);
	put32(shape, 12, static_cast<std::uint32_t>(list.size()));
	append(shapes, shape);
	append(shapes, list);

	Blob model(0x40, 0);
	append(model, nodes);
	put32(model, 4, static_cast<std::uint32_t>(model.size()));
	append(model, commands);
	put32(model, 8, static_cast<std::uint32_t>(model.size()));
	append(model, materials);
	align4(model);
	put32(model, 12, static_cast<std::uint32_t>(model.size()));
	append(model, shapes);
	put32(model, 16, static_cast<std::uint32_t>(model.size()));
	put32(model, 0, static_cast<std::uint32_t>(model.size()));
	model[0x17] = 1;
	model[0x18] = 1;
	model[0x19] = 1;
	put32(model, 0x1C, 0x2000);
	put32(model, 0x20, 0x800);
	put16(model, 0x24, 7);
	put16(model, 0x26, 2);
	put16(model, 0x28, 1);
	put16(model, 0x2A, 1);
	put32(model, 0x38, 0x1000);
	put32(model, 0x3C, 0x1000);

	Blob payload = dictionary({"model"}, {word(0)}, 4);
	const auto at = static_cast<std::uint32_t>(8 + payload.size());
	payload = dictionary({"model"}, {word(at)}, 4);
	append(payload, model);
	return payload;
}

// A texture set with one 8x8 16-color texture "tex" and a palette "pal" of 16 colors.
inline Blob texturePayloadForModel() {
	SyntheticTexture t{"tex", 3, 0, 0, false, Blob(32, 0x21)};
	std::vector<std::uint16_t> colors(16);
	for (std::size_t i = 0; i < 16; ++i)
		colors[i] = static_cast<std::uint16_t>(i * 0x421);
	return texturePayload({t}, {{"pal", false, colors}});
}

inline Blob syntheticModelFile() {
	return container("BMD0", 2, {block("MDL0", modelPayload()), block("TEX0", texturePayloadForModel())});
}

// One joint: translation x a 16-bit track, y and z constant; rotation a track of pivot and matrix indices; no scale.
// Frame count 3. Another `tag` leaves parts out, and the bytes after what it names are not read.
inline Blob syntheticAnimationFile(std::uint32_t tag = 8u << 1 | 8u << 2 | 0x200) {
	Blob joint;
	append32(joint, tag);                                      // by default y, z constant (bits 4, 5); no scale (bit 9)
	append32(joint, 1u << 29 | 3u << 16);                      // x: a 16-bit track
	append32(joint, 0);                                        // offset, set below
	append32(joint, 0x2000);                                   // y
	append32(joint, 0xFFFFE000);                               // z
	append32(joint, 3u << 16);                                 // rotation: a track
	append32(joint, 0);
	Blob anim = text("J");
	anim.push_back(0);
	anim.push_back('A');
	anim.push_back('C');
	append16(anim, 3);
	append16(anim, 1);
	append32(anim, 0);
	append32(anim, 0);  // pivot table
	append32(anim, 0);  // matrix table
	append16(anim, 24);
	align4(anim);
	append(anim, joint);
	put32(anim, 12, static_cast<std::uint32_t>(anim.size()));
	// Pivot entry 0: index 0, B into C flipped: a quarter turn about x.
	append16(anim, 0u | 1u << 5);
	append16(anim, 0);
	append16(anim, 0x1000);
	append16(anim, 0);
	put32(anim, 16, static_cast<std::uint32_t>(anim.size()));
	// Matrix entry 0: as near the identity as 13 bits go (4095 for 1.0), its sixth element 0.
	for (std::uint32_t v : {0x7FF8u, 0u, 0u, 0u, 0x7FF8u})
		append16(anim, v);
	const auto values = static_cast<std::uint32_t>(anim.size());
	for (std::uint32_t v : {0x100u, 0x200u, 0x300u})
		append16(anim, v);
	const auto rotations = static_cast<std::uint32_t>(anim.size());
	for (std::uint32_t v : {0x8000u, 0u, 0x8000u})
		append16(anim, v);
	align4(anim);
	put32(anim, 24 + 8, values);
	put32(anim, 24 + 24, rotations);
	Blob payload = dictionary({"walk"}, {word(0)}, 4);
	const auto at = static_cast<std::uint32_t>(8 + payload.size());
	payload = dictionary({"walk"}, {word(at)}, 4);
	append(payload, anim);
	return container("BCA0", 1, {block("JNT0", payload)});
}

// A file of one material-keyed animation (BMA0, BTA0, BTP0): `head` is the animation's bytes after its tag and frame
// count up to the material dictionary, `entries` each material's entry, `tail` what the entries' offsets point into,
// placed right after the dictionary (offsets in `entries` are from the tail's start; `fix` adds the tail's place).
inline Blob materialAnimationFile(std::string_view tag, std::string_view blockTag, std::string_view magic,
								  std::uint16_t frames, const Blob &head, std::vector<Blob> entries, std::size_t entrySize,
								  const std::vector<std::size_t> &fix, const Blob &tail) {
	Blob anim = text(magic);
	append16(anim, frames);
	append(anim, head);
	const std::size_t names = 16 * entries.size(), dict = 12 + 4 * entries.size() + 4 + entrySize * entries.size() + names;
	const auto tailAt = static_cast<std::uint32_t>(anim.size() + dict);
	for (Blob &e : entries)
		for (std::size_t at : fix)
			put16(e, at, static_cast<std::uint32_t>(e[at] | e[at + 1] << 8) + tailAt);
	std::vector<std::string> materialNames;
	for (std::size_t i = 0; i < entries.size(); ++i)
		materialNames.push_back("mat" + std::to_string(i));
	append(anim, dictionary(materialNames, entries, entrySize));
	append(anim, tail);
	align4(anim);
	Blob payload = dictionary({"a"}, {word(0)}, 4);
	const auto at = static_cast<std::uint32_t>(8 + payload.size());
	payload = dictionary({"a"}, {word(at)}, 4);
	append(payload, anim);
	return container(tag, 1, {block(blockTag, payload)});
}

// Material 0: diffuse constant 0x1234, ambient a track 0x0001, 0x0002, 0x0003, the rest constant, alpha a track 0, 16,
// 31. Three frames.
inline Blob syntheticMaterialAnimationFile() {
	Blob entry, tail;
	const auto track = [&](std::uint32_t v, bool constant) {
		append16(entry, v);
		append16(entry, 3u | (constant ? 0x2000u : 0u));
	};
	track(0x1234, true);
	track(0, false);  // the tail's start
	track(0x7FFF, true);
	track(0, true);
	track(6, false);
	for (std::uint32_t v : {1u, 2u, 3u})
		append16(tail, v);
	for (std::uint8_t v : {std::uint8_t{0}, std::uint8_t{16}, std::uint8_t{31}})
		tail.push_back(v);
	Blob head;
	append16(head, 0);
	return materialAnimationFile("BMA0", "MAT0", std::string_view("M\0AM", 4), 3, head, {entry}, 20, {4, 16}, tail);
}

// Material 0: scale S 2.0 constant, scale T a 32-bit track, rotation a track of quarter turns, translation S a 16-bit
// track, translation T constant 0. Two frames.
inline Blob syntheticSrtAnimationFile() {
	Blob entry, tail;
	const auto track = [&](std::uint32_t flags, std::uint32_t w) {
		append16(entry, 2);
		append16(entry, flags);
		append32(entry, w);
	};
	track(0x2000, 0x2000);
	track(0, 0);          // tail + 0: 1.0, 0.5
	track(0, 8);          // tail + 8: (sin 1, cos 0), (sin 0, cos 1)
	track(0x1000, 16);    // tail + 16: -1.0, 0.25 as 16-bit
	track(0x3000, 0);
	for (std::uint32_t v : {0x1000u, 0x800u})
		append32(tail, v);
	for (std::uint32_t v : {0x1000u, 0u, 0u, 0x1000u})
		append16(tail, v);
	for (std::uint32_t v : {0xF000u, 0x400u})
		append16(tail, v);
	Blob head;
	append16(head, 0);
	return materialAnimationFile("BTA0", "SRT0", std::string_view("M\0AT", 4), 2, head, {entry}, 40, {12, 20, 28}, tail);
}

// Material 0: texture "t0" with palette "p0" from frame 0, "t1" with "p0" from frame 2. Four frames.
inline Blob syntheticPatternAnimationFile() {
	// head: T, P, texture names' offset, palette names' offset (fixed below, once the dictionary's size is known)
	const std::size_t dict = 12 + 4 + 4 + 8 + 16;
	const std::size_t keysAt = 12 + dict, namesAt = keysAt + 8;
	Blob head = {2, 1};
	append16(head, static_cast<std::uint32_t>(namesAt));
	append16(head, static_cast<std::uint32_t>(namesAt + 32));
	Blob entry;
	append16(entry, 2);
	append16(entry, 0);
	append16(entry, 2 * 4096 / 4);
	append16(entry, static_cast<std::uint32_t>(keysAt));
	Blob tail;
	for (std::uint32_t v : {0u, 0u, 2u, 1u})
		append16(tail, v);
	for (const char *name : {"t0", "t1", "p0"}) {
		Blob padded(16, 0);
		std::copy(name, name + 2, padded.begin());
		append(tail, padded);
	}
	return materialAnimationFile("BTP0", "PAT0", std::string_view("M\0PT", 4), 4, head, {entry}, 8, {}, tail);
}

// Three nodes over four frames, a bit each, from the lowest: frame k shows node k % 3 alone, and frame 3 all.
inline Blob syntheticVisibilityAnimationFile() {
	Blob anim = text(std::string_view("V\0AV", 4));
	for (std::uint32_t v : {4u, 3u, 16u, 0u})
		append16(anim, v);
	append16(anim, 0b111'100'010'001);
	align4(anim);
	Blob payload = dictionary({"a"}, {word(0)}, 4);
	const auto at = static_cast<std::uint32_t>(8 + payload.size());
	payload = dictionary({"a"}, {word(at)}, 4);
	append(payload, anim);
	return container("BVA0", 1, {block("VIS0", payload)});
}

// Every file of the player's ROM and every archive member in it, decoded when compressed, with its place.
inline void forEachFile(const rom::Image &image, const std::function<void(const std::string &, rom::Bytes)> &visit) {
	std::function<void(const std::string &, rom::Bytes)> look = [&](const std::string &place, rom::Bytes data) {
		auto unpacked = fs::unpackMember(data);
		const rom::Bytes d = unpacked ? rom::Bytes(*unpacked) : data;
		if (fs::Archive::looksLikeArchive(d)) {
			if (auto archive = fs::Archive::read(d)) {
				for (std::size_t i = 0; i < archive->size(); ++i)
					if (auto m = archive->member(i))
						look(place + "/" + std::to_string(i), *m);
			}
			return;
		}
		visit(place, d);
	};
	for (std::size_t id = 0; id < image.files().size(); ++id)
		if (auto f = image.file(id))
			look(std::to_string(id), *f);
}

}  // namespace pt::test
