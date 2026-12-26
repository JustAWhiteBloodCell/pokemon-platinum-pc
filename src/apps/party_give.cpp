#include "apps/party_give.h"

#include <string>
#include <utility>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

constexpr char kMessages[] = "msgdata/pl_msg.narc";
constexpr std::uint16_t kPartyMessages = 453;

const formats::Message &messageOf(const GiveArt &art, GiveStage stage) {
	return stage == GiveStage::Given      ? art.given
		   : stage == GiveStage::Switched ? art.switched
		   : stage == GiveStage::MailHeld ? art.mailHeld
										  : art.holding;
}

void startMessage(Give &give, const GiveArt &art, const ItemMenuArt &items, GiveStage stage, std::uint16_t page,
				  std::uint8_t each) {
	give.stage = stage;
	startBagPrinting(give.print, lineBreaksOf(messageOf(art, stage), page, giveBuffers(art, items, give)), each,
					 page > 0);
	give.print.box.page = page;
}

// The answer printed: A or B goes back, without a sound.
std::optional<GiveEnd> stepAnswer(Give &give, const input::Actions &pressed, std::uint8_t each) {
	const bool done = give.print.box.printed() && give.print.after >= each;
	if (!done) {
		(void)bagPrintingFrame(give.print, each);
		return std::nullopt;
	}
	return input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel)
			   ? std::optional(GiveEnd::Back)
			   : std::nullopt;
}

// The question, a page at a time; YES/NO after its last.
std::optional<GiveEnd> stepQuestion(Give &give, const GiveArt &art, const ItemMenuArt &items,
									const input::Actions &pressed, std::uint8_t each) {
	const std::uint16_t page = give.print.box.page;
	const bool last = page + 1 >= pagesOf(art.holding);
	if (!last && give.print.box.printed()) {
		if (input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel)) {
			give.sounds.push_back(kPageSound);
			startMessage(give, art, items, GiveStage::Holding, static_cast<std::uint16_t>(page + 1), each);
		}
		return std::nullopt;
	}
	if (bagPrintingFrame(give.print, each) >= kGiveYesNoAfter && last) {
		give.stage = GiveStage::Switching;
		give.cursor = 0;
	}
	return std::nullopt;
}

std::optional<GiveEnd> stepSwitch(Give &give, const GiveArt &art, const ItemMenuArt &items,
								  const input::Actions &pressed, std::uint8_t each) {
	using input::Action;
	constexpr std::uint8_t kYes = 0, kNo = 1;
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
		const std::uint8_t before = give.cursor;
		give.cursor = input::has(pressed, Action::Up) ? kYes : kNo;
		if (give.cursor != before) {
			give.sounds.push_back(kPocketChoiceSound);
		}
		return std::nullopt;
	}
	const bool yes = input::has(pressed, Action::Confirm) && give.cursor == kYes;
	if (!yes && !input::has(pressed, Action::Confirm) && !input::has(pressed, Action::Cancel)) {
		return std::nullopt;
	}
	give.sounds.push_back(kPocketChoiceSound);
	if (!yes) {
		return GiveEnd::Back;
	}
	if (give.mail) {
		return GiveEnd::Write;
	}
	startMessage(give, art, items, GiveStage::Switched, 0, each);
	return GiveEnd::Given;
}

}  // namespace

rom::Result<GiveArt> readGiveArt(const fs::Tree &tree, std::size_t glyphs) {
	const auto bank = [&](std::uint16_t n) -> rom::Result<std::vector<formats::Message>> {
		auto bytes = tree.member(kMessages, n);
		auto read = bytes ? formats::readBank(*bytes, glyphs) : std::unexpected(rom::Error{bytes.error().message});
		if (!read) {
			return std::unexpected(rom::Error{"GIVE: bank " + std::to_string(n) + ": " + read.error().message});
		}
		return read;
	};
	auto party = bank(kPartyMessages);
	auto articles = party ? bank(kItemArticleBank) : std::unexpected(party.error());
	if (!articles) {
		return std::unexpected(articles.error());
	}
	if (party->size() <= std::max({kGivePromptEntry, kGivenEntry, kHoldingEntry, kSwitchedEntry, kMailHeldEntry})) {
		return std::unexpected(rom::Error{"GIVE: bank 453 has too few entries"});
	}
	GiveArt out;
	out.prompt = characters((*party)[kGivePromptEntry]);
	out.given = (*party)[kGivenEntry];
	out.holding = (*party)[kHoldingEntry];
	out.switched = (*party)[kSwitchedEntry];
	out.mailHeld = (*party)[kMailHeldEntry];
	for (const formats::Message &m : *articles) {
		out.articles.push_back(characters(m));
	}
	return out;
}

std::optional<GiveEnd> pickForGive(Give &give, const GiveArt &art, const ItemMenuArt &items, std::uint8_t member,
								   std::uint16_t held, bool mail, std::vector<std::uint16_t> name, std::uint8_t each) {
	give.member = member;
	give.held = held;
	give.name = std::move(name);
	give.sounds = {kPocketChoiceSound};
	if (give.mail && held == 0) {
		return GiveEnd::Write;
	}
	const GiveStage stage = held == 0 ? GiveStage::Given : mail ? GiveStage::MailHeld : GiveStage::Holding;
	startMessage(give, art, items, stage, 0, each);
	return held == 0 ? std::optional(GiveEnd::Given) : std::nullopt;
}

void answerWritten(Give &give, const GiveArt &art, const ItemMenuArt &items, std::uint8_t each) {
	startMessage(give, art, items, give.held == 0 ? GiveStage::Given : GiveStage::Switched, 0, each);
}

MessageBuffers giveBuffers(const GiveArt &art, const ItemMenuArt &items, const Give &give) {
	const auto nameOf = [](const std::vector<std::vector<std::uint16_t>> &names, std::uint16_t item) {
		return item < names.size() ? names[item] : std::vector<std::uint16_t>{};
	};
	MessageBuffers out;
	out[0] = give.name;
	if (give.stage == GiveStage::Switched) {
		out[1] = nameOf(items.names, give.held);
		out[2] = nameOf(items.names, give.item);
	} else if (give.stage == GiveStage::Given) {
		out[1] = nameOf(items.names, give.item);
	} else {
		out[1] = nameOf(art.articles, give.held);
	}
	return out;
}

std::optional<GiveEnd> stepGive(Give &give, const GiveArt &art, const ItemMenuArt &items,
								const input::Actions &pressed, std::uint8_t each) {
	give.sounds.clear();
	switch (give.stage) {
	case GiveStage::Choosing:
		return std::nullopt;
	case GiveStage::Given:
	case GiveStage::Switched:
	case GiveStage::MailHeld:
		return stepAnswer(give, pressed, each);
	case GiveStage::Holding:
		return stepQuestion(give, art, items, pressed, each);
	case GiveStage::Switching:
		return stepSwitch(give, art, items, pressed, each);
	}
	return std::nullopt;
}

void drawGive(render::Picture &out, const GiveArt &art, const ItemMenuArt &items, const formats::Font &font,
			  const MessageArt &box, const Give &give) {
	if (give.stage == GiveStage::Choosing) {
		return;
	}
	const formats::Message &message = messageOf(art, give.stage == GiveStage::Switching ? GiveStage::Holding : give.stage);
	pasteOpaque(out,
				messagePicture(message, give.print.box.page, font, box, giveBuffers(art, items, give), {},
							   bagLettersShown(give.print)),
				kMessageBoxAt[0], kMessageBoxAt[1]);
	if (give.stage == GiveStage::Switching) {
		pasteOpaque(out, yesNoPicture(items.window, font, items.yes, items.no, give.cursor, kTrashYesNoWidth),
					std::int64_t{kTrashYesNoColumn - 1} * 8, std::int64_t{kTrashYesNoRow - 1} * 8);
	}
}

}  // namespace pt::apps
