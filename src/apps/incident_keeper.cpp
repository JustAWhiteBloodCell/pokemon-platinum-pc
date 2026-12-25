#include "apps/incident_keeper.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <system_error>
#include <utility>

namespace pt::apps {

using rom::Error;
using rom::Result;
namespace files = std::filesystem;

namespace {

std::uintmax_t sizeOf(const files::path &folder) {
	std::uintmax_t out = 0;
	std::error_code bad;
	for (files::recursive_directory_iterator at(folder, bad), end; !bad && at != end; at.increment(bad)) {
		std::error_code none;
		const std::uintmax_t size = at->is_regular_file(none) ? at->file_size(none) : 0;
		out += none ? 0 : size;
	}
	return out;
}

}  // namespace

std::size_t makeRoom(const files::path &folder, std::uintmax_t mostBytes, std::size_t mostByPlay) {
	std::uintmax_t bytes = 0;
	std::vector<std::pair<files::path, std::uintmax_t>> byPlay;  // the newest first
	for (const files::path &path : listIncidents(folder)) {
		const std::uintmax_t size = sizeOf(path);
		bytes += size;
		if (madeByPlay(path)) {
			byPlay.emplace_back(path, size);
		}
	}
	std::size_t removed = 0;
	while (byPlay.size() > 1 && (byPlay.size() > mostByPlay || bytes > mostBytes)) {
		std::error_code bad;
		files::remove_all(byPlay.back().first, bad);
		if (!bad) {
			++removed;
		}
		bytes -= byPlay.back().second;
		byPlay.pop_back();
	}
	return removed;
}

IncidentKeeper::IncidentKeeper(const rom::Image &image, PlayOptions options, files::path folder, std::shared_future<std::string> romHash)
	: image_(&image), options_(std::move(options)), folder_(std::move(folder)), romHash_(std::move(romHash)), thread_([this] { work(); }) {
	options_.newGame = false;
}

IncidentKeeper::~IncidentKeeper() {
	{
		const std::scoped_lock hold(mutex_);
		ending_ = true;
	}
	changed_.notify_all();
	thread_.join();
}

void IncidentKeeper::work() {
	std::unique_lock hold(mutex_);
	for (;;) {
		changed_.wait(hold, [this] { return ending_ || !jobs_.empty(); });
		if (jobs_.empty()) {
			return;
		}
		auto job = std::move(jobs_.front());
		jobs_.pop_front();
		working_ = true;
		hold.unlock();
		job();
		job = nullptr;
		hold.lock();
		working_ = false;
		changed_.notify_all();
	}
}

void IncidentKeeper::run(std::function<void()> job) {
	{
		const std::scoped_lock hold(mutex_);
		jobs_.push_back(std::move(job));
	}
	changed_.notify_all();
}

void IncidentKeeper::finish() {
	std::unique_lock hold(mutex_);
	changed_.wait(hold, [this] { return jobs_.empty() && !working_; });
}

Result<files::path> IncidentKeeper::write(Incident incident, const files::path &rules) const {
	if (incident.moments.empty()) {
		return std::unexpected(Error{"the incident has no moment"});
	}
	incident.romHash = romHash_.get();
	incident.rulesHash = hashFolder(rules);
	// The battery save of its start, from a game of its own. One that cannot be made is left out.
	if (auto game = Game::create(*image_, options_); game && (*game)->load(*incident.moments.front().moment.state)) {
		if (auto save = (*game)->saveBytes()) {
			incident.startSave = std::move(*save);
		}
	}
	const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
	auto at = writeIncident(folder_, incidentName(now.time_since_epoch().count(), incident.moments.back().moment.place.zone, true), incident);
	if (at) {
		(void)makeRoom(folder_);
	}
	return at;
}

bool IncidentKeeper::keep(Incident incident, const files::path &rules) {
	{
		const std::scoped_lock hold(mutex_);
		if (std::exchange(keeping_, true)) {
			return false;
		}
	}
	run([this, incident = std::move(incident), rules]() mutable {
		const auto at = write(std::move(incident), rules);
		if (at) {
			std::printf("pt_play: what led to it is kept in %s\n", at->string().c_str());
		} else {
			std::fprintf(stderr, "pt_play: what led to it was not kept: %s\n", at.error().message.c_str());
		}
		const std::scoped_lock hold(mutex_);
		keeping_ = false;
	});
	return true;
}

}  // namespace pt::apps
