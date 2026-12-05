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

#include "ultima/ultima8/gumps/cru_status_gump.h"
#include "ultima/ultima8/gumps/cru_weapon_gump.h"
#include "ultima/ultima8/gumps/cru_ammo_gump.h"
#include "ultima/ultima8/gumps/cru_inventory_gump.h"
#include "ultima/ultima8/gumps/cru_health_gump.h"
#include "ultima/ultima8/gumps/cru_energy_gump.h"

#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/gumps/widgets/text_widget.h"
#include "ultima/ultima8/misc/localization.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/avatar_mover_process.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/get_object.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(CruStatusGump)

static const int PX_FROM_BOTTOM = 2;	//! gap (y) between bottom of screen and bottom of a single item
static const int PX_FROM_LEFT = 15;  	//! gap (x) from left of screen to weapon box
static const int PX_GAP = 17;			//! gap (x) between boxes in status bar
static const int LABEL_AREA_H = 18;		//! space above status boxes for optional inventory item name
static const int LABEL_FONT = 13;

static const int FRAME_GUMP_SHAPE = 1;

namespace {

class CruHudNameBadge : public Gump {
public:
	CruHudNameBadge(int width, int height, int centerX, bool isWeapon)
		: Gump(0, 0, width, height, 0, FLAG_DONT_SAVE),
		  _centerX(centerX), _isWeapon(isWeapon), _label(nullptr),
		  _lastL10nActive(false), _bgX(0), _bgY(0), _bgW(0), _bgH(0) {
	}

	bool PointOnGump(int /*mx*/, int /*my*/) override {
		return false; // never block world mouse clicks
	}

	void RenderSurfaceChanged() override {
		Gump::RenderSurfaceChanged();
		clearLabel();
	}

	void clearLabel() {
		if (_label) {
			RemoveChild(_label);
			_label->Close();
			_label = nullptr;
		}
		_lastRawName.clear();
		_lastText.clear();
		_bgW = 0;
		_bgH = 0;
	}

	void PaintThis(RenderSurface *surf, int32 /*lerp_factor*/, bool /*scaled*/) override {
		Ultima8Engine *engine = Ultima8Engine::get_instance();
		if (!engine || !engine->isHudItemName()) {
			clearLabel();
			return;
		}

		const MainActor *a = getMainActor();
		if (!a || a != getControlledActor()) {
			clearLabel();
			return;
		}

		uint16 activeId = _isWeapon ? a->getActiveWeapon() : a->getActiveInvItem();
		if (!activeId) {
			clearLabel();
			return;
		}

		const Item *item = getItem(activeId);
		if (!item) {
			clearLabel();
			return;
		}

		const ShapeInfo *shapeinfo = item->getShapeInfo();
		if (!shapeinfo || !shapeinfo->_weaponInfo) {
			clearLabel();
			return;
		}

		const Common::String &rawName = shapeinfo->_weaponInfo->_name;
		if (rawName.empty()) {
			clearLabel();
			return;
		}

		Localization *l10n = Localization::get_instance();
		bool l10nActive = (l10n && l10n->isActive());

		if (!_label || rawName != _lastRawName || l10nActive != _lastL10nActive) {
			Common::String displayName = l10nActive ? l10n->translateWeapon(rawName) : rawName;
			clearLabel();
			_lastRawName = rawName;
			_lastL10nActive = l10nActive;
			_lastText = displayName;

			Font *font = FontManager::get_instance()->getGameFont(LABEL_FONT, true, true);
			int32 gameW = 0, gameH = 12;
			if (font) {
				int32 tw = 0, th = 0;
				unsigned int rem = 0;
				font->getTextSize(displayName, tw, th, rem);
				gameW = font->isHighRes() ? engine->hdToGameX(tw) : tw;
				gameH = font->isHighRes() ? engine->hdToGameY(th) : th;
			}

			const int padX = 5;
			const int padY = 2;
			_bgW = MIN<int>(gameW + padX * 2, _dims.width());
			_bgH = MIN<int>(gameH + padY * 2, _dims.height() - 1);
			_bgX = CLIP<int>(_centerX - _bgW / 2, 0, MAX<int>(0, _dims.width() - _bgW));
			_bgY = MAX<int>(0, _dims.height() - _bgH - 2);

			int textX = _bgX + padX;
			int textY = _bgY + MAX<int>(0, (_bgH - gameH) / 2);
			_label = new TextWidget(textX, textY, displayName, true, LABEL_FONT);
			_label->InitGump(this, false);
		}

		if (_bgW > 0 && _bgH > 0) {
			uint32 bgCol = TEX32_PACK_RGB(0x10, 0x14, 0x18);
			uint32 borderCol = TEX32_PACK_RGB(0x48, 0x58, 0x64);
			surf->fill32(borderCol, _bgX, _bgY, _bgW, _bgH);
			if (_bgW > 2 && _bgH > 2)
				surf->fill32(bgCol, _bgX + 1, _bgY + 1, _bgW - 2, _bgH - 2);
		}
	}

private:
	int _centerX;
	bool _isWeapon;
	TextWidget *_label;
	Common::String _lastRawName;
	bool _lastL10nActive;
	Common::String _lastText;
	int _bgX, _bgY, _bgW, _bgH;
};

class CruHudRunBadge : public Gump {
public:
	CruHudRunBadge(int width, int height, int centerX)
		: Gump(0, 0, width, height, 0, FLAG_DONT_SAVE),
		  _centerX(centerX), _label(nullptr), _lastL10nActive(false),
		  _bgX(0), _bgY(0), _bgW(0), _bgH(0) {
	}

	bool PointOnGump(int /*mx*/, int /*my*/) override {
		return false; // never block world mouse clicks
	}

	void RenderSurfaceChanged() override {
		Gump::RenderSurfaceChanged();
		clearLabel();
	}

	void clearLabel() {
		if (_label) {
			RemoveChild(_label);
			_label->Close();
			_label = nullptr;
		}
		_bgW = 0;
		_bgH = 0;
	}

	void PaintThis(RenderSurface *surf, int32 /*lerp_factor*/, bool /*scaled*/) override {
		Ultima8Engine *engine = Ultima8Engine::get_instance();
		AvatarMoverProcess *mover = engine ? engine->getAvatarMoverProcess() : nullptr;
		if (!mover || !mover->isRunLocked()) {
			clearLabel();
			return;
		}

		Localization *l10n = Localization::get_instance();
		bool l10nActive = (l10n && l10n->isActive());

		if (!_label || l10nActive != _lastL10nActive) {
			clearLabel();
			_lastL10nActive = l10nActive;
			Common::String displayText = l10nActive
				? "\xE8\xB7\x91\xE6\xAD\xA5\xE9\x8E\x96\xE5\xAE\x9A"
				: "RUN LOCK";

			Font *font = FontManager::get_instance()->getGameFont(LABEL_FONT, true, true);
			int32 gameW = 0, gameH = 12;
			if (font) {
				int32 tw = 0, th = 0;
				unsigned int rem = 0;
				font->getTextSize(displayText, tw, th, rem);
				gameW = font->isHighRes() ? engine->hdToGameX(tw) : tw;
				gameH = font->isHighRes() ? engine->hdToGameY(th) : th;
			}

			const int padX = 5;
			const int padY = 2;
			_bgW = MIN<int>(gameW + padX * 2, _dims.width());
			_bgH = MIN<int>(gameH + padY * 2, _dims.height() - 1);
			_bgX = CLIP<int>(_centerX - _bgW / 2, 0, MAX<int>(0, _dims.width() - _bgW));
			_bgY = MAX<int>(0, _dims.height() - _bgH - 2);

			int textX = _bgX + padX;
			int textY = _bgY + MAX<int>(0, (_bgH - gameH) / 2);
			_label = new TextWidget(textX, textY, displayText, true, LABEL_FONT);
			_label->InitGump(this, false);
		}

		if (_bgW > 0 && _bgH > 0) {
			uint32 bgCol = TEX32_PACK_RGB(0x0B, 0x22, 0x28);
			uint32 borderCol = TEX32_PACK_RGB(0x28, 0x98, 0xA8);
			surf->fill32(borderCol, _bgX, _bgY, _bgW, _bgH);
			if (_bgW > 2 && _bgH > 2)
				surf->fill32(bgCol, _bgX + 1, _bgY + 1, _bgW - 2, _bgH - 2);
		}
	}

private:
	int _centerX;
	TextWidget *_label;
	bool _lastL10nActive;
	int _bgX, _bgY, _bgW, _bgH;
};

} // End of anonymous namespace

CruStatusGump *CruStatusGump::_instance = nullptr;

CruStatusGump::CruStatusGump() : Gump(), _lastParentW(0), _lastParentH(0) { }

// Start with an approximate width/height which we will adjust later..
CruStatusGump::CruStatusGump(bool unused) : Gump(PX_FROM_LEFT, PX_FROM_BOTTOM, 500, 100, 0, 0, LAYER_ABOVE_NORMAL), _lastParentW(0), _lastParentH(0) {
	assert(!_instance);
	_instance = this;
}

CruStatusGump::~CruStatusGump() {
	assert(!_instance || _instance == this);
	_instance = nullptr;
}

void CruStatusGump::InitGump(Gump *newparent, bool take_focus) {
	Gump::InitGump(newparent, take_focus);

	createStatusItems();
}

void CruStatusGump::createStatusItems() {
	assert(_children.size() == 0);
	GumpShapeArchive *gumpshapes = GameData::get_instance()->getGumps();
	if (!gumpshapes) {
		warning("failed to init stats gump: no gump shape archive");
		return;
	}

	Shape *frameShape = gumpshapes->getShape(FRAME_GUMP_SHAPE);
	if (!frameShape || !frameShape->getFrame(0)) {
		warning("failed to init stats gump: no gump frame");
		return;
	}

	int w = frameShape->getFrame(0)->_width;
	int h = frameShape->getFrame(0)->_height;

	int xoff = 0;
	int totalW = w * 5 + PX_GAP * 4;
	Gump *weaponGump = new CruWeaponGump(frameShape, xoff);
	weaponGump->InitGump(this);
	weaponGump->Move(xoff, LABEL_AREA_H);
	Gump *ammoGump = new CruAmmoGump(frameShape, xoff + w + PX_GAP);
	ammoGump->InitGump(this);
	ammoGump->Move(xoff + w + PX_GAP, LABEL_AREA_H);
	Gump *inventoryGump = new CruInventoryGump(frameShape, xoff + (w + PX_GAP) * 2);
	inventoryGump->InitGump(this);
	inventoryGump->Move(xoff + (w + PX_GAP) * 2, LABEL_AREA_H);
	Gump *health = new CruHealthGump(frameShape, xoff + (w + PX_GAP) * 3);
	health->InitGump(this);
	health->Move(xoff + (w + PX_GAP) * 3, LABEL_AREA_H);
	Gump *energyGump = new CruEnergyGump(frameShape, xoff + (w + PX_GAP) * 4);
	energyGump->InitGump(this);
	energyGump->Move(xoff + (w + PX_GAP) * 4, LABEL_AREA_H);

	int wpnCenterX = xoff + w / 2;
	Gump *wpnNameBadge = new CruHudNameBadge(totalW, LABEL_AREA_H, wpnCenterX, true);
	wpnNameBadge->InitGump(this, false);

	int invCenterX = xoff + (w + PX_GAP) * 2 + w / 2;
	Gump *invNameBadge = new CruHudNameBadge(totalW, LABEL_AREA_H, invCenterX, false);
	invNameBadge->InitGump(this, false);

	int energyCenterX = xoff + (w + PX_GAP) * 4 + w / 2;
	Gump *runBadge = new CruHudRunBadge(totalW, LABEL_AREA_H, energyCenterX);
	runBadge->InitGump(this, false);

	_dims.setWidth(totalW);
	_dims.setHeight(h + LABEL_AREA_H);
	repositionForScreen();
}

void CruStatusGump::repositionForScreen() {
	if (!_parent)
		return;
	Common::Rect32 pdims = _parent->getDims();
	_lastParentW = pdims.width();
	_lastParentH = pdims.height();
	if (pdims.width() > Ultima8Engine::CRUSADER_DEFAULT_SCREEN_WIDTH) {
		setRelativePosition(BOTTOM_CENTER, 0, -PX_FROM_BOTTOM);
	} else {
		setRelativePosition(BOTTOM_LEFT, PX_FROM_LEFT, -PX_FROM_BOTTOM);
	}
}

void CruStatusGump::RenderSurfaceChanged() {
	Gump::RenderSurfaceChanged();
	repositionForScreen();
}

void CruStatusGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	if (_children.empty()) {
		// children deliberately aren't saved, recreate them if needed.
		createStatusItems();
	}
	if (_parent) {
		Common::Rect32 pdims = _parent->getDims();
		if (pdims.width() != _lastParentW || pdims.height() != _lastParentH)
			repositionForScreen();
	}
	Gump::PaintThis(surf, lerp_factor, scaled);

	// All the painting logic is in the children.
}

void CruStatusGump::saveData(Common::WriteStream *ws) {
	Gump::saveData(ws);
}

bool CruStatusGump::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Gump::loadData(rs, version))
		return false;

	if (_instance && _instance != this)
		delete _instance;

	_instance = this;
	return true;
}

uint32 CruStatusGump::I_hideStatusGump(const uint8 * /*args*/,
unsigned int /*argsize*/) {
	CruStatusGump *instance = get_instance();
	if (instance) {
		instance->Close();
		_instance = nullptr;
	}
	return 0;
}

uint32 CruStatusGump::I_showStatusGump(const uint8 * /*args*/,
	unsigned int /*argsize*/) {
	CruStatusGump *instance = get_instance();
	if (!instance) {
		instance = new CruStatusGump(true);
		instance->InitGump(nullptr, false);
		assert(_instance);
	}
	return 0;
}

} // End of namespace Ultima8
} // End of namespace Ultima
