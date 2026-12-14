// Each zone's music by day and by night, from the zone table (play-audio.md, What the game plays).

#include "apps/play.h"
#include "formats/encounters.h"

namespace pt::apps {

namespace {

std::size_t members(const fs::Tree &tree, std::string_view path) {
	auto archive = tree.archive(path);
	return archive ? archive->size() : 0;
}

}  // namespace

rom::Result<std::vector<std::array<std::uint16_t, 2>>> zoneMusic(const fs::Tree &tree) {
	const rom::Image &image = tree.image();
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return std::unexpected(rom::Error{"the zones' music: the ARM9 code lies outside the ROM"});
	}
	const formats::ZoneLimits limits{members(tree, "fielddata/areadata/area_data.narc"),
									 members(tree, "fielddata/mapmatrix/map_matrix.narc"),
									 members(tree, "fielddata/script/scr_seq.narc"), members(tree, "msgdata/pl_msg.narc"),
									 members(tree, "fielddata/encountdata/pl_enc_data.narc"),
									 members(tree, "fielddata/eventdata/zone_event.narc")};
	auto zones = formats::readZones(image.bytes().subspan(arm9.romOffset, arm9.size), limits);
	if (!zones) {
		return std::unexpected(rom::Error{"the zones' music: " + zones.error().message});
	}
	std::vector<std::array<std::uint16_t, 2>> out;
	out.reserve(zones->size());
	for (const formats::Zone &z : *zones) {
		out.push_back(z.music);
	}
	return out;
}


}  // namespace pt::apps
