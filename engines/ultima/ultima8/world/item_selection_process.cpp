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


#include "common/algorithm.h"
#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/gumps/game_map_gump.h"
#include "ultima/ultima8/kernel/mouse.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/camera_process.h"
#include "ultima/ultima8/world/item_selection_process.h"
#include "ultima/ultima8/world/item_factory.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/loop_script.h"
#include "ultima/ultima8/usecode/uc_list.h"

namespace Ultima {
namespace Ultima8 {

ItemSelectionProcess *ItemSelectionProcess::_instance = nullptr;

static const uint32 SELECTOR_SHAPE = 0x5a3;
static const uint16 SELECT_FAILED_SFX_REMORSE = 0xb0;
static const uint16 SELECT_FAILED_SFX_REGRET = 0x1a7;
static const int REBEL_BASE_MAP = 40;

static bool _isSelectableItem(const Item *item) {
	if (!item || item->hasFlags(Item::FLG_HANGING))
		return false;

	const ShapeInfo *info = item->getShapeInfo();
	uint16 family = item->getFamily();
	return (item->getShape() == 0x4ed || family == ShapeInfo::SF_CRUWEAPON ||
			family == ShapeInfo::SF_CRUAMMO || family == ShapeInfo::SF_CRUBOMB ||
			family == ShapeInfo::SF_CRUINVITEM ||
			(info && (info->_flags & ShapeInfo::SI_CRU_SELECTABLE)));
}

static bool _isItemInInteractRange(const Item *item, int32 ax, int32 ay, int32 az) {
	if (!item)
		return false;

	Point3 loc = item->getLocation();
	int32 xd = 0, yd = 0, zd = 0;
	item->getFootpadWorld(xd, yd, zd);

	// Distance to closest XY point on the item's world footpad so large consoles/panels
	// are equally reachable from every side, while keeping original 0x100 reach.
	int32 nx = CLIP<int32>(ax, loc.x - xd, loc.x);
	int32 ny = CLIP<int32>(ay, loc.y - yd, loc.y);
	int32 iz = loc.z;

	return (abs(nx - ax) <= 0x100 && abs(ny - ay) <= 0x100 &&
			(iz - az) < 0x50 && (az - iz) < 0x18);
}

static int64 _itemDistSqXY(const Item *item, int32 ax, int32 ay) {
	Point3 loc = item->getLocation();
	int32 xd = 0, yd = 0, zd = 0;
	item->getFootpadWorld(xd, yd, zd);

	int64 dx = static_cast<int64>(CLIP<int32>(ax, loc.x - xd, loc.x)) - ax;
	int64 dy = static_cast<int64>(CLIP<int32>(ay, loc.y - yd, loc.y)) - ay;
	return dx * dx + dy * dy;
}

static bool _isPickupItem(const Item *item) {
	if (!item || item->hasFlags(Item::FLG_HANGING))
		return false;

	const ShapeInfo *info = item->getShapeInfo();
	if ((info && (info->_flags & ShapeInfo::SI_CRU_SELECTABLE)) ||
		dynamic_cast<const Actor *>(item))
		return false;

	uint16 family = item->getFamily();
	return (item->getShape() == 0x4ed || family == ShapeInfo::SF_CRUWEAPON ||
			family == ShapeInfo::SF_CRUAMMO || family == ShapeInfo::SF_CRUBOMB ||
			family == ShapeInfo::SF_CRUINVITEM);
}

static void _useInteractItem(Item *item, MainActor *actor) {
	if (!item)
		return;

	const ShapeInfo *info = item->getShapeInfo();
	if ((info && (info->_flags & ShapeInfo::SI_CRU_SELECTABLE)) ||
		dynamic_cast<Actor *>(item)) {
		item->callUsecodeEvent_use();
	} else if (actor) {
		actor->addItemCru(item, true);
	}
}

static void _playSelectFailedSFX() {
	AudioProcess *audio = AudioProcess::get_instance();
	assert(audio);
	// Play the "beeboop" selection failed sound.
	uint16 sfxno = GAME_IS_REGRET ? SELECT_FAILED_SFX_REGRET : SELECT_FAILED_SFX_REMORSE;
	if (!audio->isSFXPlaying(sfxno))
		audio->playSFX(sfxno, 0x10, 0, 1);
}

DEFINE_RUNTIME_CLASSTYPE_CODE(ItemSelectionProcess)

ItemSelectionProcess::ItemSelectionProcess() : Process(), _selectedItem(0),
_ax(0), _ay(0), _az(0) {
	_instance = this;
	_type = 1; // persistent
}

ItemSelectionProcess::~ItemSelectionProcess() {
	if (_instance == this)
		_instance = nullptr;
}

void ItemSelectionProcess::run() {
}

bool ItemSelectionProcess::selectNextItem(bool grab) {
	MainActor *mainactor = getMainActor();
	CurrentMap *currentmap = World::get_instance()->getCurrentMap();

	if (!mainactor || !currentmap)
		return false;

	Point3 pt = mainactor->getCentre();
	_ax = pt.x;
	_ay = pt.y;
	_az = mainactor->getZ();

	UCList uclist(2);
	LOOPSCRIPT(script, LS_TOKEN_TRUE); // we want all items
	currentmap->areaSearch(&uclist, script, sizeof(script),
						   mainactor, 0x200, false);

	Common::Array<Item *> candidates;

	for (unsigned int i = 0; i < uclist.getSize(); ++i) {
		ObjId itemid = uclist.getuint16(i);
		Item *item = getItem(itemid);
		if (!item || !_isSelectableItem(item))
			continue;

		if (!_isItemInInteractRange(item, _ax, _ay, _az))
			continue;

		candidates.push_back(item);
		if (grab) {
			const ShapeInfo *info_g = item->getShapeInfo();
			if (!info_g || !(info_g->_flags & ShapeInfo::SI_CRU_SELECTABLE)) {
				MainActor *actor = getMainActor();
				if (actor)
					actor->addItemCru(item, true);
			}
		}
	}

	if (grab) {
		clearSelection();
		return false;
	}

	if (candidates.size() < 1) {
		_playSelectFailedSFX();
		clearSelection();
		return false;
	}

	// Sort candidates nearest-first in modern controls (deterministic ObjId tie-break for cycling)
	if (Ultima8Engine::get_instance()->isModernControls()) {
		Common::sort(candidates.begin(), candidates.end(), [this](const Item *a, const Item *b) {
			int64 da = _itemDistSqXY(a, _ax, _ay);
			int64 db = _itemDistSqXY(b, _ax, _ay);
			if (da != db)
				return da < db;
			return a->getObjId() < b->getObjId();
		});
	}

	Item *item = candidates[0];
	if (_selectedItem) {
		// Pick the next item
		uint offset = 0;
		for (uint i = 0; i < candidates.size(); ++i) {
			if (candidates[i]->getObjId() == _selectedItem) {
				offset = (i + 1) % candidates.size();
				break;
			}
		}
		item = candidates[offset];
	}

	putItemSelectionOnItem(item);
	return true;
}

void ItemSelectionProcess::useSelectedItem() {
	if (!_selectedItem)
		return;
	Item *item = getItem(_selectedItem);
	if (item) {
		_useInteractItem(item, getMainActor());
	}
	clearSelection();
}

bool ItemSelectionProcess::smartUseItem() {
	if (_selectedItem) {
		useSelectedItem();
		return true;
	}

	MainActor *mainactor = getMainActor();
	CurrentMap *currentmap = World::get_instance()->getCurrentMap();
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!mainactor || !currentmap || !engine)
		return false;

	Point3 pt = mainactor->getCentre();
	int32 ax = pt.x;
	int32 ay = pt.y;
	int32 az = mainactor->getZ();

	// 1. Prefer the exact interactive item directly under a visible mouse cursor (if in range).
	// Ignore the mouse cursor while it is hidden for gamepad play so an invisible parked
	// cursor never hijacks gamepad A interactions.
	int32 mx = 0, my = 0;
	bool hasCursor = false;
	Mouse *mouse = Mouse::get_instance();
	if (mouse && !mouse->isHiddenForGamepad()) {
		mouse->getMouseCoords(mx, my);
		hasCursor = true;
		Gump *desktop = engine->getDesktopGump();
		if (desktop) {
			ObjId cursorObjId = desktop->TraceObjId(mx, my);
			Item *cursorItem = getItem(cursorObjId);
			if (cursorItem) {
				bool isRebelNPC = (mainactor->getMapNum() == REBEL_BASE_MAP &&
								   dynamic_cast<Actor *>(cursorItem) != nullptr &&
								   cursorItem != mainactor);
				if ((_isSelectableItem(cursorItem) || isRebelNPC) &&
					_isItemInInteractRange(cursorItem, ax, ay, az)) {
					_useInteractItem(cursorItem, mainactor);
					clearSelection();
					return true;
				}
			}
		}
	}

	// 2. Otherwise search all nearby interactable items within range
	UCList uclist(2);
	LOOPSCRIPT(script, LS_TOKEN_TRUE);
	currentmap->areaSearch(&uclist, script, sizeof(script), mainactor, 0x200, false);

	Common::Array<Item *> candidates;
	const bool inRebelBase = (mainactor->getMapNum() == REBEL_BASE_MAP);
	for (unsigned int i = 0; i < uclist.getSize(); ++i) {
		Item *item = getItem(uclist.getuint16(i));
		if (!item)
			continue;
		bool isRebelNPC = (inRebelBase && dynamic_cast<Actor *>(item) != nullptr && item != mainactor);
		if (!_isSelectableItem(item) && !isRebelNPC)
			continue;
		if (!_isItemInInteractRange(item, ax, ay, az))
			continue;
		candidates.push_back(item);
	}

	if (candidates.empty()) {
		_playSelectFailedSFX();
		clearSelection();
		return false;
	}

	// 2a. If cursor is right near a candidate's screen center (within 28px), pick closest to cursor
	Item *chosen = nullptr;
	GameMapGump *gameMap = engine->getGameMapGump();
	if (hasCursor && gameMap) {
		int32 cmx = mx, cmy = my;
		gameMap->ScreenSpaceToGump(cmx, cmy);
		Point3 cam = CameraProcess::GetCameraLocation();
		const int32 kCursorSnapRadiusSq = 28 * 28;
		int32 bestCursorDistSq = kCursorSnapRadiusSq + 1;

		for (Item *cand : candidates) {
			Point3 c = cand->getCentre();
			int32 gx = (c.x - c.y) / 4 - (cam.x - cam.y) / 4;
			int32 gy = ((c.x + c.y) / 8 - c.z) - ((cam.x + cam.y) / 8 - cam.z);
			int32 dx = gx - cmx;
			int32 dy = gy - cmy;
			int32 distSq = dx * dx + dy * dy;
			if (distSq < bestCursorDistSq) {
				bestCursorDistSq = distSq;
				chosen = cand;
			}
		}
	}

	// 2b. Otherwise sort candidates nearest-first. Try loose pickups (keycards, weapons,
	// ammo, credits, items) BEFORE permanent fixtures (terminals, switches, crates) so a
	// keycard/item sitting on or beside a console is never shadowed on gamepad. If a pickup
	// cannot be taken (e.g. duplicate weapon or full ammo), fall through to the next candidate.
	if (!chosen) {
		Common::sort(candidates.begin(), candidates.end(), [ax, ay](const Item *a, const Item *b) {
			int64 da = _itemDistSqXY(a, ax, ay);
			int64 db = _itemDistSqXY(b, ax, ay);
			if (da != db)
				return da < db;
			return a->getObjId() < b->getObjId();
		});

		for (Item *cand : candidates) {
			if (!_isPickupItem(cand))
				continue;
			ObjId candId = cand->getObjId();
			int16 added = mainactor->addItemCru(cand, true);
			Item *after = getItem(candId);
			if (added != 0 || !after || after->getParent() == mainactor->getObjId()) {
				clearSelection();
				return true;
			}
		}

		for (Item *cand : candidates) {
			if (!_isPickupItem(cand)) {
				chosen = cand;
				break;
			}
		}

		if (!chosen) {
			// Only full/duplicate pickups were in range; nothing actionable
			_playSelectFailedSFX();
			clearSelection();
			return false;
		}
	}

	_useInteractItem(chosen, mainactor);
	clearSelection();
	return true;
}

void ItemSelectionProcess::avatarMoved() {
	if (!_selectedItem)
		return;
	Item *item = getItem(_selectedItem);
	MainActor *mainactor = getMainActor();

	// Only clear if actor has moved a little
	if (item && mainactor) {
		Point3 a = mainactor->getCentre();
		int32 az = mainactor->getZ();
		uint32 range = MAX(abs(a.x - _ax), MAX(abs(a.y - _ay), abs(az - _az)));
		if (range > 16)
			clearSelection();
	}
}

void ItemSelectionProcess::clearSelection() {
	if (!getItemNum())
		return;
	Item *sprite = getItem(getItemNum());
	if (sprite) {
		sprite->destroy();
	}
	setItemNum(0);
	_selectedItem = 0;
}

void ItemSelectionProcess::putItemSelectionOnItem(Item *item) {
	assert(item);

	clearSelection();

	Point3 pt = item->getCentre();
	_selectedItem = item->getObjId();

	Item *sprite = ItemFactory::createItem(SELECTOR_SHAPE, 0, 0, Item::FLG_DISPOSABLE,
										   0, 0, Item::EXT_SPRITE, true);
	sprite->move(pt);
	setItemNum(sprite->getObjId());
}

void ItemSelectionProcess::saveData(Common::WriteStream *ws) {
	Process::saveData(ws);
	ws->writeUint16LE(_selectedItem);
	ws->writeSint32LE(_ax);
	ws->writeSint32LE(_ay);
	ws->writeSint32LE(_az);
}

bool ItemSelectionProcess::loadData(Common::ReadStream *rs, uint32 version) {
	if (!Process::loadData(rs, version)) return false;

	_selectedItem = rs->readUint16LE();
	_ax = rs->readSint32LE();
	_ay = rs->readSint32LE();
	_az = rs->readSint32LE();
	_type = 1; // should be persistent but older savegames may not know that.
	return true;
}

} // End of namespace Ultima8
} // End of namespace Ultima
