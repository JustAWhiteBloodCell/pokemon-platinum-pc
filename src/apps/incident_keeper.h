#pragma once

// Writes the incidents that play makes by itself, beside play (docs/design/time-machine.md, Incidents), and keeps
// their number and their size within bounds.

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "apps/incident.h"
#include "apps/play.h"
#include "rom/rom.h"

namespace pt::apps {

// The incidents' folder holds at most this much, and at most so many that play made by itself. Over either, the oldest
// of those go; never the newest one, and never one that the player made.
inline constexpr std::uintmax_t kMostIncidentBytes = std::uintmax_t{512} << 20;
inline constexpr std::size_t kMostByPlay = 20;
// Returns how many it removed.
std::size_t makeRoom(const std::filesystem::path &folder, std::uintmax_t mostBytes = kMostIncidentBytes,
					 std::size_t mostByPlay = kMostByPlay);

class IncidentKeeper {
public:
	// `image` must outlive it.
	IncidentKeeper(const rom::Image &image, PlayOptions options, std::filesystem::path folder,
				   std::shared_future<std::string> romHash);
	// Ends what it has begun.
	~IncidentKeeper();
	IncidentKeeper(const IncidentKeeper &) = delete;
	IncidentKeeper &operator=(const IncidentKeeper &) = delete;

	// Writes `incident`, without its hashes and battery save, which it adds; `rules` is the game's (Game::rules). At
	// once, on the caller's thread.
	[[nodiscard]] rom::Result<std::filesystem::path> write(Incident incident, const std::filesystem::path &rules) const;
	// The same beside play, and says where. False, and nothing is done, while an earlier one is not written yet.
	bool keep(Incident incident, const std::filesystem::path &rules);
	// Runs `job` beside play, after those before it.
	void run(std::function<void()> job);
	// Waits until nothing is left to do.
	void finish();

private:
	void work();

	const rom::Image *image_;
	PlayOptions options_;
	std::filesystem::path folder_;
	std::shared_future<std::string> romHash_;
	std::mutex mutex_;
	std::condition_variable changed_;
	std::deque<std::function<void()>> jobs_;
	bool ending_ = false, working_ = false, keeping_ = false;
	std::thread thread_;  // the last: it uses the others
};

}  // namespace pt::apps
