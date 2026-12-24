// Copyright (c) 2013- PPSSPP Project.

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.0 or later versions.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License 2.0 for more details.

// A copy of the GPL 2.0 should have been included with the program.
// If not, see http://www.gnu.org/licenses/

// Official git repository and contact information can be found at
// https://github.com/hrydgard/ppsspp and http://www.ppsspp.org/.

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "Common/Data/Color/RGBAUtil.h"
#include "Common/Render/DrawBuffer.h"
#include "Common/Data/Text/I18n.h"
#include "Common/Math/math_util.h"
#include "Common/StringUtils.h"
#include "Common/System/Display.h"
#include "Common/System/System.h"
#include "Common/UI/Context.h"
#include "Common/UI/PopupScreens.h"
#include "Common/UI/ScreenManager.h"

#include "Common/CommonTypes.h"
#include "Common/Log.h"
#include "Core/Config.h"
#include "Core/System.h"
#include "GPU/Common/PresentationCommon.h"
#include "UI/GamepadEmu.h"
#include "UI/TouchControlLayoutScreen.h"
#include "UI/TouchControlVisibilityScreen.h"


static u32 GetButtonColor() {
	return g_Config.iTouchButtonStyle != 0 ? 0xFFFFFF : 0xc0b080;
}

class DragDropButton : public MultiTouchButton {
public:
	DragDropButton(ConfigTouchPos &pos, const char *key, ImageID bgImg, ImageID img, const Bounds &screenBounds)
	: MultiTouchButton(key, bgImg, bgImg, img, pos.scale, new UI::AnchorLayoutParams(pos.x * screenBounds.w, pos.y * screenBounds.h, UI::NONE, UI::NONE, UI::Centering::Both)),
		screenBounds_(screenBounds), pos_(pos), theScale_(pos.scale), x_(pos.x), y_(pos.y) {
		scale_ = theScale_;
	}

	bool IsDownVisually() const override {
		// Don't want the button to enlarge and throw the user's perspective
		// of button size off whack. Also, the other purpose of IsDown is to prevent auto-hide,
		// but it's not relevant here.
		return false;
	};

	void Draw(UIContext &dc) override {
		scale_ = theScale_;
		MultiTouchButton::Draw(dc);
	}

	virtual void SavePosition() {
		x_ = (bounds_.centerX() - screenBounds_.x) / screenBounds_.w;
		y_ = (bounds_.centerY() - screenBounds_.y) / screenBounds_.h;
		scale_ = theScale_;
	}

	virtual float GetScale() const { return theScale_; }
	virtual void SetScale(float s) { theScale_ = s; scale_ = s; }

	virtual float GetSpacing() const { return 1.0f; }
	virtual void SetSpacing(float s) { }
	virtual bool HasSpacing() const { return false; }
	virtual const char *SpacingLabel() const { return "Button spacing"; }
	// Whether the spacing should follow the size, to keep the shape of a group of buttons.
	virtual bool SpacingFollowsScale() const { return false; }

	virtual void Hide() { pos_.show = false; }
	const std::string &Key() const { return key_; }

	virtual bool Contains(float x, float y) {
		const float thresholdFactor = 0.25f;
		const float thresholdW = thresholdFactor * bounds_.w;
		const float thresholdH = thresholdFactor * bounds_.h;

		Bounds tolerantBounds(bounds_.x - thresholdW * 0.5, bounds_.y - thresholdH * 0.5 , bounds_.w + thresholdW, bounds_.h + thresholdH);
		return tolerantBounds.Contains(x, y);
	}

protected:
	const Bounds &screenBounds_;
	ConfigTouchPos &pos_;
	float &theScale_;
	float &x_, &y_;
};

class PSPActionButtons : public DragDropButton {
public:
	PSPActionButtons(ConfigTouchPos &pos, const char *key, float &spacing, const Bounds &screenBounds)
		: DragDropButton(pos, key, ImageID::invalid(), ImageID::invalid(), screenBounds), spacing_(spacing) {
		using namespace UI;
		roundId_ = g_Config.iTouchButtonStyle ? ImageID("I_ROUND_LINE") : ImageID("I_ROUND");
	};

	// They don't use the shared flag.
	void Hide() override {
		TouchControlConfig &touch = g_Config.GetTouchControlsConfig(g_display.GetDeviceOrientation());
		touch.bShowTouchCircle = touch.bShowTouchCross = touch.bShowTouchTriangle = touch.bShowTouchSquare = false;
	}

	void setCircleVisibility(bool visible) {
		circleVisible_ = visible;
	}

	void setCrossVisibility(bool visible) {
		crossVisible_ = visible;
	}

	void setTriangleVisibility(bool visible) {
		triangleVisible_ = visible;
	}

	void setSquareVisibility(bool visible) {
		squareVisible_ = visible;
	}

	void Draw(UIContext &dc) override {
		scale_ = theScale_;
		float opacity = GamepadGetOpacity();
		uint32_t colorBg = colorAlpha(GetButtonColor(), opacity);
		uint32_t color = colorAlpha(0xFFFFFF, opacity);

		int centerX = bounds_.centerX();
		int centerY = bounds_.centerY();

		float spacing = spacing_ * baseActionButtonSpacing;
		if (circleVisible_) {
			dc.Draw()->DrawImageRotated(roundId_, centerX + spacing, centerY, scale_, 0, colorBg, false);
			dc.Draw()->DrawImageRotated(circleId_,  centerX + spacing, centerY, scale_, 0, color, false);
		}

		if (crossVisible_) {
			dc.Draw()->DrawImageRotated(roundId_, centerX, centerY + spacing, scale_, 0, colorBg, false);
			dc.Draw()->DrawImageRotated(crossId_, centerX, centerY + spacing, scale_, 0, color, false);
		}

		if (triangleVisible_) {
			float y = centerY - spacing;
			y -= 2.8f * scale_;
			dc.Draw()->DrawImageRotated(roundId_, centerX, centerY - spacing, scale_, 0, colorBg, false);
			dc.Draw()->DrawImageRotated(triangleId_, centerX, y, scale_, 0, color, false);
		}

		if (squareVisible_) {
			dc.Draw()->DrawImageRotated(roundId_, centerX - spacing, centerY, scale_, 0, colorBg, false);
			dc.Draw()->DrawImageRotated(squareId_, centerX - spacing, centerY, scale_, 0, color, false);
		}
	};

	void GetContentDimensions(const UIContext &dc, float &w, float &h) const override {
		const AtlasImage *image = dc.Draw()->GetAtlas()->getImage(roundId_);
		const float imageW = image ? image->w : 0.0f;
		const float imageH = image ? image->h : 0.0f;

		w = (2.0f * baseActionButtonSpacing * spacing_) + imageW * scale_;
		h = (2.0f * baseActionButtonSpacing * spacing_) + imageH * scale_;
	}

	float GetSpacing() const override { return spacing_; }
	void SetSpacing(float s) override { spacing_ = s; }
	bool HasSpacing() const override { return true; }
	bool SpacingFollowsScale() const override { return true; }

	bool Contains(float x, float y) override {
		float xFac = 0.0f;
		float wFac = 0.0f;
		float yFac = 0.0f;
		float hFac = 0.0f;

		// Many cases sadly...
		if (circleVisible_ && !squareVisible_) {
			if (crossVisible_ || triangleVisible_) {
				xFac = 1.0f;
				wFac = -1.0f;
			} else {
				xFac = 2.0f;
				wFac = -2.0f;
				yFac = 1.0f;
				hFac = -2.0f;
			}
		} else if (!circleVisible_ && squareVisible_) {
			if (crossVisible_ || triangleVisible_) {
				wFac = -1.0f;
			} else {
				wFac = -2.0f;
				yFac = 1.0f;
				hFac = -2.0f;
			}
		} else if (circleVisible_ && squareVisible_ && !crossVisible_ && !triangleVisible_) {
			yFac = 1.0f;
			hFac = -2.0f;
		}

		// No else here is intentional
		if (crossVisible_ && !triangleVisible_) {
			if (circleVisible_ || squareVisible_) {
				yFac = 1.0f;
				hFac = -1.0f;
			} else {
				yFac = 2.0f;
				hFac = -2.0f;
				xFac = 1.0f;
				wFac = -2.0f;
			}
		} else if (!crossVisible_ && triangleVisible_) {
			if (circleVisible_ || squareVisible_) {
				hFac = -1.0f;
			} else {
				hFac = -2.0f;
				xFac = 1.0f;
				wFac = -2.0f;
			}
		} else if (!circleVisible_ && !squareVisible_ && crossVisible_ && triangleVisible_) {
			xFac = 1.0f;
			wFac = -2.0f;
		}

		const float thresholdFactor = 0.25f;
		const float thresholdW = thresholdFactor * bounds_.w;
		const float thresholdH = thresholdFactor * bounds_.h;

		float tolerantX = bounds_.x - thresholdW*0.5 + xFac*baseActionButtonSpacing*spacing_;
		float tolerantY = bounds_.y - thresholdH*0.5 + yFac*baseActionButtonSpacing*spacing_;
		float tolerantW = bounds_.w + thresholdW + wFac*baseActionButtonSpacing*spacing_;
		float tolerantH = bounds_.h + thresholdH + hFac*baseActionButtonSpacing*spacing_;

		Bounds tolerantBounds(tolerantX, tolerantY, tolerantW, tolerantH);
		return tolerantBounds.Contains(x, y);
	}

private:
	bool circleVisible_ = true, crossVisible_ = true, triangleVisible_ = true, squareVisible_ = true;

	ImageID roundId_ = ImageID::invalid();
	ImageID circleId_ = ImageID("I_CIRCLE");
	ImageID crossId_ = ImageID("I_CROSS");
	ImageID triangleId_ = ImageID("I_TRIANGLE");
	ImageID squareId_ = ImageID("I_SQUARE");

	float &spacing_;
};

class PSPDPadButtons : public DragDropButton {
public:
	PSPDPadButtons(ConfigTouchPos &pos, const char *key, float &spacing, const Bounds &screenBounds)
		: DragDropButton(pos, key, ImageID::invalid(), ImageID::invalid(), screenBounds), spacing_(spacing) {
	}

	void Draw(UIContext &dc) override {
		scale_ = theScale_;
		float opacity = GamepadGetOpacity();
		uint32_t colorBg = colorAlpha(GetButtonColor(), opacity);
		uint32_t color = colorAlpha(0xFFFFFF, opacity);

		static const float xoff[4] = {1, 0, -1, 0};
		static const float yoff[4] = {0, 1, 0, -1};

		ImageID dirImage = g_Config.iTouchButtonStyle ? ImageID("I_DIR_LINE") : ImageID("I_DIR");

		for (int i = 0; i < 4; i++) {
			float r = D_pad_Radius * spacing_;
			float x = bounds_.centerX() + xoff[i] * r;
			float y = bounds_.centerY() + yoff[i] * r;
			float x2 = bounds_.centerX() + xoff[i] * (r + 10.f * scale_);
			float y2 = bounds_.centerY() + yoff[i] * (r + 10.f * scale_);
			float angle = i * M_PI / 2;

			dc.Draw()->DrawImageRotated(dirImage, x, y, scale_, angle + PI, colorBg, false);
			dc.Draw()->DrawImageRotated(ImageID("I_ARROW"), x2, y2, scale_, angle + PI, color);
		}
	}

	void GetContentDimensions(const UIContext &dc, float &w, float &h) const override {
		const AtlasImage *image = dc.Draw()->GetAtlas()->getImage(ImageID("I_DIR"));
		w = 2.0f * D_pad_Radius * spacing_ + (image ? image->w : 0.0f) * scale_;
		h = w;
	};

	float GetSpacing() const override { return spacing_; }
	void SetSpacing(float s) override { spacing_ = s; }
	bool HasSpacing() const override { return true; }
	bool SpacingFollowsScale() const override { return true; }

private:
	float &spacing_;
};

class PSPStickDragDrop : public DragDropButton {
public:
	PSPStickDragDrop(ConfigTouchPos &pos, const char *key, ImageID bgImg, ImageID img, const Bounds &screenBounds, float &spacing)
		: DragDropButton(pos, key, bgImg, img, screenBounds), spacing_(spacing) {
	}

	void Draw(UIContext &dc) override {
		scale_ = theScale_;

		float opacity = GamepadGetOpacity();
		uint32_t colorBg = colorAlpha(GetButtonColor(), opacity);

		const ImageID stickImage = g_Config.iTouchButtonStyle ? ImageID("I_STICK_LINE") : ImageID("I_STICK");
		const ImageID stickBg = g_Config.iTouchButtonStyle ? ImageID("I_STICK_BG_LINE") : ImageID("I_STICK_BG");

		dc.Draw()->DrawImage(stickBg, bounds_.centerX(), bounds_.centerY(), scale_, colorBg, ALIGN_CENTER);
		dc.Draw()->DrawImage(stickImage, bounds_.centerX(), bounds_.centerY(), scale_ * spacing_, colorBg, ALIGN_CENTER);

	}

	// The size of the head, in relation to the rest.
	bool HasSpacing() const override { return true; }
	const char *SpacingLabel() const override { return "Stick size"; }
	float GetSpacing() const override { return spacing_; }
	void SetSpacing(float s) override { spacing_ = s; }

private:
	float &spacing_;
};

class SnapGrid : public UI::View {
public:
	SnapGrid(int leftMargin, int rightMargin, int topMargin, int bottomMargin, u32 color)
		: UI::View(), x1(leftMargin), x2(rightMargin), y1(topMargin), y2(bottomMargin), col(color) {}

	void Draw(UIContext &dc) override {
		if (g_Config.bTouchSnapToGrid) {
			dc.Flush();
			dc.BeginNoTex();
			float xOffset = bounds_.x;
			float yOffset = bounds_.y;

			dc.Draw()->Rect((x1+x2)/2 + xOffset - g_display.pixel_in_dps_x, y1 + yOffset, 3.0f * g_display.pixel_in_dps_x, y2-y1, col);
			dc.Draw()->Rect(x1 + xOffset, (y1+y2)/2 + yOffset - g_display.pixel_in_dps_y, x2-x1, 3.0f * g_display.pixel_in_dps_y, col);

			for (int x = x1 + (x1+x2)/2 % g_Config.iTouchSnapGridSize; x < x2; x += g_Config.iTouchSnapGridSize)
				dc.Draw()->vLine(x + xOffset, y1 + yOffset, y2 + yOffset, col);
			for (int y = y1 + (y1+y2)/2 % g_Config.iTouchSnapGridSize; y < y2; y += g_Config.iTouchSnapGridSize)
				dc.Draw()->hLine(x1 + xOffset, y + yOffset, x2 + xOffset, col);

			dc.Flush();
			dc.Begin();
		}
	}

	std::string DescribeText() const override {
		return "";
	}

private:
	int x1, x2, y1, y2;
	u32 col;
};

static constexpr float MIN_SCALE = 0.5f;
static constexpr float MAX_SCALE = 3.0f;
static constexpr u32 SELECTION_COLOR = 0xFF3A32E0;  // ABGR: red, like the theme's.

// The touch buttons, where they are in the game. Tap one to select it, drag it to move it, and pinch
// anywhere to resize the selected one.
class ControlLayoutView : public UI::AnchorLayout {
public:
	ControlLayoutView(DeviceOrientation orientation, std::string *selectedKey, UI::LayoutParams *layoutParams)
		: UI::AnchorLayout(layoutParams), selectedKey_(selectedKey), deviceOrientation_(orientation) {
		SetClip(true);
	}

	bool Touch(const TouchInput &input) override;
	void CreateViews();
	void Draw(UIContext& ui) override;
	bool HasCreatedViews() const {
		return !controls_.empty();
	}

	// Touches that start on this view are left to it.
	void SetPanel(const UI::View *panel) { panel_ = panel; }

	DragDropButton *Selected() const { return selected_; }
	bool IsMoving() const { return moving_ || pinching_; }
	void ScaleSelected(float newScale);

private:
	DragDropButton *FindControl(float x, float y) const;
	void Select(DragDropButton *control);

	std::vector<DragDropButton *> controls_;
	DragDropButton *selected_ = nullptr;
	std::string *selectedKey_;  // Outlives this view, to keep the selection when the views are recreated.
	const UI::View *panel_ = nullptr;

	struct Pointer {
		int id;
		float x, y;
	};
	std::vector<Pointer> pointers_;  // The fingers on this view, in the order they came.

	bool dragging_ = false;  // A finger is on the selected control,
	bool moving_ = false;    // and has moved enough to not be a tap.
	bool pinching_ = false;
	float startObjectX_ = 0.0f;
	float startObjectY_ = 0.0f;
	float startDragX_ = 0.0f;
	float startDragY_ = 0.0f;
	float startPinch_ = 1.0f;
	float startScale_ = 1.0f;

	DeviceOrientation deviceOrientation_;
};

static Point2D ClampTo(const Point2D &p, const Bounds &b) {
	return Point2D(clamp_value(p.x, b.x, b.x + b.w), clamp_value(p.y, b.y, b.y + b.h));
}

void ControlLayoutView::Select(DragDropButton *control) {
	selected_ = control;
	*selectedKey_ = control ? control->Key() : "";
}

void ControlLayoutView::ScaleSelected(float newScale) {
	if (!selected_) {
		return;
	}
	const float oldScale = selected_->GetScale();
	newScale = clamp_value(newScale, MIN_SCALE, MAX_SCALE);
	if (selected_->SpacingFollowsScale() && oldScale > 0.0f) {
		selected_->SetSpacing(clamp_value(selected_->GetSpacing() * newScale / oldScale, MIN_SCALE, MAX_SCALE));
	}
	selected_->SetScale(newScale);
}

bool ControlLayoutView::Touch(const TouchInput &touch) {
	using namespace UI;

	auto pinchDistance = [this]() {
		return std::max(hypotf(pointers_[0].x - pointers_[1].x, pointers_[0].y - pointers_[1].y), 20.0f);
	};
	auto pointer = std::find_if(pointers_.begin(), pointers_.end(), [&](const Pointer &p) { return p.id == touch.id; });

	if (touch.flags & TouchInputFlags::RELEASE_ALL) {
		if (selected_ && moving_) {
			selected_->SavePosition();
		}
		pointers_.clear();
		dragging_ = moving_ = pinching_ = false;
		return false;
	}

	if ((touch.flags & TouchInputFlags::DOWN) && pointer == pointers_.end()) {
		if (!bounds_.Contains(touch.x, touch.y) || (panel_ && panel_->GetVisibility() == V_VISIBLE && panel_->GetBounds().Contains(touch.x, touch.y))) {
			return false;
		}
		pointers_.push_back({ touch.id, touch.x, touch.y });
		if (pointers_.size() == 1) {
			if (DragDropButton *control = FindControl(touch.x, touch.y)) {
				Select(control);
				dragging_ = true;
				startDragX_ = touch.x;
				startDragY_ = touch.y;
				const auto &params = control->GetLayoutParams()->As<AnchorLayoutParams>();
				startObjectX_ = params->left;
				startObjectY_ = params->top;
			}
		} else if (pointers_.size() == 2 && selected_) {
			// From here on, the fingers only resize.
			if (moving_) {
				selected_->SavePosition();
			}
			dragging_ = moving_ = false;
			pinching_ = true;
			startPinch_ = pinchDistance();
			startScale_ = selected_->GetScale();
		}
		return true;
	}

	if (pointer == pointers_.end()) {
		return false;
	}

	if (touch.flags & TouchInputFlags::MOVE) {
		pointer->x = touch.x;
		pointer->y = touch.y;
		if (pinching_) {
			ScaleSelected(startScale_ * pinchDistance() / startPinch_);
		} else if (dragging_) {
			const float dx = touch.x - startDragX_;
			const float dy = touch.y - startDragY_;
			if (hypotf(dx, dy) > 8.0f) {
				moving_ = true;
			}
			if (moving_) {
				// Allow placing the control halfway outside the play area.
				// Control coordinates are relative inside the bounds.
				const Bounds validRange(0.0f, 0.0f, bounds_.w, bounds_.h);
				Point2D newPos(startObjectX_ + dx, startObjectY_ + dy);
				if (g_Config.bTouchSnapToGrid) {
					newPos.x -= fmod(newPos.x - validRange.w/2, g_Config.iTouchSnapGridSize);
					newPos.y -= fmod(newPos.y - validRange.h/2, g_Config.iTouchSnapGridSize);
				}
				newPos = ClampTo(newPos, validRange);
				selected_->ReplaceLayoutParams(new AnchorLayoutParams(newPos.x, newPos.y, NONE, NONE, Centering::Both));
			}
		}
	}
	if (touch.flags & TouchInputFlags::UP) {
		if (moving_) {
			selected_->SavePosition();
		}
		pointers_.erase(pointer);
		dragging_ = moving_ = pinching_ = false;
	}
	return true;
}

void ControlLayoutView::Draw(UIContext& dc) {
	float opacity = g_Config.iTouchButtonOpacity / 100.0f;
	GamepadUpdateOpacity(std::max(0.5f, opacity));
	using namespace UI;
	dc.FillRect(Drawable(0x70000000), bounds_);
	dc.Flush();
	UI::AnchorLayout::Draw(dc);
	if (selected_) {
		const Bounds frame = selected_->GetBounds().Expand(8.0f);
		dc.Draw()->DrawRoundRect(frame, 12.0f, colorAlpha(SELECTION_COLOR, 0.18f));
		dc.Draw()->DrawRoundRect(frame, 12.0f, SELECTION_COLOR, RoundRectStyle::OutlineThin);
	}
}

void ControlLayoutView::CreateViews() {
	using namespace CustomKeyData;
	const Bounds &bounds = GetBounds();
	if (bounds.w == 0.0f || bounds.h == 0.0f) {
		// Layout hasn't happened yet, return.
		// See comment in TouchControlLayoutScreen::update().
		return;
	}

	// Create all the subviews.
	TouchControlConfig &touch = g_Config.GetTouchControlsConfig(deviceOrientation_);

	if (touch.bShowTouchCircle || touch.bShowTouchCross || touch.bShowTouchTriangle || touch.bShowTouchSquare) {
		PSPActionButtons *actionButtons = new PSPActionButtons(touch.touchActionButtonCenter, "Action buttons", touch.fActionButtonSpacing, bounds);
		actionButtons->setCircleVisibility(touch.bShowTouchCircle);
		actionButtons->setCrossVisibility(touch.bShowTouchCross);
		actionButtons->setTriangleVisibility(touch.bShowTouchTriangle);
		actionButtons->setSquareVisibility(touch.bShowTouchSquare);
		controls_.push_back(actionButtons);
	}

	ImageID rectImage = g_Config.iTouchButtonStyle ? ImageID("I_RECT_LINE") : ImageID("I_RECT");
	ImageID roundImage = g_Config.iTouchButtonStyle ? ImageID("I_ROUND_LINE") : ImageID("I_ROUND");
	ImageID shoulderImage = g_Config.iTouchButtonStyle ? ImageID("I_SHOULDER_LINE") : ImageID("I_SHOULDER");
	ImageID stickImage = g_Config.iTouchButtonStyle ? ImageID("I_STICK_LINE") : ImageID("I_STICK");
	ImageID stickBg = g_Config.iTouchButtonStyle ? ImageID("I_STICK_BG_LINE") : ImageID("I_STICK_BG");

	auto addDragDropButton = [&](ConfigTouchPos &pos, const char *key, ImageID bgImg, ImageID img) {
		DragDropButton *b = nullptr;
		if (pos.show) {
			b = new DragDropButton(pos, key, bgImg, img, bounds);
			controls_.push_back(b);
		}
		return b;
	};

	if (touch.touchDpad.show) {
		controls_.push_back(new PSPDPadButtons(touch.touchDpad, "D-pad", touch.fDpadSpacing, bounds));
	}

	addDragDropButton(touch.touchPauseKey, "Pause button", roundImage, ImageID("I_HAMBURGER"));

	addDragDropButton(touch.touchEditKey, "Edit button", roundImage, ImageID("I_EDIT_TEXT"));

	addDragDropButton(touch.touchSelectKey, "Select button", rectImage, ImageID("I_SELECT"));
	addDragDropButton(touch.touchStartKey, "Start button", rectImage, ImageID("I_START"));
	addDragDropButton(touch.touchHomeKey, "Home button", rectImage, ImageID("I_HOME"));

	addDragDropButton(touch.touchFastForwardKey, "Fast-forward button", rectImage, ImageID("I_FAST_FORWARD_LINE"));
	addDragDropButton(touch.touchLKey, "Left shoulder button", shoulderImage, ImageID("I_L"));
	if (auto *rbutton = addDragDropButton(touch.touchRKey, "Right shoulder button", shoulderImage, ImageID("I_R"))) {
		rbutton->FlipImageH(true);
	}

	if (touch.touchAnalogStick.show) {
		controls_.push_back(new PSPStickDragDrop(touch.touchAnalogStick, "Left analog stick", stickBg, stickImage, bounds, touch.fLeftStickHeadScale));
	}
	if (touch.touchRightAnalogStick.show) {
		controls_.push_back(new PSPStickDragDrop(touch.touchRightAnalogStick, "Right analog stick", stickBg, stickImage, bounds, touch.fRightStickHeadScale));
	}

	auto addDragCustomKey = [&](ConfigTouchPos &pos, const char *key, const ConfigCustomButton& cfg) {
		DragDropButton *b = nullptr;
		if (pos.show) {
			b = new DragDropButton(pos, key, g_Config.iTouchButtonStyle == 0 ? customKeyShapes[cfg.shape].i : customKeyShapes[cfg.shape].l, customKeyImages[cfg.image].i, bounds);
			b->FlipImageH(customKeyShapes[cfg.shape].f);
			b->SetAngle(customKeyImages[cfg.image].r, customKeyShapes[cfg.shape].r);
			controls_.push_back(b);
		}
		return b;
	};

	for (int i = 0; i < TouchControlConfig::CUSTOM_BUTTON_COUNT; i++) {
		// Similar to GamepadEmu, we sanitize the images for valid values.
		CustomKeyData::Sanitize(g_Config.CustomButton[i]);

		char temp[64];
		snprintf(temp, sizeof(temp), "Custom %d", i + 1);
		addDragCustomKey(touch.touchCustom[i], temp, g_Config.CustomButton[i]);
	}

	for (DragDropButton *control : controls_) {
		Add(control);
		if (control->Key() == *selectedKey_) {
			selected_ = control;
		}
	}

	Add(new SnapGrid(0, bounds.w, 0, bounds.h, 0x3FFFFFFF));
}

DragDropButton *ControlLayoutView::FindControl(float x, float y) const {
	DragDropButton *bestMatch = nullptr;
	float bestDistance = 0.0f;
	for (DragDropButton *control : controls_) {
		if (control->Contains(x, y)) {
			const Bounds &bounds = control->GetBounds();
			float distance = (bounds.centerX()-x)*(bounds.centerX()-x)+(bounds.centerY()-y)*(bounds.centerY()-y);
			if (!bestMatch || distance < bestDistance) {
				bestDistance = distance;
				bestMatch = control;
			}
		}
	}
	return bestMatch;
}

// The editor's tools. Floats over the buttons, and can be dragged away by its top.
class LayoutEditorPanel : public UI::LinearLayout {
public:
	// centerX and centerY are where it is, as parts of the size of its parent.
	LayoutEditorPanel(float width, const Bounds &parentSize, float *centerX, float *centerY)
		: LinearLayout(ORIENT_VERTICAL, MakeParams(width, parentSize, *centerX, *centerY)),
		width_(width), parentW_(parentSize.w), parentH_(parentSize.h), centerX_(centerX), centerY_(centerY) {
		SetSpacing(0.0f);
		SetPadding(UI::Margins(8, 0, 8, 8));
		SetClickableBackground(true);
	}

	void SetTitle(std::string_view title) { title_ = title; }

	void Draw(UIContext &dc) override {
		dc.Draw()->DrawRoundRect(bounds_, 18.0f, 0xE61C1614);
		dc.Draw()->DrawRoundRect(bounds_, 18.0f, 0x50FFFFFF, RoundRectStyle::OutlineThin);
		dc.Draw()->DrawRoundRect(Bounds(bounds_.centerX() - 22.0f, bounds_.y + 7.0f, 44.0f, 5.0f), 2.5f, 0x80FFFFFF);
		dc.DrawText(dc.GetTheme().uiFontSmall, title_, bounds_.centerX(), bounds_.y + 30.0f, 0xFFFFFFFF, ALIGN_CENTER);
		LinearLayout::Draw(dc);
	}

	bool Touch(const TouchInput &input) override {
		const Bounds handle(bounds_.x, bounds_.y, bounds_.w, HANDLE_HEIGHT);
		if ((input.flags & TouchInputFlags::DOWN) && dragId_ == -1 && handle.Contains(input.x, input.y)) {
			dragId_ = input.id;
			offsetX_ = input.x - *centerX_ * parentW_;
			offsetY_ = input.y - *centerY_ * parentH_;
			return true;
		}
		if (dragId_ == input.id && (input.flags & TouchInputFlags::MOVE)) {
			const float halfW = std::min(bounds_.w, parentW_) * 0.5f;
			const float halfH = std::min(bounds_.h, parentH_) * 0.5f;
			*centerX_ = clamp_value(input.x - offsetX_, halfW, parentW_ - halfW) / parentW_;
			*centerY_ = clamp_value(input.y - offsetY_, halfH, parentH_ - halfH) / parentH_;
			ReplaceLayoutParams(MakeParams(width_, Bounds(0, 0, parentW_, parentH_), *centerX_, *centerY_));
			return true;
		}
		if ((dragId_ == input.id && (input.flags & TouchInputFlags::UP)) || (input.flags & TouchInputFlags::RELEASE_ALL)) {
			dragId_ = -1;
		}
		return LinearLayout::Touch(input);
	}

	static constexpr float HANDLE_HEIGHT = 48.0f;

private:
	static UI::AnchorLayoutParams *MakeParams(float width, const Bounds &parentSize, float x, float y) {
		return new UI::AnchorLayoutParams(width, UI::WRAP_CONTENT, x * parentSize.w, y * parentSize.h, UI::NONE, UI::NONE, UI::Centering::Both);
	}

	std::string title_;
	float width_;
	float parentW_;
	float parentH_;
	float *centerX_;
	float *centerY_;
	int dragId_ = -1;
	float offsetX_ = 0.0f;
	float offsetY_ = 0.0f;
};

void TouchControlLayoutScreen::resized() {
	UIBaseDialogScreen::resized();
	RecreateViews();
}

void TouchControlLayoutScreen::onFinish(DialogResult reason) {
	UIBaseDialogScreen::onFinish(reason);
	g_Config.Save("TouchControlLayoutScreen::onFinish");
}

ViewLayoutMode TouchControlLayoutScreen::LayoutMode() const {
	return TouchControlsLayoutMode();
}

void TouchControlLayoutScreen::OnReset(UI::EventParams &e) {
	auto co = GetI18NCategory(I18NCat::CONTROLS);
	auto di = GetI18NCategory(I18NCat::DIALOG);
	screenManager()->push(new UI::MessagePopupScreen(di->T("Reset"), co->T("Are you sure you want to reset the touch control layout?"), di->T("Reset"), di->T("Cancel"), [this](bool yes) {
		if (!yes) {
			return;
		}
		INFO_LOG(Log::G3D, "Resetting touch control layout to default.");

		const Bounds &bounds = GetLayoutBounds(*screenManager()->getUIContext());
		const DeviceOrientation orientation = GetDeviceOrientation();
		TouchControlConfig &touch = g_Config.GetTouchControlsConfig(orientation);
		touch.ResetLayout();
		InitPadLayout(&touch, orientation, bounds.w, bounds.h);
		RecreateViews();
	}));
};

void TouchControlLayoutScreen::dialogFinished(const Screen *dialog, DialogResult result) {
	UIBaseDialogScreen::dialogFinished(dialog, result);
	RecreateViews();
}

void TouchControlLayoutScreen::update() {
	UIBaseDialogScreen::update();

	if (!layoutView_) {
		return;
	}

	// TODO: We really, really need a cleaner solution for creating sub-views
	// of custom compound controls.
	if (!layoutView_->HasCreatedViews()) {
		layoutView_->CreateViews();
	}
	UpdatePanel();
}

void TouchControlLayoutScreen::UpdatePanel() {
	using namespace UI;
	auto co = GetI18NCategory(I18NCat::CONTROLS);
	auto mc = GetI18NCategory(I18NCat::MAPPABLECONTROLS);

	// Out of the way while something is being moved or resized.
	panel_->SetVisibility(layoutView_->IsMoving() ? V_INVISIBLE : V_VISIBLE);

	const DragDropButton *selected = layoutView_->Selected();
	const Visibility needsSelection = selected ? V_VISIBLE : V_GONE;
	sizeRow_->SetVisibility(needsSelection);
	spacingRow_->SetVisibility(selected && selected->HasSpacing() ? V_VISIBLE : V_GONE);
	// The menu button can't be hidden where there's no other way to the menu.
	hide_->SetEnabled(selected && (selected->Key() != "Pause button" || System_GetPropertyBool(SYSPROP_HAS_BACK_BUTTON)));
	grid_->SetHighlighted(g_Config.bTouchSnapToGrid);

	if (!selected) {
		panel_->SetTitle(co->T("Tap a button to edit it"));
		return;
	}
	int custom = 0;
	if (sscanf(selected->Key().c_str(), "Custom %d", &custom) == 1) {
		panel_->SetTitle(ApplySafeSubstitutions(mc->T("Custom %1"), custom));
	} else {
		panel_->SetTitle(co->T(selected->Key()));
	}
	size_->SetText(StringFromFormat("%s  %d%%", co->T_cstr("Button size"), (int)roundf(selected->GetScale() / defaultControlScale * 100.0f)));
	spacing_->SetText(StringFromFormat("%s  %d%%", co->T_cstr(selected->SpacingLabel()), (int)roundf(selected->GetSpacing() * 100.0f)));
}

void TouchControlLayoutScreen::CreateViews() {
	using namespace UI;

	// setup g_Config for button layout
	const Bounds &bounds = GetLayoutBounds(*screenManager()->getUIContext());
	const DeviceOrientation orientation = GetDeviceOrientation();
	InitPadLayout(&g_Config.GetTouchControlsConfig(orientation), orientation, bounds.w, bounds.h);

	// const bool portrait = GetDeviceOrientation() == DeviceOrientation::Portrait;

	auto co = GetI18NCategory(I18NCat::CONTROLS);
	auto di = GetI18NCategory(I18NCat::DIALOG);

	root_ = new AnchorLayout(new LayoutParams(FILL_PARENT, FILL_PARENT));
	root_->SetExclusiveTouch(true);

	layoutView_ = root_->Add(new ControlLayoutView(orientation, &selectedKey_, new AnchorLayoutParams(FILL_PARENT, FILL_PARENT, 0.0f, 0.0f, 0.0f, 0.0f)));

	panel_ = root_->Add(new LayoutEditorPanel(std::min(580.0f, bounds.w * 0.6f), bounds, &panelX_, &panelY_));
	layoutView_->SetPanel(panel_);
	panel_->Add(new Spacer(LayoutEditorPanel::HANDLE_HEIGHT));

	// Minus and plus, with the value between them.
	auto addRow = [this](LinearLayout **row, TextView **text, std::function<void(float)> change) {
		*row = panel_->Add(new LinearLayout(ORIENT_HORIZONTAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
		(*row)->SetSpacing(0.0f);
		(*row)->SetRoundCorners();
		Choice *minus = (*row)->Add(new Choice(ImageID("I_MINUS"), new LinearLayoutParams(90.0f, 52.0f)));
		minus->OnClick.Add([change](EventParams &) { change(-0.1f); });
		*text = (*row)->Add(new TextView("", ALIGN_CENTER, false, new LinearLayoutParams(0.0f, 52.0f, 1.0f)));
		Choice *plus = (*row)->Add(new Choice(ImageID("I_PLUS"), new LinearLayoutParams(90.0f, 52.0f)));
		plus->OnClick.Add([change](EventParams &) { change(0.1f); });
	};
	addRow(&sizeRow_, &size_, [this](float diff) {
		if (DragDropButton *selected = layoutView_->Selected()) {
			layoutView_->ScaleSelected(selected->GetScale() + diff * defaultControlScale);
		}
	});
	addRow(&spacingRow_, &spacing_, [this](float diff) {
		if (DragDropButton *selected = layoutView_->Selected()) {
			selected->SetSpacing(clamp_value(selected->GetSpacing() + diff, MIN_SCALE, MAX_SCALE));
		}
	});

	LinearLayout *tools = panel_->Add(new LinearLayout(ORIENT_HORIZONTAL, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	tools->SetSpacing(0.0f);
	tools->SetRoundCorners();
	panel_->SetSpacing(6.0f);
	auto addTool = [tools](std::string_view text) {
		Choice *choice = tools->Add(new Choice(text, new LinearLayoutParams(0.0f, 52.0f, 1.0f)));
		choice->SetCentered(true);
		return choice;
	};
	hide_ = addTool(co->T("Hide"));
	hide_->OnClick.Add([this](EventParams &) {
		if (DragDropButton *selected = layoutView_->Selected()) {
			selected->Hide();
			selectedKey_.clear();
			RecreateViews();
		}
	});
	addTool(co->T("Add button"))->OnClick.Add([this](EventParams &) {
		screenManager()->push(new TouchControlVisibilityScreen(gamePath_));
	});
	grid_ = addTool(di->T("Grid"));
	grid_->OnClick.Add([](EventParams &) { g_Config.bTouchSnapToGrid = !g_Config.bTouchSnapToGrid; });
	addTool(di->T("Reset"))->OnClick.Handle(this, &TouchControlLayoutScreen::OnReset);
	addTool(co->T("Done"))->OnClick.Handle<UIScreen>(this, &UIScreen::OnBack);

	UpdatePanel();
}
