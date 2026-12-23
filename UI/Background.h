#pragma once

#include <cstdint>

#include "Common/File/Path.h"
#include "Common/Math/lin/vec3.h"

class UIContext;
struct Bounds;
enum class RoundCorners : uint8_t;

namespace Draw {
class Texture;
}

extern Path boot_filename;
extern Path boot_mountIso;

void UIBackgroundInit(UIContext &dc);
void UIBackgroundShutdown();
void DrawGameBackground(UIContext &dc, const Path &gamePath, Lin::Vec3 focus, float alpha);
// Draws a part of the tattoo pattern (waves, chrysanthemums and clouds), centered on x, y in the pattern, inside a round rect.
// scale is the size of the pattern's pixels.
void DrawTattoo(UIContext &dc, const Bounds &bounds, float radius, RoundCorners corners, float x, float y, float scale, float alpha, bool fade);
// The same for buttons and groups in the UI, on the right side. For Theme::drawOrnament.
void DrawTattooOrnament(UIContext &dc, const Bounds &bounds, float radius, RoundCorners corners, int variant, float strength);

void DrawBackground(UIContext &dc, float alpha, Lin::Vec3 focus);
void DrawBackgroundTexture(UIContext &dc, Draw::Texture *texture, Lin::Vec3 focus, float alpha);

uint32_t GetBackgroundColorWithAlpha(const UIContext &dc);
