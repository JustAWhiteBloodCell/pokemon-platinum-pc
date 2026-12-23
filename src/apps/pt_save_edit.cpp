// Reads a battery save and prints its fields; with --out, changes some of them and writes the save as the game would
// (formats::writeSave, docs/re/saves.md).
//
// usage: pt_save_edit SAVE [--out OUT] [--money N] [--badges N] [--gender N] [--place ZONE,X,Y] [--facing N]
//                [--var ID=VALUE] [--flag N] [--item POCKET,ITEM,COUNT] [--move MEMBER,SLOT,MOVE,PP]
//                [--level MEMBER,LEVEL]
//   SAVE      a chip image or a .dsv file
//   --place   the zone and the tile the player continues on
//   --var     a saved variable, 0x4000-0x411F;  --flag sets a saved flag, 1-2911
//   --item    adds a slot at the end of pocket 0-7 (the bag screen's tab order)
//   --move    the move and its PP in slot 0-3 of party member MEMBER;  --level its level in the battle values
// The options may repeat. Numbers take 0x.
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "formats/save.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_save_edit: %s\n", message.c_str());
	return 1;
}

// Numbers separated by `,` or `=`; empty when one does not parse or the count is not `n`.
std::vector<std::uint32_t> numbers(std::string_view text, std::size_t n) {
	std::vector<std::uint32_t> out;
	std::string s(text);
	std::size_t at = 0;
	while (at <= s.size()) {
		std::size_t end = s.find_first_of(",=", at);
		if (end == std::string::npos)
			end = s.size();
		std::string part = s.substr(at, end - at);
		char *stop = nullptr;
		unsigned long v = std::strtoul(part.c_str(), &stop, 0);
		if (part.empty() || *stop != '\0' || v > 0xFFFFFFFFul)
			return {};
		out.push_back(static_cast<std::uint32_t>(v));
		at = end + 1;
	}
	return out.size() == n ? out : std::vector<std::uint32_t>{};
}

// Applies option `name` with `value` to `s`, or says why it cannot.
std::string apply(formats::Save &s, std::string_view name, std::string_view value) {
	const std::size_t want = name == "--place" || name == "--item" ? 3 : name == "--move" ? 4
	                         : name == "--var" || name == "--level" ? 2 : 1;
	auto v = numbers(value, want);
	if (v.empty())
		return std::format("{} takes {} numbers, not '{}'", name, want, value);
	auto member = [&](std::uint32_t i) -> formats::PartyMember * { return i < s.party.size() ? &s.party[i] : nullptr; };
	if (name == "--money") {
		s.money = v[0];
	} else if (name == "--badges" || name == "--gender") {
		if (v[0] > 0xFF)
			return std::format("{} {} does not fit a byte", name, v[0]);
		(name == "--badges" ? s.badges : s.gender) = static_cast<std::uint8_t>(v[0]);
	} else if (name == "--place") {
		if (v[1] > 0xFFFF || v[2] > 0xFFFF)
			return "--place: a tile is a u16";
		s.zone = v[0];
		s.x = static_cast<std::uint16_t>(v[1]);
		s.y = static_cast<std::uint16_t>(v[2]);
	} else if (name == "--facing") {
		if (v[0] > 3)
			return "--facing is 0-3";
		s.facing = v[0];
	} else if (name == "--var") {
		if (v[0] < formats::firstSavedVariable || v[0] - formats::firstSavedVariable >= s.variables.size() ||
		    v[1] > 0xFFFF)
			return std::format("--var {:#x}: not a saved variable, or the value is past a u16", v[0]);
		s.variables[v[0] - formats::firstSavedVariable] = static_cast<std::uint16_t>(v[1]);
	} else if (name == "--flag") {
		if (v[0] == 0 || v[0] / 8 >= s.flags.size())
			return std::format("--flag {}: not a saved flag", v[0]);
		s.flags[v[0] / 8] = static_cast<std::uint8_t>(s.flags[v[0] / 8] | 1u << (v[0] % 8));
	} else if (name == "--item") {
		if (v[0] >= formats::pocketCount || v[1] > 0xFFFF || v[2] > 0xFFFF)
			return "--item: pocket 0-7, then an item and a count of a u16 each";
		s.pockets[v[0]].push_back({static_cast<std::uint16_t>(v[1]), static_cast<std::uint16_t>(v[2])});
	} else if (name == "--move") {
		auto *m = member(v[0]);
		if (m == nullptr || v[1] > 3 || v[2] > 0xFFFF || v[3] > 0xFF)
			return "--move: a party member, a slot 0-3, a move and its PP";
		auto &b = m->section(1);
		b[2 * v[1]] = static_cast<std::uint8_t>(v[2]);
		b[2 * v[1] + 1] = static_cast<std::uint8_t>(v[2] >> 8);
		b[8 + v[1]] = static_cast<std::uint8_t>(v[3]);
	} else if (name == "--level") {
		auto *m = member(v[0]);
		if (m == nullptr || v[1] > 100)
			return "--level: a party member and a level 0-100";
		m->battle[4] = static_cast<std::uint8_t>(v[1]);
	} else {
		return std::format("unknown option {}", name);
	}
	return {};
}

}  // namespace

int main(int argc, char **argv) {
	if (argc < 2)
		return fail("usage: pt_save_edit SAVE [--out OUT] [options], see src/apps/pt_save_edit.cpp");
	std::ifstream in(argv[1], std::ios::binary);
	if (!in)
		return fail(std::format("cannot open {}", argv[1]));
	const std::vector<std::uint8_t> base((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	auto s = formats::readSave(base);
	if (!s)
		return fail(s.error().message);
	std::string out;
	for (int i = 2; i < argc; i += 2) {
		const std::string_view name = argv[i];
		if (i + 1 >= argc)
			return fail(std::format("{} needs a value", name));
		if (name == "--out") {
			out = argv[i + 1];
			continue;
		}
		if (auto why = apply(*s, name, argv[i + 1]); !why.empty())
			return fail(why);
	}
	std::printf("halves %zu and %zu, save %u, money %u, badges %#x, zone %u, tile (%u, %u), facing %u, party %zu\n", s->halves[0],
	            s->halves[1], s->footers[0].second, s->money, s->badges, s->zone, s->x, s->y, s->facing, s->party.size());
	for (const auto &m : s->party)
		std::printf("  species %u, level %u, moves %u %u %u %u\n", m.species(), m.level(), m.move(0), m.move(1),
		            m.move(2), m.move(3));
	if (out.empty())
		return 0;
	auto written = formats::writeSave(base, *s);
	if (!written)
		return fail(written.error().message);
	std::ofstream file(out, std::ios::binary);
	file.write(reinterpret_cast<const char *>(written->data()), static_cast<std::streamsize>(written->size()));
	if (!file)
		return fail(std::format("cannot write {}", out));
	return 0;
}
