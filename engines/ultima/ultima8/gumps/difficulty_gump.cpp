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

#include "ultima/ultima8/gumps/difficulty_gump.h"
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/palette_manager.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/gumps/widgets/text_widget.h"
#include "ultima/ultima8/misc/localization.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/kernel/mouse.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(DifficultyGump)

DifficultyGump::DifficultyGump()
	: ModalGump(0, 0, 5, 5), _highlighted(3), _buttonWidth(0),
	_buttonHeight(0) {
}

DifficultyGump::~DifficultyGump() {
}

static const int BUTTON_X = 158;
static const int BUTTON_Y = 120;
static const int BUTTON_SPACE = 17;
static const int BUTTON_HEIGHT = 42;
static const int RIGHT_FRAME_IDX_OFFSET = 16;

namespace {
class CruDiffOverlayGump : public Gump {
public:
	CruDiffOverlayGump(int x, int y, int w, int h, const Common::String &label, int fontNum, int index)
		: Gump(x, y, w, h), _label(label), _fontNum(fontNum) {
		SetIndex(index);
	}

	void InitGump(Gump *newparent, bool take_focus = true) override {
		Gump::InitGump(newparent, take_focus);
		Font *font = FontManager::get_instance()->getGameFont(_fontNum, true, true);
		int32 gameW = 0, gameH = 0;
		if (font) {
			int32 tw = 0, th = 0;
			unsigned int rem = 0;
			font->getTextSize(_label, tw, th, rem);
			Ultima8Engine *eng = Ultima8Engine::get_instance();
			gameW = font->isHighRes() ? eng->hdToGameX(tw) : tw;
			gameH = font->isHighRes() ? eng->hdToGameY(th) : th;
		}
		int tx = MAX<int>(4, (_dims.width() - gameW) / 2);
		int ty = MAX<int>(0, (_dims.height() - gameH) / 2);
		TextWidget *tw = new TextWidget(tx, ty, _label, true, _fontNum);
		tw->InitGump(this, false);
		tw->SetIndex(_index);
	}

	void PaintThis(RenderSurface *surf, int32 /*lerp_factor*/, bool /*scaled*/) override {
		const int w = _dims.width();
		const int h = _dims.height();
		surf->fill32(TEX32_PACK_RGB(0x14, 0x48, 0x1A), 0, 0, w, h);
		if (w > 2 && h > 2)
			surf->fill32(TEX32_PACK_RGB(0x0B, 0x12, 0x0B), 1, 1, w - 2, h - 2);
	}

	bool coversHighResText() const override { return true; }

private:
	Common::String _label;
	int _fontNum;
};
} // End of anonymous namespace


// gumps: 73: "difficulty level"
//		74-77: levels, 2 frames per level (left/right)

void DifficultyGump::InitGump(Gump *newparent, bool take_focus) {
	ModalGump::InitGump(newparent, take_focus);

	Mouse *mouse = Mouse::get_instance();
	mouse->pushMouseCursor(Mouse::MOUSE_HAND);

	_dims.top = 0;
	_dims.left = 0;
	_dims.bottom = 480;
	_dims.right = 640;

	GumpShapeArchive *shapeArchive = GameData::get_instance()->getGumps();

	Shape *difficultyLevel = shapeArchive->getShape(73);

	Shape *levelShape[4];
	for (int s = 74; s < 78; s++) {
		levelShape[s - 74] = shapeArchive->getShape(s);
	}

	if (!difficultyLevel || !levelShape[0] || !levelShape[1] ||
							!levelShape[2] || !levelShape[3]) {
		error("Couldn't load shapes for difficulty level");
		return;
	}

	PaletteManager *palman = PaletteManager::get_instance();
	assert(palman);
	const Palette *pal = palman->getPalette(PaletteManager::Pal_Diff);
	assert(pal);
	difficultyLevel->setPalette(pal);
	for (int s = 0; s < 4; s++) {
		levelShape[s]->setPalette(pal);
	}

	const ShapeFrame *difficultyFrame = difficultyLevel->getFrame(0);
	if (!difficultyFrame) {
		error("Couldn't load shape frame for difficulty level");
		return;
	}
	const int menuFontNum = (int)FontManager::CRU_MENU_FONT;
	Font *menuFont = FontManager::get_instance()->getGameFont(menuFontNum, true, true);
	Common::String titleLabel = Localization::uiText("DIFFICULTY LEVEL", menuFontNum);
	bool titleLocalized = menuFont && menuFont->isUTF8() && titleLabel != _TL_("DIFFICULTY LEVEL");

	if (titleLocalized) {
		int32 tw = 0, th = 0;
		unsigned int rem = 0;
		menuFont->getTextSize(titleLabel, tw, th, rem);
		Ultima8Engine *eng = Ultima8Engine::get_instance();
		int32 gameW = menuFont->isHighRes() ? eng->hdToGameX(tw) : tw;
		int tx = (640 - gameW) / 2;
		TextWidget *titleWidget = new TextWidget(tx, 77, titleLabel, true, menuFontNum);
		titleWidget->InitGump(this, false);
	} else {
		Gump *diffGump = new Gump(185, 77, difficultyFrame->_width, difficultyFrame->_height);
		diffGump->SetShape(difficultyLevel, 0);
		diffGump->InitGump(this, false);
	}

	const char *const diffKeys[4] = {
		"MAMA'S BOY",
		"WEEKEND WARRIOR",
		"LOOSE CANNON",
		GAME_IS_REMORSE ? "NO REMORSE" : "NO REGRET"
	};

	for (int s = 0; s < 4; s++) {
		const int y = BUTTON_Y + (BUTTON_SPACE + BUTTON_HEIGHT) * s;
		const ShapeFrame *leftFrame = levelShape[s]->getFrame(0);
		const ShapeFrame *rightFrame = levelShape[s]->getFrame(1);
		if (!leftFrame || !rightFrame) {
			error("Couldn't load shape frame for difficulty level %d", s);
			return;
		}
		Gump *lGump = new Gump(BUTTON_X, y, leftFrame->_width, leftFrame->_height);
		lGump->SetShape(levelShape[s], 0);
		lGump->InitGump(this, false);
		lGump->SetIndex(s + 1);
		Gump *rGump = new Gump(BUTTON_X + leftFrame->_width, y, rightFrame->_width, rightFrame->_height);
		rGump->SetShape(levelShape[s], 1);
		rGump->InitGump(this, false);
		rGump->SetIndex(s + 1 + RIGHT_FRAME_IDX_OFFSET);

		int totalW = leftFrame->_width + rightFrame->_width;
		int totalH = MAX(leftFrame->_height, rightFrame->_height);
		_buttonHeight = MAX(_buttonHeight, static_cast<int16>(totalH));
		_buttonWidth = MAX(_buttonWidth, static_cast<int16>(totalW));

		Common::String diffLabel = Localization::uiText(diffKeys[s], menuFontNum);
		if (menuFont && menuFont->isUTF8() && diffLabel != _TL_(diffKeys[s])) {
			int ow = totalW - 36;
			int oh = 24;
			int ox = BUTTON_X + (totalW - ow) / 2;
			int oy = y + (totalH - oh) / 2;
			Gump *overlay = new CruDiffOverlayGump(ox, oy, ow, oh, diffLabel, menuFontNum, s + 1);
			overlay->InitGump(this, false);
		}
	}

	// remove focus from children (just in case)
	if (_focusChild) _focusChild->OnFocus(false);
	_focusChild = 0;

	// Center on desktop so high-resolution mode (e.g. 1024x768) does not pin it to top-left
	setRelativePosition(CENTER);
}

void DifficultyGump::Close(bool no_del) {
	Mouse *mouse = Mouse::get_instance();
	mouse->popMouseCursor();
	ModalGump::Close(no_del);
}

void DifficultyGump::OnFocus(bool gain) {
}

void DifficultyGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	// Paint a highlight around the current level
	int highlihght_y = BUTTON_Y + ((_highlighted - 1) * (BUTTON_SPACE + BUTTON_HEIGHT));
	uint32 color = TEX32_PACK_RGB(0x80, 0x80, 0x80);
	surf->fill32(color, BUTTON_X - 1, highlihght_y - 1, _buttonWidth + 2, _buttonHeight + 2);
	ModalGump::PaintThis(surf, lerp_factor, scaled);
}

void DifficultyGump::onMouseClick(int button, int32 mx, int32 my) {
	if (button == Mouse::BUTTON_LEFT) {
		Gump *gump = FindGump(mx, my);
		if (gump && gump->GetIndex() > 0) {
			int idx = gump->GetIndex();
			if (idx > RIGHT_FRAME_IDX_OFFSET)
				idx -= RIGHT_FRAME_IDX_OFFSET;
			selectEntry(idx);
		}
	}
}

bool DifficultyGump::OnKeyDown(int key, int mod) {
	if (ModalGump::OnKeyDown(key, mod)) return true;

	if (key == Common::KEYCODE_ESCAPE) {
		// Don't allow closing, we have to choose a difficulty.
		return true;
	} else if (key >= Common::KEYCODE_1 && key <= Common::KEYCODE_4) {
		selectEntry(key - Common::KEYCODE_1 + 1);
	} else if (key == Common::KEYCODE_UP) {
		_highlighted--;
		if (_highlighted < 1)
			_highlighted = 4;
	} else if (key == Common::KEYCODE_DOWN) {
		_highlighted++;
		if (_highlighted > 4)
			_highlighted = 1;
	} else if (key == Common::KEYCODE_RETURN) {
		selectEntry(_highlighted);
	} else {
		return false;
	}

	return true;
}

void DifficultyGump::selectEntry(int num) {
	debug(6, "selected difficulty %d", num);
	World::get_instance()->setGameDifficulty(num);
	Close();
}

} // End of namespace Ultima8
} // End of namespace Ultima
