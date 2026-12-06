// The player's controls, from the command line until the PC interface has a page for them (docs/design/controls.md).
//   pt_controls list                 every action and its controls
//   pt_controls bind ACTION CONTROL  e.g. "bind confirm key:J"; the control leaves the action that had it
//   pt_controls unbind CONTROL
//   pt_controls reset                back to the defaults
// The file is controls.txt in the configuration folder; it can also be edited by hand.
#include <cstdio>
#include <string>
#include <string_view>

#include "input/controls.h"
#include "user/directories.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_controls: %s\n", message.c_str());
	return 1;
}

int usage() {
	return fail("usage: pt_controls list | bind ACTION CONTROL | unbind CONTROL | reset");
}

}  // namespace

int main(int argc, char **argv) {
	if (argc < 2) {
		return usage();
	}
	const std::string_view command = argv[1];
	const auto config = user::configDirectory(user::processEnvironment());
	if (!config) {
		return fail("no configuration folder: neither XDG_CONFIG_HOME nor HOME is set");
	}
	const auto path = input::bindingsPath(*config);

	if (command == "reset" && argc == 2) {
		if (auto stored = input::storeBindings(path, input::Bindings::defaults()); !stored) {
			return fail(stored.error().message);
		}
		std::printf("defaults stored in %s\n", path.string().c_str());
		return 0;
	}

	auto bindings = input::loadBindings(path);
	if (!bindings) {
		return fail(bindings.error().message + " (pt_controls reset starts again from the defaults)");
	}
	if (command == "list" && argc == 2) {
		std::printf("# %s\n%s", path.string().c_str(), bindings->save().c_str());
		return 0;
	}
	if (command == "bind" && argc == 4) {
		const auto action = input::actionNamed(argv[2]);
		if (!action) {
			return fail("no action named \"" + std::string(argv[2]) + "\"");
		}
		const auto control = input::parseControl(argv[3]);
		if (!control) {
			return fail(control.error().message);
		}
		if (const auto previous = bindings->bind(*action, *control); previous && *previous != *action) {
			std::printf("%s no longer does %s\n", argv[3], std::string(input::nameOf(*previous)).c_str());
		}
	} else if (command == "unbind" && argc == 3) {
		const auto control = input::parseControl(argv[2]);
		if (!control) {
			return fail(control.error().message);
		}
		if (!bindings->unbind(*control)) {
			return fail(std::string(argv[2]) + " is not bound");
		}
	} else {
		return usage();
	}
	if (auto stored = input::storeBindings(path, *bindings); !stored) {
		return fail(stored.error().message);
	}
	std::printf("stored in %s\n", path.string().c_str());
	return 0;
}
