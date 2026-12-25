#pragma once

// An incident: what play left behind when the player went back, in a folder of its own, so that a bug can be played
// again (docs/design/time-machine.md, Incidents). It holds a state of the player's game and stays on their machine.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "apps/time_machine.h"
#include "rom/rom.h"

namespace pt::apps {

// One state of an incident. `whole` says whether it alone brings play back: the last one is where play was left, also
// in the middle of a screen that keeps its place outside the state.
struct IncidentMoment {
	Moment moment;
	bool whole = true;
};

struct Incident {
	std::string why;      // why it was made, in a line
	std::string engine;   // the engine's commit, or "unknown"
	std::string romHash;  // SHA-256 of the ROM, in hex
	std::string rulesHash;
	std::vector<std::string> notes;       // the last notices and script errors, a line each
	std::vector<IncidentMoment> moments;  // the oldest first
	InputRecord inputs;                   // from the first moment to the last, and on to a crash
	std::vector<Replaced> replaced;       // between them, in order
	std::vector<std::uint8_t> startSave;  // the battery save of the first moment; empty where it could not be made
};

inline constexpr std::string_view kIncidentText = "incident.txt", kIncidentInputs = "inputs.bin",
								  kIncidentSave = "start.sav", kIncidentStates = "states";
// More moments than this, or a file past this size, is damage: play keeps at most 210 moments of some 100 KB.
inline constexpr std::size_t kMostIncidentMoments = 1000;
inline constexpr std::uintmax_t kMostIncidentFile = std::uintmax_t{64} << 20;

// Where play keeps them, under the player's data folder.
[[nodiscard]] std::filesystem::path incidentsFolder(const std::filesystem::path &data);
// "20261224-162530-zone201": the seconds since 1970 as UTC, and the zone; with "-auto" after it for one that play made
// by itself.
[[nodiscard]] std::string incidentName(std::int64_t seconds, std::uint16_t zone, bool byPlay = false);
[[nodiscard]] bool madeByPlay(const std::filesystem::path &incident);
// Where play writes down what it does while it runs (incident_running.h), among the incidents.
inline constexpr std::string_view kRunning = "running";

// Writes it to `folder`/`name`, beside its place first and then renamed into it; a name that is taken gets "-2" and so
// on. Returns the folder made. On an error nothing is left at its place.
[[nodiscard]] rom::Result<std::filesystem::path> writeIncident(const std::filesystem::path &folder, const std::string &name,
															   const Incident &incident);
// Reads one and checks it in full: every state against its SHA-256, the lengths, the steps' order.
[[nodiscard]] rom::Result<Incident> readIncident(const std::filesystem::path &path);
// The incidents in `folder`, the newest first by name; none when there is no such folder.
[[nodiscard]] std::vector<std::filesystem::path> listIncidents(const std::filesystem::path &folder);

// One SHA-256 over every file under `folder`, by name and content; "none" when it cannot be read.
[[nodiscard]] std::string hashFolder(const std::filesystem::path &folder);

}  // namespace pt::apps
