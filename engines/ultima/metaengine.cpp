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

#include "ultima/detection.h"
#include "base/plugins.h"
#include "common/system.h"
#include "common/config-manager.h"
#include "common/savefile.h"
#include "common/str-array.h"
#include "common/memstream.h"
#include "common/translation.h"
#ifdef ENABLE_AKALABETH
#include "ultima/ultima0/ultima0.h"
#include "ultima/ultima0/metaengine.h"
#endif
#ifdef ENABLE_ULTIMA1
#include "ultima/shared/early/ultima_early.h"
#endif
#ifdef ENABLE_ULTIMA4
#include "ultima/ultima4/ultima4.h"
#include "ultima/ultima4/metaengine.h"
#endif
#ifdef ENABLE_ULTIMA6
#include "ultima/nuvie/metaengine.h"
#include "ultima/nuvie/nuvie.h"
#endif
#ifdef ENABLE_ULTIMA8
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/metaengine.h"
#include "ultima/ultima8/misc/options_widget.h"
#endif

#include "ultima/metaengine.h"

static const ADExtraGuiOptionsMap optionsList[] = {
	{
		GAMEOPTION_ORIGINAL_SAVELOAD,
		{
			_s("Use original save/load screens"),
			_s("Use the original save/load screens instead of the ScummVM ones"),
			"originalsaveload",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_FRAME_SKIPPING,
		{
			_s("Enable frame skipping"),
			_s("Allow the game to skip animation frames when running too slow."),
			"frameSkip",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_FRAME_LIMITING,
		{
			_s("Enable frame limiting"),
			_s("Limits the speed of the game to prevent running too fast."),
			"frameLimit",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_CHEATS,
		{
			_s("Enable cheats"),
			_s("Allow cheats by commands and a menu when player is clicked."),
			"cheat",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_HIGH_RESOLUTION,
		{
			_s("Enable high resolution"),
			_s("Enable a higher resolution for the game"),
			"usehighres",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_FOOTSTEP_SOUNDS,
		{
			_s("Play foot step sounds"),
			_s("Plays sound when the player moves."),
			"footsteps",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_JUMP_TO_MOUSE,
		{
			_s("Enable jump to mouse position"),
			_s("Jumping while not moving targets the mouse cursor rather than direction only."),
			"targetedjump",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_FONT_REPLACEMENT,
		{
			_s("Enable font replacement"),
			_s("Replaces game fonts with rendered fonts"),
			"font_override",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_FONT_ANTIALIASING,
		{
			_s("Enable font anti-aliasing"),
			_s("When font anti-aliasing is enabled, the text is smoother."),
			"font_antialiasing",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_CAMERA_WITH_SILENCER,
		{
			// I18N: Silencer is the player-character in Crusader games, known as the Avatar in Ultima series.
			_s("Camera moves with Silencer"),
			_s("Camera tracks the player movement rather than snapping to defined positions."),
			"camera_on_player",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_LOCALIZATION,
		{
			// The game text in Traditional Chinese (display only; English
			// version of Ultima VIII, see ultima8/misc/localization.h)
			_s("Traditional Chinese translation (\xE7\xB9\x81\xE9\xAB\x94\xE4\xB8\xAD\xE6\x96\x87)"),
			_s("Shows the game text in Traditional Chinese (English version of the game only)."),
			"localization_zh_tw",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_LOCALIZATION_ANNOTATE,
		{
			_s("Show the English after names (\xE5\x90\x8D\xE7\xA8\xB1\xE5\x8A\xA0\xE8\xA8\xBB\xE8\x8B\xB1\xE6\x96\x87)"),
			_s("With the Chinese translation, names are followed by their English the first time they are shown."),
			"localization_annotate",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_HD_TEXT,
		{
			// The game keeps its resolution; see Ultima8Engine::getHDTextSize
			_s("High-resolution Chinese text (\xE9\xAB\x98\xE8\xA7\xA3\xE6\x9E\x90\xE4\xB8\xAD\xE6\x96\x87\xE5\xAD\x97)"),
			_s("Draws the Chinese text at the resolution of the window instead of the game's 320x200. Takes effect when the game is started."),
			"hd_text",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_QUICK_BAR,
		{
			// See ultima8/gumps/quick_bar_gump.h
			_s("Quick action icons (\xE5\xBF\xAB\xE6\x8D\xB7\xE5\x9C\x96\xE7\xA4\xBA\xE5\x88\x97)"),
			_s("Icons for the backpack, keyring, saving and other actions in the bottom right corner, shown when the mouse is there."),
			"quick_bar",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_WALK_TO_USE,
		{
			// See GameMapGump::walkToUse
			_s("Walk to use (\xE8\x87\xAA\xE5\x8B\x95\xE8\xB5\xB0\xE8\xBF\x91\xE4\xBD\xBF\xE7\x94\xA8)"),
			_s("Double-clicking an item out of reach makes the Avatar walk to it and use it."),
			"walk_to_use",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_ENGRAVING_CHINESE,
		{
			// See ReadableGump::InitGump
			_s("Chinese engravings (\xE5\xA2\x93\xE7\xA2\x91\xE7\x89\x8C\xE5\x8C\xBE\xE5\x85\xA8\xE4\xB8\xAD\xE6\x96\x87)"),
			_s("Gravestones and plaques show the translation in place of the English engraving, instead of a subtitle below it."),
			"engraving_chinese",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_ALWAYS_CHRISTMAS,
		{
			_s("Christmas music easter-egg (\xE8\x81\x96\xE8\xAA\x95\xE7\xAF\x80\xE9\x9F\xB3\xE6\xA8\x82\xE5\xBD\xA9\xE8\x9B\x8B)"),
			_s("Replace mission background music with the Christmas easter-egg track (off by default)."),
			"always_christmas",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_MODERN_CONTROLS,
		{
			// See CruAvatarMoverProcess and Ultima8::MetaEngine::initKeymaps
			_s("Modern controls (\xE7\x8F\xBE\xE4\xBB\xA3\xE6\x93\x8D\xE6\x8E\xA7\xE6\xA8\xA1\xE5\xBC\x8F)"),
			_s("WASD movement, 16-direction mouse aiming, left-click fire, right-click aim/strafe, E to interact, Tab for tactical map, K for DataLink."),
			"modern_controls",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_SMOOTH_CAMERA,
		{
			// See CameraProcess::GetLerped
			_s("Smooth camera follow (\xE5\xB9\xB3\xE6\xBB\x91\xE9\x8F\xA1\xE9\xA0\xAD\xE8\xB7\x9F\xE9\x9A\xA8)"),
			_s("Smoothly damps camera tracking when following Silencer to reduce step-frame judder."),
			"smooth_camera",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_UI_DPAD_NAV,
		{
			// See KeypadGump and WeaselGump
			_s("Gamepad/keyboard menu navigation (\xE4\xBB\x8B\xE9\x9D\xA2\xE6\x96\xB9\xE5\x90\x91\xE9\x8D\xB5\xE5\xB0\x8E\xE8\x88\xAA)"),
			_s("Allow D-pad or arrow keys to snap cursor focus directly between buttons in keypads and Weasel's shop."),
			"ui_dpad_nav",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_HUD_ITEM_NAME,
		{
			// See CruStatusGump
			_s("Show HUD weapon & item names (\xE7\x8B\x80\xE6\x85\x8B\xE5\x88\x97\xE9\xA1\xAF\xE7\xA4\xBA\xE6\xAD\xA6\xE5\x99\xA8\xE8\x88\x87\xE7\x89\xA9\xE4\xBB\xB6\xE5\x90\x8D\xE7\xA8\xB1)"),
			_s("Displays the names of the selected weapon and inventory item above the bottom status bar."),
			"hud_item_name",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_CHEAT_INVINCIBLE,
		{
			// Runtime-only god mode (does not modify saved actor flags)
			_s("Cheat: God mode (\xE5\xAF\x86\xE6\x8A\x80\xEF\xBC\x9A\xE7\x84\xA1\xE6\x95\xB5\xE6\xA8\xA1\xE5\xBC\x8F)"),
			_s("Silencer takes no damage from enemy fire, traps, or explosions. Runtime-only and does not affect savegames."),
			"cheat_invincible",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_CHEAT_INFINITE_AMMO,
		{
			// Runtime-only infinite ammo & energy
			_s("Cheat: Infinite ammo & energy (\xE5\xAF\x86\xE6\x8A\x80\xEF\xBC\x9A\xE7\x84\xA1\xE9\x99\x90\xE5\xBD\x88\xE8\x97\xA5\xE8\x88\x87\xE8\x83\xBD\xE9\x87\x8F)"),
			_s("Firing weapons does not consume ammo or energy, and shields absorb hits without draining energy."),
			"cheat_infinite_ammo",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_CHEAT_FREE_SHOP,
		{
			// Runtime-only free shopping in Weasel's store (No Remorse)
			_s("Cheat: Free shopping (\xE5\xAF\x86\xE6\x8A\x80\xEF\xBC\x9A\xE8\xBB\x8D\xE7\x81\xAB\xE5\x95\x86\xE5\x85\x8D\xE8\xB2\xBB\xE8\xB3\xBC\xE7\x89\xA9)"),
			_s("Buy any weapons or ammo from Weasel without spending credits or checking credit balance."),
			"cheat_free_shop",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_CHEAT_INFINITE_ITEMS,
		{
			// Runtime-only infinite consumable inventory items
			_s("Cheat: Infinite inventory items (\xE5\xAF\x86\xE6\x8A\x80\xEF\xBC\x9A\xE9\x81\x93\xE5\x85\xB7\xE7\x84\xA1\xE9\x99\x90\xE4\xBD\xBF\xE7\x94\xA8)"),
			_s("Using consumable items (medkits, energy cubes, bombs, etc.) does not decrease their quantity."),
			"cheat_infinite_items",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_TACTICAL_MAP,
		{
			// Runtime-only tactical radar minimap & full map modal (no savegame format change)
			_s("Tactical map & HUD radar (\xE6\x88\xB0\xE8\xA1\x93\xE5\x9C\xB0\xE5\x9C\x96\xE8\x88\x87\xE5\xB0\x8F\xE5\x9C\xB0\xE5\x9C\x96\xE9\x9B\xB7\xE9\x81\x94)"),
			_s("Shows a translucent isometric blueprint minimap in the top-right corner and allows opening the full tactical map (Tab / gamepad Back)."),
			"tactical_map",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_TACTICAL_MAP_RADAR,
		{
			// Toggle enemy/NPC radar blips on the tactical map
			_s("Tactical map: Enemy/NPC radar (\xE5\x9C\xB0\xE5\x9C\x96\xE9\x9B\xB7\xE9\x81\x94\xE9\xA1\xAF\xE7\xA4\xBA\xE6\x95\xB5\xE6\x88\x91\xE8\xA8\x8A\xE8\x99\x9F)"),
			_s("Displays hostile enemy/turret blips (within sensor range) and friendly NPCs on the tactical map."),
			"tactical_map_radar",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_TACTICAL_MAP_REVEAL,
		{
			// Toggle full map reveal vs fog-of-war exploration
			_s("Tactical map: Reveal full map (\xE5\x9C\xB0\xE5\x9C\x96\xE5\x85\xA8\xE5\x9C\x96\xE9\xA1\xAF\xE7\xA4\xBA\xEF\xBC\x8F\xE9\x97\x9C\xE9\x96\x89\xE8\xBF\xB7\xE9\x9C\xA7)"),
			_s("Reveals the entire current level layout without fog of war. Can also be toggled inside the full tactical map."),
			"tactical_map_reveal",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_WIDESCREEN,
		{
			// Hor+ widescreen viewport (16:9 / 16:10 auto-aspect, 1:1 square pixels, no stretching)
			_s("Widescreen mode 16:9 / 16:10 (\xE5\xAF\xAC\xE8\x9E\xA2\xE5\xB9\x95\xE6\xA8\xA1\xE5\xBC\x8F 16:9 / 16:10)"),
			_s("Expands the horizontal field of view to match widescreen displays (16:9 or 16:10) with 1:1 square pixels and no stretching."),
			"widescreen",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_HQ_MOVIES,
		{
			// Real-time FMV enhancement (de-scanline, 4x4 deblocking, Mitchell-Netravali HD upscaling + CAS sharpening)
			_s("Enhanced movie playback (\xE5\xBD\xB1\xE7\x89\x87\xE7\x95\xAB\xE8\xB3\xAA\xE5\xA2\x9E\xE5\xBC\xB7)"),
			_s("Removes black scanlines, softens compression blocks, and smoothly upscales FMV cutscenes to window resolution."),
			"hq_movies",
			true,
			0,
			0
		}
	},
	AD_EXTRA_GUI_OPTIONS_TERMINATOR
};

const char *UltimaMetaEngine::getName() const {
	return "ultima";
}

const ADExtraGuiOptionsMap *UltimaMetaEngine::getAdvancedExtraGuiOptions() const {
	return optionsList;
}

Common::Error UltimaMetaEngine::createInstance(OSystem *syst, Engine **engine, const Ultima::UltimaGameDescription *gd) const {
	switch (gd->gameId) {
#ifdef ENABLE_AKALABETH
	case Ultima::GAME_AKALABETH:
		*engine = new Ultima::Ultima0::Ultima0Engine(syst, gd);
		break;
#endif
#ifdef ENABLE_ULTIMA1
	case Ultima::GAME_ULTIMA1:
		*engine = new Ultima::Shared::UltimaEarlyEngine(syst, gd);
		break;
#endif
#ifdef ENABLE_ULTIMA4
	case Ultima::GAME_ULTIMA4:
		*engine = new Ultima::Ultima4::Ultima4Engine(syst, gd);
		break;
#endif
#ifdef ENABLE_ULTIMA6
	case Ultima::GAME_ULTIMA6:
	case Ultima::GAME_MARTIAN_DREAMS:
	case Ultima::GAME_SAVAGE_EMPIRE:
		*engine = new Ultima::Nuvie::NuvieEngine(syst, gd);
		break;
#endif
#ifdef ENABLE_ULTIMA8
	case Ultima::GAME_ULTIMA8:
	case Ultima::GAME_CRUSADER_REG:
	case Ultima::GAME_CRUSADER_REM:
		*engine = new Ultima::Ultima8::Ultima8Engine(syst, gd);
		break;
#endif

	default:
		return Common::kUnsupportedGameidError;
	}
	return Common::kNoError;
}

int UltimaMetaEngine::getMaximumSaveSlot() const {
	return MAX_SAVES;
}

SaveStateList UltimaMetaEngine::listSaves(const char *target) const {
	SaveStateList saveList = AdvancedMetaEngine::listSaves(target);

#ifdef ENABLE_ULTIMA6
	Common::String gameId = getGameId(target);
	if (gameId == "ultima6" || gameId == "ultima6_enh")
		Ultima::Nuvie::MetaEngine::listSaves(saveList);
#endif

	return saveList;
}

GUI::OptionsContainerWidget *UltimaMetaEngine::buildEngineOptionsWidget(GUI::GuiObject *boss, const Common::String &name, const Common::String &target) const {
#ifdef ENABLE_ULTIMA8
	if (getGameId(target) == "ultima8")
		return new Ultima::Ultima8::OptionsWidget(boss, name, target, getExtraGuiOptions(target));
#endif
	return AdvancedMetaEngine::buildEngineOptionsWidget(boss, name, target);
}

SaveStateDescriptor UltimaMetaEngine::querySaveMetaInfos(const char *target, int slot) const {
	SaveStateDescriptor desc = AdvancedMetaEngine::querySaveMetaInfos(target, slot);
	if (!desc.isValid() && slot > 0) {
#ifdef ENABLE_ULTIMA8
		Common::String gameId = getGameId(target);
		if (gameId == "ultima8") {
			Common::String filename = getSavegameFile(slot, target);
			desc = SaveStateDescriptor(this, slot);
			if (!Ultima::Ultima8::MetaEngine::querySaveMetaInfos(filename, desc))
				return SaveStateDescriptor();
		}
#endif
	}

	return desc;
}

Common::KeymapArray UltimaMetaEngine::initKeymaps(const char *target) const {
#if defined(ENABLE_AKALABETH) || defined(ENABLE_ULTIMA4) || defined(ENABLE_ULTIMA6) || defined(ENABLE_ULTIMA8)
	const Common::String gameId = getGameId(target);
#endif

#ifdef ENABLE_AKALABETH
	if (gameId == "akalabeth")
		return Ultima::Ultima0::MetaEngine::initKeymaps();
#endif
#ifdef ENABLE_ULTIMA4
	if (gameId == "ultima4" || gameId == "ultima4_enh")
		return Ultima::Ultima4::MetaEngine::initKeymaps();
#endif
#ifdef ENABLE_ULTIMA6
	if (gameId == "ultima6" || gameId == "ultima6_enh"
			|| gameId == "martiandreams" || gameId == "martiandreams_enh"
			|| gameId == "savageempire" || gameId == "savageempire_enh")
		return Ultima::Nuvie::MetaEngine::initKeymaps(gameId);
#endif
#ifdef ENABLE_ULTIMA8
	if (gameId == "ultima8" || gameId == "remorse" || gameId == "regret")
		return Ultima::Ultima8::MetaEngine::initKeymaps(gameId);
#endif
	return Common::KeymapArray();
}

Common::String UltimaMetaEngine::getGameId(const Common::String& target) {
	// Store a copy of the active domain
	Common::String currDomain = ConfMan.getActiveDomainName();

	// Switch to the given target domain and get it's game Id
	ConfMan.setActiveDomain(target);
	Common::String gameId = ConfMan.get("gameid");

	// Switch back to the original domain and return the game Id
	ConfMan.setActiveDomain(currDomain);
	return gameId;
}

#if PLUGIN_ENABLED_DYNAMIC(ULTIMA)
	REGISTER_PLUGIN_DYNAMIC(ULTIMA, PLUGIN_TYPE_ENGINE, UltimaMetaEngine);
#else
	REGISTER_PLUGIN_STATIC(ULTIMA, PLUGIN_TYPE_ENGINE, UltimaMetaEngine);
#endif
