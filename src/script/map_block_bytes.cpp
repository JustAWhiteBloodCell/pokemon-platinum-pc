#include "script/map_block_bytes.h"

#include <algorithm>

#include "rom/bytes.h"

namespace pt::script {
namespace {

// The block: a u32 kind, then its data.
constexpr std::size_t kKindAt = 0, kFirstAt = 4, kSecondAt = 8;
constexpr std::size_t kLiftFloorAt = 4, kLiftRowAt = 6, kLiftMovableAt = 8;
constexpr std::uint32_t kBitsKnown = 0xFFFFFF;  // 371's 24 lifts

struct ZoneKind {
	std::uint16_t first, last;
	MapBlockKind kind;
};
constexpr std::array<ZoneKind, 9> kZoneKinds{{{35, 35, MapBlockKind::Canalave},
											  {67, 67, MapBlockKind::Eterna},
											  {89, 90, MapBlockKind::Hearthome},
											  {93, 93, MapBlockKind::Hearthome},
											  {95, 95, MapBlockKind::Hearthome},
											  {122, 122, MapBlockKind::Water},
											  {133, 133, MapBlockKind::Veilstone},
											  {154, 156, MapBlockKind::Walkways},
											  {504, 509, MapBlockKind::Tram}}};
constexpr std::uint16_t kFirstTornZone = 573, kLastTornZone = 583;

void put(std::span<std::uint8_t> out, std::size_t at, std::uint32_t value, std::size_t bytes = 4) {
	for (std::size_t i = 0; i < bytes; ++i) {
		out[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
	}
}

}  // namespace

MapBlockKind mapBlockKindOf(std::uint16_t zone) {
	const auto row = std::ranges::find_if(kZoneKinds, [&](const ZoneKind &z) { return zone >= z.first && zone <= z.last; });
	if (row != kZoneKinds.end()) {
		return row->kind;
	}
	if (std::ranges::contains(kLifts, zone, &LiftRow::zone)) {
		return MapBlockKind::Lift;
	}
	return zone >= kFirstTornZone && zone <= kLastTornZone ? MapBlockKind::Distortion : MapBlockKind::None;
}

MapBlockKind mapBlockHeld(const ScriptState &s, std::uint16_t zone) {
	return s.waterLevel							  ? MapBlockKind::Water
		   : s.hearthomeBlock					  ? MapBlockKind::Hearthome
		   : s.mapBlockBits						  ? MapBlockKind::Canalave
		   : s.veilstoneBlock					  ? MapBlockKind::Veilstone
		   : s.walkways							  ? MapBlockKind::Walkways
		   : s.tramStop							  ? MapBlockKind::Tram
		   : s.rideLift							  ? MapBlockKind::Lift
		   // The engine keeps the Eterna Gym's count in its variable alone (713).
		   : mapBlockKindOf(zone) == MapBlockKind::Eterna ? MapBlockKind::Eterna
														  : MapBlockKind::None;
}

std::optional<std::array<std::uint8_t, kSpecialSlotSize>> mapBlockBytes(const ScriptState &s, std::uint16_t zone) {
	const MapBlockKind kind = mapBlockHeld(s, zone);
	std::array<std::uint8_t, kSpecialSlotSize> out{};
	put(out, kKindAt, static_cast<std::uint32_t>(kind));
	switch (kind) {
	case MapBlockKind::Water: put(out, kFirstAt, *s.waterLevel); break;
	case MapBlockKind::Hearthome: put(out, kFirstAt, s.liftUp ? 1 : 0); break;
	case MapBlockKind::Canalave: put(out, kFirstAt, *s.mapBlockBits); break;
	case MapBlockKind::Veilstone: break;
	case MapBlockKind::Walkways:
		put(out, kFirstAt, s.walkways->rotation);
		put(out, kSecondAt, s.walkways->room);
		break;
	case MapBlockKind::Tram: put(out, kFirstAt, *s.tramStop, 2); break;
	case MapBlockKind::Lift:
		put(out, kLiftFloorAt, s.rideLift->floor, 2);
		put(out, kLiftRowAt, s.rideLift->row, 2);
		put(out, kLiftMovableAt, s.rideLift->movable ? 1 : 0);
		break;
	case MapBlockKind::Eterna: put(out, kFirstAt, variable(s, kGymTurnVariable).value_or(0)); break;
	case MapBlockKind::Distortion:
	case MapBlockKind::None: return s.specialSlot;
	}
	return out;
}

bool takeMapBlock(ScriptState &s, std::uint16_t zone, std::span<const std::uint8_t, kSpecialSlotSize> bytes) {
	const MapBlockKind kind = mapBlockKindOf(zone);
	if (rom::le32(bytes, kKindAt) != static_cast<std::uint32_t>(kind)) {
		return false;
	}
	const std::uint32_t first = rom::le32(bytes, kFirstAt), second = rom::le32(bytes, kSecondAt);
	switch (kind) {
	case MapBlockKind::Water:
		if (bytes[kFirstAt] >= kWaterLevels) {
			return false;
		}
		s.waterLevel = bytes[kFirstAt];
		return true;
	case MapBlockKind::Hearthome:
		if (bytes[kFirstAt] > 1) {
			return false;
		}
		s.hearthomeBlock = true;
		s.liftUp = bytes[kFirstAt] == 1;
		return true;
	case MapBlockKind::Canalave:
		if (first > kBitsKnown) {
			return false;
		}
		s.mapBlockBits = first;
		return true;
	case MapBlockKind::Veilstone:
		s.veilstoneBlock = true;
		return true;
	case MapBlockKind::Walkways:
		if (first >= kRotations || second >= kWalkwayRooms) {
			return false;
		}
		s.walkways = Walkways{static_cast<std::uint8_t>(second), static_cast<std::uint8_t>(first)};
		return true;
	case MapBlockKind::Tram:
		if (rom::le16(bytes, kFirstAt) >= kTramStops) {
			return false;
		}
		s.tramStop = bytes[kFirstAt];
		return true;
	case MapBlockKind::Lift: {
		const std::uint16_t floor = rom::le16(bytes, kLiftFloorAt), row = rom::le16(bytes, kLiftRowAt);
		if (floor >= kLiftFloors || row >= kLiftRows || kLifts[row].zone != zone || second > 1) {
			return false;
		}
		s.rideLift = ScriptState::Lift{static_cast<std::uint8_t>(row), static_cast<std::uint8_t>(floor), second == 1};
		return true;
	}
	case MapBlockKind::Eterna:
	case MapBlockKind::Distortion:
	case MapBlockKind::None: return true;
	}
	return false;
}

}  // namespace pt::script
