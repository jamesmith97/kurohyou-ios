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

#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "UI/MainScreen.h"

// The home screen of this fork, in place of PPSSPP's game list: a launcher for Kurohyou alone.
// It derives from MainScreen for the parts that aren't about the list, like booting a game that was
// opened from another app, or waiting for iCloud to download it.
class LauncherScreen : public MainScreen {
public:
	LauncherScreen();
	~LauncherScreen();

	const char *tag() const override { return "Launcher"; }

protected:
	void CreateViews() override;
	void DrawBackground(UIContext &dc) override;
	void update() override;
	void deviceLost() override;
	void deviceRestored(Draw::DrawContext *draw) override;
	void dialogFinished(const Screen *dialog, DialogResult result) override;

private:
	enum class GameState {
		NONE,      // No file picked, and none found yet.
		CHECKING,  // Reading the disc ID.
		READY,
		OTHER_GAME,
		UNREADABLE,
	};

	void SetGame(const Path &path, bool save);
	void PickGame();
	void Play(bool resume);
	void CheckGame();
	void SearchForGame();
	void AddCandidates(const Path &dir);

	void CreateInfoViews(UI::LinearLayout *parent);
	void CreateButtons(UI::LinearLayout *parent);

	Path gamePath_;
	GameState state_ = GameState::NONE;
	bool cloudFile_ = false;  // In iCloud Drive and not on the device, so nothing is known about it.
	std::string discID_;
	std::string resumeDate_;  // Of the newest save state. Empty if there's none.

	// Files that might be the game, with the size they had when we looked at them. A file that's
	// still being copied can't be read yet, so it's looked at again when the size changes.
	std::map<std::string, uint64_t> candidates_;
	double nextSearch_ = 0.0;

	Draw::Texture *background_ = nullptr;
	bool backgroundLoaded_ = false;  // Or failed to.
};

// Whether this is a disc ID of Kurohyou: Ryu ga Gotoku Shinshou.
bool IsKurohyouID(std::string_view discID);
