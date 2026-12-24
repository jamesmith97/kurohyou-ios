// Copyright (c) 2026- Kurohyou iOS launcher, based on PPSSPP.

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.0 or later versions.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License 2.0 for more details.

// A copy of the GPL 2.0 should have been included with the program.
// If not, see http://www.gnu.org/licenses/

#include <algorithm>
#include <string>
#include <vector>

#include "ppsspp_config.h"

#include "Common/Data/Text/I18n.h"
#include "Common/File/DirListing.h"
#include "Common/File/FileUtil.h"
#include "Common/Render/ManagedTexture.h"
#include "Common/StringUtils.h"
#include "Common/System/Request.h"
#include "Common/System/System.h"
#include "Common/TimeUtil.h"
#include "Common/UI/Context.h"
#include "Common/UI/Root.h"
#include "Common/UI/ScreenManager.h"
#include "Common/UI/TabHolder.h"
#include "Common/UI/View.h"
#include "Common/UI/ViewGroup.h"
#include "Core/Config.h"
#include "Core/SaveState.h"
#include "Core/System.h"
#include "Core/Util/PathUtil.h"
#include "Core/Util/RecentFiles.h"
#include "UI/EmuScreen.h"
#include "UI/GameInfoCache.h"
#include "UI/GameSettingsScreen.h"
#include "UI/LauncherScreen.h"
#include "UI/MiscViews.h"
#include "UI/TouchControlLayoutScreen.h"

static constexpr uint32_t ACCENT_COLOR = 0xFF2A1FC8;  // ABGR: a dark red.
static constexpr uint32_t DIM_TEXT_COLOR = 0xFFB8B8B8;
static constexpr double SEARCH_INTERVAL = 3.0;

int KurohyouPart(std::string_view discID) {
	static const std::string_view ids[2][4] = {
		{ "ULJM05713", "ULJM08047", "ULAS42244", "NPJH50333" },
		{ "ULJM05989", "NPJH50562" },
	};
	for (int part = 0; part < 2; part++) {
		for (std::string_view id : ids[part]) {
			if (!id.empty() && id == discID) {
				return part;
			}
		}
	}
	return -1;
}

static std::string &SavedGamePath(int part) {
	return part == 0 ? g_Config.sLauncherGamePath : g_Config.sLauncherGamePath2;
}

Screen *CreateHomeScreen() {
	return new LauncherScreen();
}

// The name of the app and the game, with a red bar to the left of it.
class LauncherTitleView : public UI::InertView {
public:
	LauncherTitleView(int part, UI::LayoutParams *layoutParams) : InertView(layoutParams), part_(part) {}

	void GetContentDimensions(const UIContext &dc, float &w, float &h) const override {
		w = 0.0f;
		h = 96.0f;
	}
	void Draw(UIContext &dc) override {
		dc.FillRect(UI::Drawable(ACCENT_COLOR), Bounds(bounds_.x, bounds_.y + 4.0f, 6.0f, bounds_.h - 8.0f));
		dc.SetFontScale(1.6f, 1.6f);
		dc.DrawText(dc.GetTheme().uiFontBig, "KUROHYOU 1+2", bounds_.x + 22.0f, bounds_.y + 2.0f, 0xFFFFFFFF);
		dc.SetFontScale(1.0f, 1.0f);
		dc.DrawText(dc.GetTheme().uiFontSmall, Subtitle(), bounds_.x + 22.0f, bounds_.y2() - 8.0f, DIM_TEXT_COLOR, ALIGN_BOTTOMLEFT);
	}
	std::string DescribeText() const override { return std::string("Kurohyou 1+2: ") + Subtitle(); }

private:
	const char *Subtitle() const { return part_ == 0 ? "Ryu ga Gotoku Shinshou" : "Ryu ga Gotoku Ashura Hen"; }

	int part_;
};

// A switch between the two games: a pill, with the chosen side filled.
class LauncherPartSwitch : public UI::ChoiceStrip {
public:
	explicit LauncherPartSwitch(UI::LayoutParams *layoutParams) : ChoiceStrip(ORIENT_HORIZONTAL, layoutParams) {}

	void AddPart(std::string_view title) {
		titles_.emplace_back(title);
		AddChoice(title);
		views_.back()->ReplaceLayoutParams(new UI::LinearLayoutParams(110.0f, 48.0f));
	}
	void Draw(UIContext &dc) override {
		const float radius = bounds_.h * 0.5f;
		dc.Draw()->DrawRoundRect(bounds_, radius, 0x90181410);
		for (size_t i = 0; i < views_.size(); i++) {
			const Bounds &side = views_[i]->GetBounds();
			const bool selected = (int)i == GetSelection();
			if (selected) {
				dc.Draw()->DrawRoundRect(side.Inset(4.0f, 4.0f), radius - 4.0f, ACCENT_COLOR);
			}
			if (views_[i]->HasFocus() && UI::IsFocusMovementEnabled()) {
				dc.Draw()->DrawRoundRect(side.Inset(4.0f, 4.0f), radius - 4.0f, 0xFFFFFFFF, RoundRectStyle::OutlineThin);
			}
			dc.DrawText(dc.GetTheme().uiFont, titles_[i], side.centerX(), side.centerY(), selected ? 0xFFFFFFFF : DIM_TEXT_COLOR, ALIGN_CENTER);
		}
		dc.Draw()->DrawRoundRect(bounds_, radius, 0x40FFFFFF, RoundRectStyle::OutlineThin);
	}

private:
	std::vector<std::string> titles_;
};

LauncherScreen::LauncherScreen() : part_(g_Config.iLauncherPart) {
	for (int part = 0; part < NUM_PARTS; part++) {
		Path saved(SavedGamePath(part));
		if (saved.empty()) {
			continue;
		}
		// On iOS, the app's folder moves with each update, and files elsewhere need their access renewed.
		TryUpdateSavedPath(&saved);
		if (File::Exists(saved)) {
			SetGame(part, saved);
		}
	}
}

LauncherScreen::~LauncherScreen() {
	if (background_) {
		background_->Release();
	}
}

void LauncherScreen::SetPart(int part) {
	part_ = part;
	g_Config.iLauncherPart = part;
	g_Config.Save("LauncherScreen::SetPart");
	RecreateViews();
}

// The path is saved once CheckGame() has seen that it's a game.
void LauncherScreen::SetGame(int part, const Path &path) {
	games_[part] = Game();
	games_[part].path = path;
	games_[part].state = path.empty() ? GameState::NONE : GameState::CHECKING;
}

void LauncherScreen::PickGame() {
	auto mm = GetI18NCategory(I18NCat::MAINMENU);
	picking_ = true;
	RecreateViews();
	System_BrowseForFile(GetRequesterToken(), mm->T("Choose game file"), BrowseFileType::BOOTABLE, [this](std::string_view value, int) {
		const Path path(value);
		// The file may have been replaced since we last read it.
		g_gameInfoCache->Forget(path);
		picking_ = false;
		SetGame(part_, path);
		RecreateViews();
	}, [this](int) {
		picking_ = false;
		RecreateViews();
	});
}

void LauncherScreen::Play(bool resume) {
	SetLoadNewestStateOnNextBoot(resume);
	System_PostUIMessage(UIMessage::REQUEST_GAME_BOOT, Current().path.ToString());
}

void LauncherScreen::CheckGame(int part) {
	const Path path = games_[part].path;
	std::shared_ptr<GameInfo> info = g_gameInfoCache->GetInfo(nullptr, path, GameInfoFlags::FILE_TYPE | GameInfoFlags::PARAM_SFO);
	if (!info->Ready(GameInfoFlags::FILE_TYPE | GameInfoFlags::PARAM_SFO)) {
		return;
	}

	const int actualPart = KurohyouPart(info->id);
	if (actualPart >= 0 && actualPart != part) {
		// The other game was picked. Bring back what was here, and show that one.
		Path saved(SavedGamePath(part));
		TryUpdateSavedPath(&saved);
		SetGame(part, !saved.empty() && saved != path && File::Exists(saved) ? saved : Path());
		SetGame(actualPart, path);
		SetPart(actualPart);
		return;
	}

	Game &game = games_[part];
	game.discID = info->id;
	game.cloudFile = info->notDownloaded;
	if (game.cloudFile) {
		// Starting it downloads it, with a progress bar.
		game.state = GameState::READY;
	} else if (actualPart == part) {
		game.state = GameState::READY;
		const std::string prefix = SaveState::GetGamePrefix(info->GetParamSFO());
		SaveState::Rescan(prefix);
		const int slot = SaveState::GetNewestSlot(prefix);
		if (slot >= 0) {
			game.resumeDate = SaveState::GetSlotDateAsString(prefix, slot);
		}
	} else {
		game.state = game.discID.empty() ? GameState::UNREADABLE : GameState::OTHER_GAME;
	}
	if (game.state != GameState::UNREADABLE && SavedGamePath(part) != path.ToString()) {
		SavedGamePath(part) = path.ToString();
		g_Config.Save("LauncherScreen::CheckGame");
	}
	RecreateViews();
}

void LauncherScreen::AddCandidates(const Path &dir) {
	std::vector<File::FileInfo> files;
	if (dir.empty() || !File::GetFilesInDir(dir, &files, "iso:cso:zso:chd:")) {
		return;
	}
	for (const auto &file : files) {
		if (file.isDirectory) {
			continue;
		}
		auto [iter, added] = candidates_.emplace(file.fullName.ToString(), file.size);
		if (!added && iter->second != file.size) {
			iter->second = file.size;
			g_gameInfoCache->Forget(file.fullName);
		}
	}
}

// Looks for the game where it's likely to be, so that putting it in the app's folder with the Files
// app or a computer is enough.
void LauncherScreen::SearchForGame() {
	const double now = time_now_d();
	if (now >= nextSearch_) {
		nextSearch_ = now + SEARCH_INTERVAL;
		AddCandidates(g_Config.memStickDirectory);
		AddCandidates(g_Config.memStickDirectory / "Inbox");  // Where iOS puts files sent by other apps.
		AddCandidates(GetSysDirectory(DIRECTORY_GAME));
		for (const char *id : { "NPJH50333", "NPJH50562" }) {
			const Path installed = GetSysDirectory(DIRECTORY_GAME) / id;
			if (File::Exists(installed / "EBOOT.PBP")) {
				candidates_.emplace(installed.ToString(), 0);
			}
		}
		// A game opened from the Files app ends up here.
		for (const std::string &recent : g_recentFiles.GetRecentFiles()) {
			candidates_.emplace(recent, 0);
		}
	}

	for (const auto &[name, size] : candidates_) {
		const Path path(name);
		std::shared_ptr<GameInfo> info = g_gameInfoCache->GetInfo(nullptr, path, GameInfoFlags::FILE_TYPE | GameInfoFlags::PARAM_SFO);
		if (!info->Ready(GameInfoFlags::FILE_TYPE | GameInfoFlags::PARAM_SFO)) {
			continue;
		}
		const int part = KurohyouPart(info->id);
		if (part >= 0 && games_[part].state == GameState::NONE) {
			SetGame(part, path);
			if (part != part_ && Current().state == GameState::NONE && !partChosen_) {
				SetPart(part);
			}
		}
	}
}

void LauncherScreen::update() {
	MainScreen::update();
	if (games_[0].state == GameState::NONE || games_[1].state == GameState::NONE) {
		SearchForGame();
	}
	for (int part = 0; part < NUM_PARTS; part++) {
		if (games_[part].state == GameState::CHECKING) {
			CheckGame(part);
		}
	}
}

void LauncherScreen::dialogFinished(const Screen *dialog, DialogResult result) {
	// MainScreen's is about its game list. The language may have changed, though.
	RecreateViews();
}

void LauncherScreen::deviceLost() {
	MainScreen::deviceLost();
	if (background_) {
		background_->Release();
		background_ = nullptr;
	}
	backgroundLoaded_ = false;
}

void LauncherScreen::deviceRestored(Draw::DrawContext *draw) {
	MainScreen::deviceRestored(draw);
	backgroundLoaded_ = false;
}

void LauncherScreen::DrawBackground(UIContext &dc) {
	if (!backgroundLoaded_) {
		background_ = CreateTextureFromFile(dc.GetDrawContext(), "launcher/background.jpg", ImageFileType::DETECT, true);
		backgroundLoaded_ = true;
	}
	if (!background_) {
		return;
	}

	// Cover the screen without stretching. The man is in the middle, so he stays when the sides are
	// cropped. On a wide screen, crop mostly the bottom, to keep his head.
	const Bounds &screen = dc.GetBounds();
	const float scale = std::max(screen.w / background_->Width(), screen.h / background_->Height());
	const float w = background_->Width() * scale;
	const float h = background_->Height() * scale;
	const Bounds image(screen.x + (screen.w - w) * 0.5f, screen.y + (screen.h - h) * 0.05f, w, h);
	// In portrait, the text and buttons are on top of him.
	const uint32_t color = GetDeviceOrientation() == DeviceOrientation::Portrait ? 0xFF808080 : 0xFFFFFFFF;

	dc.Flush();
	dc.GetDrawContext()->BindTexture(0, background_);
	dc.Draw()->DrawTexRect(image, 0, 0, 1, 1, color);
	dc.Flush();
	dc.RebindTexture();
}

void LauncherScreen::CreateInfoViews(UI::LinearLayout *parent) {
	using namespace UI;
	auto mm = GetI18NCategory(I18NCat::MAINMENU);

	parent->Add(new LauncherTitleView(part_, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	parent->Add(new Spacer(12.0f));

	LauncherPartSwitch *parts = parent->Add(new LauncherPartSwitch(new LinearLayoutParams(WRAP_CONTENT, WRAP_CONTENT)));
	parts->AddPart(mm->T("Part 1"));
	parts->AddPart(mm->T("Part 2"));
	parts->SetSelection(part_, false);
	parts->OnChoice.Add([this](EventParams &e) {
		partChosen_ = true;
		if ((int)e.a != part_) {
			SetPart(e.a);
		}
	});
	parent->Add(new Spacer(12.0f));

	// In landscape, keep the text off the man in the background.
	const Size textWidth = GetDeviceOrientation() == DeviceOrientation::Portrait ? FILL_PARENT : 400.0f;
	const auto addText = [&](std::string_view text, uint32_t color, bool small) {
		TextView *view = parent->Add(new TextView(text, FLAG_WRAP_TEXT, small, new LinearLayoutParams(textWidth, WRAP_CONTENT, Margins(0, 4))));
		view->SetTextColor(color);
	};

	if (picking_) {
		addText(mm->T("Adding the game file..."), 0xFFFFFFFF, false);
		addText(mm->T("LauncherCopying", "After you choose it, the file is copied into the app. That can take a minute."), DIM_TEXT_COLOR, true);
		return;
	}

	const Game &game = Current();
	switch (game.state) {
	case GameState::NONE:
		addText(mm->T("Add your game to start"), 0xFFFFFFFF, false);
		addText(mm->T("LauncherHowTo", "Choose the ISO or CHD made from your own disc, or put it in this app's folder in the Files app. It's found by itself there."), DIM_TEXT_COLOR, true);
		break;
	case GameState::CHECKING:
		addText(mm->T("Checking the game file..."), 0xFFFFFFFF, false);
		break;
	case GameState::READY:
	case GameState::OTHER_GAME:
	{
		if (!game.cloudFile) {
			parent->Add(new GameImageView(game.path, GameInfoFlags::ICON, new LinearLayoutParams(216, 120, Margins(0, 0, 0, 8))));
		}
		std::string file = game.path.GetFilename();
		if (!game.discID.empty()) {
			file = game.discID + "  ·  " + file;
		}
		addText(file, DIM_TEXT_COLOR, true);
		if (!game.resumeDate.empty()) {
			addText(std::string(mm->T("Last save state")) + ": " + game.resumeDate, DIM_TEXT_COLOR, true);
		}
		if (game.cloudFile) {
			addText(mm->T("This file is in iCloud and will be downloaded first"), 0xFFFFFFFF, true);
		} else if (game.state == GameState::OTHER_GAME) {
			addText(mm->T("LauncherOtherGame", "This isn't Kurohyou 1 or 2"), 0xFF6CC8FF, false);
		}
		break;
	}
	case GameState::UNREADABLE:
		addText(game.path.GetFilename(), DIM_TEXT_COLOR, true);
		addText(mm->T("LauncherUnreadable", "This file can't be read as a PSP game"), 0xFF6CC8FF, false);
		break;
	}
}

void LauncherScreen::CreateButtons(UI::LinearLayout *parent) {
	using namespace UI;
	auto mm = GetI18NCategory(I18NCat::MAINMENU);
	auto co = GetI18NCategory(I18NCat::CONTROLS);

	ChoiceGroupList *buttons = parent->Add(new ChoiceGroupList());
	buttons->SetPadding(Margins(0));
	buttons->SetSpacing(12.0f);

	const Game &game = Current();
	View *focus = nullptr;
	if (!picking_ && (game.state == GameState::READY || game.state == GameState::OTHER_GAME)) {
		ChoiceGroup *play = buttons->Add(new ChoiceGroup());
		play->SetOrnament(0, 1.0f);
		if (!game.resumeDate.empty()) {
			Choice *resume = play->Add(new Choice(mm->T("Continue"), ImageID("I_PLAY")));
			resume->OnClick.Add([this](EventParams &) { Play(true); });
			resume->SetHighlighted(true);
			focus = resume;
		}
		Choice *start = play->Add(new Choice(mm->T("Start game"), game.resumeDate.empty() ? ImageID("I_PLAY") : ImageID("I_ROTATE_LEFT")));
		start->OnClick.Add([this](EventParams &) { Play(false); });
		if (!focus) {
			start->SetHighlighted(true);
			focus = start;
		}
	}

	ChoiceGroup *more = buttons->Add(new ChoiceGroup());
	more->SetOrnament(1, 1.0f);
	if (System_GetPropertyBool(SYSPROP_HAS_FILE_BROWSER)) {
		Choice *pick = more->Add(new Choice(game.state == GameState::NONE ? mm->T("Choose game file") : mm->T("Change game file"), ImageID("I_FOLDER_OPEN")));
		pick->OnClick.Add([this](EventParams &) { PickGame(); });
		pick->SetEnabled(!picking_);
		if (!focus) {
			pick->SetHighlighted(true);
			focus = pick;
		}
	}
	more->Add(new Choice(mm->T("Touch buttons"), ImageID("I_CONTROLLER")))->OnClick.Add([this](EventParams &) {
		screenManager()->push(new TouchControlLayoutScreen(Path()));
	});
	more->Add(new Choice(mm->T("Settings"), ImageID("I_GEAR")))->OnClick.Add([this](EventParams &) {
		screenManager()->push(new GameSettingsScreen(Path()));
	});

	TextView *credit = parent->Add(new TextView(mm->T("LauncherCredit", "Made from the source code of PPSSPP (GPL 2.0+)"), FLAG_WRAP_TEXT, true, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT, Margins(4, 14, 4, 12))));
	credit->SetTextSize(TextSize::Tiny);
	credit->SetTextColor(DIM_TEXT_COLOR);

	if (focus) {
		root_->SetDefaultFocusView(focus);
	}
}

void LauncherScreen::CreateViews() {
	using namespace UI;

	const bool portrait = GetDeviceOrientation() == DeviceOrientation::Portrait;

	if (portrait) {
		ScrollView *scroll = new ScrollView(ORIENT_VERTICAL, new LinearLayoutParams(FILL_PARENT, FILL_PARENT));
		root_ = scroll;
		LinearLayout *column = scroll->Add(new LinearLayout(ORIENT_VERTICAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
		column->SetPadding(Margins(20, 32, 20, 20));
		column->SetSpacing(0.0f);
		CreateInfoViews(column);
		column->Add(new Spacer(24.0f));
		CreateButtons(column);
	} else {
		root_ = new LinearLayout(ORIENT_HORIZONTAL, new LinearLayoutParams(FILL_PARENT, FILL_PARENT));
		ScrollView *infoScroll = root_->Add(new ScrollView(ORIENT_VERTICAL, new LinearLayoutParams(0, FILL_PARENT, 1.0f, Margins(28, 28, 16, 0))));
		LinearLayout *info = infoScroll->Add(new LinearLayout(ORIENT_VERTICAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
		info->SetSpacing(0.0f);
		CreateInfoViews(info);

		ScrollView *buttonScroll = root_->Add(new ScrollView(ORIENT_VERTICAL, new LinearLayoutParams(360, FILL_PARENT, Margins(0, 24, 20, 0))));
		LinearLayout *buttons = buttonScroll->Add(new LinearLayout(ORIENT_VERTICAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
		buttons->SetSpacing(0.0f);
		CreateButtons(buttons);
	}
	root_->SetTag("launcher");
}
