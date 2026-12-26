// The field menus' overlays: what each open menu or screen draws over the field.

#include "apps/field_menu.h"

#include "apps/battle_screen.h"
#include "apps/menu_draw.h"
#include "script/interview.h"
#include "sim/eggs.h"
#include "assets/battle_art.h"
#include "formats/encounters.h"
#include "formats/species.h"

#include <algorithm>
#include <bit>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace pt::apps {

namespace {

// Character codes (text.md, Characters).
constexpr std::uint16_t kCapitalA = 0x12B, kSpace = 0x1DE;

using rom::Error;
using rom::Result;

}  // namespace

rom::Result<void> FieldMenus::keep(render::Renderer &renderer, std::shared_ptr<const render::Texture> &texture,
								   const render::Picture &picture) {
	auto made = renderer.makeTexture(picture, {render::Filter::Nearest, true});
	if (!made) {
		return std::unexpected(rom::Error{"a field menu's picture: " + made.error().message});
	}
	if (texture) {
		leaving_.push_back(std::move(texture));
	}
	texture = std::make_shared<const render::Texture>(std::move(*made));
	return {};
}

SaveInfo FieldMenus::saveInfoOf(const Game &game) const {
	SaveInfo info;
	const std::uint16_t zone = game.state().zone;
	if (zone < places_.size() && places_[zone] < placeNames_.size()) {
		info.place = characters(placeNames_[places_[zone]]);
	}
	info.player = playerName_;
	info.badges = static_cast<std::uint8_t>(std::popcount(game.wild().badges));
	if (const formats::Save *saved = game.startSave()) {
		info.hours = saved->playHours;
		info.minutes = saved->playMinutes;
	}
	return info;
}

rom::Result<std::span<const PlayDrawing::Overlay>> FieldMenus::overlays(render::Renderer &renderer,
																		const script::ScriptState &scripts,
																		const MessageBox &box, std::uint8_t white, std::uint8_t black,
																		const std::optional<sim::Cover> &warp) {
	overlays_.clear();
	const std::optional<TownMapCover> cover = townMap_ ? std::optional(townMapCover(*townMap_)) : std::nullopt;
	if (cover && cover->map) {
		const TownMap &m = *townMap_;
		const std::tuple<std::uint8_t, std::uint8_t, std::optional<std::uint8_t>, bool, std::size_t> key{
			m.x, m.z, m.selected, townMapFlash(m), townMapCursorCell(m)};
		if (mapDrawn_ != key || !mapTexture_) {
			std::vector<std::uint16_t> name;
			const std::uint16_t zone = townMapZone(mapData_, m.x, m.z);
			if (townMapBlock(mapData_, m) != nullptr && zone < places_.size() && places_[zone] < placeNames_.size()) {
				name = characters(placeNames_[places_[zone]]);
			}
			if (auto kept = keep(renderer, mapTexture_, townMapPicture(mapArt_, m, mapData_, font_, flyQuestion_, name));
				!kept) {
				return std::unexpected(kept.error());
			}
			mapDrawn_ = key;
		}
		overlays_.push_back({{0, 0}, {256, 192}, mapTexture_.get()});
		if (cover->radius) {
			if (irisDrawn_ != cover->radius || !irisTexture_) {
				if (auto kept = keep(renderer, irisTexture_, townMapIris(*cover->radius)); !kept) {
					return std::unexpected(kept.error());
				}
				irisDrawn_ = cover->radius;
			}
			overlays_.push_back({{0, 0}, {256, 192}, irisTexture_.get()});
		}
		return std::span<const PlayDrawing::Overlay>(overlays_);
	}
	if (auto under = menuOverlays(renderer, scripts, box); !under) {
		return std::unexpected(under.error());
	}
	if (auto letter = letterOverlay(renderer); !letter) {
		return std::unexpected(letter.error());
	}
	if (cover && cover->dark > 0) {
		if (coverDrawn_ != cover->dark || !coverTexture_) {
			if (auto kept = keep(renderer, coverTexture_, fadePicture(false, cover->dark)); !kept) {
				return std::unexpected(kept.error());
			}
			coverDrawn_ = cover->dark;
		}
		overlays_.push_back({{0, 0}, {256, 192}, coverTexture_.get()});
	}
	if (white > 0) {
		if (whiteDrawn_ != white || !whiteTexture_) {
			if (auto kept = keep(renderer, whiteTexture_, fadePicture(true, white)); !kept) {
				return std::unexpected(kept.error());
			}
			whiteDrawn_ = white;
		}
		overlays_.push_back({{0, 0}, {256, 192}, whiteTexture_.get()});
	}
	// The phrase screen has its own picture while the field under it is black (165).
	if (black > 0 && !phrase_) {
		if (blackDrawn_ != black || !blackTexture_) {
			if (auto kept = keep(renderer, blackTexture_, fadePicture(false, black)); !kept) {
				return std::unexpected(kept.error());
			}
			blackDrawn_ = black;
		}
		overlays_.push_back({{0, 0}, {256, 192}, blackTexture_.get()});
	}
	if (warp) {
		if (warpDrawn_ != warp || !warpTexture_) {
			if (auto kept = keep(renderer, warpTexture_, warpPicture(*warp)); !kept) {
				return std::unexpected(kept.error());
			}
			warpDrawn_ = warp;
		}
		overlays_.push_back({{0, 0}, {256, 192}, warpTexture_.get()});
	}
	return std::span<const PlayDrawing::Overlay>(overlays_);
}

rom::Result<void> FieldMenus::menuOverlays(render::Renderer &renderer, const script::ScriptState &scripts,
										   const MessageBox &box) {
	if (dexError_) {
		return std::unexpected(*std::exchange(dexError_, std::nullopt));
	}
	if (cardError_) {
		return std::unexpected(*std::exchange(cardError_, std::nullopt));
	}
	if (autographError_) {
		return std::unexpected(*std::exchange(autographError_, std::nullopt));
	}
	if (hatchError_) {
		return std::unexpected(*std::exchange(hatchError_, std::nullopt));
	}
	if (learnError_) {
		return std::unexpected(*std::exchange(learnError_, std::nullopt));
	}
	if (boxError_) {
		return std::unexpected(*std::exchange(boxError_, std::nullopt));
	}
	if (contestError_) {
		return std::unexpected(*std::exchange(contestError_, std::nullopt));
	}
	if (fameError_) {
		return std::unexpected(*std::exchange(fameError_, std::nullopt));
	}
	if ((fame_ && fameArt_) || fameEnded_) {
		// The scene changes most frames: drawn each one. The credits change every second frame (a pass), and their
		// backdrops are drawn whole once (CreditsLayers). After them, black.
		const std::optional<CreditsShot> shot =
			!fame_ && credits_ && creditsArt_ ? std::optional(credits_->shot()) : std::nullopt;
		if (clearSave_ && clearSaveArt_) {
			// Its picture changes every few frames: drawn when its shot does.
			const ClearSaveShot saving = clearSave_->shot();
			if (saving != clearSaveDrawn_ || !fameTexture_) {
				if (auto kept = keep(renderer, fameTexture_, clearSavePicture(*clearSaveArt_, font_, saving)); !kept) {
					return std::unexpected(kept.error());
				}
				clearSaveDrawn_ = saving;
				creditsDrawn_.reset();
			}
			overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, fameTexture_.get()});
			return {};
		}
		if (!shot || shot != creditsDrawn_ || !fameTexture_) {
			FameLook look{fameArt_ ? &*fameArt_ : nullptr, {}, fameTrainer_ ? &*fameTrainer_ : nullptr, &font_};
			for (const auto &sprite : fameSprites_) {
				look.pokemon.push_back(sprite ? &sprite->picture : nullptr);
			}
			const render::Picture shown = fame_  ? famePicture(look, *fame_)
										  : shot ? creditsPicture(*creditsArt_, font_, *shot, &creditsLayers_)
												 : blackScreen();
			if (auto kept = keep(renderer, fameTexture_, shown); !kept) {
				return std::unexpected(kept.error());
			}
			creditsDrawn_ = shot;
		}
		overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, fameTexture_.get()});
		return {};
	}
	if (auto drawn = contestOverlay(renderer); !drawn || *drawn) {
		return drawn ? Result<void>{} : std::unexpected(drawn.error());
	}
	if (boxes_) {
		const BoxLook look{&menu_, &font_, &species_, &boxLabels_, &boxMessages_, &moveNames_, &boxNatures_};
		if (auto kept = keep(renderer, boxTexture_, boxPicture(look, *boxes_)); !kept) {
			return std::unexpected(kept.error());
		}
		overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, boxTexture_.get()});
		return {};
	}
	if (learn_ && learnArt_ && !learn_->fieldShown()) {
		// Its picture changes most frames: drawn each one. Until it goes black the field shows.
		MoveLearnLook look{&*learnArt_, &font_, &font_, &text_, &menu_, yes_, no_, &learnMoves_};
		if (auto kept = keep(renderer, learnTexture_, moveLearnPicture(look, *learn_)); !kept) {
			return std::unexpected(kept.error());
		}
		overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, learnTexture_.get()});
		return {};
	}
	if (recordPicture_) {
		if (!recordTexture_) {
			if (auto kept = keep(renderer, recordTexture_, *recordPicture_); !kept) {
				return std::unexpected(kept.error());
			}
		}
		const render::Extent size = recordPicture_->extent;
		overlays_.push_back({{static_cast<float>(kRecordAt[0]), static_cast<float>(kRecordAt[1])},
							 {static_cast<float>(size.width), static_cast<float>(size.height)},
							 recordTexture_.get()});
		return {};
	}
	if (scripts.legend) {
		return legendOverlay(renderer, *scripts.legend, box);
	}
	legendClock_ = {};
	if (scratch_.screen()) {
		return scratchOverlay(renderer);
	}
	if (hall_.screen.isOpen()) {
		return hallOverlay(renderer);
	}
	if (capsules_.screen.isOpen()) {
		return capsulesOverlay(renderer);
	}
	if (mail_.screen.covers()) {
		return {};  // letterOverlay draws it
	}
	if (mailbox_.open() && !(mailbox_.rewriting() && give_)) {
		return mailboxOverlay(renderer);
	}
	if (geonet_ && geonetArt_) {
		const GeonetLook look{&*geonetArt_, &menu_, &text_, &font_, yes_, no_};
		if (auto kept = keep(renderer, geonetTexture_, geonetPicture(look, *geonet_)); !kept) {
			return std::unexpected(kept.error());
		}
		overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, geonetTexture_.get()});
		return {};
	}
	if (hatch_ && hatchArt_) {
		// Its picture changes most frames: drawn each one.
		const HatchLook look{&*hatchArt_, hatchSprite_ ? &*hatchSprite_ : nullptr, &font_, &text_, &menu_};
		if (auto kept = keep(renderer, hatchTexture_, hatchPicture(look, *hatch_)); !kept) {
			return std::unexpected(kept.error());
		}
		overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, hatchTexture_.get()});
		return {};
	}
	if (autograph_ && autographArt_) {
		if (autographDrawn_ != autograph_ || !autographTexture_) {
			render::Picture shown = autographBottom(*autographArt_, *autograph_);
			drawAutographPen(shown, *autographArt_, *autograph_);
			if (auto kept = keep(renderer, autographTexture_, shown); !kept) {
				return std::unexpected(kept.error());
			}
			autographDrawn_ = autograph_;
		}
		overlays_.push_back({{0, 0}, {256, 192}, autographTexture_.get()});
		return {};
	}
	if (phrase_) {
		if (phraseDrawn_ != phrase_->view || !phraseTexture_) {
			if (auto kept = keep(renderer, phraseTexture_, phraseTop(phraseArt_, phrase_->view)); !kept) {
				return std::unexpected(kept.error());
			}
			phraseDrawn_ = phrase_->view;
		}
		overlays_.push_back({{0, 0}, {256, 192}, phraseTexture_.get()});
		return {};
	}
	if (naming_ || namingClosing_) {
		const NamingScreen &screen = naming_ ? *naming_ : *namingClosing_;
		const std::uint8_t in = namingFadeIn(namingFrames_);
		const NamingFadeOut levels = naming_ ? NamingFadeOut{in, in} : namingFadeOut(closingFrames_);
		if (!namingDrawn_ || *namingDrawn_ != std::tuple(screen, levels) || !namingTexture_) {
			if (auto kept = keep(renderer, namingTexture_, namingShown(screen, levels)); !kept) {
				return std::unexpected(kept.error());
			}
			namingDrawn_ = std::tuple(screen, levels);
		}
		overlays_.push_back({{0, 0}, {256, 192}, namingTexture_.get()});
		return {};
	}
	if (options_) {
		if (optionsDrawn_ != options_ || !optionsTexture_) {
			if (auto kept = keep(renderer, optionsTexture_, optionsPicture(optionsArt_, *options_)); !kept) {
				return std::unexpected(kept.error());
			}
			optionsDrawn_ = options_;
		}
		overlays_.push_back({{0, 0}, {256, 192}, optionsTexture_.get()});
		return {};
	}
	if (card_) {
		const CardShown key{card_->back, cardFlipScale(card_->flip), card_->colon, card_->card.hours,
							card_->card.minutes, card_->showCase, card_->lid, card_->frames};
		if (cardDrawn_ != key || !cardTexture_) {
			if (auto kept = keep(renderer, cardTexture_,
								   card_->showCase ? badgeCasePicture(cardArt_, *card_) : cardPicture(cardArt_, *card_)); !kept) {
				return std::unexpected(kept.error());
			}
			cardDrawn_ = key;
		}
		overlays_.push_back({{0, 0}, {256, 192}, cardTexture_.get()});
		return {};
	}
	if (dex_) {
		const DexShown key{dex_->cursor,
						   dex_->entry,
						   dex_->area,
						   dex_->cry,
						   dex_->size,
						   dex_->weight,
						   dex_->forms,
						   dex_->form,
						   dexArea_ ? dexArea_->blend : std::uint8_t{0},
						   dexArea_ && dexArea_->lit,
						   dexArea_ && dexArea_->marked,
						   dexWeight_ ? dexBalanceAt(dexWeightArt_, *dexWeight_, dex_->weightFrames) : DexBalance{}};
		if (dexDrawn_ != key || !dexTexture_) {
			const auto &rows = dex_->listing.rows;
			const std::uint16_t species = dex_->cursor < rows.size() && rows[dex_->cursor]
											  ? dex_->listing.entries.at(*rows[dex_->cursor]).species
											  : 0;
			const formats::Image *sheet = dexSprite(species);
			const auto &trainer = dexTrainers_[dexSize_ && dexSize_->girl ? 1 : 0];
			const PartyIcon *icon = dexWeight_ ? iconOf(dexWeight_->species) : nullptr;
			const auto shownIcon = icon != nullptr
									   ? std::optional(dexIcon(partyArt_.iconCells, icon->tiles, partyArt_.iconColors, icon->row))
									   : std::nullopt;
			const assets::PokemonSprite *back = dexForms_ ? dexBack(species) : nullptr;
			const render::Picture picture =
				dexForms_ && dexEntry_ ? dexFormsPicture(dexArt_, dexPage_, dexFormsArt_, *dexForms_, dex_->form,
														 {sheet, back ? &back->picture : nullptr,
														  back ? std::int32_t{back->height} : 0})
				: dexWeight_ && dexEntry_ ? dexWeightPicture(dexArt_, dexPage_, dexWeightArt_, *dexWeight_, dex_->weightFrames,
														   shownIcon ? &*shownIcon : nullptr)
				: dexSize_ && dexEntry_ ? dexSizePicture(dexArt_, dexPage_, dexSizeArt_, *dexSize_, sheet,
													   trainer ? &*trainer : nullptr)
				: dex_->cry && dexEntry_ ? dexCryPicture(dexArt_, dexPage_, dexCryArt_, sheet)
				: dexArea_ && dexEntry_ ? dexAreaPicture(dexArt_, dexPage_, dexAreaArt_, *dexArea_, sheet)
				: dexEntry_			  ? dexEntryPicture(dexArt_, dexPage_, *dexEntry_, sheet)
									  : dexListPicture(dexArt_, *dex_, sheet);
			if (auto kept = keep(renderer, dexTexture_, picture); !kept) {
				return std::unexpected(kept.error());
			}
			dexDrawn_ = key;
		}
		overlays_.push_back({{0, 0}, {256, 192}, dexTexture_.get()});
		return {};
	}
	const bool teachInBag = teach_ && teach_->stage < TeachStage::Choosing;
	if (pockets_ && !give_ && !medicine_ && (!teach_ || teachInBag)) {
		const std::optional<std::uint16_t> item = shownItem(bag_, *pockets_);
		auto icon = itemIcons_.find(item);
		if (icon == itemIcons_.end()) {
			auto read = readItemIcon(*tree_, pocketArt_, item);
			icon = itemIcons_.emplace(item, read ? std::optional<ItemIcon>(std::move(*read)) : std::nullopt).first;
		}
		if (!pocketsDrawn_ || std::get<0>(*pocketsDrawn_) != pockets_->at || std::get<1>(*pocketsDrawn_) != bag_ ||
			std::get<2>(*pocketsDrawn_) != itemMenu_ || std::get<3>(*pocketsDrawn_) != bagMessage_.has_value() ||
			std::get<4>(*pocketsDrawn_) != trash_ || std::get<5>(*pocketsDrawn_) != teach_ || !pocketTexture_) {
			const bool menu = (itemMenu_ || trash_ || teach_) && itemMenuArt_, message = bagMessage_ && itemMenuArt_;
			render::Picture picture = pocketPicture(pocketArt_, bag_, *pockets_, icon->second ? &*icon->second : nullptr,
													false, menu || message);
			const auto pocket = static_cast<formats::Pocket>(pockets_->at.pocket);
			if (message) {
				drawBagMessage(picture, *itemMenuArt_, pocketArt_.font, bagMessage_->message, pocket,
							   bagMessage_->itemFirst ? bagMessage_->item : playerName_, bagMessage_->item);
			} else if (menu) {
				if (itemMenu_ && itemMenu_->item < pocketArt_.names.size()) {
					drawItemMenu(picture, *itemMenuArt_, pocketArt_.font, *itemMenu_, pocket,
								 characters(pocketArt_.names[itemMenu_->item]));
				}
				if (trash_) {  // over the item menu while it opens
					drawTrash(picture, *itemMenuArt_, pocketArt_.font, *trash_, pocket);
				}
				if (teach_ && machineArt_) {
					drawTeachInBag(picture, *machineArt_, *itemMenuArt_, pocketArt_.font, *teach_);
				}
			}
			if (auto kept = keep(renderer, pocketTexture_, picture); !kept) {
				return std::unexpected(kept.error());
			}
			pocketsDrawn_ = {pockets_->at, bag_, itemMenu_, bagMessage_.has_value(), trash_, teach_};
		}
		overlays_.push_back({{0, 0}, {256, 192}, pocketTexture_.get()});
		return {};
	}
	if (partyCursor_) {
		std::array<const PartyIcon *, 6> icons{};
		std::array<std::uint8_t, 6> frames{};
		for (std::size_t n = 0; n < members_.size() && n < 6; ++n) {
			if (!members_[n]) {
				continue;
			}
			icons[n] = iconOf(members_[n]->species);
			frames[n] = partyIconFrame(*members_[n], partyFrames_);
		}
		std::vector<std::optional<PartyMemberShown>> shown = members_;
		if (medicine_ && medicine_->member < shown.size() && shown[medicine_->member]) {
			shown[medicine_->member]->hp = medicineHpShown(*medicine_).value_or(shown[medicine_->member]->hp);
		}
		if (switch_ && switch_->traded()) {
			std::swap(shown[switch_->from], shown[switch_->to]);
			std::swap(icons[switch_->from], icons[switch_->to]);
			std::swap(frames[switch_->from], frames[switch_->to]);
		}
		const bool labelled = std::ranges::any_of(shown, [](const auto &m) { return m && m->able; });
		const bool contest = (labelled && !team_ && !medicine_) || (contestMenu_ && contestMenu_->dayCare);
		if (team_ && (!teamArt_ || !teamDrawn_ || teamDrawn_->ask != team_->ask)) {
			// The too-few message is by the team's size: read again for another size.
			auto art = readTeamArt(*tree_, partyArt_.font, team_->ask.size);
			if (!art) {
				return std::unexpected(art.error());
			}
			teamArt_ = std::move(*art);
		}
		if (contest && !contestArt_) {
			auto art = readContestArt(*tree_, partyArt_.font);
			if (!art) {
				return std::unexpected(art.error());
			}
			contestArt_ = std::move(*art);
		}
		const MemberShown membersNow{
			memberMenu_ ? std::optional(std::pair{memberMenu_->member, memberMenu_->kind}) : std::nullopt, switch_, take_, mail_.take};
		if (!partyDrawn_ || std::get<0>(*partyDrawn_) != *partyCursor_ || std::get<1>(*partyDrawn_) != shown ||
			std::get<2>(*partyDrawn_) != frames || std::get<3>(*partyDrawn_) != give_ ||
			std::get<4>(*partyDrawn_) != medicine_ || std::get<5>(*partyDrawn_) != teach_ || contestDrawn_ != contestMenu_ ||
			teamDrawn_ != team_ || membersDrawn_ != membersNow || !partyTexture_) {
			const bool switching = switch_ && switch_->frames.value_or(0) < kPromptBack;
			const std::vector<std::uint16_t> *prompt = give_ && giveArt_			   ? &giveArt_->prompt
													   : medicine_ && medicineArt_ ? &medicineArt_->prompt
													   : teach_ && machineArt_	   ? &machineArt_->prompt
													   : switching				   ? &memberArt_.where
																				   : nullptr;
			const bool picked = (give_ && give_->stage != GiveStage::Choosing) ||
								(medicine_ && medicine_->stage != MedicineStage::Choosing) ||
								(teach_ && teach_->stage > TeachStage::Choosing) || contestMenu_ || memberMenu_ || take_ || mail_.take ||
								(team_ && team_->menu);
			std::optional<PartyChange> change;
			if (switch_) {
				change = PartyChange{switch_->from, switch_->frames ? std::optional(switch_->to) : std::nullopt, switch_->out(),
									 switch_->frames.value_or(0) < kFramesGo, switch_->frames.value_or(0) < kSwitchEnds};
			}
			render::Picture picture = partyPicture(partyArt_, shown, *partyCursor_, icons, frames, prompt, picked,
												   contestMenu_ || memberMenu_, team_.has_value(), change);
			if (team_ && teamArt_) {
				const std::size_t members = std::min<std::size_t>(shown.size(), kPartyPanels.size());
				drawTeamLabels(picture, partyArt_, *teamArt_, shown, team_->picks);
				drawConfirmBox(picture, partyArt_, *teamArt_, *partyCursor_ == members);
				if (team_->refusal) {
					drawTeamRefusal(picture, partyArt_, *teamArt_, *team_->refusal);
				}
			}
			if (give_ && giveArt_ && itemMenuArt_) {
				drawGive(picture, *giveArt_, *itemMenuArt_, partyArt_.font, partyArt_.box, *give_);
			}
			if (medicine_ && medicineArt_) {
				drawMedicine(picture, *medicineArt_, partyArt_, menu_, *medicine_, shown);
			}
			if (teach_ && machineArt_ && itemMenuArt_) {
				drawTeachInParty(picture, *machineArt_, partyArt_, *itemMenuArt_, menu_, *teach_, teachFits_);
			}
			if (contest) {
				if (labelled) {
					drawContestLabels(picture, partyArt_, *contestArt_, shown);
				}
				if (contestMenu_ && shown[contestMenu_->member]) {
					drawContestQuestion(picture, partyArt_, *contestArt_, shown[contestMenu_->member]->name);
				}
			}
			if (memberMenu_ && memberMenu_->member < shown.size() && shown[memberMenu_->member]) {
				drawMemberQuestion(picture, partyArt_, memberArt_, *memberMenu_, shown[memberMenu_->member]->name);
			}
			if (take_) {
				drawTake(picture, partyArt_, memberArt_, *take_);
			}
			if (mail_.take && mail_.takeArt && itemMenuArt_) {
				drawMailTake(picture, partyArt_, *itemMenuArt_, *mail_.takeArt, *mail_.take);
			}
			membersDrawn_ = membersNow;
			contestDrawn_ = contestMenu_;
			teamDrawn_ = team_;
			if (auto kept = keep(renderer, partyTexture_, picture); !kept) {
				return std::unexpected(kept.error());
			}
			partyDrawn_ = {*partyCursor_, shown, frames, give_, medicine_, teach_};
		}
		overlays_.push_back({{0, 0}, {256, 192}, partyTexture_.get()});
		if (memberMenu_) {
			if (memberDrawn_ != memberMenu_ || !memberTexture_) {
				if (auto kept = keep(renderer, memberTexture_, memberMenuPicture(menu_, partyArt_, memberArt_, *memberMenu_)); !kept) {
					return std::unexpected(kept.error());
				}
				memberDrawn_ = memberMenu_;
			}
			const auto w = static_cast<float>((kContestMenuColumns + 2) * 8);
			const auto h = static_cast<float>((2 * memberMenu_->rows.size() + 2) * 8);
			overlays_.push_back({{256 - w, 192 - h}, {w, h}, memberTexture_.get()});
		}
		if (team_ && team_->menu && teamArt_) {
			const auto rows = teamRows(*teamArt_, team_->menu->items);
			if (teamWindowDrawn_ != team_->menu || !memberTexture_) {
				// The member menu's texture: the menus are never open together.
				render::Picture menu = contestMenuPicture(menu_, partyArt_, rows, team_->menu->cursor);
				if (auto kept = keep(renderer, memberTexture_, menu); !kept) {
					return std::unexpected(kept.error());
				}
				teamWindowDrawn_ = team_->menu;
				contestWindowDrawn_.reset();
				memberDrawn_.reset();
			}
			const auto w = static_cast<float>((kContestMenuColumns + 2) * 8);
			const auto h = static_cast<float>((2 * rows.size() + 2) * 8);
			overlays_.push_back({{256 - w, 192 - h}, {w, h}, memberTexture_.get()});
		}
		if (contestMenu_ && contestArt_) {
			const auto rows = contestRows(*contestArt_, contestMenu_->able, contestMenu_->dayCare);
			if (contestWindowDrawn_ != contestMenu_ || !memberTexture_) {
				// The member menu's texture: the two menus are never open together.
				render::Picture menu = contestMenuPicture(menu_, partyArt_, rows, contestMenu_->cursor);
				if (auto kept = keep(renderer, memberTexture_, menu); !kept) {
					return std::unexpected(kept.error());
				}
				contestWindowDrawn_ = contestMenu_;
				teamWindowDrawn_.reset();
				memberDrawn_.reset();
			}
			const auto w = static_cast<float>((kContestMenuColumns + 2) * 8);
			const auto h = static_cast<float>((2 * rows.size() + 2) * 8);
			overlays_.push_back({{256 - w, 192 - h}, {w, h}, memberTexture_.get()});
		}
		return {};
	}
	if (boardShown(scripts, box)) {
		// The request and its frames move the picture, and do not change it.
		script::Board key = *scripts.board;
		key.request = 0;
		key.frames = 0;
		key.up = false;
		if (!boardDrawn_ || boardDrawn_->first != key || boardDrawn_->second != box || !boardTexture_) {
			auto picture = boardOf(key, box);
			if (!picture) {
				return std::unexpected(picture.error());
			}
			if (auto kept = keep(renderer, boardTexture_, *picture); !kept) {
				return std::unexpected(kept.error());
			}
			boardDrawn_ = {key, box};
		}
		if (const std::uint8_t under = script::boardUnder(*scripts.board); under < script::kBoardUnder) {
			overlays_.push_back({{static_cast<float>(kMessageBoxAt[0]), static_cast<float>(kMessageBoxAt[1] + under)},
								 {static_cast<float>(kMessageBox.width), static_cast<float>(kMessageBox.height)},
								 boardTexture_.get()});
		}
	}
	if (scripts.moneyBox && moneyShown_) {
		if (moneyDrawn_ != moneyShown_ || !moneyTexture_) {
			if (auto kept = keep(renderer, moneyTexture_, moneyBoxPicture(menu_, font_, moneyBank_, moneyShown_->second));
				!kept) {
				return std::unexpected(kept.error());
			}
			moneyDrawn_ = moneyShown_;
		}
		const auto [x, y, redraws] = moneyShown_->first;
		overlays_.push_back({{8.0f * static_cast<float>(x - 1), 8.0f * static_cast<float>(y - 1)},
							 {static_cast<float>(8 * (kMoneyBoxColumns + 2)), static_cast<float>(8 * (kMoneyBoxRows + 2))},
							 moneyTexture_.get()});
	}
	if (scripts.floorBox && floorShown_) {
		if (floorDrawn_ != floorShown_ || !floorTexture_) {
			if (auto kept = keep(renderer, floorTexture_, floorBoxPicture(menu_, font_, floorTitle_, floorShown_->second));
				!kept) {
				return std::unexpected(kept.error());
			}
			floorDrawn_ = floorShown_;
		}
		const script::FloorBox &floor = floorShown_->first;
		overlays_.push_back({{8.0f * static_cast<float>(floor.x - 1), 8.0f * static_cast<float>(floor.y - 1)},
							 {static_cast<float>(8 * (kFloorBoxColumns + 2)), static_cast<float>(8 * (kFloorBoxRows + 2))},
							 floorTexture_.get()});
	}
	if (scripts.saveInfo && saveShown_) {
		if (saveInfoDrawn_ != saveShown_ || !saveInfoTexture_) {
			if (auto kept = keep(renderer, saveInfoTexture_, saveInfoPicture(menu_, font_, saveInfoBank_, *saveShown_)); !kept) {
				return std::unexpected(kept.error());
			}
			saveInfoDrawn_ = saveShown_;
		}
		overlays_.push_back({{0, 0}, {static_cast<float>(8 * (kSaveInfoColumns + 2)), saveShown_->seen ? 96.0f : 80.0f},
							 saveInfoTexture_.get()});
	}
	if (scripts.choice) {
		if (yesNoDrawn_ != scripts.choice || !yesNo_) {
			if (auto kept = keep(renderer, yesNo_, yesNoPicture(menu_, font_, yes_, no_, *scripts.choice)); !kept) {
				return std::unexpected(kept.error());
			}
			yesNoDrawn_ = scripts.choice;
		}
		overlays_.push_back({{static_cast<float>(kYesNoAt[0]), static_cast<float>(kYesNoAt[1])}, {64, 48}, yesNo_.get()});
	}
	if (scripts.menu && scripts.menu->shown) {
		const script::Menu &menu = *scripts.menu;
		listTop_ = menu.speciesNames ? menu.top
				   : menu.list		 ? listTop(listTop_, menu.cursor, menu.options.size(), menu.moveNames ? kTutorListMargin : 0)
									 : 0;
		script::Menu key = menu;
		key.age = 0;
		if (!scriptMenuDrawn_ || *scriptMenuDrawn_ != std::tuple(key, listTop_, box.buffers) || !scriptMenu_) {
			auto picture = scriptMenuOf(menu, box.buffers);
			if (!picture) {
				return std::unexpected(picture.error());
			}
			scriptMenuExtent_ = picture->extent;
			scriptMenuAt_ = scriptMenuAt(menu.x, menu.y, menu.fromRight, menu.fromBottom, picture->extent);
			if (auto kept = keep(renderer, scriptMenu_, *picture); !kept) {
				return std::unexpected(kept.error());
			}
			scriptMenuDrawn_ = std::tuple(key, listTop_, box.buffers);
		}
		overlays_.push_back({{static_cast<float>(scriptMenuAt_[0]), static_cast<float>(scriptMenuAt_[1])},
							 {static_cast<float>(scriptMenuExtent_.width), static_cast<float>(scriptMenuExtent_.height)},
							 scriptMenu_.get()});
	} else {
		listTop_ = 0;
	}
	if (scripts.tutorCosts) {
		if (tutorCostsDrawn_ != scripts.tutorCosts || !tutorCosts_) {
			auto picture = tutorCostsOf(scripts.tutorCosts->costs);
			if (!picture) {
				return std::unexpected(picture.error());
			}
			if (auto kept = keep(renderer, tutorCosts_, *picture); !kept) {
				return std::unexpected(kept.error());
			}
			tutorCostsDrawn_ = scripts.tutorCosts;
		}
		// The picture is the window in its frame, a tile wider all round.
		constexpr render::Extent kShown{(kTutorCostsColumns + 2) * 8, (kTutorCostsRows + 2) * 8};
		const auto at = scriptMenuAt(scripts.tutorCosts->x, scripts.tutorCosts->y, false, false, kShown);
		overlays_.push_back({{static_cast<float>(at[0]), static_cast<float>(at[1])},
							 {static_cast<float>(kShown.width), static_cast<float>(kShown.height)}, tutorCosts_.get()});
	}
	std::optional<FieldMenuShown> shown;  // none before the game shows it
	if (open_) {
		if (!menuSprites_) {
			auto read = readFieldMenuSprites(*tree_);
			if (!read) {
				return std::unexpected(read.error());
			}
			menuSprites_ = std::move(*read);
		}
		shown = fieldMenuShown(*menuSprites_, *open_);
	}
	if (shown) {
		const FieldMenuPose pose = shown->pose;
		if (!menuDrawn_ || menuDrawn_->entries != open_->entries || menuDrawn_->cursor != shown->cursor ||
			menuPose_ != pose || !menuTexture_) {
			std::vector<std::vector<std::uint16_t>> rows;
			for (const FieldEntry e : open_->entries) {
				rows.push_back(e == FieldEntry::Player ? playerName_ : characters(entries_[static_cast<std::size_t>(e)]));
			}
			auto picture =
				fieldMenuPicture(list_, font_, rows, shown->cursor, &*menuSprites_, open_->entries, pose, open_->girl);
			if (auto kept = keep(renderer, menuTexture_, std::move(picture)); !kept) {
				return std::unexpected(kept.error());
			}
			menuDrawn_ = open_;
			menuDrawn_->cursor = shown->cursor;
			menuPose_ = pose;
		}
		overlays_.push_back({{static_cast<float>(kFieldMenuAt[0]), static_cast<float>(kFieldMenuAt[1])},
							 {104, static_cast<float>(24 * open_->entries.size() + 16)}, menuTexture_.get()});
		if (open_->notice) {
			if (!noticeTexture_) {
				// Not the game's: our words, in its plain window over the message box's place.
				render::Picture notice = menuWindow(menu_, 30, 4);
				std::vector<std::uint16_t> words;
				for (const char c : std::string_view("NOT THERE YET")) {
					words.push_back(c == ' ' ? kSpace : static_cast<std::uint16_t>(kCapitalA + (c - 'A')));
				}
				writeLetters(notice, font_, words, 16, 16, menu_.windowColors[1], menu_.windowColors[2]);
				if (auto kept = keep(renderer, noticeTexture_, notice); !kept) {
					return std::unexpected(kept.error());
				}
			}
			overlays_.push_back({{static_cast<float>(kMessageBoxAt[0]), static_cast<float>(kMessageBoxAt[1])},
								 {static_cast<float>(kMessageBox.width), static_cast<float>(kMessageBox.height)},
								 noticeTexture_.get()});
		}
	}
	if (scripts.fade) {
		const std::pair<bool, std::uint8_t> fade{scripts.fade->white, fadeLevel(*scripts.fade)};
		if (fade.second > 0) {
			if (fadeDrawn_ != fade || !fadeTexture_) {
				if (auto kept = keep(renderer, fadeTexture_, fadePicture(fade.first, fade.second)); !kept) {
					return std::unexpected(kept.error());
				}
				fadeDrawn_ = fade;
			}
			overlays_.push_back({{0, 0}, {256, 192}, fadeTexture_.get()});
		}
	}
	return {};
}

}  // namespace pt::apps
