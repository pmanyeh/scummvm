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

#include "ultima/ultima8/games/game_data.h"

#include "common/config-manager.h"
#include "common/file.h"
#include "ultima/ultima8/audio/music_flex.h"
#include "ultima/ultima8/audio/speech_flex.h"
#include "ultima/ultima8/conf/config_file_manager.h"
#include "ultima/ultima8/convert/crusader/convert_shape_crusader.h"
#include "ultima/ultima8/games/game_info.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/gfx/fonts/font_shape_archive.h"
#include "ultima/ultima8/gfx/fonts/tt_font.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/gfx/palette_manager.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/wpn_ovlay_dat.h"
#include "ultima/ultima8/gumps/weasel_dat.h"
#include "ultima/ultima8/misc/localization.h"
#include "ultima/ultima8/misc/util.h"
#include "ultima/ultima8/usecode/usecode_flex.h"
#include "ultima/ultima8/world/actors/combat_dat.h"
#include "ultima/ultima8/world/actors/npc_dat.h"
#include "ultima/ultima8/world/fire_type_table.h"
#include "ultima/ultima8/world/map_glob.h"
#include "ultima/ultima8/ultima8.h"

namespace Ultima {
namespace Ultima8 {

GameData *GameData::_gameData = nullptr;

GameData::GameData(GameInfo *gameInfo)
	: _fixed(nullptr), _mainShapes(nullptr), _mainUsecode(nullptr), _globs(),
	  _fonts(nullptr), _gumps(nullptr), _mouse(nullptr), _music(nullptr),
	  _weaponOverlay(nullptr), _soundFlex(nullptr), _gameInfo(gameInfo) {
	debug(1, "Creating GameData...");

	_gameData = this;
	_speech.resize(1024);
}

GameData::~GameData() {
	debug(1, "Destroying GameData...");

	delete _fixed;
	_fixed = nullptr;

	delete _mainShapes;
	_mainShapes = nullptr;

	delete _mainUsecode;
	_mainUsecode = nullptr;

	for (unsigned int i = 0; i < _globs.size(); ++i)
		delete _globs[i];
	_globs.clear();

	delete _fonts;
	_fonts = nullptr;

	delete _gumps;
	_gumps = nullptr;

	delete _mouse;
	_mouse = nullptr;

	delete _music;
	_music = nullptr;

	delete _weaponOverlay;
	_weaponOverlay = nullptr;

	delete _soundFlex;
	_soundFlex = nullptr;

	for (unsigned int i = 0; i < _npcTable.size(); ++i)
		delete _npcTable[i];
	_npcTable.clear();

	_gameData = nullptr;

	for (unsigned int i = 0; i < _speech.size(); ++i) {
		SpeechFlex **s = _speech[i];
		if (s) delete *s;
		delete s;
	}
	_speech.clear();
}

MapGlob *GameData::getGlob(uint32 glob) const {
	if (glob < _globs.size())
		return _globs[glob];
	else
		return nullptr;
}

ShapeArchive *GameData::getShapeFlex(uint16 flexId) const {
	switch (flexId) {
	case MAINSHAPES:
		return _mainShapes;
	case GUMPS:
		return _gumps;
	default:
		break;
	};
	return nullptr;
}

Shape *GameData::getShape(FrameID f) const {
	ShapeArchive *sf = getShapeFlex(f._flexId);
	if (!sf)
		return nullptr;
	Shape *shape = sf->getShape(f._shapeNum);
	return shape;
}

const ShapeFrame *GameData::getFrame(FrameID f) const {
	const Shape *shape = getShape(f);
	if (!shape)
		return nullptr;
	const ShapeFrame *frame = shape->getFrame(f._frameNum);
	return frame;
}

void GameData::loadTranslation() {
	ConfigFileManager *config = ConfigFileManager::get_instance();
	Common::Path translationfile;

	if (_gameInfo->_type == GameInfo::GAME_U8) {
		switch (_gameInfo->_language) {
		case GameInfo::GAMELANG_ENGLISH:
			// using "translation" to enable bug fixes
			translationfile = "u8english.ini";
			break;
		case GameInfo::GAMELANG_FRENCH:
			translationfile = "u8french.ini";
			break;
		case GameInfo::GAMELANG_GERMAN:
			translationfile = "u8german.ini";
			break;
		case GameInfo::GAMELANG_SPANISH:
			translationfile = "u8spanish.ini";
			break;
		case GameInfo::GAMELANG_JAPANESE:
			translationfile = "u8japanese.ini";
			break;
		default:
			warning("Unknown language.");
			break;
		}
	}

	if (!translationfile.empty()) {
		debug(1, "Loading translation: %s", translationfile.toString().c_str());

		config->readConfigFile(translationfile, "language");
	}
}

Common::String GameData::translate(const Common::String &text) {
	// TODO: maybe cache these lookups? config calls may be expensive
	ConfigFileManager *config = ConfigFileManager::get_instance();
	Common::String trans;
	if (config->get("language", "text", text, trans)) {
		return trans;
	}
	return text;
}

FrameID GameData::translate(FrameID f) {
	// TODO: maybe cache these lookups? config calls may be expensive
	// TODO: add any non-gump shapes when applicable
	// TODO: allow translations to be in another shapeflex

	ConfigFileManager *config = ConfigFileManager::get_instance();
	Common::String category = "language";
	Common::String section;

	switch (f._flexId) {
	case GUMPS:
		section = "gumps";
		break;
	default:
		return f;
	}

	char buf[100];
	Common::sprintf_s(buf, "%d,%d", f._shapeNum, f._frameNum);

	Common::String key = buf;
	Common::String trans;
	if (!config->get(category, section, key, trans)) {
		return f;
	}

	FrameID t;
	t._flexId = f._flexId;
	int n = sscanf(trans.c_str(), "%u,%u", &t._shapeNum, &t._frameNum);
	if (n != 2) {
		warning("Invalid shape translation: %s", trans.c_str());
		return f;
	}

	return t;
}

void GameData::loadU8Data() {
	auto *fd = new Common::File();
	if (!fd->open("static/fixed.dat"))
		error("Unable to load static/fixed.dat");

	_fixed = new RawArchive(fd);

	char langletter = _gameInfo->getLanguageUsecodeLetter();
	if (!langletter)
		error("Unknown language. Unable to open usecode");

	Common::String filename = "usecode/";
	filename += langletter;
	filename += "usecode.flx";


	auto *uds = new Common::File();
	if (!uds->open(Common::Path(filename)))
		error("Unable to load %s", filename.c_str());

	_mainUsecode = new UsecodeFlex(uds);

	// Load main shapes
	debug(1, "Load Shapes");
	auto *sf = new Common::File();
	if (!(sf->open("static/u8shapes.flx") || sf->open("static/u8shapes.cmp")))
		error("Unable to load static/u8shapes.flx or static/u8shapes.cmp");

	_mainShapes = new MainShapeArchive(sf, MAINSHAPES,
	                                  PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game));

	// Load weapon, armour info
	ConfigFileManager *config = ConfigFileManager::get_instance();
	config->readConfigFile("u8weapons.ini", "weapons");
	config->readConfigFile("u8armour.ini", "armour");
	config->readConfigFile("u8monsters.ini", "monsters");
	config->readConfigFile("u8game.ini", "game");

	// Load typeflags
	auto *tfs = new Common::File();
	if (!tfs->open("static/typeflag.dat"))
		error("Unable to load static/typeflag.dat");

	_mainShapes->loadTypeFlags(tfs);
	delete tfs;

	// Load animdat
	auto *af = new Common::File();
	if (!af->open("static/anim.dat"))
		error("Unable to load static/anim.dat");

	_mainShapes->loadAnimDat(af);
	delete af;

	// Load weapon overlay data
	auto *wod = new Common::File();
	if (!wod->open("static/wpnovlay.dat"))
		error("Unable to load static/wpnovlay.dat");

	RawArchive *overlayflex = new RawArchive(wod);
	_weaponOverlay = new WpnOvlayDat();
	_weaponOverlay->load(overlayflex);
	delete overlayflex;

	// Load _globs
	auto *gds = new Common::File();
	if (!gds->open("static/glob.flx"))
		error("Unable to load static/glob.flx");

	RawArchive *globflex = new RawArchive(gds);
	_globs.clear();
	_globs.resize(globflex->getCount());
	for (unsigned int i = 0; i < globflex->getCount(); ++i) {
		MapGlob *glob = 0;
		Common::SeekableReadStream *globrs = globflex->get_datasource(i);

		if (globrs && globrs->size()) {
			glob = new MapGlob();
			glob->read(globrs);
		}
		delete globrs;

		_globs[i] = glob;
	}
	delete globflex;

	// Load fonts
	auto *fds = new Common::File();
	if (!fds->open("static/u8fonts.flx"))
		error("Unable to load static/u8fonts.flx");

	_fonts = new FontShapeArchive(fds, OTHER,
	                             PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game));
	_fonts->setHVLeads();

	// Load \mouse
	auto *msds = new Common::File();
	if (!msds->open("static/u8mouse.shp"))
		error("Unable to load static/u8mouse.shp");

	_mouse = new Shape(msds, 0);
	_mouse->setPalette(PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game));
	delete msds;

	auto *gumpds = new Common::File();
	if (!gumpds->open("static/u8gumps.flx"))
		error("Unable to load static/u8gumps.flx");

	_gumps = new GumpShapeArchive(gumpds, GUMPS,
	                             PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game));

	auto *gumpageds = new Common::File();
	if (!gumpageds->open("static/gumpage.dat"))
		error("Unable to load static/gumpage.dat");

	_gumps->loadGumpage(gumpageds);
	delete gumpageds;


	auto *mf = new Common::File();
	if (!mf->open("sound/music.flx"))
		error("Unable to load sound/music.flx");

	_music = new MusicFlex(mf);

	auto *sndflx = new Common::File();
	if (!sndflx->open("sound/sound.flx"))
		error("Unable to load sound/sound.flx");

	_soundFlex = new SoundFlex(sndflx);

	loadTranslation();
}

void GameData::setupFontOverrides() {
	setupTTFOverrides("game", false);

	// Translated text is UTF-8 and needs the CJK font; without it the
	// localization stays off and the English text is shown.
	Localization *l10n = Localization::get_instance();
	if (l10n && l10n->wantsCJKFont())
		l10n->setCJKFontReady(setupCJKOverrides());

	if (_gameInfo->_language == GameInfo::GAMELANG_JAPANESE)
		setupJPOverrides();
}

void GameData::setupJPOverrides() {
	ConfigFileManager *config = ConfigFileManager::get_instance();
	FontManager *fontmanager = FontManager::get_instance();
	KeyMap jpkeyvals;

	jpkeyvals = config->listKeyValues("language", "jpfonts");
	for (const auto &i : jpkeyvals) {
		int fontnum = atoi(i._key.c_str());
		const Common::String &fontdesc = i._value;

		Common::Array<Common::String> vals;
		SplitString(fontdesc, ',', vals);
		if (vals.size() != 2) {
			warning("Invalid jpfont override: %s", fontdesc.c_str());
			continue;
		}

		unsigned int jpfontnum = atoi(vals[0].c_str());
		uint32 col32 = strtol(vals[1].c_str(), 0, 0);

		if (!fontmanager->addJPOverride(fontnum, jpfontnum, col32)) {
			warning("failed to setup jpfont override for font %d", fontnum);
		}
	}

	setupTTFOverrides("language", true);
}

// Replace the game fonts listed in the [fontoverride] section with a UTF-8
// capable CJK font (font_cjk_file), keeping their colours and borders.
// Returns false, with the previous overrides restored, unless every listed
// font could be replaced.
bool GameData::setupCJKOverrides() {
	if (GAME_IS_CRUSADER)
		return setupCrusaderCJKOverrides();

	Common::String file = ConfMan.hasKey("font_cjk_file") ? ConfMan.get("font_cjk_file") : "";
	if (file.empty())
		file = "Cubic_11.ttf";
	const Common::Path filename(file);
	int pointsize = ConfMan.hasKey("font_cjk_size") ? ConfMan.getInt("font_cjk_size") : 12;
	bool antialiasing = ConfMan.hasKey("font_cjk_antialiasing") && ConfMan.getBool("font_cjk_antialiasing");
	// extra spacing in pixels: between characters, between CJK and Latin
	// letters / digits, between lines
	int letterSpacing = ConfMan.hasKey("font_cjk_letter_spacing") ? ConfMan.getInt("font_cjk_letter_spacing") : 1;
	int latinSpacing = ConfMan.hasKey("font_cjk_latin_spacing") ? ConfMan.getInt("font_cjk_latin_spacing") : 3;
	int lineSpacing = ConfMan.hasKey("font_cjk_line_spacing") ? ConfMan.getInt("font_cjk_line_spacing") : 0;

	ConfigFileManager *config = ConfigFileManager::get_instance();
	FontManager *fontmanager = FontManager::get_instance();
	KeyMap ttfkeyvals = config->listKeyValues("game", "fontoverride");
	Common::Array<int> replaced;
	Common::HashMap<int, uint32> colours, borders; // of the replaced fonts
	bool ok = true;
	for (const auto &i : ttfkeyvals) {
		int fontnum = atoi(i._key.c_str());

		Common::Array<Common::String> vals;
		SplitString(i._value, ',', vals);
		if (vals.size() != 4) {
			warning("Invalid ttf override: %s", i._value.c_str());
			ok = false;
			break;
		}

		uint32 col32 = strtol(vals[2].c_str(), 0, 0);
		int border = atoi(vals[3].c_str());
		if (!fontmanager->addCJKOverride(fontnum, filename, pointsize, col32, border, antialiasing,
		                                 letterSpacing, latinSpacing, lineSpacing)) {
			warning("failed to setup CJK font %s for font %d", filename.toString().c_str(), fontnum);
			ok = false;
			break;
		}
		replaced.push_back(fontnum);
		colours[fontnum] = col32;
		borders[fontnum] = border;

		if (Ultima8Engine::get_instance()->isHDText()) {
			setupHDCJKOverride(fontnum, pointsize, col32, border,
			                   letterSpacing, latinSpacing, lineSpacing);
			// the status panel labels: font 0's colours, 8 pixels for
			// its rows of 9
			if (fontnum == 0)
				setupHDCJKOverride(FontManager::HD_SMALL_CJK_FONT, 8, col32, border,
				                   0, 0, 0, false);
		}
	}

	if (ok && !replaced.empty()) {
		setupCategoryFonts(colours, borders);
		return true;
	}

	for (int fontnum : replaced)
		fontmanager->removeOverride(fontnum);
	setupTTFOverrides("game", false);
	return false;
}

// Replace Crusader's 4 text fonts (3/4 subtitles, 6 computer/Weasel, 13 pickup)
// with a UTF-8 CJK vector font (default jf-openhuninn-2.1.ttf). Pure digit (12)
// and English credits (16/17) fonts keep their original bitmaps.
bool GameData::setupCrusaderCJKOverrides() {
	Common::String file = ConfMan.hasKey("font_cjk_file") ? ConfMan.get("font_cjk_file") : "";
	if (file.empty())
		file = "jf-openhuninn-2.1.ttf";
	const Common::Path filename(file);
	bool antialiasing = !ConfMan.hasKey("font_cjk_antialiasing") || ConfMan.getBool("font_cjk_antialiasing");
	int letterSpacing = ConfMan.hasKey("font_cjk_letter_spacing") ? ConfMan.getInt("font_cjk_letter_spacing") : 0;
	int latinSpacing = ConfMan.hasKey("font_cjk_latin_spacing") ? ConfMan.getInt("font_cjk_latin_spacing") : 1;
	int lineSpacing = ConfMan.hasKey("font_cjk_line_spacing") ? ConfMan.getInt("font_cjk_line_spacing") : 0;

	int subSize = ConfMan.hasKey("font_cjk_subtitle_size") ? ConfMan.getInt("font_cjk_subtitle_size") : 16;
	int compSize = ConfMan.hasKey("font_cjk_computer_size") ? ConfMan.getInt("font_cjk_computer_size") : 11;
	int pickupSize = ConfMan.hasKey("font_cjk_pickup_size") ? ConfMan.getInt("font_cjk_pickup_size") : 12;

	struct CruFontSpec {
		int fontnum;
		int pointsize;
		uint32 colour;
		int border;
	};
	const CruFontSpec specs[] = {
		{  3, subSize,    0xFFFFFF, 0 }, // Regret FMV subtitles (on solid black bar)
		{  4, subSize,    0xFFFFFF, 0 }, // Remorse FMV subtitles (on solid black bar)
		{  6, compSize,   0x20E030, 0 }, // ComputerGump & WeaselGump (CRT green)
		{ 13, pickupSize, 0xFF3030, 0 }, // CruPickupGump item name (red on dark translucent bar)
		{ (int)FontManager::CRU_MENU_FONT,       18, 0x30F040, 0 }, // CruMenuGump & DifficultyGump neon green
		{ (int)FontManager::CRU_UI_GREEN_FONT,   14, 0x30F040, 0 }, // Remorse QuitGump green on black
		{ (int)FontManager::CRU_UI_WHITE_FONT,   13, 0xFFFFFF, 0 }, // Regret QuitGump white on crimson
		{ (int)FontManager::CRU_WEASEL_BTN_FONT, 15, 0x141414, 0 }, // WeaselGump dark ink on light metallic pill
	};

	FontManager *fontmanager = FontManager::get_instance();
	Common::Array<int> replaced;
	bool ok = true;
	for (const CruFontSpec &s : specs) {
		if (!fontmanager->addCJKOverride(s.fontnum, filename, s.pointsize, s.colour, s.border,
		                                 antialiasing, letterSpacing, latinSpacing, lineSpacing)) {
			warning("[U8-L10N] failed to setup Crusader CJK font %s for font %d",
			        filename.toString().c_str(), s.fontnum);
			ok = false;
			break;
		}
		replaced.push_back(s.fontnum);
		if (Ultima8Engine::get_instance()->isHDText()) {
			setupHDCJKOverride(s.fontnum, s.pointsize, s.colour, s.border,
			                   letterSpacing, latinSpacing, lineSpacing, false);
		}
	}

	if (ok)
		return true;

	for (int fontnum : replaced)
		fontmanager->removeOverride(fontnum);
	return false;
}

// A setting as a colour (RRGGBB, with or without #), or def
static uint32 colourSetting(const Common::String &key, uint32 def) {
	if (!ConfMan.hasKey(key) || ConfMan.get(key).empty())
		return def;
	Common::String v = ConfMan.get(key);
	v.trim();
	if (v.hasPrefix("#"))
		v.deleteChar(0);
	return (uint32)strtoul(v.c_str(), nullptr, 16);
}

// A number setting, or def
static double numberSetting(const Common::String &key, double def) {
	if (!ConfMan.hasKey(key) || ConfMan.get(key).empty())
		return def;
	return atof(ConfMan.get(key).c_str());
}

// Fonts of their own for kinds of text (books, scrolls, the intro,
// gravestones, plaques), set with font_cjk_<kind>_* in game pixels:
// file, size, color, antialiasing, letter_spacing, latin_spacing,
// line_spacing, border, shadow_color (none: no shadow), shadow_x, shadow_y.
// Unset values are those of the dialogue font; engravings have their own
// defaults (a carved look).
void GameData::setupCategoryFonts(const Common::HashMap<int, uint32> &colours,
		const Common::HashMap<int, uint32> &borders) {
	static const struct Category {
		const char *_name;
		unsigned int _font;
		int _gameFont;       //!< colour and border from its [fontoverride], or -1
		double _size;        //!< 0: the dialogue size
		uint32 _colour;
		int _border;         //!< -1: from _gameFont
		uint32 _shadow;      //!< 0: none
		const char *_file;   //!< used when found, or nullptr
	} categories[] = {
		{ "book", FontManager::CJK_BOOK_FONT, 9, 0, 0, -1, 0, nullptr },
		{ "scroll", FontManager::CJK_SCROLL_FONT, 9, 0, 0, -1, 0, nullptr },
		{ "intro", FontManager::CJK_INTRO_FONT, 6, 0, 0, -1, 0, nullptr },
		// red with a dark edge
		{ "damage", FontManager::CJK_DAMAGE_FONT, -1, 12, 0xFF4040, 1, 0, nullptr },
		// the Avatar hurt: amber; a miss: grey
		{ "damage_avatar", FontManager::CJK_DAMAGE_AVATAR_FONT, -1, 12, 0xFFB020, 1, 0, nullptr },
		{ "damage_miss", FontManager::CJK_DAMAGE_MISS_FONT, -1, 12, 0xC8C8C8, 1, 0, nullptr },
		// dark letters with the light edge of a carving
		{ "grave", FontManager::CJK_GRAVE_FONT, -1, 32, 0x404040, 0, 0xAEAEAE, "WangHanZongWeiBeiTiFan-2.ttf" },
		{ "plaque", FontManager::CJK_PLAQUE_FONT, -1, 32, 0x6A4A1C, 0, 0xFFDB61, "WangHanZongWeiBeiTiFan-2.ttf" }
	};

	Ultima8Engine *engine = Ultima8Engine::get_instance();
	FontManager *fontmanager = FontManager::get_instance();
	const bool hd = engine->isHDText();
	const double sx = engine->getHDScaleX() / 65536.0;
	const double sy = engine->getHDScaleY() / 65536.0;

	// the dialogue fonts, of the game and of the high-res text layer
	Common::String dialogueFile = ConfMan.hasKey("font_cjk_file") && !ConfMan.get("font_cjk_file").empty()
	                              ? ConfMan.get("font_cjk_file") : "Cubic_11.ttf";
	Common::String dialogueHDFile = ConfMan.hasKey("font_cjk_hd_file") && !ConfMan.get("font_cjk_hd_file").empty()
	                                ? ConfMan.get("font_cjk_hd_file") : "jf-openhuninn-2.1.ttf";
	double size = numberSetting("font_cjk_size", 12);
	double letter = numberSetting("font_cjk_letter_spacing", 1);
	double latin = numberSetting("font_cjk_latin_spacing", 3);
	double line = numberSetting("font_cjk_line_spacing", 0);
	bool aa = ConfMan.hasKey("font_cjk_antialiasing") && ConfMan.getBool("font_cjk_antialiasing");

	auto scaled = [](double v, double s) {
		int r = (int)(v * s + (v < 0 ? -0.5 : 0.5));
		return r == 0 && v != 0 ? (v < 0 ? -1 : 1) : r;
	};

	for (const Category &c : categories) {
		Common::String key = Common::String("font_cjk_") + c._name + "_";
		bool ownFile = ConfMan.hasKey(key + "file") && !ConfMan.get(key + "file").empty();
		Common::String file = ownFile ? ConfMan.get(key + "file") : "";
		if (!ownFile && c._file && Common::File::exists(Common::Path(c._file))) {
			file = c._file;
			ownFile = true;
		}

		uint32 colour = c._colour, border = c._border >= 0 ? c._border : 1;
		if (c._gameFont >= 0 && colours.contains(c._gameFont)) {
			colour = colours[c._gameFont];
			border = borders[c._gameFont];
		}
		colour = colourSetting(key + "color", colour);
		double cBorder = numberSetting(key + "border", border);
		uint32 shadow = c._shadow;
		if (ConfMan.hasKey(key + "shadow_color"))
			shadow = ConfMan.get(key + "shadow_color") == "none" ? 0 : colourSetting(key + "shadow_color", 0);
		double shadowX = numberSetting(key + "shadow_x", 1);
		double shadowY = numberSetting(key + "shadow_y", 1);

		// the game's resolution
		double cSize = numberSetting(key + "size", c._size > 0 ? c._size : size);
		bool cAA = ConfMan.hasKey(key + "antialiasing") ? ConfMan.getBool(key + "antialiasing")
		           : (ownFile ? true : aa);
		double cLetter = numberSetting(key + "letter_spacing", letter);
		double cLatin = numberSetting(key + "latin_spacing", latin);
		double cLine = numberSetting(key + "line_spacing", line);
		Common::Path path(ownFile ? file : dialogueFile);
		if (fontmanager->addCJKOverride(c._font, path, (int)(cSize + 0.5), colour, (int)(cBorder + 0.5),
		                                cAA, (int)(cLetter + 0.5), (int)(cLatin + 0.5), (int)(cLine + 0.5))) {
			TTFont *font = dynamic_cast<TTFont *>(fontmanager->getGameFont(c._font, true));
			if (font && shadow)
				font->setShadow(shadow, scaled(shadowX, 1), scaled(shadowY, 1));
		} else {
			warning("failed to setup CJK font %s for %s", path.toString().c_str(), c._name);
		}

		if (!hd)
			continue;
		// the high-res text layer: the same in window pixels, the dialogue
		// font of the layer when not set
		if (!ownFile) {
			cSize = numberSetting(key + "size", c._size > 0 ? c._size : numberSetting("font_cjk_hd_size", size));
			cLetter = numberSetting(key + "letter_spacing", numberSetting("font_cjk_hd_letter_spacing", 0.3));
			cLatin = numberSetting(key + "latin_spacing", numberSetting("font_cjk_hd_latin_spacing", 1));
			cLine = numberSetting(key + "line_spacing", numberSetting("font_cjk_hd_line_spacing", line));
		}
		bool hdAA = ConfMan.hasKey(key + "antialiasing") ? ConfMan.getBool(key + "antialiasing")
		            : (!ConfMan.hasKey("font_cjk_hd_antialiasing") || ConfMan.getBool("font_cjk_hd_antialiasing"));
		// a border of a whole game pixel looks too heavy
		double hdBorderSetting = ConfMan.hasKey(key + "border") ? cBorder : cBorder * 0.5;
		int hdBorder = hdBorderSetting > 0 ? MAX(1, (int)(hdBorderSetting * sx + 0.5)) : 0;
		Common::Path hdPath(ownFile ? file : dialogueHDFile);
		if (fontmanager->addCJKOverride(c._font, hdPath, (int)(cSize * sx + 0.5), colour, hdBorder, hdAA,
		                                (int)(cLetter * sx + 0.5), (int)(cLatin * sx + 0.5),
		                                (int)((2 + cLine) * sy + 0.5) - 2, true)) {
			TTFont *font = dynamic_cast<TTFont *>(fontmanager->getHDFont(c._font));
			if (font && shadow)
				font->setShadow(shadow, scaled(shadowX, sx), scaled(shadowY, sy));
		} else {
			warning("failed to setup high-res CJK font %s for %s", hdPath.toString().c_str(), c._name);
		}
	}
}

// A setting of the high-res CJK font, in game pixels (decimals allowed)
static double hdFontSetting(const char *key, double def, bool useSettings = true) {
	if (!useSettings || !ConfMan.hasKey(key) || ConfMan.get(key).empty())
		return def;
	return atof(ConfMan.get(key).c_str());
}

// The CJK font for the high-res text layer, which draws in window pixels.
// Its settings (font_cjk_hd_*) are in game pixels like the others, so they
// do not depend on the window size. By default: jf open huninn, the size
// of the game font, letter spacing 0.3 and CJK-Latin spacing 1. With useSettings false, the size and
// spacing are the given ones.
void GameData::setupHDCJKOverride(int fontnum, int pointsize, uint32 col32, int border,
		int letterSpacing, int latinSpacing, int lineSpacing, bool useSettings) {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	// game pixels to window pixels
	const double sx = engine->getHDScaleX() / 65536.0;
	const double sy = engine->getHDScaleY() / 65536.0;

	// a vector font by default: pixel fonts look blurred at most scales
	Common::Path hdFilename("jf-openhuninn-2.1.ttf");
	if (ConfMan.hasKey("font_cjk_hd_file") && !ConfMan.get("font_cjk_hd_file").empty())
		hdFilename = Common::Path(ConfMan.get("font_cjk_hd_file"));
	bool antialiasing = !ConfMan.hasKey("font_cjk_hd_antialiasing") ||
	                    ConfMan.getBool("font_cjk_hd_antialiasing");
	int hdSize = (int)(hdFontSetting("font_cjk_hd_size", pointsize, useSettings) * sx + 0.5);
	// a border of a whole game pixel looks too heavy
	double borderSetting = hdFontSetting("font_cjk_hd_border", border * 0.5, useSettings);
	int hdBorder = borderSetting > 0 ? MAX(1, (int)(borderSetting * sx + 0.5)) : 0;
	int hdLetter = (int)(hdFontSetting("font_cjk_hd_letter_spacing", useSettings ? 0.3 : letterSpacing, useSettings) * sx + 0.5);
	int hdLatin = (int)(hdFontSetting("font_cjk_hd_latin_spacing", useSettings ? 1 : latinSpacing, useSettings) * sx + 0.5);
	// the font adds 2 pixels between lines
	int hdLine = (int)((2 + hdFontSetting("font_cjk_hd_line_spacing", lineSpacing, useSettings)) * sy + 0.5) - 2;

	if (hdSize <= 0 || !FontManager::get_instance()->addCJKOverride(fontnum, hdFilename, hdSize,
	        col32, hdBorder, antialiasing, hdLetter, hdLatin, hdLine, true))
		warning("failed to setup high-res CJK font %s for font %d", hdFilename.toString().c_str(), fontnum);
}

void GameData::setupTTFOverrides(const char *category, bool SJIS) {
	ConfigFileManager *config = ConfigFileManager::get_instance();
	FontManager *fontmanager = FontManager::get_instance();
	KeyMap ttfkeyvals;

	bool overridefonts = ConfMan.getBool("font_override");
	if (!overridefonts) return;

	ttfkeyvals = config->listKeyValues(category, "fontoverride");
	for (const auto &i : ttfkeyvals) {
		int fontnum = atoi(i._key.c_str());
		const Common::String &fontdesc = i._value;

		Common::Array<Common::String> vals;
		SplitString(fontdesc, ',', vals);
		if (vals.size() != 4) {
			warning("Invalid ttf override: %s", fontdesc.c_str());
			continue;
		}

		const Common::Path filename(vals[0]);
		int pointsize = atoi(vals[1].c_str());
		uint32 col32 = strtol(vals[2].c_str(), 0, 0);
		int border = atoi(vals[3].c_str());

		if (!fontmanager->addTTFOverride(fontnum, filename, pointsize,
										 col32, border, SJIS)) {
			warning("failed to setup ttf override for font %d", fontnum);
		}
	}
}

SpeechFlex *GameData::getSpeechFlex(uint32 shapeNum) {
	if (shapeNum >= _speech.size())
		return nullptr;

	SpeechFlex **s = _speech[shapeNum];
	if (s)
		return *s;

	char langletter = _gameInfo->getLanguageFileLetter();
	if (!langletter) {
		warning("GameData::getSpeechFlex: Unknown language.");
		return nullptr;
	}

	Common::Path path(Common::String::format("sound/%c%i.flx", langletter, shapeNum));

	auto *sflx = new Common::File();
	if (!sflx->open(path)) {
		delete sflx;
		return nullptr;
	}

	s = new SpeechFlex *;
	*s = new SpeechFlex(sflx);
	_speech[shapeNum] = s;

	return *s;
}

const NPCDat *GameData::getNPCData(uint16 entry) const {
	if (entry < _npcTable.size()) {
		return _npcTable[entry];
	}
	return nullptr;
}

const NPCDat *GameData::getNPCDataForShape(uint16 shapeno) const {
	for (const auto *npcdat : _npcTable) {
		if (npcdat->getShapeNo() == shapeno)
			return npcdat;
	}
	return nullptr;
}

const CombatDat *GameData::getCombatDat(uint16 entry) const {
	if (entry < _combatData.size()) {
		return _combatData[entry];
	}
	return nullptr;
}

const WeaselDat *GameData::getWeaselDat(uint16 entry) const {
	if (entry < _weaselData.size()) {
		return _weaselData[entry];
	}
	return nullptr;
}

const FireType *GameData::getFireType(uint16 type) const {
	return FireTypeTable::get(type);
}

void GameData::loadRemorseData() {
	auto *fd = new Common::File();
	if (!fd->open("static/fixed.dat"))
		error("Unable to load static/fixed.dat");

	_fixed = new RawArchive(fd);

	char langletter = _gameInfo->getLanguageUsecodeLetter();
	if (!langletter)
		error("Unknown language. Unable to open usecode");

	Common::String filename = "usecode/";
	filename += langletter;
	filename += "usecode.flx";

	auto *uds = new Common::File();
	if (!uds->open(filename.c_str()))
		error("Unable to load %s", filename.c_str());

	_mainUsecode = new UsecodeFlex(uds);

	// Load main shapes
	debug(1, "Load Shapes");
	auto *sf = new Common::File();
	if (!sf->open("static/shapes.flx"))
		error("Unable to load static/shapes.flx");

	_mainShapes = new MainShapeArchive(sf, MAINSHAPES,
	                                  PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game),
	                                  &CrusaderShapeFormat);

	ConfigFileManager *config = ConfigFileManager::get_instance();
	// Load weapon, armour info
	if (_gameInfo->_type == GameInfo::GAME_REMORSE)
		config->readConfigFile("remorseweapons.ini", "weapons");
	else
		config->readConfigFile("regretweapons.ini", "weapons");

	config->readConfigFile("remorsegame.ini", "game");

	// Load typeflags
	auto *tfs = new Common::File();
	if (!tfs->open("static/typeflag.dat"))
		error("Unable to load static/typeflag.dat");

	_mainShapes->loadTypeFlags(tfs);
	delete tfs;

	// Load animdat
	auto *af = new Common::File();
	if (!af->open("static/anim.dat"))
		error("Unable to load static/anim.dat");

	_mainShapes->loadAnimDat(af);
	delete af;

	// Load weapon overlay data
	auto *wod = new Common::File();
	if (!wod->open("static/wpnovlay.dat"))
		error("Unable to load static/wpnovlay.dat");

	RawArchive *overlayflex = new RawArchive(wod);
	_weaponOverlay = new WpnOvlayDat();
	_weaponOverlay->load(overlayflex);
	delete overlayflex;

	// Load globs
	auto *gds = new Common::File();
	if (!gds->open("static/glob.flx"))
		error("Unable to load static/glob.flx");

	RawArchive *globflex = new RawArchive(gds);
	_globs.clear();
	_globs.resize(globflex->getCount());
	for (unsigned int i = 0; i < globflex->getCount(); ++i) {
		MapGlob *glob = 0;
		Common::SeekableReadStream *globrs = globflex->get_datasource(i);

		if (globrs && globrs->size()) {
			glob = new MapGlob();
			glob->read(globrs);
		}
		delete globrs;

		_globs[i] = glob;
	}
	delete globflex;

	// Load fonts
	auto *fds = new Common::File();
	if (!fds->open("static/fonts.flx"))
		error("Unable to load static/fonts.flx");

	_fonts = new FontShapeArchive(fds, OTHER,
	                             PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game));
	_fonts->setHVLeads();

	// Load mouse
	auto *msds = new Common::File();
	if (!msds->open("static/mouse.shp"))
		error("Unable to load static/mouse.shp");

	_mouse = new Shape(msds, 0);
	_mouse->setPalette(PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game));
	delete msds;

	auto *gumpds = new Common::File();
	if (!gumpds->open("static/gumps.flx"))
		error("Unable to load static/gumps.flx");

	_gumps = new GumpShapeArchive(gumpds, GUMPS,
		PaletteManager::get_instance()->getPalette(PaletteManager::Pal_Game));

	auto *dtableds = new Common::File();
	if (!dtableds->open("static/dtable.flx"))
		error("Unable to load static/dtable.flx");

	RawArchive *dtableflex = new RawArchive(dtableds);
	_npcTable = NPCDat::load(dtableflex);
	delete dtableflex;

	auto *damageds = new Common::File();
	if (!damageds->open("static/damage.flx"))
		error("Unable to load static/damage.flx");

	RawArchive *damageflex = new RawArchive(damageds);
	if (damageflex->getCount() != 1)
		error("static/damage.flx appears corrupted");

	_mainShapes->loadDamageDat(damageflex->get_datasource(0));

	delete damageflex;

	auto *combatds = new Common::File();
	if (!combatds->open("static/combat.dat"))
		error("Unable to load static/combat.dat");

	RawArchive *combatflex = new RawArchive(combatds);
	_combatData.clear();
	_combatData.resize(combatflex->getCount());
	for (uint32 i = 0; i < combatflex->getCount(); i++) {
		Common::SeekableReadStream *combatflexrs = combatflex->get_datasource(i);

		if (combatflexrs && combatflexrs->size() > 20) {
			_combatData[i] = new CombatDat(*combatflexrs);
		}
		delete combatflexrs;
	}

	delete combatflex;

	auto *stuffds = new Common::File();
	if (!stuffds->open("static/stuff.dat"))
		error("Unable to load static/stuff.dat");

	// Weasel shop data.
	// 14 blocks of 323 bytes, references like W01 and I07
	// (weapon and inventory)
	while (!stuffds->eos()) {
		WeaselDat *data = new WeaselDat(stuffds);
		_weaselData.push_back(data);
	}

	delete stuffds;

	auto *xformpalds = new Common::File();
	if (!xformpalds->open("static/xformpal.dat"))
		error("Unable to load static/xformpal.dat");
	RawArchive *xformpalflex = new RawArchive(xformpalds);

	// TODO: What's in this flex?
	// Object 1: 32 bytes
	// Object 2: 2304 bytes - presumably data for 3 palettes == 768 * 3
	//           almost no low numbers (so not raw palette data, would be missing black..)

	delete xformpalflex;

	// Note: No MusicFlex for Remorse, as the music is all in different AMF files.
	// The remorse_music_process will load them.

	auto *sndflx = new Common::File();
	if (!sndflx->open("sound/sound.flx"))
		error("Unable to load sound/sound.flx");

	_soundFlex = new SoundFlex(sndflx);

	loadTranslation();
}

} // End of namespace Ultima8
} // End of namespace Ultima
