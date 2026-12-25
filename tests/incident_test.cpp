// An incident's folder (docs/design/time-machine.md, Incidents): written and read back, a name that is taken, and every
// file cut, changed or missing.
#include "apps/incident.h"
#include "rom_fixture.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace pt;
namespace files = std::filesystem;

namespace {

apps::Moment moment(std::uint64_t step, std::uint8_t fill, apps::MomentPlace place = {}) {
	return {step, place, std::make_shared<const std::vector<std::uint8_t>>(100, fill)};
}

apps::Incident made() {
	apps::Incident out;
	out.why = "the player went\nback";
	out.engine = "abc";
	out.romHash = "11";
	out.rulesHash = "22";
	out.notes = {"60 one", "61 two"};
	out.moments = {{moment(60, 1, {201, false, 2}), true}, {moment(120, 2, {201, true, 3}), true}, {moment(130, 3), false}};
	out.inputs.startAt(60);
	for (int i = 0; i < 70; ++i) {
		out.inputs.push({});
	}
	const auto loaded = std::make_shared<const std::vector<std::uint8_t>>(50, 9);
	out.replaced = {{70, false, loaded}, {120, true, loaded}, {120, true, std::make_shared<const std::vector<std::uint8_t>>(5, 8)}};
	out.moments[0].moment.memory = {0, 0xAB, 0xFF};
	out.startSave = {9, 8, 7};
	return out;
}

std::string bytesOf(const files::path &path) {
	std::ifstream in(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(in), {}};
}

void put(const files::path &path, const std::string &bytes) {
	std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes;
}

void roundTrip(const files::path &root) {
	const auto at = apps::writeIncident(root, "20261224-162530-zone201", made());
	PT_CHECK(at && at->filename() == "20261224-162530-zone201");
	const auto again = apps::writeIncident(root, "20261224-162530-zone201", made());
	PT_CHECK(again && again->filename() == "20261224-162530-zone201-2");
	const auto list = apps::listIncidents(root);
	PT_CHECK(list.size() == 2 && at && list.back() == *at);
	const auto read = at ? apps::readIncident(*at) : std::unexpected(at.error());
	PT_CHECK(read.has_value());
	if (!read) {
		return;
	}
	const apps::Incident want = made();
	PT_CHECK(read->why == "the player went back" && read->engine == want.engine && read->romHash == want.romHash &&
			 read->rulesHash == want.rulesHash && read->notes == want.notes && read->startSave == want.startSave);
	PT_CHECK(read->inputs == want.inputs && read->moments.size() == want.moments.size());
	PT_CHECK(read->replaced.size() == want.replaced.size());
	for (std::size_t i = 0; i < want.replaced.size() && i < read->replaced.size(); ++i) {
		const auto &a = read->replaced[i], &b = want.replaced[i];
		PT_CHECK(a.step == b.step && a.afterMoment == b.afterMoment && *a.state == *b.state);
	}
	for (std::size_t i = 0; i < want.moments.size() && i < read->moments.size(); ++i) {
		const auto &a = read->moments[i], &b = want.moments[i];
		PT_CHECK(a.whole == b.whole && a.moment.step == b.moment.step && a.moment.place == b.moment.place && a.moment.memory == b.moment.memory &&
				 *a.moment.state == *b.moment.state);
	}
}

void damage(const files::path &root) {
	const auto at = apps::writeIncident(root, "damaged", made());
	PT_CHECK(at.has_value());
	if (!at) {
		return;
	}
	for (const char *name : {"incident.txt", "inputs.bin", "states/120.state"}) {
		const files::path file = *at / name;
		const std::string whole = bytesOf(file);
		// The text's last line is a state's hash, so every cut of it loses a line's end or a moment.
		for (std::size_t n = 0; n < whole.size(); n += 1 + whole.size() / 40) {
			put(file, whole.substr(0, n));
			PT_CHECK(!apps::readIncident(*at));
		}
		files::remove(file);
		PT_CHECK(!apps::readIncident(*at));
		put(file, whole);
		PT_CHECK(apps::readIncident(*at).has_value());
	}
	const files::path text = *at / "incident.txt";
	const std::string good = bytesOf(text);
	const auto changedText = [&](const std::string &from, const std::string &to) {
		std::string bad = good;
		const std::size_t where = bad.find(from);
		PT_CHECK(where != std::string::npos);
		put(text, where == std::string::npos ? bad : bad.replace(where, from.size(), to));
		PT_CHECK(!apps::readIncident(*at));
	};
	changedText("replaced: 70 0", "replaced: 170 0");  // outside the moments, and out of order
	changedText("replaced: 70 0", "replaced: 70 2");
	changedText("replaced: 70 0 ", "replaced: 70 0 ../");  // a file's name is made of it
	changedText(" 00abff ", " 00abf ");
	changedText(" 00abff ", " 00abfg ");
	put(text, good);
	PT_CHECK(apps::readIncident(*at).has_value());
	for (const auto &file : files::directory_iterator(*at / "states")) {
		if (file.path().extension() == ".replaced") {
			const std::string whole = bytesOf(file.path());
			put(file.path(), whole + "x");
			PT_CHECK(!apps::readIncident(*at));
			put(file.path(), whole);
		}
	}
	const files::path state = *at / "states/120.state";
	std::string changed = bytesOf(state);
	changed[50] ^= 1;
	put(state, changed);
	PT_CHECK(!apps::readIncident(*at));
	PT_CHECK(!apps::readIncident(root / "none"));
}

void names(const files::path &root) {
	PT_CHECK(apps::incidentName(0, 7) == "19700101-000000-zone7");
	PT_CHECK(apps::incidentName(0, 7, true) == "19700101-000000-zone7-auto");
	for (const char *name : {"19700101-000000-zone7-auto", "19700101-000000-zone7-auto-2"}) {
		PT_CHECK(apps::madeByPlay(root / name));
	}
	for (const char *name : {"19700101-000000-zone7", "19700101-000000-zone7-2", "a-auto-b", "a-automatic"}) {
		PT_CHECK(!apps::madeByPlay(root / name));
	}
	PT_CHECK(apps::listIncidents(root / "none").empty());
	// What cannot be written leaves nothing behind.
	put(root / "file", "x");
	PT_CHECK(!apps::writeIncident(root / "file", "a", made()));
	files::create_directories(root / "rules");
	put(root / "rules" / "a.lua", "1");
	const std::string one = apps::hashFolder(root / "rules");
	put(root / "rules" / "a.lua", "2");
	PT_CHECK(one != "none" && apps::hashFolder(root / "rules") != one && apps::hashFolder(root / "none") == "none");
}

}  // namespace

int main() {
	const files::path root = files::temp_directory_path() / "pt-incident-test";
	files::remove_all(root);
	files::create_directories(root / "own");
	roundTrip(root / "own");
	damage(root / "damaged");
	names(root);
	files::remove_all(root);
	return test::finish("incident_test");
}
