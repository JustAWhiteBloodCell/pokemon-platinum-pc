// What play writes down for a crash, and the room the incidents have (docs/design/time-machine.md, Incidents): a
// program killed in the middle, files cut at every byte, and which incidents go first.
#include "apps/incident_keeper.h"
#include "apps/incident_running.h"
#include "rom_fixture.h"

#include <filesystem>
#include <fstream>
#include <future>
#include <string>
#include <vector>

#if __has_include(<sys/wait.h>)
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace pt;
using apps::RunningRecord;
namespace files = std::filesystem;

namespace {

constexpr std::uint64_t kFirst = 60;

std::shared_future<std::string> hash() {
	std::promise<std::string> made;
	made.set_value("11");
	return made.get_future().share();
}

// The input of step `n`: some alike in a row, some with letters.
apps::StepInput inputOf(std::uint64_t n) {
	apps::StepInput in;
	in.confirm = n % 7 < 2;
	in.typed = n % 11 == 0 ? "ab" : "";
	return in;
}

// Play from kFirst that stands at step `end`.
apps::Incident upTo(std::uint64_t end) {
	apps::Incident out;
	out.inputs.startAt(kFirst);
	for (std::uint64_t n = kFirst; n < end; ++n) {
		out.inputs.push(inputOf(n));
	}
	out.moments.push_back({{kFirst, {}, std::make_shared<const std::vector<std::uint8_t>>(10, 1)}, true});
	if (end != kFirst) {
		out.moments.push_back({{end, {}, std::make_shared<const std::vector<std::uint8_t>>(10, 2)}, true});
	}
	return out;
}

void steps(RunningRecord &record, std::uint64_t from, std::uint64_t to) {
	for (std::uint64_t n = from; n < to; ++n) {
		record.step(inputOf(n));
	}
}

bool holds(const std::optional<apps::Incident> &incident, std::uint64_t lastMoment, std::uint64_t end) {
	return incident && incident->moments.back().moment.step == lastMoment && incident->inputs == upTo(end).inputs;
}

void goesOn(const files::path &folder) {
	auto record = RunningRecord::take(folder);
	PT_CHECK(record.has_value());
	if (!record) {
		return;
	}
	PT_CHECK(!RunningRecord::take(folder));  // it is held
	PT_CHECK(!record->leftOver());
	steps(*record, kFirst, 70);  // nothing is begun: nowhere to go
	record->begin(upTo(70), hash())();
	PT_CHECK(holds(record->leftOver(), 70, 70) && record->leftOver()->romHash == "11");
	steps(*record, 70, 100);
	PT_CHECK(holds(record->leftOver(), 70, 100));

	// The next incident is not written yet: the one before it, with the inputs of both.
	auto job = record->begin(upTo(100), hash());
	steps(*record, 100, 120);
	PT_CHECK(holds(record->leftOver(), 70, 120));
	job();
	PT_CHECK(holds(record->leftOver(), 100, 120));
	PT_CHECK(!files::exists(folder / "1") && !files::exists(folder / "1.inputs"));

	// After a replaced state the inputs do not follow.
	record->cut();
	steps(*record, 120, 130);
	PT_CHECK(holds(record->leftOver(), 100, 120));
	auto later = record->begin(upTo(120), hash());
	steps(*record, 120, 130);
	PT_CHECK(holds(record->leftOver(), 100, 120));
	later();
	PT_CHECK(holds(record->leftOver(), 120, 130));

	record->clear();
	PT_CHECK(!record->leftOver());
	record.reset();
	PT_CHECK(!RunningRecord::take(folder));  // its jobs may still write there
	job = later = nullptr;
	PT_CHECK(RunningRecord::take(folder).has_value());
}

void cutShort(const files::path &folder) {
	auto record = RunningRecord::take(folder);
	PT_CHECK(record.has_value());
	if (!record) {
		return;
	}
	record->begin(upTo(70), hash())();
	steps(*record, 70, 100);
	record->cut();
	const files::path inputs = folder / "1.inputs";
	std::uint64_t last = 70;
	const auto size = files::file_size(inputs);
	files::copy_file(inputs, folder / "whole");
	for (std::uintmax_t length = 0; length <= size; ++length) {
		files::copy_file(folder / "whole", inputs, files::copy_options::overwrite_existing);
		files::resize_file(inputs, length);
		const auto left = record->leftOver();
		const std::uint64_t end = left ? left->inputs.end() : 0;
		PT_CHECK(end >= last && holds(left, 70, end));
		last = end;
	}
	PT_CHECK(last == 100);
	files::resize_file(folder / "1" / "incident.txt", 5);
	PT_CHECK(!record->leftOver());
}

// A program that is killed: the system lets go of its lock, and every step it began is there.
void killed(const files::path &folder) {
#if __has_include(<sys/wait.h>)
	const pid_t child = ::fork();
	if (child == 0) {
		if (auto record = RunningRecord::take(folder)) {
			record->begin(upTo(70), hash())();
			steps(*record, 70, 95);
			(void)::raise(SIGKILL);
		}
		::_exit(1);
	}
	int status = 0;
	PT_CHECK(child > 0 && ::waitpid(child, &status, 0) == child && WIFSIGNALED(status));
	const auto record = RunningRecord::take(folder);
	PT_CHECK(record && holds(record->leftOver(), 70, 95));
#else
	(void)folder;
#endif
}

void room(const files::path &folder) {
	constexpr std::uintmax_t kEach = 1000;
	const auto put = [&](const std::string &name) {
		files::create_directories(folder / name / "states");
		std::ofstream(folder / name / "states" / "1.state") << std::string(kEach, 'x');
	};
	const auto has = [&](const std::string &name) { return files::exists(folder / name); };
	put("20260101-000000-zone1");
	put("20260102-000000-zone1-auto");
	put("20260103-000000-zone1-auto");
	put("20260104-000000-zone1-auto-2");
	put("20260105-000000-zone1-auto");
	put("running");
	PT_CHECK(apps::makeRoom(folder) == 0);
	PT_CHECK(apps::makeRoom(folder, 5 * kEach, 3) == 1 && !has("20260102-000000-zone1-auto"));
	PT_CHECK(apps::makeRoom(folder, 3 * kEach, 3) == 1 && !has("20260103-000000-zone1-auto"));
	// The newest stays, and so does the player's own, however small the room.
	PT_CHECK(apps::makeRoom(folder, 0, 0) == 1 && has("20260105-000000-zone1-auto") && has("20260101-000000-zone1") && has("running"));
	PT_CHECK(apps::listIncidents(folder).size() == 2);
}

}  // namespace

int main() {
	const files::path root = files::temp_directory_path() / "pt-incident-running-test";
	files::remove_all(root);
	killed(root / "killed");
	goesOn(root / "on");
	cutShort(root / "cut");
	room(root / "room");
	files::remove_all(root);
	return test::finish("incident_running_test");
}
