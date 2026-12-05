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

#include "ultima/ultima8/metaengine.h"

#include "backends/keymapper/action.h"
#include "backends/keymapper/standard-actions.h"
#include "common/savefile.h"
#include "common/system.h"
#include "common/translation.h"
#include "ultima/ultima8/filesys/savegame.h"

namespace Ultima {
namespace Ultima8 {

struct KeybindingRecord {
	KeybindingAction _action;
	const char *_id;
	const char *_desc;
	const char *_descZh;
	const char *_input1;
	const char *_input2;
	const char *_input3;
	const char *_input4;
};

static bool isTraditionalChineseGui() {
#ifdef USE_TRANSLATION
	Common::String lang = TransMan.getCurrentLanguage();
	lang.toLowercase();
	return lang.hasPrefix("zh_hant") || lang.hasPrefix("zh_tw") || lang.hasPrefix("zh-tw");
#else
	return false;
#endif
}

static Common::U32String keyDesc(const char *en, const char *zhHant, bool useZh) {
	if (useZh && zhHant && zhHant[0] != '\0')
		return Common::U32String(zhHant);
	return _(en);
}

static const KeybindingRecord COMMON_KEYS[] = {
	{ ACTION_QUICKSAVE, "QUICKSAVE", _s("Quick save"), "\xE5\xBF\xAB\xE9\x80\x9F\xE5\xAD\x98\xE6\xAA\x94", "F1", nullptr },
	{ ACTION_SAVE, "SAVE", _s("Save game"), "\xE5\x84\xB2\xE5\xAD\x98\xE9\x81\x8A\xE6\x88\xB2", "F5", nullptr },
	{ ACTION_LOAD, "LOAD", _s("Load game"), "\xE8\xBC\x89\xE5\x85\xA5\xE9\x81\x8A\xE6\x88\xB2", "F7", nullptr },
	{ ACTION_COMBAT, "COMBAT", _s("Draw weapon / Combat"), "\xE6\x8B\x94\xE6\xA7\x8D / \xE6\x88\xB0\xE9\xAC\xA5\xE5\xA7\xBF\xE6\x85\x8B", "c", "JOY_X" },
	{ ACTION_MENU, "MENU", _s("Game menu"), "\xE9\x81\x8A\xE6\x88\xB2\xE9\x81\xB8\xE5\x96\xAE", "ESCAPE", "JOY_Y" },
	{ ACTION_TURN_LEFT, "TURN_LEFT", _s("Turn left"), "\xE5\x90\x91\xE5\xB7\xA6\xE8\xBD\x89", "LEFT", "KP4" },
	{ ACTION_TURN_RIGHT, "TURN_RIGHT", _s("Turn right"), "\xE5\x90\x91\xE5\x8F\xB3\xE8\xBD\x89", "RIGHT", "KP6" },
	{ ACTION_MOVE_FORWARD, "MOVE_FORWARD", _s("Move forward"), "\xE5\x90\x91\xE5\x89\x8D\xE7\xA7\xBB\xE5\x8B\x95", "UP", "KP8" },
	{ ACTION_MOVE_BACK, "MOVE_BACK", _s("Move back"), "\xE5\x90\x91\xE5\xBE\x8C\xE7\xA7\xBB\xE5\x8B\x95", "DOWN", "KP2" },
	{ ACTION_MOVE_UP, "MOVE_UP", _s("Move up"), "\xE5\x90\x91\xE4\xB8\x8A\xE7\xA7\xBB\xE5\x8B\x95", nullptr, "JOY_UP" },
	{ ACTION_MOVE_DOWN, "MOVE_DOWN", _s("Move down"), "\xE5\x90\x91\xE4\xB8\x8B\xE7\xA7\xBB\xE5\x8B\x95", nullptr, "JOY_DOWN" },
	{ ACTION_MOVE_LEFT, "MOVE_LEFT", _s("Move left"), "\xE5\x90\x91\xE5\xB7\xA6\xE7\xA7\xBB\xE5\x8B\x95", nullptr, "JOY_LEFT" },
	{ ACTION_MOVE_RIGHT, "MOVE_RIGHT", _s("Move right"), "\xE5\x90\x91\xE5\x8F\xB3\xE7\xA7\xBB\xE5\x8B\x95", nullptr, "JOY_RIGHT" },
	{ ACTION_MOVE_RUN, "MOVE_RUN", _s("Run"), "\xE5\xA5\x94\xE8\xB7\x91", "LSHIFT", "JOY_RIGHT_TRIGGER" },
	{ ACTION_HIGHLIGHT_ITEMS, "HIGHLIGHT_ITEMS", _s("Highlight items"), "\xE9\xAB\x98\xE4\xBA\xAE\xE9\xA1\xAF\xE7\xA4\xBA\xE7\x89\xA9\xE5\x93\x81", "h", nullptr },

	{ ACTION_NONE, nullptr, nullptr, nullptr, nullptr, nullptr }
};

static const KeybindingRecord U8_KEYS[] = {
	{ ACTION_BEDROLL, "BEDROLL", _s("Use bedroll"), nullptr, "b", nullptr },
	{ ACTION_BACKPACK, "BACKPACK", _s("Open backpack"), nullptr, "i", "JOY_LEFT_SHOULDER" },
	{ ACTION_KEYRING, "KEYRING", _s("Use keyring"), nullptr, "k", "JOY_RIGHT_STICK" },
	{ ACTION_MINIMAP, "MINIMAP", _s("Open minimap"), nullptr, "m", "JOY_BACK" },
	{ ACTION_RECALL, "RECALL", _s("Use recall"), nullptr, "r", nullptr },
	{ ACTION_INVENTORY, "INVENTORY", _s("Open inventory & statistics"), nullptr, "z", "JOY_LEFT_STICK" },
	// I18N: gump is Graphical User Menu Pop-up
	{ ACTION_CLOSE_GUMPS, "CLOSE_GUMPS", _s("Close all displays"), nullptr, "BACKSPACE", nullptr },
	{ ACTION_JUMP, "JUMP", _s("Jump (fake both-button-click)"), nullptr, "SPACE", nullptr },
	{ ACTION_MOVE_STEP, "MOVE_STEP", _s("Careful step"), nullptr, "LCTRL", "JOY_LEFT_TRIGGER" },

	{ ACTION_NONE, nullptr, nullptr, nullptr, nullptr, nullptr }
};

static const KeybindingRecord CRUSADER_KEYS[] = {
	{ ACTION_NEXT_WEAPON, "NEXT_WEAPON", _s("Cycle through weapon inventory"), "\xE5\x88\x87\xE6\x8F\x9B\xE6\xAD\xA6\xE5\x99\xA8", "w", "KP_MULTIPLY" },
	{ ACTION_NEXT_INVENTORY, "NEXT_INVENTORY", _s("Cycle through item inventory"), "\xE5\x88\x87\xE6\x8F\x9B\xE9\x81\x93\xE5\x85\xB7", "i", "KP_MINUS" },
	{ ACTION_USE_INVENTORY, "USE_INVENTORY", _s("Use inventory item"), "\xE4\xBD\xBF\xE7\x94\xA8\xE7\x9B\xAE\xE5\x89\x8D\xE9\x81\x93\xE5\x85\xB7", "u", "KP_PERIOD" },
	{ ACTION_USE_MEDIKIT, "USE_MEDIKIT", _s("Use medikit"), "\xE4\xBD\xBF\xE7\x94\xA8\xE9\x86\xAB\xE7\x99\x82\xE5\x8C\x85", "m", nullptr },
	{ ACTION_USE_ENERGYCUBE, "USE_ENERGYCUBE", _s("Use energy cube"), "\xE4\xBD\xBF\xE7\x94\xA8\xE8\x83\xBD\xE9\x87\x8F\xE6\x96\xB9\xE5\xA1\x8A", "e", nullptr },
	{ ACTION_DETONATE_BOMB, "DETONATE_BOMB", _s("Detonate bomb"), "\xE5\xBC\x95\xE7\x88\x86\xE7\x82\xB8\xE5\xBD\x88", "b", nullptr },
	// TODO: The same key should be "use datalink" in no regret.
	{ ACTION_DROP_WEAPON, "DROP_WEAPON", _s("Drop weapon"), "\xE4\xB8\x9F\xE6\xA3\x84\xE6\xAD\xA6\xE5\x99\xA8", "C+d", nullptr },
	{ ACTION_SELECT_ITEMS, "SELECT_ITEM", _s("Search / Select item"), "\xE6\x90\x9C\xE5\xB0\x8B / \xE9\x81\xB8\xE5\x8F\x96\xE7\x89\xA9\xE5\x93\x81", "s", "KP_PLUS" },
	{ ACTION_USE_SELECTION, "USE_SELECTION", _s("Use selection"), "\xE4\xBD\xBF\xE7\x94\xA8\xE9\x81\xB8\xE4\xB8\xAD\xE7\x9B\xAE\xE6\xA8\x99", "RETURN", "KP_ENTER" },
	{ ACTION_GRAB_ITEMS, "GRAB_ITEM", _s("Grab items"), "\xE6\x8B\xBE\xE5\x8F\x96\xE5\x91\xA8\xE5\x9C\x8D\xE7\x89\xA9\xE5\x93\x81", "g", nullptr },
	{ ACTION_ATTACK, "ATTACK", _s("Fire weapon"), "\xE9\x96\x8B\xE7\x81\xAB\xE5\xB0\x84\xE6\x93\x8A", "SPACE", "KP0" },
	{ ACTION_CAMERA_AVATAR, "CAMERA_AVATAR", _s("Center screen on Silencer"), "\xE9\x8F\xA1\xE9\xA0\xAD\xE7\xBD\xAE\xE4\xB8\xAD\xE6\x96\xBC\xE9\x9D\x9C\xE9\xBB\x98\xE8\x80\x85", "z", nullptr },
	{ ACTION_JUMP, "JUMP", _s("Jump / Roll / Crouch"), "\xE8\xB7\xB3\xE8\xBA\x8D / \xE7\xBF\xBB\xE6\xBB\xBE / \xE8\xB9\xB2\xE4\xB8\x8B", "LCTRL", nullptr },
	{ ACTION_SHORT_JUMP, "SHORT_JUMP", _s("Short jump"), "\xE7\x9F\xAD\xE8\xB7\xB3", "TAB", "j" },
	{ ACTION_STEP_LEFT, "STEP_LEFT", _s("Sidestep left"), "\xE5\x90\x91\xE5\xB7\xA6\xE6\xA9\xAB\xE7\xA7\xBB", "DELETE", "KP7" },
	{ ACTION_STEP_RIGHT, "STEP_RIGHT", _s("Sidestep right"), "\xE5\x90\x91\xE5\x8F\xB3\xE6\xA9\xAB\xE7\xA7\xBB", "PAGEDOWN", "KP9" },
	{ ACTION_STEP_FORWARD, "STEP_FORWARD", _s("Step forward"), "\xE5\x90\x91\xE5\x89\x8D\xE4\xB8\x80\xE6\xAD\xA5", "HOME", "KP_DIVIDE" },
	{ ACTION_STEP_BACK, "STEP_BACK", _s("Step back"), "\xE5\x90\x91\xE5\xBE\x8C\xE4\xB8\x80\xE6\xAD\xA5", "END", "KP2" },
	{ ACTION_ROLL_LEFT, "ROLL_LEFT", _s("Roll left"), "\xE5\x90\x91\xE5\xB7\xA6\xE7\xBF\xBB\xE6\xBB\xBE", "INSERT", "KP1" },
	{ ACTION_ROLL_RIGHT, "ROLL_RIGHT", _s("Roll right"), "\xE5\x90\x91\xE5\x8F\xB3\xE7\xBF\xBB\xE6\xBB\xBE", "PAGEUP", "KP3" },
	{ ACTION_TOGGLE_CROUCH, "TOGGLE_CROUCH", _s("Toggle crouch"), "\xE5\x88\x87\xE6\x8F\x9B\xE8\xB9\xB2\xE4\xB8\x8B", "KP5", nullptr },
	{ ACTION_MOVE_STEP, "MOVE_STEP", _s("Side step / Advance / Retreat"), "\xE6\xA9\xAB\xE7\xA7\xBB / \xE5\x89\x8D\xE9\x80\xB2 / \xE5\xBE\x8C\xE9\x80\x80", "LALT", "JOY_RIGHT_SHOULDER" },
	{ ACTION_TOGGLE_RUN, "TOGGLE_RUN", _s("Toggle run lock"), "\xE5\x88\x87\xE6\x8F\x9B\xE8\xB7\x91\xE6\xAD\xA5\xE9\x8E\x96\xE5\xAE\x9A", nullptr, "JOY_LEFT_STICK" },
	{ ACTION_TACTICAL_MAP, "TACTICAL_MAP", _s("Open tactical map"), "\xE9\x96\x8B\xE5\x95\x9F\xE6\x88\xB0\xE8\xA1\x93\xE5\x9C\xB0\xE5\x9C\x96", "n", nullptr },
	{ ACTION_TOGGLE_MINIMAP, "TOGGLE_MINIMAP", _s("Toggle HUD minimap"), "\xE9\x96\x8B\xE9\x97\x9C\xE5\x8F\xB3\xE4\xB8\x8A\xE8\xA7\x92\xE5\xB0\x8F\xE5\x9C\xB0\xE5\x9C\x96", nullptr, nullptr },
	{ ACTION_NONE, nullptr, nullptr, nullptr, nullptr, nullptr }
};

static const KeybindingRecord CRUSADER_MODERN_KEYS[] = {
	{ ACTION_QUICKSAVE, "QUICKSAVE", _s("Quick save"), "\xE5\xBF\xAB\xE9\x80\x9F\xE5\xAD\x98\xE6\xAA\x94", "F1", nullptr },
	{ ACTION_SAVE, "SAVE", _s("Save game"), "\xE5\x84\xB2\xE5\xAD\x98\xE9\x81\x8A\xE6\x88\xB2", "F5", nullptr },
	{ ACTION_LOAD, "LOAD", _s("Load game"), "\xE8\xBC\x89\xE5\x85\xA5\xE9\x81\x8A\xE6\x88\xB2", "F7", nullptr },
	{ ACTION_MENU, "MENU", _s("Game menu"), "\xE9\x81\x8A\xE6\x88\xB2\xE9\x81\xB8\xE5\x96\xAE / \xE8\xA7\xA3\xE9\x99\xA4\xE9\x81\x99\xE6\x8E\xA7", "ESCAPE", "JOY_START" },
	{ ACTION_MOVE_UP, "MOVE_UP", _s("Move up"), "\xE5\x90\x91\xE4\xB8\x8A\xE7\xA7\xBB\xE5\x8B\x95", "w", "UP" },
	{ ACTION_MOVE_DOWN, "MOVE_DOWN", _s("Move down"), "\xE5\x90\x91\xE4\xB8\x8B\xE7\xA7\xBB\xE5\x8B\x95", "s", "DOWN" },
	{ ACTION_MOVE_LEFT, "MOVE_LEFT", _s("Move left"), "\xE5\x90\x91\xE5\xB7\xA6\xE7\xA7\xBB\xE5\x8B\x95", "a", "LEFT" },
	{ ACTION_MOVE_RIGHT, "MOVE_RIGHT", _s("Move right"), "\xE5\x90\x91\xE5\x8F\xB3\xE7\xA7\xBB\xE5\x8B\x95", "d", "RIGHT" },
	{ ACTION_MOVE_RUN, "MOVE_RUN", _s("Run / Sprint (hold)"), "\xE8\xA1\x9D\xE5\x88\xBA / \xE5\xA5\x94\xE8\xB7\x91\xEF\xBC\x88\xE6\x8C\x89\xE4\xBD\x8F\xEF\xBC\x89", "LSHIFT", "JOY_LEFT_SHOULDER" },
	{ ACTION_TOGGLE_RUN, "TOGGLE_RUN", _s("Toggle run lock"), "\xE5\x88\x87\xE6\x8F\x9B\xE8\xB7\x91\xE6\xAD\xA5\xE9\x8E\x96\xE5\xAE\x9A", nullptr, "JOY_LEFT_STICK" },
	{ ACTION_ATTACK, "ATTACK", _s("Fire weapon (gamepad)"), "\xE9\x96\x8B\xE7\x81\xAB\xE5\xB0\x84\xE6\x93\x8A\xEF\xBC\x88\xE6\x90\x96\xE6\xA1\xBF\xEF\xBC\x89", nullptr, "JOY_RIGHT_TRIGGER" },
	{ ACTION_MODERN_AIM, "MODERN_AIM", _s("Aim & Strafe (gamepad)"), "\xE8\x88\x89\xE6\xA7\x8D\xE7\x9E\x84\xE6\xBA\x96\xE8\x88\x87\xE6\xA9\xAB\xE7\xA7\xBB\xEF\xBC\x88\xE6\x90\x96\xE6\xA1\xBF\xEF\xBC\x89", nullptr, "JOY_LEFT_TRIGGER" },
	{ ACTION_MODERN_DODGE, "MODERN_DODGE", _s("Roll / Jump"), "\xE6\x88\xB0\xE9\xAC\xA5\xE7\xBF\xBB\xE6\xBB\xBE / \xE7\x9F\xAD\xE8\xB7\xB3", "SPACE", "JOY_B", "JOY_RIGHT_SHOULDER" },
	{ ACTION_TOGGLE_CROUCH, "TOGGLE_CROUCH", _s("Toggle crouch"), "\xE5\x88\x87\xE6\x8F\x9B\xE8\xB9\xB2\xE4\xB8\x8B", "c", "LCTRL", "JOY_RIGHT_STICK" },
	{ ACTION_SMART_USE, "SMART_USE", _s("Interact / Use nearby"), "\xE4\xBA\x92\xE5\x8B\x95 / \xE6\x8B\xBE\xE5\x8F\x96 / \xE5\xB0\x8D\xE8\xA9\xB1", "e", "RETURN", "JOY_A" },
	{ ACTION_GRAB_ITEMS, "GRAB_ITEM", _s("Grab nearby items"), "\xE6\x8B\xBE\xE5\x8F\x96\xE5\x91\xA8\xE5\x9C\x8D\xE7\x89\xA9\xE5\x93\x81", "g", nullptr },
	{ ACTION_SELECT_ITEMS, "SELECT_ITEM", _s("Cycle nearby target"), "\xE5\x88\x87\xE6\x8F\x9B\xE9\x99\x84\xE8\xBF\x91\xE4\xBA\x92\xE5\x8B\x95\xE7\x9B\xAE\xE6\xA8\x99", "r", "KP_PLUS" },
	{ ACTION_USE_SELECTION, "USE_SELECTION", _s("Use selected target"), "\xE4\xBD\xBF\xE7\x94\xA8\xE9\x81\xB8\xE4\xB8\xAD\xE7\x9B\xAE\xE6\xA8\x99", "KP_ENTER", nullptr },
	{ ACTION_PREV_WEAPON, "PREV_WEAPON", _s("Previous weapon"), "\xE4\xB8\x8A\xE4\xB8\x80\xE6\x8A\x8A\xE6\xAD\xA6\xE5\x99\xA8", nullptr, "JOY_UP" },
	{ ACTION_NEXT_WEAPON, "NEXT_WEAPON", _s("Next weapon"), "\xE4\xB8\x8B\xE4\xB8\x80\xE6\x8A\x8A\xE6\xAD\xA6\xE5\x99\xA8", "q", "KP_MULTIPLY", "JOY_DOWN" },
	{ ACTION_TACTICAL_MAP, "TACTICAL_MAP", _s("Open tactical map"), "\xE9\x96\x8B\xE5\x95\x9F\xE5\xAE\x8C\xE6\x95\xB4\xE6\x88\xB0\xE8\xA1\x93\xE5\x9C\xB0\xE5\x9C\x96", "TAB", nullptr },
	{ ACTION_TOGGLE_MINIMAP, "TOGGLE_MINIMAP", _s("Toggle HUD minimap"), "\xE9\x96\x8B\xE9\x97\x9C\xE5\x8F\xB3\xE4\xB8\x8A\xE8\xA7\x92\xE5\xB0\x8F\xE5\x9C\xB0\xE5\x9C\x96", "n", nullptr },
	{ ACTION_USE_DATALINK, "USE_DATALINK", _s("Open DataLink"), "\xE9\x96\x8B\xE5\x95\x9F\xE8\xB3\x87\xE6\x96\x99\xE9\x80\xA3\xE7\xB5\x90\xE5\x99\xA8 (DataLink)", "k", nullptr },
	{ ACTION_MAP_OR_DATALINK, "MAP_OR_DATALINK", _s("Tactical map (tap) / DataLink (hold)"), "\xE6\x88\xB0\xE8\xA1\x93\xE5\x9C\xB0\xE5\x9C\x96\xEF\xBC\x88\xE7\x9F\xAD\xE6\x8C\x89\xEF\xBC\x89/ DataLink\xEF\xBC\x88\xE9\x95\xB7\xE6\x8C\x89\xEF\xBC\x89", "JOY_BACK", nullptr },
	{ ACTION_USE_MEDIKIT, "USE_MEDIKIT", _s("Use medikit"), "\xE4\xBD\xBF\xE7\x94\xA8\xE9\x86\xAB\xE7\x99\x82\xE5\x8C\x85", "1", "m" },
	{ ACTION_USE_ENERGYCUBE, "USE_ENERGYCUBE", _s("Use energy cube"), "\xE4\xBD\xBF\xE7\x94\xA8\xE8\x83\xBD\xE9\x87\x8F\xE6\x96\xB9\xE5\xA1\x8A", "2", nullptr },
	{ ACTION_PREV_INVENTORY, "PREV_INVENTORY", _s("Previous inventory item"), "\xE4\xB8\x8A\xE4\xB8\x80\xE5\x80\x8B\xE9\x81\x93\xE5\x85\xB7", nullptr, "JOY_LEFT" },
	{ ACTION_NEXT_INVENTORY, "NEXT_INVENTORY", _s("Next inventory item"), "\xE4\xB8\x8B\xE4\xB8\x80\xE5\x80\x8B\xE9\x81\x93\xE5\x85\xB7", "3", "i", "JOY_RIGHT" },
	{ ACTION_USE_INVENTORY, "USE_INVENTORY", _s("Use inventory item"), "\xE4\xBD\xBF\xE7\x94\xA8\xE7\x9B\xAE\xE5\x89\x8D\xE9\x81\x93\xE5\x85\xB7", "4", "u", "JOY_X" },
	{ ACTION_DETONATE_BOMB, "DETONATE_BOMB", _s("Detonate bomb"), "\xE5\xBC\x95\xE7\x88\x86\xE7\x82\xB8\xE5\xBD\x88", "b", "JOY_Y" },
	{ ACTION_COMBAT, "COMBAT", _s("Toggle combat stance"), "\xE5\x88\x87\xE6\x8F\x9B\xE6\x88\xB0\xE9\xAC\xA5\xE5\xA7\xBF\xE6\x85\x8B", "x", nullptr },
	{ ACTION_CAMERA_AVATAR, "CAMERA_AVATAR", _s("Center camera on Silencer"), "\xE9\x8F\xA1\xE9\xA0\xAD\xE7\xBD\xAE\xE4\xB8\xAD\xE6\x96\xBC\xE9\x9D\x9C\xE9\xBB\x98\xE8\x80\x85", "z", nullptr },
	{ ACTION_HIGHLIGHT_ITEMS, "HIGHLIGHT_ITEMS", _s("Highlight items"), "\xE9\xAB\x98\xE4\xBA\xAE\xE9\xA1\xAF\xE7\xA4\xBA\xE7\x89\xA9\xE5\x93\x81", "h", nullptr },
	{ ACTION_DROP_WEAPON, "DROP_WEAPON", _s("Drop weapon"), "\xE4\xB8\x9F\xE6\xA3\x84\xE6\xAD\xA6\xE5\x99\xA8", "C+d", nullptr },
	{ ACTION_NONE, nullptr, nullptr, nullptr, nullptr, nullptr }
};

static const KeybindingRecord CHEAT_KEYS[] = {
	{ ACTION_CLIPPING, "CLIPPING", _s("Toggle clipping"), "\xE5\x88\x87\xE6\x8F\x9B\xE7\xA9\xBF\xE7\x89\x86\xE6\xA8\xA1\xE5\xBC\x8F", "M+INSERT", nullptr },
	{ ACTION_MOVE_ASCEND, "ASCEND", _s("Ascend"), "\xE4\xB8\x8A\xE5\x8D\x87\xEF\xBC\x88\xE7\xA9\xBF\xE7\x89\x86\xEF\xBC\x89", "M+HOME", nullptr },
	{ ACTION_MOVE_DESCEND, "DESCEND", _s("Descend"), "\xE4\xB8\x8B\xE9\x99\x8D\xEF\xBC\x88\xE7\xA9\xBF\xE7\x89\x86\xEF\xBC\x89", "M+END", nullptr },

	{ ACTION_NONE, nullptr, nullptr, nullptr, nullptr, nullptr }
};

#ifndef RELEASE_BUILD
static const KeybindingRecord DEBUG_KEYS[] = {
	{ ACTION_TOGGLE_TOUCHING, "TOUCHING", _s("Show touching items"), "\xE9\xA1\xAF\xE7\xA4\xBA\xE6\x8E\xA5\xE8\xA7\xB8\xE7\x89\xA9\xE4\xBB\xB6", "C+h", nullptr },
	{ ACTION_TOGGLE_PAINT, "TOGGLE_PAINT", _s("Show editor items"), "\xE9\xA1\xAF\xE7\xA4\xBA\xE7\xB7\xA8\xE8\xBC\xAF\xE5\x99\xA8\xE7\x89\xA9\xE4\xBB\xB6", "F9", nullptr },
	{ ACTION_DEC_SORT_ORDER, "DEC_SORT_ORDER", _s("Decrement map sort order"), "\xE6\xB8\x9B\xE5\xB0\x91\xE5\x9C\xB0\xE5\x9C\x96\xE6\x8E\x92\xE5\xBA\x8F", "LEFTBRACKET", nullptr },
	{ ACTION_INC_SORT_ORDER, "INC_SORT_ORDER", _s("Increment map sort order"), "\xE5\xA2\x9E\xE5\x8A\xA0\xE5\x9C\xB0\xE5\x9C\x96\xE6\x8E\x92\xE5\xBA\x8F", "RIGHTBRACKET", nullptr },
	{ ACTION_FRAME_BY_FRAME, "FRAME_BY_FRAME", _s("Toggle frame by frame"), "\xE5\x88\x87\xE6\x8F\x9B\xE9\x80\x90\xE5\xB9\x80\xE6\xA8\xA1\xE5\xBC\x8F", "F12", nullptr },
	{ ACTION_ADVANCE_FRAME, "ADVANCE_FRAME", _s("Advance frame"), "\xE5\x89\x8D\xE9\x80\xB2\xE4\xB8\x80\xE5\xB9\x80", "f", nullptr },
	{ ACTION_TOGGLE_STASIS, "TOGGLE_STASIS", _s("Toggle Avatar in stasis"), "\xE5\x88\x87\xE6\x8F\x9B\xE4\xB8\xBB\xE8\xA7\x92\xE5\x87\x8D\xE7\xB5\x90", "F10", nullptr },
	{ ACTION_SHAPE_VIEWER, "SHAPE_VIEWER", _s("Show shape viewer"), "\xE9\x96\x8B\xE5\x95\x9F\xE8\xB2\xBC\xE5\x9C\x96\xE6\xAA\xA2\xE8\xA6\x96\xE5\x99\xA8", "F11", nullptr },

	{ ACTION_NONE, nullptr, nullptr, nullptr, nullptr, nullptr }
};
#endif

Common::KeymapArray MetaEngine::initKeymaps(const Common::String &gameId) {
	Common::KeymapArray keymapArray;
	const bool isCrusader = !gameId.equals("ultima8");
	const bool useZh = isCrusader && isTraditionalChineseGui();

	Common::Action *act;

	if (isCrusader) {
		// Put Crusader Modern controls FIRST so players immediately see their active keybindings at the top
		Common::U32String modernDesc = useZh
			? Common::U32String("\xE5\x8D\x81\xE5\xAD\x97\xE8\xBB\x8D\xEF\xBC\x88\xE7\x8F\xBE\xE4\xBB\xA3\xE6\x93\x8D\xE6\x8E\xA7\xEF\xBC\x89")
			: _("Crusader (Modern)");
		Common::Keymap *modernMap = new Common::Keymap(Common::Keymap::kKeymapTypeGame, "crusader_modern", modernDesc);
		modernMap->setEnabled(false);
		keymapArray.push_back(modernMap);

		act = new Common::Action(Common::kStandardActionLeftClick,
		                         keyDesc(_s("Fire / Left click"), "\xE9\x96\x8B\xE7\x81\xAB / \xE5\xB7\xA6\xE9\x8D\xB5\xE9\xBB\x9E\xE6\x93\x8A", useZh));
		act->setLeftClickEvent();
		act->addDefaultInputMapping("MOUSE_LEFT");
		modernMap->addAction(act);

		act = new Common::Action(Common::kStandardActionRightClick,
		                         keyDesc(_s("Aim & Strafe / Right click"), "\xE8\x88\x89\xE6\xA7\x8D\xE7\x9E\x84\xE6\xBA\x96\xE8\x88\x87\xE6\xA9\xAB\xE7\xA7\xBB / \xE5\x8F\xB3\xE9\x8D\xB5", useZh));
		act->setRightClickEvent();
		act->addDefaultInputMapping("MOUSE_RIGHT");
		modernMap->addAction(act);

		// True analog left-stick movement (avoids half-axis Start/End stick-rebound bug,
		// applies circular deadzone, and overrides VirtualMouse during gameplay only).
		struct AnalogMoveDef {
			const char *id;
			const char *desc;
			const char *descZh;
			const char *input;
			byte axisTag;
		};
		static const AnalogMoveDef kAnalogMoves[] = {
			{ "ANALOG_MOVE_UP",    _s("Move up (left stick)"),    "\xE5\x90\x91\xE4\xB8\x8A\xE7\xA7\xBB\xE5\x8B\x95\xEF\xBC\x88\xE5\xB7\xA6\xE6\x90\x96\xE6\xA1\xBF\xEF\xBC\x89", "JOY_LEFT_STICK_Y-", 100 },
			{ "ANALOG_MOVE_DOWN",  _s("Move down (left stick)"),  "\xE5\x90\x91\xE4\xB8\x8B\xE7\xA7\xBB\xE5\x8B\x95\xEF\xBC\x88\xE5\xB7\xA6\xE6\x90\x96\xE6\xA1\xBF\xEF\xBC\x89", "JOY_LEFT_STICK_Y+", 101 },
			{ "ANALOG_MOVE_LEFT",  _s("Move left (left stick)"),  "\xE5\x90\x91\xE5\xB7\xA6\xE7\xA7\xBB\xE5\x8B\x95\xEF\xBC\x88\xE5\xB7\xA6\xE6\x90\x96\xE6\xA1\xBF\xEF\xBC\x89", "JOY_LEFT_STICK_X-", 102 },
			{ "ANALOG_MOVE_RIGHT", _s("Move right (left stick)"), "\xE5\x90\x91\xE5\x8F\xB3\xE7\xA7\xBB\xE5\x8B\x95\xEF\xBC\x88\xE5\xB7\xA6\xE6\x90\x96\xE6\xA1\xBF\xEF\xBC\x89", "JOY_LEFT_STICK_X+", 103 }
		};
		for (int i = 0; i < ARRAYSIZE(kAnalogMoves); ++i) {
			act = new Common::Action(kAnalogMoves[i].id, keyDesc(kAnalogMoves[i].desc, kAnalogMoves[i].descZh, useZh));
			Common::Event axisEv;
			axisEv.type = Common::EVENT_JOYAXIS_MOTION;
			axisEv.joystick.axis = kAnalogMoves[i].axisTag;
			act->setEvent(axisEv);
			act->addDefaultInputMapping(kAnalogMoves[i].input);
			modernMap->addAction(act);
		}

		for (const KeybindingRecord *r = CRUSADER_MODERN_KEYS; r->_id; ++r) {
			act = new Common::Action(r->_id, keyDesc(r->_desc, r->_descZh, useZh));
			act->setCustomEngineActionEvent(r->_action);
			if (r->_input1)
				act->addDefaultInputMapping(r->_input1);
			if (r->_input2)
				act->addDefaultInputMapping(r->_input2);
			if (r->_input3)
				act->addDefaultInputMapping(r->_input3);
			if (r->_input4)
				act->addDefaultInputMapping(r->_input4);
			modernMap->addAction(act);
		}
	}

	// Core / Classic keymap
	Common::U32String desc;
	if (!isCrusader) {
		desc = _("Ultima VIII");
	} else {
		desc = useZh
			? Common::U32String("\xE5\x8D\x81\xE5\xAD\x97\xE8\xBB\x8D\xEF\xBC\x88\xE5\x8E\x9F\xE7\x89\x88\xE6\x93\x8D\xE6\x8E\xA7\xEF\xBC\x89")
			: _("Crusader (Classic)");
	}

	Common::Keymap *keyMap = new Common::Keymap(Common::Keymap::kKeymapTypeGame, gameId, desc);
	keymapArray.push_back(keyMap);

	act = new Common::Action(Common::kStandardActionLeftClick,
	                         keyDesc(_s("Left click"), "\xE5\xB7\xA6\xE9\x8D\xB5\xE9\xBB\x9E\xE6\x93\x8A", useZh));
	act->setLeftClickEvent();
	act->addDefaultInputMapping("MOUSE_LEFT");
	act->addDefaultInputMapping("JOY_A");
	keyMap->addAction(act);

	act = new Common::Action(Common::kStandardActionRightClick,
	                         keyDesc(_s("Right click"), "\xE5\x8F\xB3\xE9\x8D\xB5\xE9\xBB\x9E\xE6\x93\x8A", useZh));
	act->setRightClickEvent();
	act->addDefaultInputMapping("MOUSE_RIGHT");
	act->addDefaultInputMapping("JOY_B");
	keyMap->addAction(act);

	for (const KeybindingRecord *r = COMMON_KEYS; r->_id; ++r) {
		act = new Common::Action(r->_id, keyDesc(r->_desc, r->_descZh, useZh));
		act->setCustomEngineActionEvent(r->_action);
		if (r->_input1)
			act->addDefaultInputMapping(r->_input1);
		if (r->_input2)
			act->addDefaultInputMapping(r->_input2);
		keyMap->addAction(act);
	}

	// Game specific keymaps
	const KeybindingRecord *game_keys = (gameId.equals("ultima8") ? U8_KEYS : CRUSADER_KEYS);
	for (const KeybindingRecord *r = game_keys; r->_id; ++r) {
		act = new Common::Action(r->_id, keyDesc(r->_desc, r->_descZh, useZh));
		act->setCustomEngineActionEvent(r->_action);
		if (r->_input1)
			act->addDefaultInputMapping(r->_input1);
		if (r->_input2)
			act->addDefaultInputMapping(r->_input2);
		keyMap->addAction(act);
	}

	// Cheat keymaps (keep internal ID "ultima8_cheats" for config compatibility)
	Common::U32String cheatDesc = isCrusader
		? (useZh ? Common::U32String("\xE5\x8D\x81\xE5\xAD\x97\xE8\xBB\x8D\xE5\xAF\x86\xE6\x8A\x80\xE7\x86\xB1\xE9\x8D\xB5") : _("Crusader Cheats"))
		: _("Ultima VIII Cheats");
	keyMap = new Common::Keymap(Common::Keymap::kKeymapTypeGame, "ultima8_cheats", cheatDesc);
	keymapArray.push_back(keyMap);

	for (const KeybindingRecord *r = CHEAT_KEYS; r->_id; ++r) {
		act = new Common::Action(r->_id, keyDesc(r->_desc, r->_descZh, useZh));
		act->setCustomEngineActionEvent(r->_action);
		if (r->_input1)
			act->addDefaultInputMapping(r->_input1);
		if (r->_input2)
			act->addDefaultInputMapping(r->_input2);
		keyMap->addAction(act);
	}

#ifndef RELEASE_BUILD
	// Debug keymaps (Debug builds only)
	Common::U32String debugDesc = isCrusader
		? (useZh ? Common::U32String("\xE5\x8D\x81\xE5\xAD\x97\xE8\xBB\x8D\xE9\x99\xA4\xE9\x8C\xAF") : _("Crusader Debug"))
		: _("Ultima VIII Debug");
	keyMap = new Common::Keymap(Common::Keymap::kKeymapTypeGame, "ultima8_debug", debugDesc);
	keymapArray.push_back(keyMap);

	for (const KeybindingRecord *r = DEBUG_KEYS; r->_id; ++r) {
		act = new Common::Action(r->_id, keyDesc(r->_desc, r->_descZh, useZh));
		act->setCustomEngineActionEvent(r->_action);
		if (r->_input1)
			act->addDefaultInputMapping(r->_input1);
		if (r->_input2)
			act->addDefaultInputMapping(r->_input2);
		keyMap->addAction(act);
	}
#endif

	return keymapArray;
}

bool MetaEngine::querySaveMetaInfos(const Common::String &filename, SaveStateDescriptor& desc) {
	Common::ScopedPtr<Common::InSaveFile> f(g_system->getSavefileManager()->openForLoading(filename));

	if (f) {
		SavegameReader sg(f.get(), true);
		desc.setDescription(sg.getDescription());
		return sg.isValid();
	}

	return false;
}

} // End of namespace Ultima8
} // End of namespace Ultima
