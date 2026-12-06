#include "formats/event.h"

#include <format>

namespace pt::formats {
namespace {

using rom::fits;
using rom::le16;
using rom::le32;

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

bool zero(Bytes d, std::size_t from, std::size_t count) {
	for (std::size_t k = from; k < from + count; ++k)
		if (d[k] != 0)
			return false;
	return true;
}

// The records of one section: a count, then `count` records of `size` bytes, each handed to `read`.
template <class T, class Read>
Result<std::vector<T>> section(Bytes d, std::size_t &at, std::size_t size, const char *name, Read read) {
	if (!fits(d, at, 4))
		return fail(std::format("events: no count of {}", name));
	std::size_t count = le32(d, at);
	at += 4;
	if (count > d.size() / size || !fits(d, at, count * size))
		return fail(std::format("events: {} {} run past the file", count, name));
	std::vector<T> out;
	for (std::size_t k = 0; k < count; ++k, at += size) {
		auto r = read(d, at);
		if (!r)
			return fail(std::format("events: {} {}: {}", name, k, r.error().message));
		out.push_back(*r);
	}
	return out;
}

}  // namespace

Result<Events> readEvents(Bytes d) {
	Events e;
	std::size_t at = 0;
	auto signs = section<Sign>(d, at, 20, "signs", [](Bytes b, std::size_t o) -> Result<Sign> {
		if (le16(b, o + 6) != 0 || !zero(b, o + 10, 6) || le16(b, o + 18) != 0)
			return fail("bytes the spec says are zero are not");
		return Sign{le16(b, o), le16(b, o + 2), le32(b, o + 4), le32(b, o + 8), le16(b, o + 16)};
	});
	if (!signs)
		return std::unexpected(signs.error());
	auto people = section<Person>(d, at, 32, "people", [](Bytes b, std::size_t o) -> Result<Person> {
		if (le16(b, o + 18) != 0 || le16(b, o + 28) != 0)
			return fail("words 18 and 28 are not zero");
		Person p;
		p.id = le16(b, o);
		p.look = le16(b, o + 2);
		p.movement = le16(b, o + 4);
		p.kind = le16(b, o + 6);
		p.flag = le16(b, o + 8);
		p.script = le16(b, o + 10);
		p.facing = le16(b, o + 12);
		p.parameter = le16(b, o + 14);
		p.unknown16 = le16(b, o + 16);
		p.rangeX = le16(b, o + 20);
		p.rangeZ = le16(b, o + 22);
		p.x = le16(b, o + 24);
		p.z = le16(b, o + 26);
		p.height = le16(b, o + 30);
		return p;
	});
	if (!people)
		return std::unexpected(people.error());
	auto warps = section<Warp>(d, at, 12, "warps", [](Bytes b, std::size_t o) -> Result<Warp> {
		if (le32(b, o + 8) != 0)
			return fail("the last word is not zero");
		return Warp{le16(b, o), le16(b, o + 2), le16(b, o + 4), le16(b, o + 6)};
	});
	if (!warps)
		return std::unexpected(warps.error());
	auto triggers = section<Trigger>(d, at, 16, "triggers", [](Bytes b, std::size_t o) -> Result<Trigger> {
		Trigger t{le16(b, o), le16(b, o + 2), le16(b, o + 4), le16(b, o + 6), le16(b, o + 8), le16(b, o + 12),
		          le16(b, o + 14)};
		if (le16(b, o + 10) != 0 || t.width == 0 || t.depth == 0)
			return fail("word 10 not zero, or an empty area");
		return t;
	});
	if (!triggers)
		return std::unexpected(triggers.error());
	if (at != d.size())
		return fail(std::format("events: {} bytes after the last section", d.size() - at));
	return Events{std::move(*signs), std::move(*people), std::move(*warps), std::move(*triggers)};
}

}  // namespace pt::formats
