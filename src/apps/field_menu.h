#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "apps/pointing_script.h"
#include "apps/party_give.h"
#include "apps/party_member.h"
#include "apps/party_machine.h"
#include "apps/party_medicine.h"
#include "apps/play.h"
#include "apps/autograph_view.h"
#include "apps/ball_capsules_screen.h"
#include "apps/box_view.h"
#include "apps/credits_screen.h"
#include "apps/fame_screen.h"
#include "apps/fame_screen_save.h"
#include "apps/hall_records.h"
#include "apps/party_screen_contest.h"
#include "apps/party_screen_team.h"
#include "apps/contest_view.h"
#include "apps/hatch_screen.h"
#include "apps/move_learn_view.h"
#include "apps/card_screen.h"
#include "apps/dex_screen.h"
#include "apps/field_menu_geonet.h"
#include "apps/field_menu_scratch.h"
#include "apps/mail_writer.h"
#include "apps/mailbox_menu.h"
#include "apps/field_menu_legend.h"
#include "apps/field_menu_record.h"
#include "apps/naming_screen.h"
#include "apps/options_screen.h"
#include "apps/phrase_screen.h"
#include "apps/pocket_screen.h"
#include "apps/pocket_screen_menu.h"
#include "apps/town_map.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "sim/battle.h"
#include "sim/field.h"
#include "render/renderer.h"
#include "render/types.h"
#include "script/state.h"

// The field's menus as play draws them over the field (docs/design/field-menus.md): the YES/NO menu of command 62 and
// the signboard of commands 54-57. Pictures only; what they do is the scripts' (script::ScriptState).
namespace pt::apps {

// The field menu (X; field-menus.md, Field menu): bank 367's entries, which the game lists in this order, from those
// it shows: Retire, Chat, Pokédex, Pokémon, Bag, the player (buffer 0, the player's name), Save, Options, Exit.
inline constexpr std::uint16_t kFieldMenuBank = 367;
enum class FieldEntry : std::uint8_t { Pokedex = 0, Pokemon, Bag, Player, Save, Options, Exit, Chat, Retire };
// Its window 11 x 3n tiles at tile (20, 1) for n rows, so its picture 104 x (24n + 16) at (152, 0); a row is 24 pixels,
// its words at the window's (28, 4 + 24 x row).
inline constexpr std::array<std::int32_t, 2> kFieldMenuAt{152, 0};
// Its sprites (field-menus.md, Field menu): graphic/menu_gra.narc member 6's icons, a 32 x 32 block of 16 tiles each,
// block n for entry n; member 2's highlight, three such blocks; member 5's colours, row 1 for the highlight and the
// chosen entry's icon, row 0 for the others; member 3's animations, three for block n from 3n: at rest, grown (as the
// cursor comes to it) and rocking (while it stays), one tick every kMenuIconTickFrames.
inline constexpr std::string_view kMenuSprites = "graphic/menu_gra.narc";
inline constexpr std::size_t kMenuHighlightTiles = 2, kMenuIconMoves = 3, kMenuSpriteColors = 5, kMenuIconTiles = 6;
inline constexpr std::uint32_t kMenuIconTickFrames = 2;
struct FieldMenuSprites {
	formats::g2d::Tiles icons, highlight;
	formats::g2d::Palettes colors;
	formats::g2d::Animations moves;
};
[[nodiscard]] rom::Result<FieldMenuSprites> readFieldMenuSprites(const fs::Tree &tree);
// The chosen icon's turn (65536 a full turn) and size (4096 its own) `frames` after the menu opened on it, or after the
// cursor came to it (`moved`): a grown icon rocks once its growing ends.
struct FieldMenuPose {
	std::uint16_t rotation = 0;
	std::int32_t scale = 4096;
	bool operator==(const FieldMenuPose &) const = default;
};
// The block (and animations) of entry `e`'s icon: block n for entry n, but the girl's Bag is block kMenuGirlBagBlock.
inline constexpr std::size_t kMenuGirlBagBlock = 9;
[[nodiscard]] constexpr std::size_t fieldMenuBlock(FieldEntry e, bool girl) {
	return girl && e == FieldEntry::Bag ? kMenuGirlBagBlock : static_cast<std::size_t>(e);
}
[[nodiscard]] FieldMenuPose fieldMenuPose(const FieldMenuSprites &sprites, FieldEntry chosen, bool moved,
										  std::uint32_t frames, bool girl = false);
// The window and the rows' words, and the icon of each of `entries` (one per row), the chosen one in `pose`, and the
// cursor row's highlight; with no sprites, our own cursor: the font's arrow at the window's (12, 4 + 24 x cursor).
[[nodiscard]] render::Picture fieldMenuPicture(const MenuArt &art, const formats::Font &font,
											   std::span<const std::vector<std::uint16_t>> rows, std::uint8_t cursor,
											   const FieldMenuSprites *sprites = nullptr,
											   std::span<const FieldEntry> entries = {}, FieldMenuPose pose = {},
											   bool girl = false);

// The field menu while it is open: the entries it shows, the cursor, and whether an entry said it is not there yet.
struct FieldMenu {
	std::vector<FieldEntry> entries;
	std::uint8_t cursor = 0;
	bool notice = false;
	bool closed = false;
	// The frames since it opened, or since the cursor last moved (`moved`), for the chosen icon's pose.
	std::uint32_t chosenFrames = 0;
	bool moved = false;
	// Where the cursor was before it last moved, and that entry's pose then, shown until kFieldMenuShownFrom.
	std::uint8_t lastCursor = 0;
	bool lastMoved = false;
	std::uint32_t lastFrames = 0;
	bool girl = false;  // the player is the girl: her Bag's icon (fieldMenuBlock)
};
// The game shows the menu, and a moved cursor, this many frames after the chosen icon's animation starts; before it,
// no menu, or the cursor where it was with its icon still turning (field-menus.md, Field menu).
inline constexpr std::uint32_t kFieldMenuShownFrom = 2;
// What the open menu shows this frame: none before kFieldMenuShownFrom after it opened, else the cursor and the chosen
// icon's pose then.
struct FieldMenuShown {
	std::uint8_t cursor = 0;
	FieldMenuPose pose;
	bool operator==(const FieldMenuShown &) const = default;
};
[[nodiscard]] std::optional<FieldMenuShown> fieldMenuShown(const FieldMenuSprites &sprites, const FieldMenu &menu);
// The entries the field menu shows: the Pokédex once it is given, Pokémon with a party, then Bag, the player, Save,
// Options and Exit.
[[nodiscard]] std::vector<FieldEntry> fieldEntries(bool party, bool dex = false);
// One frame of the open menu: Up and Down move the cursor, round from one end to the other; Cancel and Menu close
// it, as does Confirm on Exit; Confirm on another entry returns it. The notice goes at the next press.
[[nodiscard]] std::optional<FieldEntry> stepFieldMenu(FieldMenu &menu, const input::Actions &pressed);

// A signboard's art, graphic/field_board.narc: member 0's frame tiles and member 1's colours, 16 a style.
struct BoardArt {
	formats::g2d::Tiles frame;
	std::vector<std::uint16_t> colors;
};
[[nodiscard]] rom::Result<BoardArt> readBoardArt(const fs::Tree &tree);
// The picture beside the text, for styles 0 and 1 only: member picture + 33 (style 0) or picture + 2 (style 1), 6 x 4
// tiles.
[[nodiscard]] rom::Result<formats::g2d::Tiles> readBoardPicture(const fs::Tree &tree, std::uint8_t style,
																std::uint16_t picture);

// The board in the message box's place, the screen's tile rows 18-23 (256 x 48 at (0, 144)): its frame around the text
// window, which is 20 x 4 tiles at tile (9, 19) beside the picture for styles 0 and 1, else 27 x 4 at (2, 19), filled
// with the style's colour 15. `text` is messagePicture's for the message, drawn in `textArt`; its letters are moved
// into the board's window and drawn in the style's colours 1 and 2.
[[nodiscard]] render::Picture boardPicture(const BoardArt &art, const formats::g2d::Tiles *picture, std::uint8_t style,
										   const render::Picture &text, const MessageArt &textArt);

// A script's screen fade (field-menus.md, Screen fades): how far the screen is toward the fade's colour on the fade's frame,
// in sixteenths, 0 to 16.
[[nodiscard]] std::uint8_t fadeLevel(const script::Fade &fade);
// The fade's colour at `level` sixteenths, to mix over the whole screen.
[[nodiscard]] render::Picture fadePicture(bool white, std::uint8_t level);
[[nodiscard]] render::Picture warpPicture(const sim::Cover &cover);

// The menus' sounds (play-audio.md, Menus): the field menu opening, its cursor moving, and an entry chosen or the
// party screen's cursor moving or going back.
inline constexpr std::uint16_t kOpenSound = 1533, kCursorSound = 1504, kChoiceSound = 1500;
// A menu window at the picture's right, `columns` wide inside its frame: its width.
inline constexpr int kTilePixels = 8;
constexpr int rightWindowWidth(std::uint32_t columns) { return static_cast<int>(columns + 2) * kTilePixels; }

// The menus over play's field (field-menus.md, In play): the YES/NO menu while the scripts wait for its answer, and the
// signboard in the message box's place while one is built and a message is shown, and a script's fade over all of
// it. Reads the scripts; never changes
// them.
// The save prompt's window (field-menus.md, Save): bank 534's labels and values, the place's name from bank 433 by
// its zone's place byte, in a window 13 tiles wide at tile (1, 1), with a Pokédex row only when `seen` is given.
inline constexpr std::uint16_t kSaveInfoBank = 534, kPlaceBank = 433, kTownMapBank = 615;
// The common script the field menu's Save runs (field-menus.md, Save).
inline constexpr std::uint16_t kSaveScript = 2005;
inline constexpr std::uint32_t kSaveInfoColumns = 13;
struct SaveInfo {
	std::vector<std::uint16_t> place, player;  // character codes
	std::uint8_t badges = 0;
	std::optional<std::uint16_t> seen;
	std::uint16_t hours = 0;
	std::uint8_t minutes = 0;
	bool operator==(const SaveInfo &) const = default;
};
// The window with its frame, to put at the screen's (0, 0).
[[nodiscard]] render::Picture saveInfoPicture(const MenuArt &art, const formats::Font &font,
											  const std::vector<formats::Message> &bank, const SaveInfo &info);
// The money box scripts open with 114 (script-commands/100-199.md, Commands 114, 115 and 116): bank 543's entry 18, its
// label, and entry 19, the amount's letters, which the mart's window uses too; 10 x 4 tiles in the menu's window.
inline constexpr std::uint16_t kMoneyBoxBank = 543, kMoneyLabel = 18, kMoneyAmount = 19;
inline constexpr std::uint32_t kMoneyBoxColumns = 10, kMoneyBoxRows = 4;
// The window with its frame, to put a tile up and left of the box's tile: the label on the top line, the amount in
// six digits' room on the next, ending at the window's right.
[[nodiscard]] render::Picture moneyBoxPicture(const MenuArt &art, const formats::Font &font,
											  const std::vector<formats::Message> &bank, std::uint32_t money);
// The lift's floor box 285 opens (field-menus.md, Floor box): 11 x 4 tiles in the menu's window, bank 361's entry 15
// at the window's (0, 0) and the floor, buffer 0 as 285 found it, at (32, 16).
inline constexpr std::uint16_t kFloorTitleEntry = 15;
inline constexpr std::uint32_t kFloorBoxColumns = 11, kFloorBoxRows = 4;
// The window with its frame, to put a tile up and left of the box's tile.
[[nodiscard]] render::Picture floorBoxPicture(const MenuArt &art, const formats::Font &font,
											  std::span<const std::uint16_t> title, std::span<const std::uint16_t> floor);
// Each zone's place byte (+0x12 of its header): the entry of bank 433 that names it.
[[nodiscard]] rom::Result<std::vector<std::uint8_t>> placesOfZones(const fs::Tree &tree);

inline constexpr std::uint16_t kMoveNameBank = 648;  // the moves' names (as battle_screen.h)

// 187's screen for a member (field-menus.md, Naming a member): the naming screen with the member's icon left of the
// name's window and its gender sign right of it (none for no sign), darkened by `levels`.
[[nodiscard]] render::Picture namedMemberPicture(const NamingArt &art, const PartyArt &party, const NamingScreen &screen,
												 const MessageBuffers &buffers, const PartyIcon *icon,
												 std::optional<bool> female, NamingFadeOut levels);
// 541's group name has at most this many letters, its end mark after them (script::kGroupNameLength).
inline constexpr std::size_t kGroupNameLetters = script::kGroupNameLength - 1;
// 541's screen for the group's name (field-menus.md, The group name): the naming screen with bank 422's entry 5 as
// its prompt and entry 7 ("Group") right of the name's window, darkened by `levels`. The game's icon of two people
// left of the name is not drawn (O235).
inline constexpr std::uint16_t kGroupPrompt = 5, kGroupWord = 7;
[[nodiscard]] render::Picture groupNamePicture(const NamingArt &art, const NamingScreen &screen,
											   const formats::Message &prompt, const formats::Message &word,
											   NamingFadeOut levels);
// 625's screen for the stone's word (script-commands/600-699.md, Command 625): the naming screen with its own prompt,
// darkened by `levels`. The game's stone picture left of the name's window is not drawn (O235).
[[nodiscard]] render::Picture stoneWordPicture(const NamingArt &art, const NamingScreen &screen, NamingFadeOut levels);

class FieldMenus {
public:
	// `playerName` is the player's, in character codes, for the field menu's player entry; `data`, the species for the
	// party screen's gender signs, outlives this.
	[[nodiscard]] static rom::Result<FieldMenus> create(const fs::Tree &tree, std::vector<std::uint16_t> playerName = {},
														const sim::battle::Data *data = nullptr);
	// Whether the board takes the message box's place: play then draws no box.
	[[nodiscard]] static bool boardShown(const script::ScriptState &scripts, const MessageBox &box);
	// The pictures to draw over the field, in order, the last the fades. Their textures are the renderer's, kept until
	// the picture after the one that draws them has ended; forget() lets go of them before the renderer goes.
	[[nodiscard]] rom::Result<std::span<const PlayDrawing::Overlay>> overlays(render::Renderer &renderer,
																			  const script::ScriptState &scripts,
																			  const MessageBox &box,
																			  std::uint8_t white = 0, std::uint8_t black = 0, const std::optional<sim::Cover> &warp = {});
	// The field menu on X: one frame of the player's presses. Opens the menu on Menu when the field is still (no
	// battle, script, message or motion), on the entry chosen last. Returns whether the menu has the frame, the field
	// then waiting. Pokémon opens the party screen; entries other than Exit say they are not there yet.
	// `held` moves the town map's cursor. `pointer`: the mouse, which the open screen turns into presses (controls.md).
	bool step(const Game &game, const input::Actions &pressed, const input::Actions &held = {},
			  const input::Pointer &pointer = {});
	[[nodiscard]] const std::optional<FieldMenu> &menu() const { return open_; }
	[[nodiscard]] std::pair<FieldEntry, PocketMemory> memory() const { return {last_, pocketMemory_}; }
	void remember(FieldEntry entry, const PocketMemory &bag) { last_ = entry, pocketMemory_ = bag; }
	// The sounds the last step asked for (play-audio.md, Menus): the menu opening, its cursor moving, an entry chosen.
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	// The party screen's cursor while it is open: a member, or the member count for CANCEL.
	[[nodiscard]] std::optional<std::uint8_t> party() const { return partyCursor_; }
	// Whether the open party screen is 677's, which picks a member for a script (field-menus.md, Picking a member).
	[[nodiscard]] bool picking() const { return picking_; }
	// 677's screen closed since the last call: the member picked, or none for CANCEL or B. The caller answers the
	// script (Game::choosePartyMember).
	[[nodiscard]] std::optional<std::optional<std::uint8_t>> takePartyPick() { return std::exchange(partyPick_, std::nullopt); }
	// 477's team pick closed since the last call: the members in the order picked, or none for CANCEL or B. The
	// caller answers the script (Game::chooseTeam).
	[[nodiscard]] std::optional<std::optional<std::vector<std::uint8_t>>> takeTeamPick() {
		return std::exchange(teamPick_, std::nullopt);
	}
	// The open team pick (field-menus.md, The Tower's team pick).
	struct TeamOpen {
		script::TeamPickAsk ask;
		std::vector<std::uint8_t> picks;
		std::optional<TeamMenu> menu;
		std::optional<TeamRefusal> refusal;  // shown until the next press
		bool operator==(const TeamOpen &) const = default;
	};
	[[nodiscard]] const std::optional<TeamOpen> &team() const { return team_; }
	// Whether that pick was SUMMARY on 404's menu (field-menus.md, The contest's pick); false after the call.
	[[nodiscard]] bool takePartySummary() { return std::exchange(partySummary_, false); }
	// A member's menu while it is open over the party screen, SWITCH while it goes on and TAKE's answer while it shows;
	// and what they ask of play since the last call.
	[[nodiscard]] const std::optional<MemberMenu> &memberMenu() const { return memberMenu_; }
	[[nodiscard]] const std::optional<PartySwitch> &switching() const { return switch_; }
	[[nodiscard]] const std::optional<MemberTake> &taking() const { return take_; }
	[[nodiscard]] MemberAsks takeMemberAsks() { return std::exchange(memberAsks_, {}); }
	// 404's menu for a member while it is open over its party screen (field-menus.md, The contest's pick).
	[[nodiscard]] const std::optional<ContestMenu> &contestMenu() const { return contestMenu_; }
	// A field move picked in the member menu since the last call, and the member: the caller asks the game's check
	// (Game::checkUse) and answers with answerUse.
	[[nodiscard]] std::optional<std::pair<sim::PartyUse, std::uint8_t>> takeUse() { return std::exchange(picked_, std::nullopt); }
	// Allowed closes every menu, the caller then making the use (Game::use); another keeps the member menu open (O97).
	void answerUse(sim::UseCheck check);
	// Fly allowed for member `slot`: the town map opens (town-map.md, Fades). The menus have every frame of it but those
	// after the map's A, when the field runs under its way out. B on it brings the party screen back.
	[[nodiscard]] rom::Result<void> flyFrom(const Game &game, std::uint8_t slot);
	// The town Fly chose on the map since the last call, and the member: the caller makes the use (Game::use).
	[[nodiscard]] std::optional<std::pair<std::uint8_t, sim::Location>> takeFly() { return std::exchange(flight_, std::nullopt); }
	// 170's Town Map to look at closed since the last call (town-map.md, In play; Game::closeTownMapView).
	[[nodiscard]] bool takeTownMapViewed() { return std::exchange(townMapViewed_, false); }
	// 517's Geonet while it is open, and once it closed the place registered on it, if any (Game::closeGeonet).
	[[nodiscard]] const std::optional<GeonetScreen> &geonet() const { return geonet_; }
	[[nodiscard]] MailboxMenu &mailbox() { return mailbox_; }  // 435's mailbox (docs/design/mail.md)
	[[nodiscard]] LetterMenus &letters() { return mail_; }  // and the letters written, read and taken over any menu
	[[nodiscard]] HallMenus &hall() { return hall_; }  // 177's Hall of Fame records (docs/design/hall-records.md)
	[[nodiscard]] CapsuleMenus &capsules() { return capsules_; }  // 169's Ball Capsules (docs/design/ball-capsules.md)
	[[nodiscard]] ScratchMenu &scratch() { return scratch_; }  // 738's scratch cards (Game::closeScratchCards)
	// 278's contest record while open, and once closed (Game::closeContestRecord).
	[[nodiscard]] bool contestRecordOpen() const { return recordPicture_.has_value(); }
	[[nodiscard]] bool takeContestRecordClosed() { return std::exchange(recordClosed_, false); }
	[[nodiscard]] std::optional<std::optional<std::pair<std::uint8_t, std::uint8_t>>> takeGeonetEnded() {
		return std::exchange(geonetEnded_, std::nullopt);
	}
	// 376's bag closed since the last call, with the item picked or 0 for none (pocket-screen.md, Picking for a
	// script): the caller closes the script's screen (Game::closeBagPick).
	[[nodiscard]] std::optional<std::uint16_t> takeBagPick() { return std::exchange(bagPicked_, std::nullopt); }
	[[nodiscard]] const std::optional<TownMap> &townMap() const { return townMap_; }
	// Save was chosen since the last call: the caller starts kSaveScript, and the menu has closed.
	[[nodiscard]] bool takeSave() { return std::exchange(saveChosen_, false); }
	// The bag's screen while it is open (pocket-screen.md).
	[[nodiscard]] const std::optional<PocketScreen> &pockets() const { return pockets_; }
	// The item menu while it is open over the bag (pocket-screen.md, The item menu).
	[[nodiscard]] const std::optional<ItemMenu> &itemMenu() const { return itemMenu_; }
	// USE or WALK chosen on an item since the last call: the caller checks the use and answers with answerItemUse.
	[[nodiscard]] std::optional<std::uint16_t> takeItemUse() { return std::exchange(itemUse_, std::nullopt); }
	// Allowed closes every menu, the caller then making the use; otherwise the bag stays open, showing `refusal`
	// (bank, entry of pl_msg.narc, its buffer 0 the player's name) in its description box until Confirm or Cancel,
	// which play kPocketChoiceSound unless `quiet`.
	void answerItemUse(bool allowed, std::optional<std::pair<std::uint16_t, std::uint16_t>> refusal = {},
					   bool quiet = false);
	// The bag's USE on a repel, as play answers it (field-menus.md, Repel): `used` plays kRepelSound and shows bank 7's
	// entry 61 (the player used the item), and closing it uses one up (takeUsedUp); otherwise entry 62 (one still
	// works). The bag stays open; closing either message plays no sound.
	void answerRepel(bool used);
	static constexpr std::uint16_t kRepelSound = 0x600;
	// The item a closed message used up since the last call: the caller takes one out (Game::throwAway).
	[[nodiscard]] std::optional<std::uint16_t> takeUsedUp() { return std::exchange(usedUp_, std::nullopt); }
	// TRASH while it is open over the bag.
	[[nodiscard]] const std::optional<Trash> &trash() const { return trash_; }
	// The item and count TRASH threw away since the last call: the caller takes them out (Game::throwAway).
	[[nodiscard]] std::optional<std::pair<std::uint16_t, std::uint16_t>> takeTrash() {
		return std::exchange(thrown_, std::nullopt);
	}
	// GIVE while the party screen is open for it (field-menus.md, Giving an item).
	[[nodiscard]] const std::optional<Give> &give() const { return give_; }
	// The member and the item GIVE gave since the last call: the caller makes the exchange (Game::giveItem).
	[[nodiscard]] std::optional<std::pair<std::uint8_t, std::uint16_t>> takeGive() { return std::exchange(given_, {}); }
	// USE on medicine while the party screen is open for it (field-menus.md, Medicine).
	[[nodiscard]] const std::optional<Medicine> &medicine() const { return medicine_; }
	[[nodiscard]] std::optional<MedicineUsed> takeMedicine() { return std::exchange(medicineUsed_, {}); }  // used now
	void answerLevel(const sim::battle::Battler &after, const rom::Result<LevelMoves> &moves);  // Level, LevelMove
	// USE on a TM or HM: the bag's questions, then the party screen (field-menus.md, TMs and HMs).
	[[nodiscard]] const std::optional<Teach> &teach() const { return teach_; }
	// The move taught since the last call: the caller writes it (Game::teachMachine).
	[[nodiscard]] std::optional<Taught> takeTaught() { return std::exchange(taught_, std::nullopt); }
	// REGISTER or DESELECT chosen since the last call: the item the Y button is to use, 0 for none.
	[[nodiscard]] std::optional<std::uint16_t> takeRegister() { return std::exchange(register_, std::nullopt); }
	// The Pokédex's screen while it is open (pokedex-screen.md), and the entry page shown on it.
	[[nodiscard]] const std::optional<DexScreen> &dex() const { return dex_; }
	[[nodiscard]] const std::optional<DexEntry> &dexEntry() const { return dexEntry_; }
	[[nodiscard]] const std::optional<DexArea> &dexArea() const { return dexArea_; }
	[[nodiscard]] const std::optional<DexSize> &dexSize() const { return dexSize_; }
	[[nodiscard]] const std::optional<DexWeight> &dexWeight() const { return dexWeight_; }
	[[nodiscard]] const std::optional<DexForms> &dexForms() const { return dexForms_; }
	// The trainer card while it is open (trainer-card.md).
	[[nodiscard]] const std::optional<CardScreen> &card() const { return card_; }
	// The options screen while it is open (options.md), and the word it closed with, once.
	[[nodiscard]] const std::optional<OptionsScreen> &optionsScreen() const { return options_; }
	// The Options screen's hint for the controls screen, in plain letters (controls.md); empty, the screen is the game's.
	void setControlsHint(std::string_view hint);
	// Whether the Options screen asked for the controls screen since the last call.
	[[nodiscard]] bool takeControlsAsked();
	// Where a script's menu was last drawn, for the mouse (pointing_script.h).
	[[nodiscard]] ScriptMenuPlace scriptMenuPlace() const { return {scriptMenuAt_, scriptMenuExtent_, listTop_}; }
	[[nodiscard]] std::optional<std::uint16_t> takeOptions() { return std::exchange(optionsChosen_, std::nullopt); }
	// Whether a screen that closed the field (the bag, the party, the Pokédex, the trainer card, the options) closed
	// since the last call: the field starts again (Game::fieldStarted).
	[[nodiscard]] bool takeFieldBack() { return std::exchange(fieldBack_, false); }
	// Whether the field menu opened for 60's ask (Command 60), for stepMenusInPlay to clear it.
	[[nodiscard]] bool takeMenuAfter() { return std::exchange(menuAfter_, false); }
	// 187's or 625's naming screen while it is open (script-commands/100-199.md, Command 187), and the name it closed
	// with, once: the caller answers the script (Game::nameMember).
	[[nodiscard]] const std::optional<NamingScreen> &naming() const { return naming_; }
	[[nodiscard]] std::optional<std::vector<std::uint16_t>> takeName() { return std::exchange(named_, std::nullopt); }
	// 541's group name, once its naming screen closed (field-menus.md, The group name): the caller answers the script
	// (Game::nameGroup).
	[[nodiscard]] std::optional<std::vector<std::uint16_t>> takeGroupName() { return std::exchange(groupNamed_, {}); }
	// 782's phrase screen while it is open (field-menus.md, The phrase screen), and how it closed, once: CONFIRM's
	// phrase, or none for a quit. The caller answers the script (Game::closePhrase).
	[[nodiscard]] const std::optional<PhraseScreen> &phrase() const { return phrase_; }
	[[nodiscard]] std::optional<std::optional<std::array<std::uint16_t, 4>>> takePhrase() {
		return std::exchange(phraseEnded_, std::nullopt);
	}
	// 299's autograph screen while it is open (field-menus.md, The autograph screen), and its canvas once YES closed
	// it. The caller answers the script (Game::closeAutograph).
	[[nodiscard]] const std::optional<AutographScreen> &autograph() const { return autograph_; }
	[[nodiscard]] std::optional<AutographCanvas> takeAutograph() { return std::exchange(autographEnded_, {}); }
	// 428's hatch scene while it is open (field-menus.md, The hatch scene), the cry its last step started, and how it
	// closed, once: the nickname the naming screen gave after YES, empty for NO or no letters. The caller answers the
	// script (Game::closeHatch).
	[[nodiscard]] const std::optional<HatchScreen> &hatch() const { return hatch_; }
	[[nodiscard]] std::optional<std::uint16_t> hatchCry() const { return hatchCry_; }
	[[nodiscard]] std::optional<std::vector<std::uint16_t>> takeHatch() { return std::exchange(hatchEnded_, {}); }
	// 548's move-learning screen while it is open (field-menus.md, The move-learning screen), and how it closed, once:
	// the move and the slot it was written to, or none. The caller answers the script (Game::closeMoveLearn).
	[[nodiscard]] const std::optional<MoveLearnScreen> &moveLearn() const { return learn_; }
	// 257's contest screen while it is open (docs/design/contest.md, The screens), and how the player played the stage
	// once it closed. The caller answers the script (Game::closeContestStage).
	[[nodiscard]] const std::optional<ContestScreen> &contest() const { return contest_; }
	[[nodiscard]] std::optional<ContestPlayed> takeContest() { return std::exchange(contestEnded_, std::nullopt); }
	[[nodiscard]] std::optional<std::optional<MoveLearnt>> takeMoveLearn() {
		return std::exchange(learnEnded_, std::nullopt);
	}
	// 171's box screen while it is open (docs/design/boxes.md, Play), what it asks, once, and whether it has closed,
	// once. The caller runs the request and answers it with what the boxes then hold, and closes the script's screen
	// (Game::boxAsk, Game::closeBoxes).
	[[nodiscard]] const std::optional<BoxScreen> &boxes() const { return boxes_; }
	[[nodiscard]] std::optional<BoxRequest> takeBoxRequest() { return boxes_ ? boxes_->request() : std::nullopt; }
	void answerBoxes(std::optional<sim::boxes::Refusal> refused, BoxesShown now) {
		if (boxes_) {
			boxes_->answer(refused, std::move(now));
		}
	}
	[[nodiscard]] bool takeBoxesEnded() { return std::exchange(boxesEnded_, false); }
	// 176's Hall of Fame scene while the game clear shows it (field-menus.md, The Hall of Fame), the cry its last step
	// started, and whether it has ended. The credits follow it (The credits), and then the reset to the title.
	[[nodiscard]] const std::optional<FameScreen> &fame() const { return fame_; }
	[[nodiscard]] const std::optional<CreditsScreen> &credits() const { return credits_; }
	// The save's screen between them (The game clear's save): no music plays while it shows.
	[[nodiscard]] const std::optional<ClearSaveScreen> &clearSave() const { return clearSave_; }
	[[nodiscard]] std::optional<std::uint16_t> fameCry() const { return fame_ ? fame_->cry() : std::nullopt; }
	[[nodiscard]] std::optional<std::uint16_t> hallCry() const { return hall_.screen.cry(); }  // 177's, of its last step
	[[nodiscard]] bool fameEnded() const { return fameEnded_; }
	// The credits have ended: the game resets to the title (The credits).
	[[nodiscard]] bool creditsEnded() const { return creditsEnded_; }
	// A letter typed on the PC's keyboard, for the naming screen if it is open.
	void type(std::uint16_t code);
	void pictureEnded();
	void forget();

private:
	// Entry `at.second` of bank `at.first`, none where it does not read.
	std::optional<formats::Message> messageOf(std::pair<std::uint16_t, std::uint16_t> at) const;
	FieldMenus(const fs::Tree &tree, formats::Font font, MenuArt menu, MenuArt list, BoardArt board, MessageArt text,
			   std::vector<std::uint16_t> yes, std::vector<std::uint16_t> no, std::vector<formats::Message> entries,
			   std::vector<std::uint16_t> playerName, PartyArt partyArt, std::vector<formats::Message> species,
			   PocketArt pocketArt, const sim::battle::Data *data)
		: tree_(&tree), font_(std::move(font)), menu_(std::move(menu)), list_(std::move(list)), board_(std::move(board)),
		  text_(std::move(text)), yes_(std::move(yes)), no_(std::move(no)), entries_(std::move(entries)),
		  playerName_(std::move(playerName)), partyArt_(std::move(partyArt)), species_(std::move(species)),
		  data_(data), pocketArt_(std::move(pocketArt)) {}
	void openItemMenu(const Game &game, std::uint16_t item);
	void stepItemMenuInBag(const input::Actions &pressed);
	void stepTrashInBag(const input::Actions &pressed);
	// Our keys on the party screen (O49): Up and Left go back through the members and CANCEL, Down and Right on. Returns
	// whether the step goes back (B, or A on CANCEL), and whether it picks the member at the cursor.
	std::pair<bool, bool> stepPartyCursor(std::size_t members, const input::Actions &pressed);
	void openGive(std::uint16_t item);
	void stepGiveInParty(const Game &game, const input::Actions &pressed);
	void openMedicine(std::uint16_t item);
	void giveMedicine(const sim::battle::Battler &before, std::uint8_t member);
	void levelGoesOn(std::optional<MedicineEnd> end, const sim::battle::Battler &b);
	std::optional<MedicineEnd> stepAsh(const std::vector<sim::battle::Battler> &party, const input::Actions &pressed);
	void stepMedicineInParty(const std::vector<sim::battle::Battler> &party, const input::Actions &pressed);
	void startTeach(std::uint16_t item, std::uint16_t move);
	TeachPick teachPick(const sim::battle::Battler &b, std::uint8_t member) const;
	void stepTeachInMenus(const std::vector<sim::battle::Battler> &party, const input::Actions &pressed);
	rom::Result<render::Picture> boardOf(const script::Board &board, const MessageBox &box);
	rom::Result<void> keep(render::Renderer &renderer, std::shared_ptr<const render::Texture> &texture,
						   const render::Picture &picture);

	const fs::Tree *tree_;
	formats::Font font_;
	MenuArt menu_, list_;
	BoardArt board_;
	MessageArt text_;
	std::vector<std::uint16_t> yes_, no_;
	std::vector<formats::Message> entries_;  // bank 367
	std::vector<std::uint16_t> playerName_;
	std::optional<FieldMenu> open_;
	bool saveChosen_ = false;
	// The save script's window (field-menus.md, Save): banks 534 and 433, each zone's place byte, what it shows now.
	std::vector<formats::Message> saveInfoBank_, placeNames_;
	std::vector<std::uint8_t> places_;
	std::optional<SaveInfo> saveShown_, saveInfoDrawn_;
	std::shared_ptr<const render::Texture> saveInfoTexture_;
	SaveInfo saveInfoOf(const Game &game) const;
	// The money box: bank 543, the box and the money it shows, read as 114 opens it and as 116 asks again.
	std::vector<formats::Message> moneyBank_;
	std::optional<std::pair<script::ScriptState::MoneyBox, std::uint32_t>> moneyShown_, moneyDrawn_;
	std::shared_ptr<const render::Texture> moneyTexture_;
	// The floor box: bank 361's entry 15, and the box with the floor it shows, taken as 285 opens it.
	std::vector<std::uint16_t> floorTitle_;
	std::optional<std::pair<script::FloorBox, std::vector<std::uint16_t>>> floorShown_, floorDrawn_;
	std::shared_ptr<const render::Texture> floorTexture_;
	std::vector<std::uint16_t> sounds_;
	FieldEntry last_ = FieldEntry::Pokemon;  // the entry chosen last, where the cursor starts
	std::optional<FieldMenu> menuDrawn_;
	FieldMenuPose menuPose_;
	PartyArt partyArt_;
	std::vector<formats::Message> species_;  // bank 412, the species' names
	const sim::battle::Data *data_;
	std::optional<std::uint8_t> partyCursor_;
	bool picking_ = false;                                    // the party screen is 677's
	std::optional<std::optional<std::uint8_t>> partyPick_;  // 677's answer, until stepMenusInPlay takes it
	bool partySummary_ = false;                             // with partyPick_: 404's SUMMARY
	std::optional<MemberMenu> memberMenu_, memberDrawn_;
	std::optional<MemberShown> membersDrawn_;
	std::optional<PartySwitch> switch_;
	std::optional<MemberTake> take_;
	std::optional<std::uint8_t> bagFor_;  // the open bag is ITEM's GIVE for this member
	MemberAsks memberAsks_;
	void startMemberTake(const Game &game, std::uint8_t member);
	void giveFromMember(const Game &game, std::uint16_t item);  // the bag's item for bagFor_
	bool readItemMenuParts(), readGiveParts();  // itemMenuArt_, and giveArt_ too; false where the ROM refuses them
	bool stepMemberMenu(const Game &game, const input::Actions &pressed);  // and SWITCH; whether they had the frame
	MemberArt memberArt_;
	std::optional<ContestArt> contestArt_;  // read as 404's screen is first drawn
	std::optional<ContestMenu> contestMenu_;
	std::optional<std::optional<ContestMenu>> contestDrawn_;  // the menu the party's picture was drawn with
	std::optional<ContestMenu> contestWindowDrawn_;           // the menu in memberTexture_
	std::optional<TeamOpen> team_, teamDrawn_;  // teamDrawn_: as the party's picture was drawn
	std::optional<TeamMenu> teamWindowDrawn_;   // the menu in memberTexture_
	std::optional<TeamArt> teamArt_;            // read as 477's screen is first drawn
	std::optional<std::optional<std::vector<std::uint8_t>>> teamPick_;  // its answer, until stepMenusInPlay takes it
	std::optional<std::pair<sim::PartyUse, std::uint8_t>> picked_;
	std::vector<formats::Message> moveNames_;  // bank 648
	std::shared_ptr<const render::Texture> memberTexture_;
	std::vector<std::optional<PartyMemberShown>> members_;  // the party as the last step saw it
	std::uint32_t partyFrames_ = 0;  // since the party screen opened
	std::map<std::uint16_t, std::optional<PartyIcon>> icons_;  // by species; none where none is read
	std::optional<std::tuple<std::uint8_t, std::vector<std::optional<PartyMemberShown>>, std::array<std::uint8_t, 6>,
							 std::optional<Give>, std::optional<Medicine>, std::optional<Teach>>>
		partyDrawn_;
	std::shared_ptr<const render::Texture> partyTexture_;
	PocketArt pocketArt_;
	std::optional<PocketScreen> pockets_;
	PocketMemory pocketMemory_;  // kept between openings while play runs, as the game keeps it
	sim::bag::Bag bag_;          // the bag as the last step saw it
	std::map<std::optional<std::uint16_t>, std::optional<ItemIcon>> itemIcons_;  // by item; none where none is read
	std::optional<std::tuple<PocketMemory, sim::bag::Bag, std::optional<ItemMenu>, bool, std::optional<Trash>,
						   std::optional<Teach>>>
		pocketsDrawn_;
	std::optional<ItemMenu> itemMenu_;
	std::optional<ItemMenuArt> itemMenuArt_;  // read when the item menu first opens
	std::optional<FieldMenuSprites> menuSprites_;  // read when the field menu first opens
	std::optional<std::uint16_t> itemUse_, register_;
	std::optional<std::uint16_t> usedItem_;  // the last USE handed out, until answered
	std::optional<Trash> trash_;
	std::optional<std::pair<std::uint16_t, std::uint16_t>> thrown_;
	std::optional<Give> give_;
	std::optional<GiveArt> giveArt_;  // read when GIVE first opens
	std::optional<std::pair<std::uint8_t, std::uint16_t>> given_;
	std::optional<Medicine> medicine_;
	std::optional<MedicineArt> medicineArt_;  // read when USE on medicine first opens
	std::optional<MedicineUsed> medicineUsed_;
	std::vector<std::array<std::uint8_t, sim::medicine::kMoves>> basePps_;  // each member's moves', as the last step saw them
	std::optional<Teach> teach_;
	std::optional<MachineArt> machineArt_;  // read when USE on a TM or HM first opens
	std::optional<Taught> taught_;
	sim::machine::Table machines_{};                          // the machines' moves
	std::vector<std::optional<sim::machine::Fit>> teachFits_;  // each member's label, as the last step saw it
	std::uint8_t letterFrames_ = 1;  // the player's text speed, as the last step saw it
	std::optional<BagMessage> bagMessage_;
	std::optional<std::uint16_t> usedUp_;
	std::shared_ptr<const render::Texture> pocketTexture_;
	DexArt dexArt_;
	DexEntryArt dexPage_;
	std::optional<DexScreen> dex_;
	std::optional<DexEntry> dexEntry_;
	std::optional<rom::Error> dexError_;  // reading the entry page failed; overlays() returns it
	rom::Result<DexEntry> dexEntryOf(const DexScreen &screen) const;
	DexAreaArt dexAreaArt_;
	std::optional<DexArea> dexArea_;
	DexSizeArt dexSizeArt_;
	std::optional<DexSize> dexSize_;
	DexWeightArt dexWeightArt_;
	DexCryArt dexCryArt_;
	std::optional<DexWeight> dexWeight_;
	DexFormsArt dexFormsArt_;
	std::optional<DexForms> dexForms_;
	rom::Result<formats::SpeciesRecord> speciesOf(std::uint16_t species) const;
	rom::Result<DexForms> dexFormsOf(std::uint16_t species) const;
	std::map<std::uint16_t, std::optional<assets::PokemonSprite>> dexBacks_;  // by species, as dexSprites_
	const assets::PokemonSprite *dexBack(std::uint16_t species);
	std::array<std::optional<formats::Image>, 2> dexTrainers_;  // the boy's and the girl's front pictures
	std::map<std::uint16_t, std::optional<formats::Image>> dexSprites_;  // by species; none where the ROM gives none
	const formats::Image *dexSprite(std::uint16_t species);
	// What the Pokédex's drawn picture shows: the row, the page and the area page's blink.
	struct DexShown {
		std::uint16_t cursor = 0;
		bool entry = false, area = false, cry = false, size = false, weight = false, forms = false;
		std::size_t form = 0;
		std::uint8_t blend = 0;
		bool lit = false, marked = false;
		DexBalance balance;
		bool operator==(const DexShown &) const = default;
	};
	std::optional<DexShown> dexDrawn_;
	std::shared_ptr<const render::Texture> dexTexture_;
	OptionsArt optionsArt_;
	std::optional<OptionsScreen> options_;
	std::vector<std::uint16_t> controlsHint_;
	bool controlsAsked_ = false;
	NamingArt namingArt_;
	PhraseArt phraseArt_;
	std::optional<PhraseScreen> phrase_;
	PhraseChoices phraseChoices_;
	std::optional<std::optional<std::array<std::uint16_t, 4>>> phraseEnded_;
	std::optional<PhraseView> phraseDrawn_;
	std::shared_ptr<const render::Texture> phraseTexture_;
	std::optional<AutographArt> autographArt_;  // read as 299 opens, in the options' frame style
	std::optional<AutographScreen> autograph_;
	std::optional<AutographCanvas> autographEnded_;
	std::optional<AutographScreen> autographDrawn_;
	std::shared_ptr<const render::Texture> autographTexture_;
	std::optional<rom::Error> autographError_;
	// 428's scene: its art, read as it first opens; the Pokémon's sprite and species; whether YES opened the naming
	// screen for it.
	// step's phases, in order.
	bool stepTownMapOpen(const input::Actions &pressed, const input::Actions &held);
	// 170's map, opened over the field as the script asks.
	void openTownMapView(const Game &game);
	// 517's Geonet (field_menu_geonet.cpp): opened when the script's screen is, stepped while it is open.
	void openGeonet(const Game &game);
	rom::Result<GeonetScreen> readGeonet(const Game &game);
	bool stepGeonet(const input::Actions &pressed, const input::Actions &held);
	// 278's contest record (field_menu_record.cpp), closed by A or B, and 763's scene (field_menu_legend.cpp).
	void openContestRecord(const Game &game);
	bool stepContestRecord(const input::Actions &pressed);
	[[nodiscard]] rom::Result<void> legendOverlay(render::Renderer &renderer, const script::LegendRun &run,
												  const MessageBox &box);
	// 376's bag, opened over the field on one pocket as the script asks; and a pick in it.
	void openBagPick(const Game &game);
	void pickInBag(std::uint16_t item);
	void takeParty(const Game &game);
	void openScreens(const Game &game);
	bool stepScreens(const Game &game, const input::Actions &pressed, const input::Actions &held);
	bool stepPartyAndBag(const Game &game, const input::Actions &pressed);
	// 477's team pick (field_menu_team.cpp): opened as the script asks, then a frame of it while it is open.
	void openTeam(const Game &game);
	bool stepTeam(const Game &game, const input::Actions &pressed);
	void takeBoxes(const Game &game);
	bool stepFieldMenuOpen(const Game &game, const input::Actions &pressed);
	rom::Result<void> openHatch(const Game &game);
	rom::Result<void> openMoveLearn(const Game &game);
	rom::Result<void> openBoxes(const Game &game);
	void openContest(const Game &game);
	bool stepContest(const input::Actions &pressed);
	rom::Result<bool> contestOverlay(render::Renderer &renderer);
	rom::Result<void> openFame(const Game &game);
	rom::Result<void> openCredits(const Game &game);
	rom::Result<void> openClearSave(const Game &game);
	std::optional<FameArt> fameArt_;
	std::optional<FameScreen> fame_;
	std::vector<std::optional<assets::PokemonSprite>> fameSprites_;
	std::optional<formats::Image> fameTrainer_;
	bool fameEnded_ = false;
	std::shared_ptr<const render::Texture> fameTexture_;
	std::optional<rom::Error> fameError_;
	std::optional<ClearSaveArt> clearSaveArt_;
	std::optional<ClearSaveScreen> clearSave_;
	std::optional<ClearSaveShot> clearSaveDrawn_;
	std::optional<CreditsArt> creditsArt_;
	std::optional<CreditsScreen> credits_;
	CreditsLayers creditsLayers_;
	std::optional<CreditsShot> creditsDrawn_;  // the credits' frame last drawn
	bool creditsEnded_ = false;
	std::optional<HatchArt> hatchArt_;
	std::optional<HatchScreen> hatch_;
	std::optional<assets::PokemonSprite> hatchSprite_;
	std::uint16_t hatchSpecies_ = 0;
	bool hatchNaming_ = false;
	std::optional<std::uint16_t> hatchCry_;
	std::optional<std::vector<std::uint16_t>> hatchEnded_;
	std::shared_ptr<const render::Texture> hatchTexture_;
	std::optional<rom::Error> hatchError_;
	std::optional<MoveLearnArt> learnArt_;
	std::optional<ContestScreen> contest_;
	std::optional<ContestPlayed> contestEnded_;
	std::optional<rom::Error> contestError_;
	ContestLook contestLook_;
	std::shared_ptr<const render::Texture> contestTexture_;
	std::optional<MoveLearnScreen> learn_;
	std::vector<formats::move::Move> learnMoves_;  // the moves' battle data, copied as the screen opens
	std::optional<std::optional<MoveLearnt>> learnEnded_;
	std::shared_ptr<const render::Texture> learnTexture_;
	std::optional<rom::Error> learnError_;
	std::optional<BoxScreen> boxes_;
	std::vector<formats::Message> boxLabels_, boxMessages_, boxNatures_;  // banks 18, 19 and 202, read on first open
	std::shared_ptr<const render::Texture> boxTexture_;
	bool boxesEnded_ = false;
	std::optional<rom::Error> boxError_;
	// The species' party icon, read once; none for eggs and forms (O49).
	const PartyIcon *iconOf(std::uint16_t species);
	// 187's screen with the member's icon and gender sign, faded (naming_screen.h).
	render::Picture namingShown(const NamingScreen &screen, NamingFadeOut levels);
	std::optional<NamingScreen> naming_;
	std::uint32_t namingFrames_ = 0;  // since 187 opened it
	// The screen after OK while it fades out, and the frames since OK (naming_screen.h, kNamingClosing).
	std::optional<NamingScreen> namingClosing_;
	std::uint32_t closingFrames_ = 0;
	std::uint16_t namingSpecies_ = 0;     // the member's, for its icon
	bool namingStone_ = false;            // 625's screen, for the stone's word, not a member's
	std::optional<bool> namingFemale_;    // the member's gender sign; none: no sign
	std::optional<std::tuple<NamingScreen, NamingFadeOut>> namingDrawn_;  // the screen and its two levels
	MessageBuffers namingBuffers_;  // buffer 0: the member's species name, for the prompt
	std::optional<std::vector<std::uint16_t>> named_;
	bool namingGroup_ = false;  // the open naming screen is 541's, for the group's name
	void openGroupName(const Game &game);
	std::optional<std::vector<std::uint16_t>> groupNamed_;
	std::shared_ptr<const render::Texture> namingTexture_;
	std::optional<std::uint16_t> optionsChosen_;  // the word YES kept, until stepMenusInPlay takes it
	bool fieldBack_ = false;  // a screen that closed the field closed, until stepMenusInPlay takes it
	input::Pointer pointer_;  // this step's mouse
	bool menuAfter_ = false;  // the field menu opened for 60's ask, until stepMenusInPlay takes it
	std::optional<OptionsScreen> optionsDrawn_;
	std::shared_ptr<const render::Texture> optionsTexture_;
	CardArt cardArt_;
	std::optional<CardScreen> card_;
	std::optional<rom::Error> cardError_;  // building the card failed; overlays() returns it
	// What the trainer card's drawn picture shows: the side, the turn's scale, the colon, the play time, and the badge
	// case with its lid and the shines' frame.
	struct CardShown {
		bool back = false;
		std::int32_t scale = 0;
		bool colon = false;
		std::uint16_t hours = 0;
		std::uint8_t minutes = 0;
		bool showCase = false;
		std::uint8_t lid = 0;
		std::uint32_t frames = 0;
		bool operator==(const CardShown &) const = default;
	};
	std::optional<CardShown> cardDrawn_;
	std::shared_ptr<const render::Texture> cardTexture_;
	// Fly's town map: its tables and pictures, the question (bank 615 entry 0), the menus it hid, and what it chose.
	rom::Result<void> scratchOverlay(render::Renderer &renderer), mailboxOverlay(render::Renderer &renderer);
	rom::Result<void> hallOverlay(render::Renderer &renderer), capsulesOverlay(render::Renderer &renderer), letterOverlay(render::Renderer &renderer), mailBlack(render::Renderer &renderer, std::uint8_t black);
	void writeLetter(const Game &game, std::uint8_t member, std::uint16_t paper), endGive(std::uint8_t papers);
	void readLetter(formats::Mail mail, LetterFrom from), checkPaper(std::uint16_t item);
	bool stepLetter(const Game &game, const input::Actions &pressed), stepHall(const Game &game, const input::Actions &pressed);
	bool stepCapsules(const Game &game, const input::Actions &pressed, const input::Actions &held);
	void mailOfMember(const Game &game, std::uint8_t member, MemberItem row), stepTakeLetter(const Game &game, const input::Actions &pressed);
	rom::Result<void> menuOverlays(render::Renderer &renderer, const script::ScriptState &scripts, const MessageBox &box);
	TownMapData mapData_;
	TownMapArt mapArt_;
	std::vector<std::uint16_t> flyQuestion_;
	std::optional<TownMap> townMap_;
	std::uint8_t flier_ = 0;
	bool viewing_ = false, townMapViewed_ = false;  // 170's map: open, A choosing nothing; closed, until taken
	std::optional<GeonetArt> geonetArt_;
	std::optional<GeonetScreen> geonet_;
	std::optional<std::pair<std::uint8_t, std::uint8_t>> geonetRegistered_;
	std::optional<std::optional<std::pair<std::uint8_t, std::uint8_t>>> geonetEnded_;  // until stepMenusInPlay takes it
	std::shared_ptr<const render::Texture> geonetTexture_, scratchTexture_;
	ScratchMenu scratch_;
	HallMenus hall_;
	CapsuleMenus capsules_;
	MailboxMenu mailbox_;
	LetterMenus mail_;
	std::optional<render::Picture> recordPicture_;
	bool recordClosed_ = false;  // until stepMenusInPlay takes them
	std::shared_ptr<const render::Texture> recordTexture_, legendTexture_;
	LegendClock legendClock_;  // of 763's scene, begun anew when it opens
	std::optional<script::Screen> bagPick_;     // the open bag is 376's, for this screen
	std::optional<std::uint16_t> bagPicked_;    // 376's bag closed with this item, until stepMenusInPlay takes it
	std::vector<sim::Location> flyTowns_;
	std::optional<std::pair<std::uint8_t, sim::Location>> flight_;
	std::optional<std::tuple<std::uint8_t, std::uint8_t, std::optional<std::uint8_t>, bool, std::size_t>> mapDrawn_;
	std::optional<std::uint16_t> irisDrawn_;
	std::optional<std::uint8_t> coverDrawn_;
	std::shared_ptr<const render::Texture> mapTexture_, irisTexture_, coverTexture_;
	std::shared_ptr<const render::Texture> menuTexture_, noticeTexture_;
	std::optional<std::uint8_t> yesNoDrawn_;
	// A script's menu (field-menus.md, Script menus): its options' banks as read, the list's top row, and what the
	// picture shows.
	rom::Result<render::Picture> scriptMenuOf(const script::Menu &menu, const MessageBuffers &buffers);
	std::map<std::uint16_t, std::vector<formats::Message>> menuBanks_;
	// A message bank for script menus, read once.
	[[nodiscard]] rom::Result<const std::vector<formats::Message> *> menuBank(std::uint16_t number);
	std::size_t listTop_ = 0;
	std::optional<std::tuple<script::Menu, std::size_t, MessageBuffers>> scriptMenuDrawn_;
	std::shared_ptr<const render::Texture> scriptMenu_;
	// 748's window of a move's costs, as last drawn.
	std::optional<script::ScriptState::TutorCosts> tutorCostsDrawn_;
	std::shared_ptr<const render::Texture> tutorCosts_;
	[[nodiscard]] rom::Result<render::Picture> tutorCostsOf(const std::array<std::uint8_t, kTutorShards> &costs);
	std::array<std::int32_t, 2> scriptMenuAt_{};
	render::Extent scriptMenuExtent_{};
	std::optional<std::pair<script::Board, MessageBox>> boardDrawn_;
	std::optional<std::pair<bool, std::uint8_t>> fadeDrawn_;
	std::shared_ptr<const render::Texture> yesNo_, boardTexture_, fadeTexture_, whiteTexture_, blackTexture_, warpTexture_;
	std::optional<std::uint8_t> whiteDrawn_, blackDrawn_;  // the party use's fades (Game::useFade)
	std::optional<sim::Cover> warpDrawn_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::vector<PlayDrawing::Overlay> overlays_;
};

// One frame of the field's menus in play: the menus' step, then what they hand on made in the game: Save's script,
// a field move after the game's check (Fly through the town map), and Fly's chosen town. Returns whether the menus
// had the frame; what failed is in `errors`, the frame going on.
bool stepMenusInPlay(FieldMenus &menus, Game &game, const input::Actions &pressed, const input::Actions &held,
					 std::vector<std::string> &errors, const input::Pointer &pointer = {});

}  // namespace pt::apps
