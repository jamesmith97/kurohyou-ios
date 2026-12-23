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

bool IsKurohyouID(std::string_view discID) {
	return discID == "ULJM05713" || discID == "NPJH50333";
}

Screen *CreateHomeScreen() {
	return new LauncherScreen();
}

// The name of the game, with a red bar to the left of it.
class LauncherTitleView : public UI::InertView {
public:
	explicit LauncherTitleView(UI::LayoutParams *layoutParams) : InertView(layoutParams) {}

	void GetContentDimensions(const UIContext &dc, float &w, float &h) const override {
		w = 0.0f;
		h = 96.0f;
	}
	void Draw(UIContext &dc) override {
		dc.FillRect(UI::Drawable(ACCENT_COLOR), Bounds(bounds_.x, bounds_.y + 4.0f, 6.0f, bounds_.h - 8.0f));
		dc.SetFontScale(1.6f, 1.6f);
		dc.DrawText(dc.GetTheme().uiFontBig, "KUROHYOU", bounds_.x + 22.0f, bounds_.y + 2.0f, 0xFFFFFFFF);
		dc.SetFontScale(1.0f, 1.0f);
		dc.DrawText(dc.GetTheme().uiFontSmall, "Ryu ga Gotoku Shinshou", bounds_.x + 22.0f, bounds_.y2() - 8.0f, DIM_TEXT_COLOR, ALIGN_BOTTOMLEFT);
	}
	std::string DescribeText() const override { return "Kurohyou: Ryu ga Gotoku Shinshou"; }
};

LauncherScreen::LauncherScreen() {
	Path saved(g_Config.sLauncherGamePath);
	if (!saved.empty()) {
		// On iOS, the app's folder moves with each update, and files elsewhere need their access renewed.
		TryUpdateSavedPath(&saved);
		if (File::Exists(saved)) {
			SetGame(saved, false);
		}
	}
}

LauncherScreen::~LauncherScreen() {
	if (background_) {
		background_->Release();
	}
}

void LauncherScreen::SetGame(const Path &path, bool save) {
	gamePath_ = path;
	discID_.clear();
	resumeDate_.clear();
	cloudFile_ = false;
	state_ = path.empty() ? GameState::NONE : GameState::CHECKING;
	if (save) {
		g_Config.sLauncherGamePath = path.ToString();
		g_Config.Save("LauncherScreen::SetGame");
	}
}

void LauncherScreen::PickGame() {
	auto mm = GetI18NCategory(I18NCat::MAINMENU);
	System_BrowseForFile(GetRequesterToken(), mm->T("Choose game file"), BrowseFileType::BOOTABLE, [this](std::string_view value, int) {
		const Path path(value);
		// The file may have been replaced since we last read it.
		g_gameInfoCache->Forget(path);
		SetGame(path, true);
		RecreateViews();
	});
}

void LauncherScreen::Play(bool resume) {
	SetLoadNewestStateOnNextBoot(resume);
	System_PostUIMessage(UIMessage::REQUEST_GAME_BOOT, gamePath_.ToString());
}

void LauncherScreen::CheckGame() {
	std::shared_ptr<GameInfo> info = g_gameInfoCache->GetInfo(nullptr, gamePath_, GameInfoFlags::FILE_TYPE | GameInfoFlags::PARAM_SFO);
	if (!info->Ready(GameInfoFlags::FILE_TYPE | GameInfoFlags::PARAM_SFO)) {
		return;
	}

	discID_ = info->id;
	cloudFile_ = info->notDownloaded;
	if (cloudFile_) {
		// Starting it downloads it, with a progress bar.
		state_ = GameState::READY;
	} else if (IsKurohyouID(discID_)) {
		state_ = GameState::READY;
		const std::string prefix = SaveState::GetGamePrefix(info->GetParamSFO());
		SaveState::Rescan(prefix);
		const int slot = SaveState::GetNewestSlot(prefix);
		if (slot >= 0) {
			resumeDate_ = SaveState::GetSlotDateAsString(prefix, slot);
		}
	} else {
		state_ = discID_.empty() ? GameState::UNREADABLE : GameState::OTHER_GAME;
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
		AddCandidates(GetSysDirectory(DIRECTORY_GAME));
		const Path installed = GetSysDirectory(DIRECTORY_GAME) / "NPJH50333";
		if (File::Exists(installed / "EBOOT.PBP")) {
			candidates_.emplace(installed.ToString(), 0);
		}
		// A game opened from the Files app ends up here.
		for (const std::string &recent : g_recentFiles.GetRecentFiles()) {
			candidates_.emplace(recent, 0);
		}
	}

	for (const auto &[name, size] : candidates_) {
		const Path path(name);
		std::shared_ptr<GameInfo> info = g_gameInfoCache->GetInfo(nullptr, path, GameInfoFlags::FILE_TYPE | GameInfoFlags::PARAM_SFO);
		if (info->Ready(GameInfoFlags::FILE_TYPE | GameInfoFlags::PARAM_SFO) && IsKurohyouID(info->id)) {
			SetGame(path, true);
			return;
		}
	}
}

void LauncherScreen::update() {
	MainScreen::update();
	if (state_ == GameState::NONE) {
		SearchForGame();
	}
	if (state_ == GameState::CHECKING) {
		CheckGame();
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

	parent->Add(new LauncherTitleView(new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	parent->Add(new Spacer(20.0f));

	// In landscape, keep the text off the man in the background.
	const Size textWidth = GetDeviceOrientation() == DeviceOrientation::Portrait ? FILL_PARENT : 400.0f;
	const auto addText = [&](std::string_view text, uint32_t color, bool small) {
		TextView *view = parent->Add(new TextView(text, FLAG_WRAP_TEXT, small, new LinearLayoutParams(textWidth, WRAP_CONTENT, Margins(0, 4))));
		view->SetTextColor(color);
	};

	switch (state_) {
	case GameState::NONE:
		addText(mm->T("Add your game to start"), 0xFFFFFFFF, false);
		addText(mm->T("LauncherHowTo", "Choose the ISO made from your own disc, or put it in this app's folder in the Files app. It's found by itself there."), DIM_TEXT_COLOR, true);
		break;
	case GameState::CHECKING:
		addText(mm->T("Checking the game file..."), 0xFFFFFFFF, false);
		break;
	case GameState::READY:
	case GameState::OTHER_GAME:
	{
		if (!cloudFile_) {
			parent->Add(new GameImageView(gamePath_, GameInfoFlags::ICON, new LinearLayoutParams(216, 120, Margins(0, 0, 0, 8))));
		}
		std::string file = gamePath_.GetFilename();
		if (!discID_.empty()) {
			file = discID_ + "  ·  " + file;
		}
		addText(file, DIM_TEXT_COLOR, true);
		if (!resumeDate_.empty()) {
			addText(std::string(mm->T("Last save state")) + ": " + resumeDate_, DIM_TEXT_COLOR, true);
		}
		if (cloudFile_) {
			addText(mm->T("This file is in iCloud and will be downloaded first"), 0xFFFFFFFF, true);
		} else if (state_ == GameState::OTHER_GAME) {
			addText(mm->T("LauncherOtherGame", "This isn't Kurohyou 1 (ULJM-05713 or NPJH-50333)"), 0xFF6CC8FF, false);
		}
		break;
	}
	case GameState::UNREADABLE:
		addText(gamePath_.GetFilename(), DIM_TEXT_COLOR, true);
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

	View *focus = nullptr;
	if (state_ == GameState::READY || state_ == GameState::OTHER_GAME) {
		ChoiceGroup *play = buttons->Add(new ChoiceGroup());
		play->SetOrnament(0, 1.0f);
		if (!resumeDate_.empty()) {
			Choice *resume = play->Add(new Choice(mm->T("Continue"), ImageID("I_PLAY")));
			resume->OnClick.Add([this](EventParams &) { Play(true); });
			resume->SetHighlighted(true);
			focus = resume;
		}
		Choice *start = play->Add(new Choice(mm->T("Start game"), resumeDate_.empty() ? ImageID("I_PLAY") : ImageID("I_ROTATE_LEFT")));
		start->OnClick.Add([this](EventParams &) { Play(false); });
		if (!focus) {
			start->SetHighlighted(true);
			focus = start;
		}
	}

	ChoiceGroup *more = buttons->Add(new ChoiceGroup());
	more->SetOrnament(1, 1.0f);
	if (System_GetPropertyBool(SYSPROP_HAS_FILE_BROWSER)) {
		Choice *pick = more->Add(new Choice(state_ == GameState::NONE ? mm->T("Choose game file") : mm->T("Change game file"), ImageID("I_FOLDER_OPEN")));
		pick->OnClick.Add([this](EventParams &) { PickGame(); });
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
