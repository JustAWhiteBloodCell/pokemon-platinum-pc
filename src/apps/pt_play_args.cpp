// pt_play's command line (pt_play.cpp's usage), and --message's picture.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string_view>

#include "apps/pt_play_parts.h"
#include "formats/text.h"

namespace pt::play {

namespace {

// --keys' letters: Confirm, Cancel, the pad and Menu.
std::optional<input::Action> keyAction(char key) {
	using input::Action;
	constexpr std::array<std::pair<char, Action>, 7> kKeys{{{'a', Action::Confirm}, {'b', Action::Cancel},
															 {'u', Action::Up}, {'d', Action::Down},
															 {'l', Action::Left}, {'r', Action::Right},
															 {'m', Action::Menu}}};
	const auto found = std::ranges::find(kKeys, key, &std::pair<char, Action>::first);
	return found == kKeys.end() ? std::nullopt : std::optional{found->second};
}

}  // namespace

rom::Result<Args> parseArgs(int argc, char **argv) {
	const auto bad = [](std::string message) { return std::unexpected(rom::Error{std::move(message)}); };
	Args a;
	a.options.zone = 3;
	a.romPath = std::getenv("PT_ROM") != nullptr ? std::getenv("PT_ROM") : "";
	auto &api = a.api;
	auto &settings = a.settings;
	auto &options = a.options;
	auto &romPath = a.romPath;
	auto &picture = a.picture;
	auto &savePath = a.savePath;
	auto &statePath = a.statePath;
	auto &breakShown = a.breakShown;
	auto &surfShown = a.surfShown;
	auto &breakLast = a.breakLast;
	auto &newName = a.newName;
	auto &newRival = a.newRival;
	auto &newGame = a.newGame;
	auto &girl = a.girl;
	auto &placed = a.placed;
	auto &lookGiven = a.lookGiven;
	auto &messageAsked = a.messageAsked;
	auto &messageLetters = a.messageLetters;
	auto &buffers = a.buffers;
	auto &software = a.software;
	auto &touring = a.touring;
	auto &loadNow = a.loadNow;
	auto &talk = a.talk;
	auto &mute = a.mute;
	auto &keysAt = a.keysAt;
	auto &padPresses = a.padPresses;
	auto &speed = a.speed;
	auto &quitAfter = a.quitAfter;
	auto &frame = a.frame;
	auto &benchSeconds = a.benchSeconds;
	auto &pace = a.pace;
	auto &hpDrain = a.hpDrain;
	auto &drainMs = a.drainMs;
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (arg == "--software") {
			software = true;
			continue;
		}
		if (arg == "--talk") {
			talk = true;
			continue;
		}
		if (arg == "--tour") {
			touring = true;
			placed = true;
			continue;
		}
		if (arg == "--new-game") {
			newGame = true;
			continue;
		}
		if (arg == "--girl") {
			girl = true;
			continue;
		}
		if (arg == "--mute") {
			mute = true;
			continue;
		}
		if (arg == "--continue") {
			a.continuing = true;
			continue;
		}
		if (arg == "--stop-on-error") {
			a.stopOnError = true;
			continue;
		}
		if (arg == "--no-moments") {
			a.noMoments = true;
			continue;
		}
		if (arg == "--load-now") {
			loadNow = true;
			continue;
		}
		if (i + 1 >= argc) {
			return bad(std::string(arg) + " needs a value");
		}
		const std::string value = argv[++i];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--save") {
			savePath = value;
		} else if (arg == "--name" || arg == "--rival") {
			auto &codes = arg == "--name" ? newName : newRival;
			codes.clear();
			for (const char c : value) {
				if (c < 'A' || c > 'Z' || codes.size() == 7) {
					return bad(std::string(arg) + " takes 1 to 7 capitals A-Z");
				}
				codes.push_back(static_cast<std::uint16_t>(0x12B + (c - 'A')));  // text.md, Characters
			}
		} else if (arg == "--zone") {
			placed = true;
			options.zone = static_cast<std::uint16_t>(std::strtoul(value.c_str(), nullptr, 10));
		} else if (arg == "--at") {
			placed = true;
			const auto comma = value.find(',');
			if (comma == std::string::npos) {
				return bad("--at takes X,Z");
			}
			options.at = std::array<std::int32_t, 2>{std::atoi(value.substr(0, comma).c_str()), std::atoi(value.substr(comma + 1).c_str())};
		} else if (arg == "--facing") {
			const std::array<std::string_view, 4> ways{"up", "down", "left", "right"};
			const auto way = std::ranges::find(ways, value);
			if (way == ways.end()) {
				return bad("--facing takes up, down, left or right");
			}
			options.facing = static_cast<sim::Facing>(way - ways.begin());
		} else if (arg == "--look") {
			options.look = static_cast<std::uint16_t>(std::strtoul(value.c_str(), nullptr, 10));
			lookGiven = true;
		} else if (arg == "--rules") {
			options.rules = value;
		} else if (arg == "--api") {
			api = value == "opengl" ? render::Api::OpenGl : render::Api::Vulkan;
		} else if (arg == "--mode") {
			settings = value == "enhanced" ? render::Settings::enhanced() : render::Settings::accurate();
		} else if (arg == "--speed") {
			speed = std::atoi(value.c_str());
		} else if (arg == "--steps") {
			quitAfter = std::strtoull(value.c_str(), nullptr, 10);
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--state") {
			statePath = value;
		} else if (arg == "--keys") {
			for (std::size_t at = 0; at < value.size();) {
				const std::size_t comma = std::min(value.find(',', at), value.size());
				const std::string key = value.substr(at, comma - at);
				const std::size_t colon = key.find(':');
				const auto action = colon == std::string::npos || colon + 2 != key.size()
										? std::nullopt
										: keyAction(key[colon + 1]);
				if (!action) {
					return bad("--keys takes STEP[-LAST]:KEY,... with KEY one of a b u d l r m");
				}
				const std::string steps = key.substr(0, colon);
				const std::size_t dash = steps.find('-');
				const std::uint64_t first = std::strtoull(steps.c_str(), nullptr, 10);
				const std::uint64_t last =
					dash == std::string::npos ? first : std::strtoull(steps.c_str() + dash + 1, nullptr, 10);
				if (last < first) {
					return bad("--keys: a key held to a step before its first");
				}
				keysAt.push_back({first, last, *action});
				at = comma + 1;
			}
		} else if (arg == "--pad") {
			for (std::size_t at = 0; at < value.size();) {
				const std::size_t comma = std::min(value.find(',', at), value.size());
				const std::string press = value.substr(at, comma - at);
				const std::size_t colon = press.find(':');
				if (colon == std::string::npos || colon + 1 == press.size()) {
					return bad("--pad takes POLL[-LAST]:BUTTON,... with BUTTON a gamepad button's name");
				}
				const std::string polls = press.substr(0, colon);
				const std::size_t dash = polls.find('-');
				const std::uint64_t first = std::strtoull(polls.c_str(), nullptr, 10);
				const std::uint64_t last =
					dash == std::string::npos ? first : std::strtoull(polls.c_str() + dash + 1, nullptr, 10);
				if (last < first) {
					return bad("--pad: a button held to a poll before its first");
				}
				padPresses.push_back({first, last, press.substr(colon + 1)});
				at = comma + 1;
			}
		} else if (arg == "--break") {
			const std::size_t comma = value.find(','), second = value.find(',', comma + 1);
			if (comma == std::string::npos) {
				return bad("--break takes KIND,FRAME[,LAST]");
			}
			breakShown = script::Break{static_cast<std::uint8_t>(std::strtoul(value.substr(0, comma).c_str(), nullptr, 10)), 0,
									   static_cast<std::uint16_t>(std::strtoul(value.substr(comma + 1).c_str(), nullptr, 10))};
			if (second != std::string::npos) {
				breakLast = static_cast<std::uint16_t>(std::strtoul(value.substr(second + 1).c_str(), nullptr, 10));
			}
		} else if (arg == "--surf") {
			surfShown = std::strtoull(value.c_str(), nullptr, 10);
		} else if (arg == "--message") {
			std::array<std::uint16_t, 3> asked{};
			std::size_t at = 0;
			for (std::size_t part = 0; part < 3; ++part) {
				const std::size_t comma = value.find(',', at);
				asked[part] = static_cast<std::uint16_t>(std::strtoul(value.substr(at, comma - at).c_str(), nullptr, 10));
				if (comma == std::string::npos && part < 2) {
					return bad("--message takes BANK,MESSAGE,PAGE");
				}
				at = comma + 1;
				if (part == 2 && comma != std::string::npos) {
					messageLetters = std::strtoull(value.substr(at).c_str(), nullptr, 10);
				}
			}
			messageAsked = asked;
		} else if (arg == "--buffer") {
			const std::size_t equals = value.find('=');
			const unsigned long n = std::strtoul(value.substr(0, equals).c_str(), nullptr, 10);
			if (equals == std::string::npos || n >= buffers.size()) {
				return bad("--buffer takes N=CODE,CODE... with N below " + std::to_string(buffers.size()));
			}
			for (std::size_t at = equals + 1; at < value.size();) {
				const std::size_t comma = std::min(value.find(',', at), value.size());
				buffers[n].push_back(static_cast<std::uint16_t>(std::strtoul(value.substr(at, comma - at).c_str(), nullptr, 16)));
				at = comma + 1;
			}
		} else if (arg == "--hp-drain") {
			if (value != "game" && value != "fast") {
				return bad("--hp-drain takes game or fast");
			}
			hpDrain = value == "game" ? apps::HpDrain::Game : apps::HpDrain::Fast;
		} else if (arg == "--hp-drain-ms") {
			drainMs = std::strtoull(value.c_str(), nullptr, 10);
		} else if (arg == "--bench") {
			benchSeconds = std::strtod(value.c_str(), nullptr);
		} else if (arg == "--incident") {
			a.incident = value;
		} else if (arg == "--replay") {
			a.replay = value;
		} else if (arg == "--from") {
			a.fromStep = std::strtoull(value.c_str(), nullptr, 10);
		} else if (arg == "--pace") {
			pace = std::strtod(value.c_str(), nullptr);
		} else if (arg == "--frame") {
			frame = std::max<std::uint64_t>(1, std::strtoull(value.c_str(), nullptr, 10));
		} else if (arg == "--clock") {
			unsigned year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
			constexpr unsigned kFirstYear = 2000, kLastYear = 2099, kMonths = 12, kDays = 31, kHours = 23, kSixty = 59;
			if (std::sscanf(value.c_str(), "%u-%u-%uT%u:%u:%u", &year, &month, &day, &hour, &minute, &second) != 6 ||
				year < kFirstYear || year > kLastYear || month < 1 || month > kMonths || day < 1 || day > kDays ||
				hour > kHours || minute > kSixty || second > kSixty) {
				return bad("--clock takes YYYY-MM-DDTHH:MM:SS, years 2000-2099");
			}
			options.date = {static_cast<std::uint8_t>(year - kFirstYear), static_cast<std::uint8_t>(month),
							static_cast<std::uint8_t>(day)};
			options.hour = static_cast<std::uint8_t>(hour);
			options.minute = static_cast<std::uint8_t>(minute);
			options.second = static_cast<std::uint8_t>(second);
			a.clockGiven = true;
		} else if (arg == "--scale") {
			settings.scale = static_cast<std::uint32_t>(std::clamp(std::atoi(value.c_str()), 1, 8));
		} else {
			return bad("unknown argument: " + std::string(arg));
		}
	}
	return a;
}

int writeMessage(const fs::Tree &tree, const Args &args) {
	const auto &messageAsked = args.messageAsked;
	const auto &messageLetters = args.messageLetters;
	const auto &picture = args.picture;
	const auto &buffers = args.buffers;
	// The box's picture alone, its transparent frame pixels magenta: for comparing with the game's.
	const auto [bank, index, page] = *messageAsked;
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto banks = tree.archive("msgdata/pl_msg.narc");
	auto bankFile = banks ? banks->member(bank) : std::unexpected(banks.error());
	auto messages = font && bankFile ? formats::readBank(*bankFile, font->glyphs.size())
									 : std::unexpected(font ? bankFile.error() : font.error());
	auto art = apps::readMessageArt(tree);
	if (!messages || !art) {
		return fail(!messages ? messages.error().message : art.error().message);
	}
	if (index >= messages->size() || page >= apps::pagesOf((*messages)[index])) {
		return fail("no such message or page in bank " + std::to_string(bank));
	}
	if (picture.empty()) {
		return fail("--message writes to --picture OUT.ppm");
	}
	render::Picture box = apps::messagePicture((*messages)[index], page, *font, *art, buffers, {},
													 messageLetters.value_or(std::numeric_limits<std::size_t>::max()));
	for (std::size_t i = 0; i < box.rgba.size(); i += 4) {
		if (box.rgba[i + 3] == 0) {
			box.rgba[i] = box.rgba[i + 2] = 255;  // magenta: no 15-bit colour of the game is shown as exactly this
		}
	}
	return writePpm(picture, box) ? 0 : fail("cannot write " + picture);
}

}  // namespace pt::play
