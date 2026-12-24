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

// The home screen of this fork, in place of PPSSPP's game list: a launcher for the two Kurohyou games.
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

	// What's known about one of the two games.
	struct Game {
		Path path;
		GameState state = GameState::NONE;
		bool cloudFile = false;  // In iCloud Drive and not on the device, so nothing is known about it.
		std::string discID;
		std::string resumeDate;  // Of the newest save state. Empty if there's none.
	};

	Game &Current() { return games_[part_]; }
	void SetPart(int part);
	void SetGame(int part, const Path &path);
	void PickGame();
	void Play(bool resume);
	void CheckGame(int part);
	void SearchForGame();
	void AddCandidates(const Path &dir);

	void CreateInfoViews(UI::LinearLayout *parent);
	void CreateButtons(UI::LinearLayout *parent);

	static constexpr int NUM_PARTS = 2;
	Game games_[NUM_PARTS];
	int part_ = 0;  // The one shown.
	bool partChosen_ = false;  // By the user, so don't switch to the other when it's found.
	bool picking_ = false;  // The file picker is open, or iOS is copying the file into the app.

	// Files that might be the game, with the size they had when we looked at them. A file that's
	// still being copied can't be read yet, so it's looked at again when the size changes.
	std::map<std::string, uint64_t> candidates_;
	double nextSearch_ = 0.0;

	Draw::Texture *background_ = nullptr;
	bool backgroundLoaded_ = false;  // Or failed to.
};

// Which of the games has this disc ID: 0 for Kurohyou: Ryu ga Gotoku Shinshou, 1 for
// Kurohyou 2: Ryu ga Gotoku Ashura Hen, -1 for neither.
int KurohyouPart(std::string_view discID);
