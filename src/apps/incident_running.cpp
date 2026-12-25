#include "apps/incident_running.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <iterator>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <system_error>
#include <utility>

#if __has_include(<sys/file.h>)
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace pt::apps {

namespace files = std::filesystem;

namespace {

// N.inputs beside the incident N: magic, version, the first step, whether it goes on where the file before it ends,
// then for each step kSame, or kOther, a length and an input record of that one step.
constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'R', 'N'};
constexpr std::uint8_t kVersion = 1, kSame = 1, kOther = 2;
constexpr std::size_t kHeaderBytes = kMagic.size() + 1 + 8 + 1, kLengthBytes = 2;
constexpr std::string_view kInputs = ".inputs", kLock = "lock";

files::path inputsFile(const files::path &folder, std::uint64_t number) { return folder / (std::to_string(number) + std::string(kInputs)); }

std::optional<std::uint64_t> numberOf(std::string_view name) {
	std::uint64_t out = 0;
	const auto [end, bad] = std::from_chars(name.data(), name.data() + name.size(), out);
	return !name.empty() && bad == std::errc{} && end == name.data() + name.size() ? std::optional(out) : std::nullopt;
}

struct Followed {
	InputRecord inputs;
	bool follows = false;
};

// The steps of an inputs file up to its end, or to where it stops making sense: the last one may be cut.
std::optional<Followed> readInputs(const files::path &path) {
	std::ifstream in(path, std::ios::binary);
	const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in), {}};
	if (bytes.size() < kHeaderBytes || bytes.size() > kMostIncidentFile || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin()) ||
		bytes[kMagic.size()] != kVersion) {
		return std::nullopt;
	}
	std::uint64_t first = 0;
	for (std::size_t i = 0; i < 8; ++i) {
		first |= std::uint64_t{bytes[kMagic.size() + 1 + i]} << (8 * i);
	}
	Followed out;
	out.follows = bytes[kHeaderBytes - 1] == 1;
	out.inputs.startAt(first);
	std::optional<StepInput> last;
	for (std::size_t at = kHeaderBytes; at < bytes.size();) {
		if (bytes[at] == kSame && last) {
			++at;
		} else if (bytes[at] == kOther && bytes.size() - at > kLengthBytes) {
			const std::size_t length = std::size_t{bytes[at + 1]} | std::size_t{bytes[at + 2]} << 8;
			at += 1 + kLengthBytes;
			if (length > bytes.size() - at) {
				break;
			}
			const auto one = InputRecord::load(std::span(bytes).subspan(at, length));
			last = one ? one->at(out.inputs.end()) : std::nullopt;
			at += length;
		} else {
			break;
		}
		if (!last) {
			break;
		}
		out.inputs.push(*last);
	}
	return out;
}

#if __has_include(<sys/file.h>)
// An open file, closed with this object.
class Held {
public:
	explicit Held(int file) : file_(file) {}
	~Held() { ::close(file_); }
	Held(const Held &) = delete;
	Held &operator=(const Held &) = delete;

private:
	int file_;
};
#endif

// Holds `path` as this program's own; null when another has it. The system lets go of it when the program ends, in
// whatever way. A system without such a lock has none: then no record is written while play runs.
std::shared_ptr<void> lock(const files::path &path) {
#if __has_include(<sys/file.h>)
	const int file = ::open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
	if (file < 0) {
		return nullptr;
	}
	if (::flock(file, LOCK_EX | LOCK_NB) != 0) {
		::close(file);
		return nullptr;
	}
	return std::make_shared<Held>(file);
#else
	(void)path;
	return nullptr;
#endif
}

// Removes what is numbered below `number` in `folder`.
void dropBelow(const files::path &folder, std::uint64_t number) {
	std::error_code bad;
	std::vector<files::path> old;
	for (files::directory_iterator at(folder, bad), end; !bad && at != end; at.increment(bad)) {
		std::string name = at->path().filename().string();
		if (name.starts_with('.')) {
			name.erase(0, 1);  // one a crash left half written
		}
		if (name.ends_with(kInputs)) {
			name.resize(name.size() - kInputs.size());
		}
		if (const auto n = numberOf(name); n && *n < number) {
			old.push_back(at->path());
		}
	}
	for (const files::path &path : old) {
		files::remove_all(path, bad);
	}
}

}  // namespace

std::optional<RunningRecord> RunningRecord::take(const files::path &folder) {
	std::error_code bad;
	files::create_directories(folder, bad);
	auto held = bad ? nullptr : lock(folder / kLock);
	return held ? std::optional(RunningRecord(folder, std::move(held))) : std::nullopt;
}

std::optional<Incident> RunningRecord::leftOver() const {
	std::map<std::uint64_t, files::path, std::greater<>> found;
	std::error_code bad;
	for (files::directory_iterator at(folder_, bad), end; !bad && at != end; at.increment(bad)) {
		std::error_code none;
		if (const auto n = numberOf(at->path().filename().string()); n && at->is_directory(none)) {
			found.emplace(*n, at->path());
		}
	}
	for (const auto &[number, path] : found) {
		auto incident = readIncident(path);
		if (!incident) {
			continue;
		}
		for (std::uint64_t n = number;; ++n) {
			const auto more = readInputs(inputsFile(folder_, n));
			if (!more || more->inputs.first() != incident->inputs.end() || (n > number && !more->follows)) {
				break;
			}
			for (std::uint64_t step = more->inputs.first(); step < more->inputs.end(); ++step) {
				incident->inputs.push(*more->inputs.at(step));
			}
		}
		return std::move(*incident);
	}
	return std::nullopt;
}

void RunningRecord::clear() {
	inputs_.close();
	follows_ = false;
	dropBelow(folder_, std::numeric_limits<std::uint64_t>::max());
}

void RunningRecord::step(const StepInput &in) {
	if (!inputs_.is_open()) {
		return;
	}
	if (last_ == in) {
		inputs_.put(static_cast<char>(kSame));
	} else {
		InputRecord one;
		one.startAt(step_);
		one.push(in);
		const std::vector<std::uint8_t> bytes = one.save();
		inputs_.put(static_cast<char>(kOther));
		inputs_.put(static_cast<char>(bytes.size() & 0xFF)).put(static_cast<char>(bytes.size() >> 8));
		for (const std::uint8_t b : bytes) {
			inputs_.put(static_cast<char>(b));
		}
		last_ = in;
	}
	inputs_.flush();
	++step_;
}

void RunningRecord::cut() {
	inputs_.close();
	follows_ = false;
}

std::function<void()> RunningRecord::begin(Incident incident, std::shared_future<std::string> romHash) {
	++number_;
	step_ = incident.inputs.end();
	last_.reset();
	inputs_.close();
	inputs_.clear();
	inputs_.open(inputsFile(folder_, number_), std::ios::binary | std::ios::trunc);
	std::vector<std::uint8_t> header(kMagic.begin(), kMagic.end());
	header.push_back(kVersion);
	for (int i = 0; i < 8; ++i) {
		header.push_back(static_cast<std::uint8_t>(step_ >> (8 * i)));
	}
	header.push_back(std::exchange(follows_, true) ? 1 : 0);
	for (const std::uint8_t b : header) {
		inputs_.put(static_cast<char>(b));
	}
	inputs_.flush();
	return [folder = folder_, lock = lock_, number = number_, incident = std::move(incident), romHash = std::move(romHash)]() mutable {
		incident.romHash = romHash.get();
		if (writeIncident(folder, std::to_string(number), incident)) {
			dropBelow(folder, number);
		}
	};
}

}  // namespace pt::apps
