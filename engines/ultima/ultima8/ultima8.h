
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

#ifndef ULTIMA8_ULTIMA8
#define ULTIMA8_ULTIMA8

#include "common/random.h"
#include "common/stream.h"
#include "graphics/screen.h"
#include "ultima/detection.h"
#include "ultima/ultima8/games/game_info.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/metaengine.h"
#include "ultima/ultima8/usecode/intrinsics.h"

namespace Ultima {
namespace Ultima8 {

class Debugger;
class Kernel;
class UCMachine;
class Game;
class Gump;
class GameMapGump;
class MenuGump;
class InverterGump;
class RenderSurface;
class PaletteManager;
class GameData;
class World;
class ObjectManager;
class FontManager;
class Localization;
class Mouse;
class AvatarMoverProcess;
class CruTacticalMap;
class Texture;
class AudioMixer;
class ConfigFileManager;

#define GAME_IS_U8 (Ultima8Engine::get_instance()->getGameInfo()->_type == GameInfo::GAME_U8)
#define GAME_IS_REMORSE (Ultima8Engine::get_instance()->getGameInfo()->_type == GameInfo::GAME_REMORSE)
#define GAME_IS_REGRET (Ultima8Engine::get_instance()->getGameInfo()->_type == GameInfo::GAME_REGRET)
#define GAME_IS_CRUSADER (GAME_IS_REMORSE || GAME_IS_REGRET)
#define GAME_IS_DEMO (Ultima8Engine::get_instance()->getGameInfo()->_ucOffVariant == GameInfo::GAME_UC_DEMO)

class Ultima8Engine : public Engine {
	friend class Debugger;
private:
	Common::RandomSource _randomSource;

	bool _isRunning;
	GameInfo *_gameInfo;
	const UltimaGameDescription *_gameDescription;

	// minimal system
	ConfigFileManager *_configFileMan;

	static Ultima8Engine *_instance;

	bool _fontOverride;
	bool _fontAntialiasing;
	Common::String _localizationKey; //!< settings the game fonts were set up for
	// Audio Mixer
	AudioMixer *_audioMixer;
	uint32 _saveCount;

	// full system
	Game *_game;
	Common::Error _lastError;

	Kernel *_kernel;
	ObjectManager *_objectManager;
	UCMachine *_ucMachine;
	RenderSurface *_screen;
	//! Window resolution surface of the high-res text layer, or null. The
	//! game is still drawn on _screen at its own resolution, then scaled to
	//! this surface and high-res text is drawn on top (hd_text).
	RenderSurface *_hdScreen;
	int32 _hdScaleX, _hdScaleY; //!< _hdScreen / _screen size, 16.16 fixed point
	//! What a gump with high-res text had painted on _screen, to find the
	//! pixels painted over by the gumps after it (see saveHDOcclusion)
	struct HDOcclusion {
		const Gump *_gump;
		Common::Rect _rect;
		Common::Array<byte> _pixels;
	};
	Common::Array<HDOcclusion> _hdOcclusions;
	uint _hdOcclusionCount;
	//! Opaque gumps, in painting order: the text of the occlusions saved
	//! before each is hidden within its rect
	struct HDCover {
		Common::Rect _rect;
		uint _occlusionCount; //!< number of occlusions saved before it
	};
	Common::Array<HDCover> _hdCovers;
	//! Restore window pixels from the game for game pixel (x, y)
	void restoreHDPixel(int x, int y);
	Mouse *_mouse;
	PaletteManager *_paletteManager;
	GameData *_gameData;
	World *_world;
	FontManager *_fontManager;
	Localization *_localization;

	Gump *_desktopGump;
	GameMapGump *_gameMapGump;
	InverterGump *_inverterGump;
	AvatarMoverProcess *_avatarMoverProcess;
	CruTacticalMap *_tacticalMap;

	// Various dependency flags
	// Timing stuff
	int32 _lerpFactor;       //!< Interpolation factor for this frame (0-256)
	bool _inBetweenFrame;    //!< Set true if we are doing an inbetween frame
	uint32 _priorFrameCounterTime;

	bool _highRes;			 //!< Set to true to enable larger screen size
	bool _widescreen;        //!< Crusader Hor+ widescreen mode (16:9 / 16:10 auto-aspect)
	bool _hqMovies;          //!< Crusader real-time FMV enhancement (de-scanline, deblock, HD upscale)
	bool _modernControls;    //!< Crusader modern controls (WASD + mouse aim/fire)
	bool _smoothCamera;      //!< Crusader smooth camera follow when camera_on_player is enabled
	bool _uiDpadNav;         //!< D-pad / arrow-key cursor snap navigation in Keypad & Weasel UIs
	bool _hudItemName;       //!< Show selected inventory item name above Crusader status bar
	bool _passableCorpses;   //!< Allow walking over dead Crusader enemy corpses (default true)
	bool _cheatInvincible;   //!< Crusader runtime-only god mode cheat
	bool _cheatInfiniteAmmo; //!< Crusader runtime-only infinite ammo & energy cheat
	bool _cheatFreeShop;     //!< Crusader runtime-only free Weasel shop cheat
	bool _cheatInfiniteItems; //!< Crusader runtime-only infinite consumable items cheat
	bool _tacticalMapEnabled; //!< Crusader runtime-only tactical map & HUD radar
	bool _tacticalMapRadar;   //!< Crusader tactical map enemy/NPC radar blips
	bool _tacticalMapReveal;  //!< Crusader tactical map full reveal (false = fog of war)
	bool _hudMinimapVisible;  //!< Runtime toggle for top-right HUD minimap visibility
	bool _mapOrDatalinkHeld;  //!< Gamepad Back hold tracking (tap = map, hold = DataLink)
	bool _mapOrDatalinkTriggeredHold;
	uint32 _mapOrDatalinkDownMs;
	bool _pendingScreenChange; //!< Debounced EVENT_SCREEN_CHANGED rebuild for HD text & widescreen
	uint32 _pendingScreenChangeMs;
	int _lastOverlayW;
	int _lastOverlayH;
	bool _gamepadCursorMode;     //!< Crusader: true while cursor is hidden for gamepad input
	bool _gamepadWasConnected;   //!< Crusader: tracks gamepad presence to auto-hide on connect
	bool _wasInNonMapModal;      //!< Crusader: tracks non-map modal transitions for cursor re-hide
	int32 _cursorHiddenAnchorX;  //!< Mouse X when cursor was hidden (filters jitter / warpMouse)
	int32 _cursorHiddenAnchorY;  //!< Mouse Y when cursor was hidden
	uint32 _cursorHideGraceUntilMs; //!< Ignore stale queued warpMouse moves right after hiding
	int16 _joyAxisLastPos[16];      //!< Last seen joystick axis values (0..7 raw, 8..11 analog move)
	int16 _joyAxisMouseBaseline[16]; //!< Axis snapshot when mouse became visible (drift immunity)
	bool _frameSkip;         //!< Set to true to enable frame skipping (default false)
	bool _frameLimit;        //!< Set to true to enable frame limiting (default true)
	bool _interpolate;       //!< Set to true to enable interpolation (default true)
	int32 _animationRate;    //!< The animation rate, frames per second in "fast" ticks (3000 per second). Affects all processes! (default 100 = 30 fps)

	// Sort of Camera Related Stuff, move somewhere else

	bool _avatarInStasis;    //!< If this is set to true, Avatar can't move,
	//!< nor can Avatar start more usecode
	bool _showEditorItems;   //!< If true, paint items with the SI_EDITOR flag
	bool _showTouching;      //!< If true, highlight items touching Avatar
	bool _hackMoverEnabled;  //!< If true, any item can be moved
	int32 _timeOffset;
	bool _hasCheated;
	bool _cheatsEnabled;
	unsigned int _inversion;
	bool _crusaderTeleporting; //!< Flag used by the usecode to know if Crusader is currently teleporting
	uint32 _moveKeyFrame; //!< An imperfect way for the Crusader usecode to stop remote camera viewing.
	bool _cruStasis; //!< A slightly different kind of stasis for Crusader that stops some keyboard events
private:
	/**
	 * Shows the Pentagram splash screen
	 */
	void showSplashScreen();

	//! Compute desired Crusader screen resolution (respecting widescreen/usehighres/manual width+height)
	void computeCrusaderResolution(int &width, int &height, bool probeWindow);

	//! Rebuild HD text layer (and Crusader widescreen aspect if needed) after window resize / fullscreen
	void refreshVideoModeForScreenChange();

	//! Crusader gamepad cursor hide/show state machine (drift-immune)
	void enterGamepadCursorMode(bool withGrace);
	void exitGamepadCursorMode();
	static int mapJoyAxisSlot(int axis);

	//! write savegame info (time, ..., game-specifics)
	void writeSaveInfo(Common::WriteStream *ws);

	//! save CoreApp/Ultima8Engine data
	void save(Common::WriteStream *ws);

	//! load CoreApp/Ultima8Engine data
	bool load(Common::ReadStream *rs, uint32 version);

	//! reset engine (including World, UCMachine, a.o.)
	void resetEngine();

	//! create core gumps (DesktopGump, GameMapGump, ConsoleGump, ...)
	void setupCoreGumps();

	//! Does a Full reset of the Engine (including shutting down Video)
//	void fullReset();

	void handleDelayedEvents();

	bool pollEvent(Common::Event &event);
protected:
	// Engine APIs
	Common::Error run() override;

	Common::Error initialize();
	void deinitialize();

	void pauseEngineIntern(bool pause) override;

public:
	Ultima8Engine(OSystem *syst, const Ultima::UltimaGameDescription *gameDesc);
	~Ultima8Engine() override;

	void initializePath(const Common::FSNode &gamePath) override;

	static Ultima8Engine *get_instance() {
		return _instance;
	}

	bool hasFeature(EngineFeature f) const override;

	Common::Language getLanguage() const;

	bool setupGame();
	Common::Error startupGame();

	Common::Error changeVideoMode(int width, int height, bool rebuildFonts = false);
	//! Size of the high-res text layer for a game resolution, false if off
	bool getHDTextSize(int width, int height, int &hdWidth, int &hdHeight) const;

	//! Get current GameInfo struct
	const GameInfo *getGameInfo() const {
		return _gameInfo;
	}

	RenderSurface *getRenderScreen() {
		return _screen;
	}

	Graphics::Screen *getScreen() const;

	//! True if text in high-res fonts is drawn at the window resolution
	bool isHDText() const {
		return _hdScreen != nullptr;
	}
	//! Scale from game pixels to high-res text pixels, 16.16 fixed point
	int32 getHDScaleX() const {
		return _hdScaleX;
	}
	int32 getHDScaleY() const {
		return _hdScaleY;
	}
	//! High-res text is drawn after the whole game. A gump with high-res
	//! text saves what it painted (rect: in pixels of the game screen);
	//! after its text is drawn, the pixels other gumps painted over are
	//! restored from the game.
	void saveHDOcclusion(const Gump *gump, RenderSurface *surf, Common::Rect32 rect);
	//! An opaque gump (see Gump::coversHighResText) is being painted
	void addHDCover(RenderSurface *surf, Common::Rect32 rect);
	void restoreHDOcclusion(const Gump *gump);

	//! Convert a length from high-res text pixels to game pixels (rounded up)
	int32 hdToGameX(int32 v) const {
		return (int32)(((int64)v * 0x10000 + _hdScaleX - 1) / _hdScaleX);
	}
	int32 hdToGameY(int32 v) const {
		return (int32)(((int64)v * 0x10000 + _hdScaleY - 1) / _hdScaleY);
	}
	//! Convert a length from game pixels to high-res text pixels
	int32 gameToHDX(int32 v) const {
		return (int32)(((int64)v * _hdScaleX + 0x8000) >> 16);
	}
	int32 gameToHDY(int32 v) const {
		return (int32)(((int64)v * _hdScaleY + 0x8000) >> 16);
	}

	Common::Error runGame();
	virtual void handleEvent(const Common::Event &event);

	void handleActionDown(KeybindingAction action);
	void handleActionUp(KeybindingAction action);

	void paint();

	static const int U8_DEFAULT_SCREEN_WIDTH = 320;
	static const int U8_DEFAULT_SCREEN_HEIGHT = 200;
	static const int CRUSADER_DEFAULT_SCREEN_WIDTH = 640;
	static const int CRUSADER_DEFAULT_SCREEN_HEIGHT = 480;

	static const int U8_HIRES_SCREEN_WIDTH = 640;
	static const int U8_HIRES_SCREEN_HEIGHT = 400;
	static const int CRUSADER_HIRES_SCREEN_WIDTH = 1024;
	static const int CRUSADER_HIRES_SCREEN_HEIGHT = 768;

	INTRINSIC(I_getCurrentTimerTick);
	INTRINSIC(I_setAvatarInStasis);
	INTRINSIC(I_getAvatarInStasis);
	INTRINSIC(I_getTimeInGameHours);
	INTRINSIC(I_getTimeInMinutes);
	INTRINSIC(I_getTimeInSeconds);
	INTRINSIC(I_setTimeInGameHours);
	INTRINSIC(I_avatarCanCheat);
	INTRINSIC(I_getCrusaderTeleporting);
	INTRINSIC(I_setCrusaderTeleporting);
	INTRINSIC(I_clrCrusaderTeleporting);
	INTRINSIC(I_makeAvatarACheater);
	INTRINSIC(I_closeItemGumps);
	INTRINSIC(I_setCruStasis);
	INTRINSIC(I_clrCruStasis);
	INTRINSIC(I_moveKeyDownRecently);

	void setAvatarInStasis(bool stat) {
		_avatarInStasis = stat;
	}
	bool isAvatarInStasis() const {
		return _avatarInStasis;
	}
	bool isAvatarControlled() const;
	bool isShowEditorItems() const {
		return _showEditorItems;
	}
	void setShowEditorItems(bool flag) {
		_showEditorItems = flag;
	}
	bool isShowTouchingItems() const {
		return _showTouching;
	}
	void setShowTouchingItems(bool flag) {
		_showTouching = flag;
	}

	bool isHackMoverEnabled() const {
		return _hackMoverEnabled;
	}
	void setHackMoverEnabled(bool flag) {
		_hackMoverEnabled = flag;
	}

	bool isCrusaderTeleporting() const {
		return _crusaderTeleporting;
	}
	void setCrusaderTeleporting(bool flag) {
		_crusaderTeleporting = flag;
	}
	void setCruStasis(bool flag) {
		_cruStasis = flag;
	}
	bool isCruStasis() const {
		return _cruStasis;
	}

	void moveKeyEvent();
	bool moveKeyDownRecently();

	uint32 getGameTimeInSeconds();

	GameMapGump *getGameMapGump() {
		return _gameMapGump;
	}
	Gump *getDesktopGump() {
		return _desktopGump;
	}
	Gump *getGump(uint16 gumpid);

	//! add a gump to the right core gump (such as desktopgump)
	//! \param gump the gump to be added
	void addGump(Gump *gump);

	AvatarMoverProcess *getAvatarMoverProcess() {
		return _avatarMoverProcess;
	}

	Common::RandomSource &getRandomSource() {
		return _randomSource;
	}

	/**
	 * Notifies the engine that the sound settings may have changed
	 */
	void syncSoundSettings() override;

	/**
	* Notifies the engine that the game settings may have changed
	*/
	void applyGameSettings() override;

	/**
	* Opens the config dialog and apply setting after close
	*/
	void openConfigDialog();

	/**
	 * Returns true if a savegame can be loaded
	 */
	bool canLoadGameStateCurrently(Common::U32String *msg = nullptr) override { return true; }

	/**
	 * Returns true if the game can be saved
	 */
	bool canSaveGameStateCurrently(Common::U32String *msg = nullptr) override;

	/**
	 * Load a game
	 */
	Common::Error loadGameState(int slot) override;

	/**
	 * Saves the game
	 */
	Common::Error saveGameState(int slot, const Common::String &desc, bool isAutosave = false) override;

	/**
	 * Load a game state
	 */
	Common::Error loadGameStream(Common::SeekableReadStream *stream) override;

	/**
	 * Handles saving savegame state to a stream
	 */
	Common::Error saveGameStream(Common::WriteStream *stream, bool isAutosave) override;

	//! start a new game
	//! \return true if successful.
	bool newGame(int saveSlot = -1);

	//! Sets an error to end the engine run loop
	//! \param error The error to return from the engine
	void setError(Common::Error &error);
public:
	unsigned int getInversion() const {
		return _inversion;
	}
	void setInversion(unsigned int i) {
		_inversion = i & 0xFFFF;
	}
	bool isInverted() {
		return (_inversion >= 0x4000 && _inversion < 0xC000);
	}
public:
	bool areCheatsEnabled() const {
		return _cheatsEnabled;
	}
	void setCheatMode(bool enabled) {
		_cheatsEnabled = enabled;
	}
	bool hasCheated() const {
		return _hasCheated;
	}
	void makeCheater() {
		_hasCheated = true;
	}
	bool isInterpolationEnabled() const {
		return _interpolate;
	}
	bool isModernControls() const {
		return _modernControls;
	}
	bool isSmoothCamera() const {
		return _smoothCamera;
	}
	bool isUIDpadNav() const {
		return _uiDpadNav;
	}
	bool isHudItemName() const {
		return _hudItemName;
	}
	bool isPassableCorpses() const {
		return _passableCorpses;
	}
	bool isCheatInvincible() const {
		return _cheatInvincible;
	}
	bool isCheatInfiniteAmmo() const {
		return _cheatInfiniteAmmo;
	}
	bool isCheatFreeShop() const {
		return _cheatFreeShop;
	}
	bool isCheatInfiniteItems() const {
		return _cheatInfiniteItems;
	}
	bool isTacticalMap() const {
		return _tacticalMapEnabled;
	}
	bool isTacticalMapRadar() const {
		return _tacticalMapRadar;
	}
	void setTacticalMapRadar(bool enabled) {
		_tacticalMapRadar = enabled;
	}
	bool isTacticalMapReveal() const {
		return _tacticalMapReveal;
	}
	void setTacticalMapReveal(bool enabled) {
		_tacticalMapReveal = enabled;
	}
	bool isHudMinimapVisible() const {
		return _hudMinimapVisible;
	}
	void setHudMinimapVisible(bool visible) {
		_hudMinimapVisible = visible;
	}
	bool isWidescreen() const {
		return _widescreen;
	}
	bool isHqMovies() const {
		return _hqMovies;
	}
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
