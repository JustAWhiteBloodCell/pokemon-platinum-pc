#include "script/state_parts.h"

#include <algorithm>
#include <format>
#include <utility>

#include "formats/sound.h"
#include "script/movement.h"

namespace pt::script::state_parts {

void saveItems(std::vector<std::uint8_t> &out, const ScriptState &s) {
	put(out, s.items.size(), 4);
	for (const ItemChange &c : s.items) {
		put(out, c.item, 2);
		put(out, c.n, 2);
		put(out, c.take ? 1 : 0, 1);
	}
	put(out, s.seals.size(), 4);
	for (const SealChange &c : s.seals) {
		put(out, c.seal, 1);
		put(out, static_cast<std::uint16_t>(c.n), 2);
	}
	put(out, s.seenSpecies.size(), 4);
	for (const std::uint16_t species : s.seenSpecies) {
		put(out, species, 2);
	}
	put(out, s.storeAdds.size(), 4);
	for (const std::uint8_t b : s.storeAdds) {
		put(out, b, 1);
	}
	put(out, s.listAdds.size(), 4);
	for (const ListAdd &a : s.listAdds) {
		put(out, static_cast<std::uint8_t>(a.list), 1);
		put(out, a.a, 1);
		put(out, a.b, 1);
	}
	put(out, s.picture ? 1 : 0, 1);
	put(out, s.picture ? s.picture->species : 0, 2);
	put(out, s.picture ? s.picture->gender : 0, 1);
	put(out, s.picture ? s.picture->moving : 0, 1);
	put(out, s.picture ? s.picture->slot : kNoPictureSlot, 1);
	put(out, s.message ? 1 : 0, 1);
	put(out, s.message ? s.message->bank : 0, 2);
	put(out, s.message ? s.message->index : 0, 2);
	put(out,
		s.message ? (s.message->otherGlyphs ? kOtherGlyphsBit : 0) | (s.message->atOnce ? kAtOnceBit : 0) |
						(s.message->unhurried ? kUnhurriedBit : 0)
				  : 0,
		1);
	const OwnWords own = s.message && s.message->ownWords ? *s.message->ownWords : OwnWords{};
	put(out, s.message && s.message->ownWords ? 1 : 0, 1);
	put(out, own.number, 2);
	put(out, own.species.size(), 1);
	for (const std::uint16_t species : own.species) {
		put(out, species, 2);
	}
	put(out, s.held ? 1 : 0, 1);
	put(out, s.turnToPlayer ? 1 : 0, 1);
	for (const Text t : s.buffers) {
		put(out, static_cast<std::uint8_t>(t), 1);
	}
	for (const std::uint16_t v : s.bufferValues) {
		put(out, v, 2);
	}
	for (const BufferNumber &n : s.bufferNumbers) {
		put(out, n.value, 4);
		put(out, n.digits, 1);
		put(out, static_cast<std::uint8_t>(n.pad), 1);
	}
	for (const std::vector<std::uint16_t> &letters : s.bufferLetters) {
		put(out, letters.size(), 1);
		for (const std::uint16_t code : letters) {
			put(out, code, 2);
		}
	}
	put(out, s.gender, 1);
	put(out, s.number, 2);
	put(out, s.calling ? 1 : 0, 1);
	put(out, s.moves.size(), 2);
	for (const MoveRequest &m : s.moves) {
		put(out, m.object, 2);
		put(out, m.steps.size(), 2);
		for (const MoveStep &st : m.steps) {
			put(out, st.action, 2);
			put(out, st.count, 2);
		}
	}
	put(out, s.moving, 1);
	put(out, s.trainerMusic ? 1 : 0, 1);
	put(out, s.trainerMusic.value_or(0), 2);
	put(out, s.battle ? 1 : 0, 1);
	const BattleRequest b = s.battle.value_or(BattleRequest{});
	put(out, b.enemy1, 2);
	put(out, b.partner, 2);
	put(out, b.enemy2, 2);
	put(out, b.wildSpecies, 2);
	put(out, b.wildLevel, 1);
	put(out, b.wildForm, 1);
	put(out, s.battleResult, 4);
	put(out, s.windowOpen ? 1 : 0, 1);
	put(out, s.board ? 1 : 0, 1);
	const Board sign = s.board.value_or(Board{});
	put(out, sign.style, 1);
	put(out, sign.picture, 2);
	put(out, sign.request, 1);
	put(out, sign.frames, 1);
	put(out, sign.up ? 1 : 0, 1);
	put(out, s.settleTalker ? 1 : 0, 1);
	put(out, s.turnPlayer ? 1 : 0, 1);
	put(out, s.turnPlayer.value_or(0), 1);
	put(out, s.choice ? 1 : 0, 1);
	put(out, s.choice.value_or(0), 1);
	put(out, s.shop ? 1 : 0, 1);
	put(out, s.shop && s.shop->byBadges ? 1 : 0, 1);
	put(out, s.shop ? s.shop->list : 0, 2);
	put(out, s.warpTo ? 1 : 0, 1);
	put(out, s.warpTo ? s.warpTo->zone : 0, 2);
	put(out, s.warpTo ? s.warpTo->x : 0, 2);
	put(out, s.warpTo ? s.warpTo->z : 0, 2);
	put(out, s.warpTo ? s.warpTo->facing : 0, 1);
	put(out, s.menu ? 1 : 0, 1);
	const Menu menu = s.menu.value_or(Menu{});
	put(out, menu.x, 1);
	put(out, menu.y, 1);
	put(out, menu.cursor, 1);
	put(out, menu.cancel ? 1 : 0, 1);
	put(out, menu.variable, 2);
	put(out, menu.bank, 2);
	put(out, menu.shown ? 1 : 0, 1);
	put(out, menu.age, 2);
	put(out, packed({menu.fromRight, menu.fromBottom, menu.list, menu.own, menu.moveNames,
				   menu.speciesNames}), 1);
	put(out, menu.columns, 1);
	put(out, menu.top, 1);
	put(out, menu.keptIn ? 1 : 0, 1);
	put(out, menu.keptIn ? (*menu.keptIn)[0] : 0, 2);
	put(out, menu.keptIn ? (*menu.keptIn)[1] : 0, 2);
	put(out, menu.options.size(), 1);
	for (const MenuOption &o : menu.options) {
		put(out, o.entry, 2);
		put(out, o.value, 2);
		put(out, o.help, 1);
	}
}

Result<void> loadItems(Reader &r, ScriptState &s) {
	const auto items = r.get(4);
	if (items > kMostSounds) {
		return fail(std::format("the script state has {} bag changes waiting", items));
	}
	for (std::uint64_t i = 0; i < items && !r.past; ++i) {
		ItemChange change{static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint16_t>(r.get(2))};
		const auto take = r.get(1);
		if (take > 1) {
			return fail("the script state has a bad bag change");
		}
		change.take = take == 1;
		s.items.push_back(change);
	}
	const auto sealChanges = r.get(4);
	if (sealChanges > kMostSounds) {
		return fail(std::format("the script state has {} seal changes waiting", sealChanges));
	}
	for (std::uint64_t i = 0; i < sealChanges && !r.past; ++i) {
		const SealChange change{static_cast<std::uint8_t>(r.get(1)), static_cast<std::int16_t>(r.get(2))};
		if (change.seal == 0 || change.seal > kSealKinds) {
			return fail("the script state has a bad seal change");
		}
		s.seals.push_back(change);
	}
	const auto seen = r.get(4);
	if (seen > kMostSounds) {
		return fail(std::format("the script state has {} species to mark seen", seen));
	}
	for (std::uint64_t i = 0; i < seen && !r.past; ++i) {
		const auto species = static_cast<std::uint16_t>(r.get(2));
		if (species == 0 || species > kLastSpecies) {
			return fail("the script state has a bad species to mark seen");
		}
		s.seenSpecies.push_back(species);
	}
	const auto adds = r.get(4);
	if (adds > kStoreSlots) {
		return fail(std::format("the script state has {} bytes for the store", adds));
	}
	for (std::uint64_t i = 0; i < adds && !r.past; ++i) {
		const auto b = static_cast<std::uint8_t>(r.get(1));
		if (b == 0) {
			return fail("the script state has an empty byte for the store");
		}
		s.storeAdds.push_back(b);
	}
	const auto listAdds = r.get(4);
	if (listAdds > 2 * kStoreListSlots) {
		return fail(std::format("the script state has {} entries for section 12's lists", listAdds));
	}
	for (std::uint64_t i = 0; i < listAdds && !r.past; ++i) {
		const auto list = r.get(1);
		const auto a = static_cast<std::uint8_t>(r.get(1));
		const auto b = static_cast<std::uint8_t>(r.get(1));
		if (list > static_cast<std::uint8_t>(kLastStoreList)) {
			return fail(std::format("the script state has list {}'s entry {} for section 12", list, a));
		}
		s.listAdds.push_back({static_cast<StoreList>(list), a, b});
	}
	const auto hasPicture = r.get(1);
	const SpeciesPicture picture{static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint8_t>(r.get(1)),
								 static_cast<std::uint8_t>(r.get(1)), static_cast<std::uint8_t>(r.get(1))};
	if (hasPicture > 1 || (hasPicture == 0 && picture != SpeciesPicture{}) ||
		(hasPicture == 1 && (picture.species == 0 || picture.species > kLastSpecies || picture.gender > kLastPictureGender ||
							 picture.moving > kPictureMoveFrames))) {
		return fail("the script state has a damaged picture window");
	}
	if (hasPicture == 1) {
		s.picture = picture;
	}
	const auto shown = r.get(1);
	const auto bank = static_cast<std::uint16_t>(r.get(2));
	const auto index = static_cast<std::uint16_t>(r.get(2));
	const auto messageMarks = r.get(1);
	Message message{bank, index, (messageMarks & kOtherGlyphsBit) != 0, (messageMarks & kAtOnceBit) != 0,
					(messageMarks & kUnhurriedBit) != 0};
	const auto owned = r.get(1);
	OwnWords own{static_cast<std::uint16_t>(r.get(2)), {}};
	const auto ownCount = r.get(1);
	for (std::uint64_t i = 0; i < ownCount && i < kOwnSpeciesWords && !r.past; ++i) {
		own.species.push_back(static_cast<std::uint16_t>(r.get(2)));
	}
	if (owned > 1 || ownCount > kOwnSpeciesWords) {
		return fail("the script state has a damaged message");
	}
	if (owned == 1) {
		message.ownWords = std::move(own);
	}
	if (shown > 1 || messageMarks > (kOtherGlyphsBit | kAtOnceBit | kUnhurriedBit) || (shown == 0 && message != Message{})) {
		return fail("the script state has a damaged message");
	}
	if (shown == 1) {
		s.message = message;
	}
	const auto held = r.get(1);
	const auto turn = r.get(1);
	if (held > 1 || turn > 1) {
		return fail("the script state has a damaged hold or turn");
	}
	s.held = held == 1;
	s.turnToPlayer = turn == 1;
	for (Text &t : s.buffers) {
		const auto v = r.get(1);
		if (v > static_cast<std::uint8_t>(kLastText)) {
			return fail("the script state has a message buffer out of range");
		}
		t = static_cast<Text>(v);
	}
	for (std::uint16_t &v : s.bufferValues) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	for (BufferNumber &n : s.bufferNumbers) {
		n.value = static_cast<std::uint32_t>(r.get(4));
		n.digits = static_cast<std::uint8_t>(r.get(1));
		const auto pad = r.get(1);
		if (pad > static_cast<std::uint8_t>(kLastNumberPad)) {
			return fail("the script state has a number's padding out of range");
		}
		n.pad = static_cast<NumberPad>(pad);
	}
	for (std::vector<std::uint16_t> &letters : s.bufferLetters) {
		const auto count = r.get(1);
		if (count > kMostLetters) {
			return fail("the script state has a word of more letters than a name holds");
		}
		letters.clear();
		for (std::size_t i = 0; i < count; ++i) {
			letters.push_back(static_cast<std::uint16_t>(r.get(2)));
		}
	}
	const auto gender = r.get(1);
	if (gender > 1) {
		return fail("the script state has a gender out of range");
	}
	s.gender = static_cast<std::uint8_t>(gender);
	s.number = static_cast<std::uint16_t>(r.get(2));
	const auto calling = r.get(1);
	if (calling > 1) {
		return fail("the script state has a call flag out of range");
	}
	s.calling = calling == 1;
	const auto requests = r.get(2);
	for (std::uint64_t i = 0; i < requests && !r.past; ++i) {
		MoveRequest m;
		m.object = static_cast<std::uint16_t>(r.get(2));
		const auto steps = r.get(2);
		if (steps > kMovementMostSteps) {
			return fail("the script state has a movement list too long");
		}
		for (std::uint64_t k = 0; k < steps; ++k) {
			MoveStep st;
			st.action = static_cast<std::uint16_t>(r.get(2));
			st.count = static_cast<std::uint16_t>(r.get(2));
			if (!action(st.action)) {
				return fail("the script state has a movement action with no meaning");
			}
			m.steps.push_back(st);
		}
		s.moves.push_back(std::move(m));
	}
	s.moving = static_cast<std::uint8_t>(r.get(1));
	const auto music = r.get(1);
	const auto trainer = static_cast<std::uint16_t>(r.get(2));
	if (music > 1 || (music == 0 && trainer != 0)) {
		return fail("the script state has a bad trainer music request");
	}
	if (music == 1) {
		s.trainerMusic = trainer;
	}
	const auto fighting = r.get(1);
	BattleRequest b;
	b.enemy1 = static_cast<std::uint16_t>(r.get(2));
	b.partner = static_cast<std::uint16_t>(r.get(2));
	b.enemy2 = static_cast<std::uint16_t>(r.get(2));
	b.wildSpecies = static_cast<std::uint16_t>(r.get(2));
	b.wildLevel = static_cast<std::uint8_t>(r.get(1));
	b.wildForm = static_cast<std::uint8_t>(r.get(1));
	if (fighting > 1 || (fighting == 0 && b != BattleRequest{}) || b.wildForm > kOriginForm) {
		return fail("the script state has a bad battle request");
	}
	if (fighting == 1) {
		s.battle = b;
	}
	s.battleResult = static_cast<std::uint32_t>(r.get(4));
	const auto open = r.get(1);
	if (open > 1) {
		return fail("the script state has a bad window flag");
	}
	s.windowOpen = open == 1;
	const auto built = r.get(1);
	Board board;
	board.style = static_cast<std::uint8_t>(r.get(1));
	board.picture = static_cast<std::uint16_t>(r.get(2));
	board.request = static_cast<std::uint8_t>(r.get(1));
	board.frames = static_cast<std::uint8_t>(r.get(1));
	const auto up = r.get(1);
	board.up = up != 0;
	if (built > 1 || (built == 0 && board != Board{}) || board.style > kBuiltBoardMostStyle ||
		board.request > boardRequest::kOpen || board.frames > kBoardFrames || up > 1) {
		return fail("the script state has a bad signboard");
	}
	if (built == 1) {
		s.board = board;
	}
	const auto settle = r.get(1);
	if (settle > 1) {
		return fail("the script state has a bad settle flag");
	}
	s.settleTalker = settle == 1;
	const auto turning = r.get(1), facing = r.get(1);
	if (turning > 1 || facing >= kFacings || (turning == 0 && facing != 0)) {
		return fail("the script state has a bad turn of the player");
	}
	if (turning == 1) {
		s.turnPlayer = static_cast<std::uint8_t>(facing);
	}
	const auto asking = r.get(1), cursor = r.get(1);
	if (asking > 1 || cursor > 1 || (asking == 0 && cursor != 0)) {
		return fail("the script state has a bad YES/NO menu");
	}
	if (asking == 1) {
		s.choice = static_cast<std::uint8_t>(cursor);
	}
	const auto shopOn = r.get(1), byBadges = r.get(1), shopList = r.get(2);
	if (shopOn > 1 || byBadges > 1 || (shopOn == 0 && (byBadges != 0 || shopList != 0)) || shopList >= kShopLists ||
		(byBadges == 1 && shopList != 0)) {
		return fail("the script state has a bad shop");
	}
	if (shopOn == 1) {
		s.shop = Shop{byBadges == 1, static_cast<std::uint16_t>(shopList)};
	}
	const auto warping = r.get(1);
	const WarpTo to{static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint16_t>(r.get(2)),
					static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint8_t>(r.get(1))};
	if (warping > 1 || to.facing >= kFacings || (warping == 0 && to != WarpTo{})) {
		return fail("the script state has a bad warp");
	}
	if (warping == 1) {
		s.warpTo = to;
	}
	const auto menuOn = r.get(1);
	Menu menu;
	menu.x = static_cast<std::uint8_t>(r.get(1));
	menu.y = static_cast<std::uint8_t>(r.get(1));
	menu.cursor = static_cast<std::uint8_t>(r.get(1));
	const auto cancel = r.get(1);
	menu.variable = static_cast<std::uint16_t>(r.get(2));
	menu.bank = static_cast<std::uint16_t>(r.get(2));
	const auto menuShown = r.get(1);
	menu.age = static_cast<std::uint16_t>(r.get(2));
	const auto edges = r.get(1);
	const bool edgesKnown = unpack(edges, {&menu.fromRight, &menu.fromBottom, &menu.list, &menu.own, &menu.moveNames,
										  &menu.speciesNames});
	menu.columns = static_cast<std::uint8_t>(r.get(1));
	menu.top = static_cast<std::uint8_t>(r.get(1));
	const auto keptOn = r.get(1);
	const auto keptTop = static_cast<std::uint16_t>(r.get(2)), keptRow = static_cast<std::uint16_t>(r.get(2));
	if (keptOn == 1) {
		menu.keptIn = std::array<std::uint16_t, 2>{keptTop, keptRow};
	}
	const auto options = r.get(1);
	if (keptOn > 1) {
		return fail("the script state has a bad choice menu");
	}
	if (menuOn > 1 || cancel > 1 || menuShown > 1 || !edgesKnown || menu.columns == 0 ||
		options > (menu.speciesNames ? kSpeciesListMost : kMenuMostOptions)) {
		return fail("the script state has a bad choice menu");
	}
	menu.cancel = cancel == 1;
	menu.shown = menuShown == 1;
	for (std::uint64_t i = 0; i < options && !r.past; ++i) {
		const auto entry = static_cast<std::uint16_t>(r.get(2));
		const auto optionValue = static_cast<std::uint16_t>(r.get(2));
		menu.options.push_back(MenuOption{entry, optionValue, static_cast<std::uint8_t>(r.get(1))});
	}
	if ((menuOn == 0 && menu != Menu{}) || (menuOn == 1 && !menu.options.empty() && menu.cursor >= menu.options.size() &&
											 menu.shown)) {
		return fail("the script state has a bad choice menu");
	}
	if (menuOn == 1) {
		s.menu = std::move(menu);
	}
	return {};
}

}  // namespace pt::script::state_parts
