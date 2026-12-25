#pragma once

// What play writes down while it runs, so that a crash leaves an incident (docs/design/time-machine.md, After a crash):
// now and then a short incident of the last minutes, and beside it every step's input as the step begins.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>

#include "apps/incident.h"
#include "apps/time_machine.h"

namespace pt::apps {

class RunningRecord {
public:
	// Takes `folder` for this program until the record goes. None when another program that runs has it, or when it
	// cannot be made.
	[[nodiscard]] static std::optional<RunningRecord> take(const std::filesystem::path &folder);

	// What a program that did not come to its end left there: its last incident, with the inputs up to where it
	// stopped. None when the last one ended well.
	[[nodiscard]] std::optional<Incident> leftOver() const;
	// Play ended well, or what was left over is kept elsewhere.
	void clear();

	// A step is about to run with `in`. It is on its way to the disk before the step can go wrong.
	void step(const StepInput &in);
	// The state was replaced: the inputs from here on do not follow from the last incident's. They are written again
	// from the next begin() on.
	void cut();
	// Play stands at `incident`'s last moment: the inputs go on from there. The job returned writes the incident and
	// then lets go of what is older; it may run on another thread, after the jobs before it. It waits for the ROM's hash.
	[[nodiscard]] std::function<void()> begin(Incident incident, std::shared_future<std::string> romHash);

private:
	explicit RunningRecord(std::filesystem::path folder, std::shared_ptr<void> lock)
		: folder_(std::move(folder)), lock_(std::move(lock)) {}

	std::filesystem::path folder_;
	std::shared_ptr<void> lock_;
	std::ofstream inputs_;
	std::optional<StepInput> last_;
	std::uint64_t number_ = 0, step_ = 0;
	bool follows_ = false;  // the next file's inputs go on where this one's end
};

}  // namespace pt::apps
