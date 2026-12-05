/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef ULTIMA8_GUMPS_CRU_TACTICAL_MAP_GUMP_H
#define ULTIMA8_GUMPS_CRU_TACTICAL_MAP_GUMP_H

#include "common/events.h"
#include "ultima/ultima8/gumps/gump.h"
#include "ultima/ultima8/gumps/modal_gump.h"
#include "ultima/ultima8/misc/classtype.h"

namespace Ultima {
namespace Ultima8 {

class TextWidget;

/**
 * Top-right translucent sci-fi radar minimap HUD for Crusader.
 * Pure runtime gump (FLAG_DONT_SAVE); never modifies savegames or blocks clicks.
 * Also drives continuous fog-of-war updates while exploring.
 */
class CruTacticalMapHudGump : public Gump {
public:
	ENABLE_RUNTIME_CLASSTYPE()

	CruTacticalMapHudGump();
	~CruTacticalMapHudGump() override;

	static void updateHud();

	void run() override;
	void PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) override;
	bool PointOnGump(int mx, int my) override { return false; }

private:
	static constexpr int HUD_W = 136;
	static constexpr int HUD_H = 104;
	static constexpr int HUD_MARGIN = 8;

	bool shouldRender() const;
};

/**
 * Full-screen/windowed interactive tactical map modal for Crusader.
 * Pauses gameplay while open; supports mouse drag/wheel, keyboard, and gamepad
 * pan/zoom/center/fog-toggle/minimap-toggle/radar-toggle.
 */
class CruTacticalMapGump : public ModalGump {
public:
	ENABLE_RUNTIME_CLASSTYPE()

	CruTacticalMapGump();
	~CruTacticalMapGump() override;

	static void toggle();
	static CruTacticalMapGump *getActive();

	void InitGump(Gump *newparent, bool take_focus = true) override;
	void RenderSurfaceChanged() override;
	void Close(bool no_del = false) override;
	void run() override;
	void PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) override;

	bool OnKeyDown(int key, int mod) override;
	bool OnKeyUp(int key) override;
	Gump *onMouseDown(int button, int32 mx, int32 my) override;
	void onMouseUp(int button, int32 mx, int32 my) override;
	void onMouseOver() override {}

	//! Forwarded from Ultima8Engine while this modal is active
	void onMouseWheel(int dir);
	bool onJoyButtonDown(uint8 button);
	bool onJoyButtonUp(uint8 button);
	bool onJoyAxis(uint8 axis, int16 position);

	void ChildNotify(Gump *child, uint32 message) override;

private:
	enum ButtonId {
		BTN_CLOSE = 1,
		BTN_TOGGLE_FOG = 2,
		BTN_TOGGLE_MINIMAP = 3,
		BTN_TOGGLE_RADAR = 4,
		BTN_CENTER = 5,
		BTN_ZOOM_IN = 6,
		BTN_ZOOM_OUT = 7
	};

	Common::Rect32 _mapViewport;
	Common::Rect32 _panelRect;
	int32 _viewCenterX;
	int32 _viewCenterY;
	int32 _refZ;
	float _scale;

	bool _dragging;
	int32 _dragLastMx;
	int32 _dragLastMy;

	// Held pan keys & gamepad stick state
	bool _panUp;
	bool _panDown;
	bool _panLeft;
	bool _panRight;
	int16 _stickX;
	int16 _stickY;
	uint32 _openTimeMs;

	bool _l10nActive;
	int _uiFont;
	int _titleFont;

	TextWidget *_titleWidget;
	Gump *_btnFog;
	Gump *_btnMinimap;
	Gump *_btnRadar;

	int32 _legendHeaderY;
	int32 _legendHeaderH;
	int32 _legendRowY[7];
	int32 _legendRowCount;
	int32 _legendRowH;

	void centerOnPlayer();
	void adjustZoom(float factor);
	void rebuildUi();
	void updateTitleText();
	void toggleFogMode();
	void toggleMinimapHud();
	void toggleRadarMode();
	int getZoomPercent() const;
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
