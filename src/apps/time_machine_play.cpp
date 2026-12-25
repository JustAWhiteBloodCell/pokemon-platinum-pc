#include "apps/time_machine_play.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iterator>
#include <utility>

#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "apps/play_message.h"
#include "cache/sha256.h"

#ifndef PT_COMMIT
#define PT_COMMIT "unknown"
#endif

namespace pt::apps {

using rom::Error;
using rom::Result;

namespace {

constexpr std::size_t kNotesKept = 20;
constexpr std::size_t kTexturesKept = 3;
// An incident made on leaving play's line for another incident's holds this much of it.
constexpr std::uint64_t kLeftBehind = 5 * 60 * kPlayStepsPerSecond;
// The record for a crash is begun anew this often, with moments this far apart: it is written again and again.
constexpr std::uint64_t kRunningEvery = 60 * kPlayStepsPerSecond, kRunningApart = 30 * kPlayStepsPerSecond;
constexpr std::uint64_t kKeptApart = 10 * kPlayStepsPerSecond;  // between two errors' incidents

}  // namespace

Result<TimePlay> TimePlay::create(const rom::Image &image, const fs::Tree &tree, std::optional<std::filesystem::path> data,
								  const PlayOptions &options) {
	auto fonts = tree.archive(kFontArchive);
	auto bytes = fonts ? fonts->member(kMessageFont) : std::unexpected(fonts.error());
	auto font = bytes ? formats::readFont(*bytes) : std::unexpected(bytes.error());
	auto banks = font ? tree.archive(kBankArchive) : std::unexpected(font.error());
	auto file = banks ? banks->member(kPlaceBank) : std::unexpected(banks.error());
	auto names = file ? formats::readBank(*file, font->glyphs.size()) : std::unexpected(file.error());
	auto places = names ? placesOfZones(tree) : std::unexpected(names.error());
	if (!places) {
		return std::unexpected(Error{"the time machine: " + places.error().message});
	}
	TimePlay out(image, tree, std::move(*font));
	for (const std::uint8_t place : *places) {
		out.places_.push_back(place < names->size() ? characters((*names)[place]) : std::vector<std::uint16_t>{});
	}
	out.options_ = options;
	if (data) {
		out.folder_ = incidentsFolder(*data);
	}
	out.romHash_ = std::async(std::launch::async, [&image] { return cache::hex(cache::sha256(image.bytes())); }).share();
	return out;
}

void TimePlay::stepped(const Game &game, bool whole, const std::function<std::vector<std::uint8_t>()> &memory) {
	if (whole && machine_.due()) {
		machine_.take(game.save(), {game.state().zone, game.battle() || game.doubles(), saves_},
					  memory ? memory() : std::vector<std::uint8_t>{});
		if (running_ && machine_.step() >= runningDue_) {
			writeRunning(game);
		}
	}
	if (const auto error = std::exchange(wrong_, std::nullopt); error && keeper_->keep(gathered(game, oldest(), "an error: " + *error), game.rules())) {
		kept_[*error] = machine_.step();
		keptNext_ = machine_.step() + kKeptApart;
	}
}

void TimePlay::watch(const Game &game) {
	if (!folder_) {
		return;
	}
	keeper_ = std::make_unique<IncidentKeeper>(*image_, options_, *folder_, romHash_);
	running_ = RunningRecord::take(*folder_ / kRunning);
	if (!running_) {
		return;
	}
	if (auto crashed = running_->leftOver()) {
		crashed->why = "play stopped without coming to its end";
		const bool same = crashed->romHash == romHash_.get();
		if (auto at = same ? keeper_->write(std::move(*crashed), game.rules()) : std::unexpected(Error{"another ROM's"})) {
			std::printf("pt_play: the last time play stopped without coming to its end; what led to it is in %s\n", at->string().c_str());
			offered_ = std::move(*at);
		} else {
			std::fprintf(stderr, "pt_play: what a stop of play left was not kept: %s\n", at.error().message.c_str());
		}
	}
	running_->clear();
}

void TimePlay::left() {
	finishWriting();
	if (running_) {
		running_->clear();
		running_.reset();
	}
}

void TimePlay::finishWriting() {
	if (keeper_) {
		keeper_->finish();
	}
}

void TimePlay::record(const StepInput &in) {
	machine_.record(in);
	if (running_) {
		running_->step(in);
	}
}

void TimePlay::replaced(const Game &game) {
	machine_.replaced(game.save());
	if (running_) {
		running_->cut();
		runningDue_ = 0;
	}
}

void TimePlay::writeRunning(const Game &game) {
	keeper_->run(running_->begin(gathered(game, oldest(), "", kRunningApart), romHash_));
	runningDue_ = machine_.step() + kRunningEvery;
}

std::uint64_t TimePlay::oldest() const { return machine_.step() - std::min(machine_.step(), kLeftBehind); }

void TimePlay::wrong(const std::string &error) {
	note(error);
	const auto last = kept_.find(error);
	const bool again = last != kept_.end() && machine_.step() < last->second + kLeftBehind && machine_.step() >= last->second;
	if (keeper_ && !wrong_ && !again && machine_.step() >= keptNext_) {
		wrong_ = error;
	}
}

void TimePlay::note(const std::string &text) {
	notes_.push_back(std::to_string(machine_.step()) + " " + text);
	while (notes_.size() > kNotesKept) {
		notes_.pop_front();
	}
}

void TimePlay::openScreen() {
	screen_.emplace();
	incidents_ = folder_ ? listIncidents(*folder_) : std::vector<std::filesystem::path>{};
	screen_->sources = 1 + incidents_.size();
	if (!viewer_) {
		PlayOptions options = options_;
		options.newGame = false;
		auto made = Game::create(*image_, options);
		if (made) {
			viewer_ = std::move(*made);
		} else {
			std::fprintf(stderr, "pt_play: the time machine's picture: %s\n", made.error().message.c_str());
		}
	}
	source();
}

void TimePlay::source() {
	unkept_ = false;
	screen_->notice.clear();
	screen_->moments.clear();
	if (screen_->source == 0) {
		screen_->moments = machine_.moments();
		screen_->now = machine_.step();
		screen_->saves = saves_;
	} else if (auto read = readIncident(incidents_[screen_->source - 1]); read) {
		screen_->now = read->inputs.end();
		screen_->saves = read->moments.back().moment.place.saves;
		for (IncidentMoment &m : read->moments) {
			if (m.whole) {
				screen_->moments.push_back(std::move(m.moment));
			}
		}
	} else {
		screen_->notice = "It cannot be read";
		std::fprintf(stderr, "pt_play: %s\n", read.error().message.c_str());
	}
	screen_->at = screen_->moments.empty() ? 0 : screen_->moments.size() - 1;
	showMoment();
}

void TimePlay::showMoment() {
	showing_ = inBattle_ = false;
	if (!viewer_ || screen_->moments.empty()) {
		return;
	}
	if (auto loaded = viewer_->load(*screen_->moments[screen_->at].state); !loaded) {
		screen_->notice = "This moment does not load";
		std::fprintf(stderr, "pt_play: %s\n", loaded.error().message.c_str());
		return;
	}
	showing_ = true;
	if (!viewer_->battle() && !viewer_->doubles()) {
		return;
	}
	if (!battle_) {
		auto made = BattlePlay::create(*image_, *tree_);
		if (!made) {
			std::fprintf(stderr, "pt_play: %s\n", made.error().message.c_str());
			return;
		}
		battle_.emplace(std::move(*made));
	}
	battle_->resume();
	auto opened = battle_->step(*viewer_, {});
	inBattle_ = opened && battle_->drawable();
}

Incident TimePlay::gathered(const Game &game, std::uint64_t from, const std::string &why, std::uint64_t apart) const {
	Incident out;
	out.why = why;
	out.engine = PT_COMMIT;
	out.notes.assign(notes_.begin(), notes_.end());
	bool nowIsWhole = false;
	std::vector<std::uint8_t> memory;
	for (Moment &m : machine_.moments()) {
		if (m.step == machine_.step()) {
			nowIsWhole = true;  // taken after the last step: now can be gone back to as well
			memory = std::move(m.memory);
		} else if (m.step >= from && (out.moments.empty() || m.step >= out.moments.back().moment.step + apart)) {
			out.moments.push_back({std::move(m), true});
		}
	}
	const MomentPlace place{game.state().zone, game.battle() || game.doubles(), saves_};
	out.moments.push_back(
		{{machine_.step(), place, std::make_shared<const std::vector<std::uint8_t>>(game.save()), std::move(memory)}, nowIsWhole});
	out.inputs = machine_.inputs().between(out.moments.front().moment.step, machine_.step());
	const std::uint64_t first = out.moments.front().moment.step;
	std::ranges::copy_if(machine_.replacements(), std::back_inserter(out.replaced),
						 [&](const Replaced &r) { return r.step > first || (r.step == first && r.afterMoment); });
	return out;
}

Result<std::filesystem::path> TimePlay::leave(const Game &game, std::uint64_t from, const std::string &why) {
	if (!folder_) {
		return std::unexpected(Error{"there is no folder for the player's data"});
	}
	Incident out = gathered(game, from, why);
	out.romHash = romHash_.get();
	out.rulesHash = hashFolder(game.rules());
	if (viewer_ && viewer_->load(*out.moments.front().moment.state)) {
		if (auto save = viewer_->saveBytes()) {
			out.startSave = std::move(*save);
		}
	}
	const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
	return writeIncident(*folder_, incidentName(now.time_since_epoch().count(), game.state().zone), out);
}

bool TimePlay::goBack(Game &game) {
	const Moment to = screen_->moments[screen_->at];
	const bool own = screen_->source == 0;
	const bool played = machine_.inputs().first() != machine_.step();  // else nothing is left behind
	if (!unkept_ && played) {
		auto left = leave(game, own ? to.step : oldest(), own ? "the player went back" : "the player went to another incident");
		if (!left) {
			std::fprintf(stderr, "pt_play: what is left behind was not kept: %s\n", left.error().message.c_str());
			screen_->notice = "Not kept   Confirm goes back without it";
			unkept_ = true;
			showMoment();
			return false;
		}
		std::printf("pt_play: what was left behind is in %s\n", left->string().c_str());
	}
	if (auto loaded = game.load(*to.state); !loaded) {
		showMoment();
		screen_->notice = "This moment does not load";
		std::fprintf(stderr, "pt_play: %s\n", loaded.error().message.c_str());
		return false;
	}
	if (own) {
		machine_.goBack(to.step);
	} else {
		machine_.startAt(to.step);
	}
	if (running_) {
		running_->cut();
		runningDue_ = 0;
	}
	kept_.clear();
	keptNext_ = 0;
	memory_ = to.memory;
	note("went back to step " + std::to_string(to.step));
	screen_.reset();
	showing_ = inBattle_ = false;
	return true;
}

TimePlay::Did TimePlay::step(Game &game, const input::Actions &pressed) {
	if (!screen_) {
		const auto offered = std::exchange(offered_, std::nullopt);
		if (!offered && !input::has(pressed, input::Action::Rewind)) {
			return Did::Nothing;
		}
		openScreen();
		if (const auto at = offered ? std::ranges::find(incidents_, *offered) : incidents_.end(); at != incidents_.end()) {
			screen_->source = 1 + static_cast<std::size_t>(std::distance(incidents_.begin(), at));
			source();
			if (screen_->notice.empty()) {
				screen_->notice = "Play stopped here   Confirm goes on from it";
			}
		}
		return Did::Has;
	}
	const std::size_t before = screen_->at;
	switch (stepTimeScreen(*screen_, pressed)) {
	case TimeAsk::Close:
		screen_.reset();
		showing_ = inBattle_ = false;
		return Did::Has;
	case TimeAsk::Go:
		return goBack(game) ? Did::Went : Did::Has;
	case TimeAsk::Keep: {
		auto kept = leave(game, oldest(), "the player kept it");
		if (kept) {
			std::printf("pt_play: kept in %s\n", kept->string().c_str());
		} else {
			std::fprintf(stderr, "pt_play: not kept: %s\n", kept.error().message.c_str());
		}
		openScreen();  // with the new incident in the list
		screen_->notice = kept ? "Kept" : "Not kept";
		return Did::Has;
	}
	case TimeAsk::Source:
		source();
		return Did::Has;
	case TimeAsk::None:
		break;
	}
	if (screen_->at != before) {
		unkept_ = false;
		showMoment();
	}
	return Did::Has;
}

std::optional<Result<render::Scene>> TimePlay::battleScene(render::Renderer &renderer) {
	if (!inBattle_) {
		return std::nullopt;
	}
	return battle_->scene(renderer);
}

render::Scene TimePlay::over(render::Renderer &renderer, const render::Scene &scene) {
	const Moment *m = screen_ && !screen_->moments.empty() ? &screen_->moments[screen_->at] : nullptr;
	const std::vector<std::uint16_t> none;
	const auto &place = m && m->place.zone < places_.size() ? places_[m->place.zone] : none;
	const auto corners = overlayCorners(scene.main.transform, {0, static_cast<float>(kScreenHeight - kTimePanel.height)},
										{static_cast<float>(kTimePanel.width), static_cast<float>(kTimePanel.height)}, kMostOverlays);
	if (!screen_ || !corners) {
		return scene;
	}
	render::Picture drawn = timePanel(font_, *screen_, place);
	if (textures_.empty() || drawn.rgba != panel_.rgba) {
		auto texture = renderer.makeTexture(drawn, {render::Filter::Nearest, true});
		if (!texture) {
			return scene;
		}
		textures_.push_back(std::move(*texture));
		panel_ = std::move(drawn);
	}
	while (textures_.size() > kTexturesKept) {
		textures_.pop_front();
	}
	vertices_.assign(scene.vertices.begin(), scene.vertices.end());
	indices_.assign(scene.indices.begin(), scene.indices.end());
	batches_.assign(scene.main.batches.begin(), scene.main.batches.end());
	const auto base = static_cast<std::uint32_t>(vertices_.size()), first = static_cast<std::uint32_t>(indices_.size());
	vertices_.insert(vertices_.end(), corners->begin(), corners->end());
	for (const std::uint32_t i : kQuadCorners) {
		indices_.push_back(base + i);
	}
	batches_.push_back({first, static_cast<std::uint32_t>(kQuadCorners.size()), {&textures_.back(), render::Blend::None}});
	render::Scene out = scene;
	out.vertices = vertices_;
	out.indices = indices_;
	out.main.batches = batches_;
	return out;
}

void TimePlay::pictureEnded() {
	if (battle_) {
		battle_->pictureEnded();
	}
}

void TimePlay::forget() {
	textures_.clear();
	if (battle_) {
		battle_->forget();
	}
}

}  // namespace pt::apps
