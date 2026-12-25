#include "apps/incident.h"

#include "cache/sha256.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <format>
#include <fstream>
#include <iterator>
#include <span>
#include <system_error>
#include <utility>

namespace pt::apps {

using rom::Error;
using rom::Result;
namespace files = std::filesystem;

namespace {

constexpr std::string_view kFirstLine = "pokemon-platinum-pc incident 2";
constexpr std::size_t kMostMemory = 4096;  // bytes a moment holds beside its state
constexpr std::string_view kByPlay = "-auto";
constexpr int kMostNames = 100;  // "-2" to "-100" after a name that is taken

std::string stateFile(std::uint64_t step) { return std::format("{}/{}.state", kIncidentStates, step); }

// What replaced the state is named by its hash: many replacements are often of one state.
std::string replacedFile(std::string_view hash) { return std::format("{}/{}.replaced", kIncidentStates, hash); }

bool isHash(std::string_view text) {
	return text.size() == 2 * cache::Digest{}.size() &&
		   std::ranges::all_of(text, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

Result<void> write(const files::path &path, std::span<const std::uint8_t> bytes) {
	std::ofstream out(path, std::ios::binary | std::ios::trunc);
	for (const std::uint8_t b : bytes) {
		out.put(static_cast<char>(b));
	}
	out.close();
	if (!out) {
		return std::unexpected(Error{"cannot write " + path.string()});
	}
	return {};
}

Result<std::vector<std::uint8_t>> read(const files::path &path) {
	std::error_code bad;
	const std::uintmax_t size = files::file_size(path, bad);
	if (bad || size > kMostIncidentFile) {
		return std::unexpected(Error{"no such file, or too large: " + path.string()});
	}
	std::ifstream in(path, std::ios::binary);
	std::vector<std::uint8_t> out;
	out.reserve(static_cast<std::size_t>(size));
	for (std::istreambuf_iterator<char> at(in), end; at != end && out.size() <= size; ++at) {
		out.push_back(static_cast<std::uint8_t>(*at));
	}
	if (!in || out.size() != size) {
		return std::unexpected(Error{"cannot read " + path.string()});
	}
	return out;
}

// One line of the text: no line ends within it.
std::string oneLine(std::string text) {
	std::ranges::replace_if(text, [](char c) { return c == '\n' || c == '\r'; }, ' ');
	return text;
}

std::string hexOf(const std::vector<std::uint8_t> &bytes) {
	std::string out;
	for (const std::uint8_t b : bytes) {
		out += std::format("{:02x}", b);
	}
	return out.empty() ? "-" : out;
}

// hexOf's bytes back; none when it is not that, or longer than kMostMemory.
std::optional<std::vector<std::uint8_t>> bytesOf(std::string_view hex) {
	std::vector<std::uint8_t> out;
	if (hex == "-") {
		return out;
	}
	if (hex.empty() || hex.size() % 2 != 0 || hex.size() > 2 * kMostMemory) {
		return std::nullopt;
	}
	for (std::size_t i = 0; i < hex.size(); i += 2) {
		std::uint8_t b = 0;
		const auto [end, bad] = std::from_chars(hex.data() + i, hex.data() + i + 2, b, 16);
		if (bad != std::errc{} || end != hex.data() + i + 2) {
			return std::nullopt;
		}
		out.push_back(b);
	}
	return out;
}

std::string textOf(const Incident &incident) {
	std::string out(kFirstLine);
	out += "\nwhy: " + oneLine(incident.why) + "\nengine: " + oneLine(incident.engine) + "\nrom: " +
		   oneLine(incident.romHash) + "\nrules: " + oneLine(incident.rulesHash) + "\n";
	for (const std::string &note : incident.notes) {
		out += "note: " + oneLine(note) + "\n";
	}
	// step, zone, battle, saves, whole, what the screens remember in hex or "-", the state's SHA-256
	for (const IncidentMoment &m : incident.moments) {
		out += std::format("moment: {} {} {} {} {} {} {}\n", m.moment.step, m.moment.place.zone, m.moment.place.battle ? 1 : 0,
						   m.moment.place.saves, m.whole ? 1 : 0, hexOf(m.moment.memory), cache::hex(cache::sha256(*m.moment.state)));
	}
	// step, after the moment of that step, the state's SHA-256
	for (const Replaced &r : incident.replaced) {
		out += std::format("replaced: {} {} {}\n", r.step, r.afterMoment ? 1 : 0, cache::hex(cache::sha256(*r.state)));
	}
	return out;
}

template <typename Number>
bool number(std::string_view text, Number &out) {
	const auto [end, bad] = std::from_chars(text.data(), text.data() + text.size(), out);
	return bad == std::errc{} && end == text.data() + text.size();
}

// The next word of `line`, which loses it and the space after it.
std::string_view word(std::string_view &line) {
	const std::size_t space = std::min(line.find(' '), line.size());
	const std::string_view out = line.substr(0, space);
	line.remove_prefix(std::min(space + 1, line.size()));
	return out;
}

// A "moment:" line, without its state; and the hash its state must have.
std::optional<std::pair<IncidentMoment, std::string>> momentOf(std::string_view line) {
	IncidentMoment m;
	unsigned battle = 0, whole = 0;
	std::optional<std::vector<std::uint8_t>> memory;
	const bool good = number(word(line), m.moment.step) && number(word(line), m.moment.place.zone) &&
					  number(word(line), battle) && number(word(line), m.moment.place.saves) && number(word(line), whole) &&
					  (memory = bytesOf(word(line)));
	if (!good || battle > 1 || whole > 1 || !isHash(line)) {
		return std::nullopt;
	}
	m.moment.place.battle = battle == 1;
	m.whole = whole == 1;
	m.moment.memory = std::move(*memory);
	return std::pair{m, std::string(line)};
}

// A "replaced:" line, without its state; and the hash its state must have.
std::optional<std::pair<Replaced, std::string>> replacedOf(std::string_view line) {
	Replaced r;
	unsigned after = 0;
	if (!number(word(line), r.step) || !number(word(line), after) || after > 1 || !isHash(line)) {
		return std::nullopt;
	}
	r.afterMoment = after == 1;
	return std::pair{r, std::string(line)};
}

Result<void> writeAll(const files::path &folder, const Incident &incident) {
	std::error_code bad;
	files::create_directories(folder / kIncidentStates, bad);
	if (bad) {
		return std::unexpected(Error{"cannot make " + folder.string() + ": " + bad.message()});
	}
	for (const IncidentMoment &m : incident.moments) {
		if (auto done = write(folder / stateFile(m.moment.step), *m.moment.state); !done) {
			return done;
		}
	}
	const std::vector<std::uint8_t> *last = nullptr;
	for (const Replaced &r : incident.replaced) {
		if (r.state.get() == last) {
			continue;
		}
		last = r.state.get();
		if (auto done = write(folder / replacedFile(cache::hex(cache::sha256(*r.state))), *r.state); !done) {
			return done;
		}
	}
	if (auto done = write(folder / kIncidentInputs, incident.inputs.save()); !done) {
		return done;
	}
	if (!incident.startSave.empty()) {
		if (auto done = write(folder / kIncidentSave, incident.startSave); !done) {
			return done;
		}
	}
	const std::string text = textOf(incident);
	return write(folder / kIncidentText, std::vector<std::uint8_t>(text.begin(), text.end()));
}

}  // namespace

files::path incidentsFolder(const files::path &data) { return data / "incidents"; }

std::string incidentName(std::int64_t seconds, std::uint16_t zone, bool byPlay) {
	const std::chrono::sys_seconds at{std::chrono::seconds(seconds)};
	return std::format("{:%Y%m%d-%H%M%S}-zone{}{}", at, zone, byPlay ? kByPlay : "");
}

bool madeByPlay(const files::path &incident) {
	const std::string name = incident.filename().string();
	const std::size_t at = name.rfind(kByPlay);
	if (at == std::string::npos) {
		return false;
	}
	// Its end, or the "-2" of a name that was taken.
	const std::string_view rest = std::string_view(name).substr(at + kByPlay.size());
	int n = 0;
	return rest.empty() || (rest.front() == '-' && number(rest.substr(1), n));
}

Result<files::path> writeIncident(const files::path &folder, const std::string &name, const Incident &incident) {
	// A name that starts with a dot is one being written, or one a crash left: listIncidents passes it by.
	const files::path beside = folder / ("." + name);
	std::error_code bad;
	files::remove_all(beside, bad);
	if (auto done = writeAll(beside, incident); !done) {
		files::remove_all(beside, bad);
		return std::unexpected(done.error());
	}
	for (int n = 1; n <= kMostNames; ++n) {
		const files::path place = folder / (n == 1 ? name : std::format("{}-{}", name, n));
		if (files::exists(place, bad)) {
			continue;
		}
		files::rename(beside, place, bad);
		if (!bad) {
			return place;
		}
		break;
	}
	files::remove_all(beside, bad);
	return std::unexpected(Error{"cannot put the incident at " + (folder / name).string()});
}

Result<Incident> readIncident(const files::path &path) {
	const auto fail = [&](const std::string &why) {
		return std::unexpected(Error{"the incident " + path.filename().string() + ": " + why});
	};
	auto text = read(path / kIncidentText);
	if (!text) {
		return fail(text.error().message);
	}
	const std::string all(text->begin(), text->end());
	std::string_view rest = all;
	Incident out;
	std::string lastReplaced;
	for (bool first = true; !rest.empty(); first = false) {
		const std::size_t end = rest.find('\n');
		if (end == std::string_view::npos) {
			return fail("its text is cut off");
		}
		std::string_view line = rest.substr(0, end);
		rest.remove_prefix(end + 1);
		if (first) {
			if (line != kFirstLine) {
				return fail("not one, or of another version");
			}
			continue;
		}
		const std::string_view key = word(line);
		if (key == "why:") {
			out.why = line;
		} else if (key == "engine:") {
			out.engine = line;
		} else if (key == "rom:") {
			out.romHash = line;
		} else if (key == "rules:") {
			out.rulesHash = line;
		} else if (key == "note:") {
			out.notes.emplace_back(line);
		} else if (key == "moment:") {
			auto m = momentOf(line);
			const bool ordered = m && (out.moments.empty() || m->first.moment.step > out.moments.back().moment.step);
			if (!ordered || out.moments.size() == kMostIncidentMoments) {
				return fail("a moment's line is damaged");
			}
			auto state = read(path / stateFile(m->first.moment.step));
			if (!state) {
				return fail(state.error().message);
			}
			if (cache::hex(cache::sha256(*state)) != m->second) {
				return fail(std::format("the state of step {} is damaged", m->first.moment.step));
			}
			m->first.moment.state = std::make_shared<const std::vector<std::uint8_t>>(std::move(*state));
			out.moments.push_back(std::move(m->first));
		} else if (key == "replaced:") {
			auto r = replacedOf(line);
			if (!r || out.replaced.size() == kMostReplaced || (!out.replaced.empty() && r->first.step < out.replaced.back().step)) {
				return fail("a replaced state's line is damaged");
			}
			if (r->second == lastReplaced) {
				r->first.state = out.replaced.back().state;
			} else {
				auto state = read(path / replacedFile(r->second));
				if (!state || cache::hex(cache::sha256(*state)) != r->second) {
					return fail(std::format("the state that replaced step {}'s is missing or damaged", r->first.step));
				}
				r->first.state = std::make_shared<const std::vector<std::uint8_t>>(std::move(*state));
				lastReplaced = r->second;
			}
			out.replaced.push_back(std::move(r->first));
		} else {
			return fail("a line it does not know");
		}
	}
	if (out.moments.empty()) {
		return fail("it has no moment");
	}
	if (!out.replaced.empty() && (out.replaced.front().step < out.moments.front().moment.step ||
								  out.replaced.back().step > out.moments.back().moment.step)) {
		return fail("a state was replaced outside its moments");
	}
	auto inputs = read(path / kIncidentInputs);
	auto record = inputs ? InputRecord::load(*inputs) : std::unexpected(inputs.error());
	if (!record) {
		return fail(record.error().message);
	}
	if (record->first() != out.moments.front().moment.step || record->end() < out.moments.back().moment.step) {
		return fail("its input record is not from its first moment to its last or on from there");
	}
	out.inputs = std::move(*record);
	std::error_code bad;
	if (files::exists(path / kIncidentSave, bad)) {
		auto save = read(path / kIncidentSave);
		if (!save) {
			return fail(save.error().message);
		}
		out.startSave = std::move(*save);
	}
	return out;
}

std::vector<files::path> listIncidents(const files::path &folder) {
	std::vector<files::path> out;
	std::error_code bad;
	for (files::directory_iterator at(folder, bad), end; !bad && at != end; at.increment(bad)) {
		std::error_code none;
		const std::string name = at->path().filename().string();
		if (at->is_directory(none) && !name.starts_with('.') && name != kRunning) {
			out.push_back(at->path());
		}
	}
	std::ranges::sort(out, std::ranges::greater{});
	return out;
}

std::string hashFolder(const files::path &folder) {
	std::vector<files::path> found;
	std::error_code bad;
	for (files::recursive_directory_iterator at(folder, bad), end; !bad && at != end; at.increment(bad)) {
		std::error_code none;
		if (at->is_regular_file(none)) {
			found.push_back(at->path());
		}
	}
	if (bad || found.empty()) {
		return "none";
	}
	std::ranges::sort(found);
	std::vector<std::uint8_t> all;
	for (const files::path &path : found) {
		auto bytes = read(path);
		if (!bytes) {
			return "none";
		}
		const std::string name = path.lexically_relative(folder).generic_string();
		const cache::Digest digest = cache::sha256(*bytes);
		all.insert(all.end(), name.begin(), name.end());
		all.push_back(0);
		all.insert(all.end(), digest.begin(), digest.end());
	}
	return cache::hex(cache::sha256(all));
}

}  // namespace pt::apps
