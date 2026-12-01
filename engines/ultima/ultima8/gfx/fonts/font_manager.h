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

#ifndef ULTIMA8_GFX_FONTS_FONTMANAGER_H
#define ULTIMA8_GFX_FONTS_FONTMANAGER_H

#include "common/hashmap.h"
#include "common/path.h"
#include "graphics/font.h"

namespace Ultima {
namespace Ultima8 {

class Font;

// This is TTF_Font struct
typedef struct _TTF_Font TTF_Font;

class TTFont;


class FontManager {
private:
	struct TTFId {
		Common::Path _filename;
		int _pointSize;
		bool _antialiasing;
		bool operator<(const TTFId &other) const {
			return (_pointSize < other._pointSize ||
			        (_pointSize == other._pointSize &&
			         _filename < other._filename));
		}
	};

	// The hash must not depend on where the key is: hashing its address
	// broke the map once it grew (an assertion in HashMap::getOrCreateVal)
	struct TTFHash {
		uint operator()(const TTFId &x) const {
			return x._filename.hash() ^ ((uint)x._pointSize << 1) ^ (x._antialiasing ? 1 : 0);
		}
	};
	struct TTFEqual {
		bool operator()(const TTFId &x, const TTFId &y) const {
			return x._filename == y._filename && x._pointSize == y._pointSize &&
			       x._antialiasing == y._antialiasing;
		}
	};

	typedef Common::HashMap<TTFId, Graphics::Font *, TTFHash, TTFEqual> TTFFonts;
	TTFFonts _ttfFonts;

	//! Get a (possibly cached) TTF_Font structure for filename/pointsize,
	//! loading it if necessary.
	Graphics::Font *getTTF_Font(const Common::Path &filename, int pointsize, bool antialiasing);

	//! Override fontnum with specified font
	void setOverride(unsigned int fontnum, Font *newFont, bool hd = false);

	bool addTTFOverride(unsigned int fontnum, const Common::Path &filename,
	                    int pointsize, uint32 rgb, int bordersize,
	                    bool antialiasing, bool SJIS, bool utf8, bool hd = false);

	Common::Array<Font *> _overrides;
	//! Overrides for text drawn at the window resolution (high-res text layer)
	Common::Array<Font *> _hdOverrides;

	Common::Array<Font *> _ttFonts;

	static FontManager *_fontManager;
public:
	FontManager();
	~FontManager();

	static FontManager *get_instance() {
		return _fontManager;
	}

	//! get a Font by fontnum (for game fonts)
	//! \param fontnum the number of the font
	//! \param allowOverride if true, allow an override font to be used
	//! \param hd if true, prefer the override for the high-res text layer
	Font *getGameFont(unsigned int fontnum,
	                             bool allowOverride = false, bool hd = false);

	//! get a TTF font (for non-game fonts)
	Font *getTTFont(unsigned int ttfnum);

	//! A small CJK font of the high-res text layer, for the labels of the
	//! status panel (stored as a high-res override of this font number)
	static const unsigned int HD_SMALL_CJK_FONT = 64;
	//! CJK fonts for engravings in Chinese (engraving_chinese): gravestones
	//! (game font 11) and plaques (10)
	static const unsigned int CJK_GRAVE_FONT = 65;
	static const unsigned int CJK_PLAQUE_FONT = 66;
	//! CJK fonts of their own for books, scrolls and the intro subtitles
	//! (font_cjk_book_* ...); game fonts 9, 9 and 6 otherwise
	static const unsigned int CJK_BOOK_FONT = 67;
	static const unsigned int CJK_SCROLL_FONT = 68;
	static const unsigned int CJK_INTRO_FONT = 69;
	//! CJK font of the damage numbers (damage_numbers, font_cjk_damage_*)
	static const unsigned int CJK_DAMAGE_FONT = 70;
	//! ... of the damage the Avatar takes (font_cjk_damage_avatar_*), and of
	//! his blows that hit nothing (font_cjk_damage_miss_*)
	static const unsigned int CJK_DAMAGE_AVATAR_FONT = 71;
	static const unsigned int CJK_DAMAGE_MISS_FONT = 72;
	//! CJK UI overlay fonts for Crusader bitmap menus/dialogs (Phase 5)
	static const unsigned int CRU_MENU_FONT = 73;
	static const unsigned int CRU_UI_GREEN_FONT = 74;
	static const unsigned int CRU_UI_WHITE_FONT = 75;
	static const unsigned int CRU_WEASEL_BTN_FONT = 76;

	//! cjkFont if it is set up (localized), else gameFont
	unsigned int localizedFont(unsigned int gameFont, unsigned int cjkFont) const {
		return cjkFont < _overrides.size() && _overrides[cjkFont] ? cjkFont : gameFont;
	}

	//! get the high-res text layer's font for fontnum, or nullptr
	Font *getHDFont(unsigned int fontnum) {
		return fontnum < _hdOverrides.size() ? _hdOverrides[fontnum] : nullptr;
	}

	//! override a game font with a TTF.
	//! \param fontnum the font to override
	//! \param filename the filename of the TTF
	//! \param pointsize the pointsize to use
	//! \param rgb the color to use for the font
	//! \param bordersize the size of the black border to add
	//! \param SJIS true for a Japanese game font
	bool addTTFOverride(unsigned int fontnum, const Common::Path &filename,
	                    int pointsize, uint32 rgb, int bordersize,
	                    bool SJIS = false);

	//! override a game font with a TTF that renders UTF-8 text (CJK).
	//! Antialiasing is set per font so pixel fonts can turn it off.
	//! letterSpacing, cjkLatinSpacing, lineSpacing: extra pixels between
	//! characters, between CJK and Latin letters / digits, between lines
	//! hd: the font for the high-res text layer, in window pixels
	bool addCJKOverride(unsigned int fontnum, const Common::Path &filename,
	                    int pointsize, uint32 rgb, int bordersize,
	                    bool antialiasing, int letterSpacing = 0,
	                    int cjkLatinSpacing = 0, int lineSpacing = 0,
	                    bool hd = false);

	//! remove the override of a game font
	void removeOverride(unsigned int fontnum) {
		setOverride(fontnum, nullptr);
		setOverride(fontnum, nullptr, true);
	}

	//! override a game font with a Japanese font.
	//! \param fontnum the font to override
	//! \param jpfont the fontnum of the Japanese font to use
	//! \param rgb the color to use
	bool addJPOverride(unsigned int fontnum, unsigned int jpfont, uint32 rgb);

	//! load a TTF (for non-game fonts)
	bool loadTTFont(unsigned int ttfnum, const Common::Path &filename,
	                int pointsize, uint32 rgb, int bordersize);

	// Reset the game fonts
	void resetGameFonts();
};

} // End of namespace Ultima8
} // End of namespace Ultima // End of namespace Ultima8

#endif
