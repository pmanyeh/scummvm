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

#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/gumps/quit_gump.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/misc/localization.h"
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/kernel/mouse.h"
#include "ultima/ultima8/gumps/widgets/button_widget.h"
#include "ultima/ultima8/gumps/widgets/text_widget.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(QuitGump)

static const int u8GumpShape = 17;
static const int u8AskShapeId = 18;
static const int u8YesShapeId = 47;
static const int u8NoShapeId = 50;

static const int remGumpShape = 21;
static const int remAskShapeId = 0;
static const int remYesShapeId = 19;
static const int remNoShapeId = 20;
static const int remQuitSound = 0x109;

static const int regGumpShape = 21;
static const int regAskShapeId = 0;
static const int regYesShapeId = 19;
static const int regNoShapeId = 20;
static const int regQuitSound = 0;  // TODO: Work out what sound id

namespace {
class CruQuitButton : public ButtonWidget {
public:
	CruQuitButton(int x, int y, int w, int h, const Common::String &label,
	              int fontNum, uint32 fillNorm, uint32 fillHover,
	              uint32 borderNorm, uint32 borderHover, uint32 textHover)
		: ButtonWidget(), _label(label), _fontNum(fontNum),
		  _fillNorm(fillNorm), _fillHover(fillHover),
		  _borderNorm(borderNorm), _borderHover(borderHover),
		  _textHover(textHover), _hovered(false), _labelWidget(nullptr) {
		assignObjId();
		_x = x;
		_y = y;
		_dims.left = 0;
		_dims.top = 0;
		_dims.setWidth(w);
		_dims.setHeight(h);
		_mouseOver = true;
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
		int tx = MAX<int>(2, (_dims.width() - gameW) / 2);
		int ty = MAX<int>(0, (_dims.height() - gameH) / 2);
		_labelWidget = new TextWidget(tx, ty, _label, true, _fontNum);
		_labelWidget->InitGump(this, false);
	}

	void PaintThis(RenderSurface *surf, int32 /*lerp_factor*/, bool /*scaled*/) override {
		const int w = _dims.width();
		const int h = _dims.height();
		surf->fill32(_hovered ? _borderHover : _borderNorm, 0, 0, w, h);
		if (w > 2 && h > 2)
			surf->fill32(_hovered ? _fillHover : _fillNorm, 1, 1, w - 2, h - 2);
	}

	void onMouseOver() override {
		_hovered = true;
		if (_labelWidget)
			_labelWidget->setBlendColour(_textHover);
	}

	void onMouseLeft() override {
		_hovered = false;
		if (_labelWidget)
			_labelWidget->setBlendColour(0);
	}

	bool coversHighResText() const override { return true; }

private:
	Common::String _label;
	int _fontNum;
	uint32 _fillNorm, _fillHover, _borderNorm, _borderHover, _textHover;
	bool _hovered;
	TextWidget *_labelWidget;
};
} // End of anonymous namespace

QuitGump::QuitGump(): ModalGump(0, 0, 5, 5), _yesWidget(0), _noWidget(0), _cruLocalized(false) {
	Mouse *mouse = Mouse::get_instance();
	mouse->pushMouseCursor(Mouse::MOUSE_HAND);
	if (GAME_IS_U8) {
		_gumpShape = u8GumpShape;
		_askShape = u8AskShapeId;
		_yesShape = u8YesShapeId;
		_noShape = u8NoShapeId;
		_buttonXOff = 16;
		_buttonYOff = 38;
		_playSound = 0;
	} else if (GAME_IS_REMORSE) {
		_gumpShape = remGumpShape;
		_askShape = remAskShapeId;
		_yesShape = remYesShapeId;
		_noShape = remNoShapeId;
		_buttonXOff = 55;
		_buttonYOff = 47;
		_playSound = remQuitSound;
	} else if (GAME_IS_REGRET) {
		_gumpShape = regGumpShape;
		_askShape = regAskShapeId;
		_yesShape = regYesShapeId;
		_noShape = regNoShapeId;
		// Regret shape 21 (178x130) has its crimson screen at x=18..151, y=22..100
		_buttonXOff = 36;
		_buttonYOff = 78;
		_playSound = regQuitSound;
	} else {
		error("unsupported game type");
	}
}

QuitGump::~QuitGump() {
	Mouse::get_instance()->popMouseCursor();
}

void QuitGump::InitGump(Gump *newparent, bool take_focus) {
	ModalGump::InitGump(newparent, take_focus);

	_shape = GameData::get_instance()->getGumps()->getShape(_gumpShape);
	UpdateDimsFromShape();

	if (GAME_IS_CRUSADER) {
		const int uiFontNum = GAME_IS_REMORSE ? (int)FontManager::CRU_UI_GREEN_FONT
		                                      : (int)FontManager::CRU_UI_WHITE_FONT;
		Font *uiFont = FontManager::get_instance()->getGameFont(uiFontNum, true, true);
		Common::String askStr = Localization::uiText("QUIT TO DOS?", uiFontNum);
		Common::String yesStr = Localization::uiText("YES", uiFontNum);
		Common::String noStr = Localization::uiText("NO", uiFontNum);
		if (uiFont && uiFont->isUTF8() && askStr != _TL_("QUIT TO DOS?")) {
			_cruLocalized = true;
			int32 tw = 0, th = 0;
			unsigned int rem = 0;
			uiFont->getTextSize(askStr, tw, th, rem);
			Ultima8Engine *eng = Ultima8Engine::get_instance();
			int32 gameW = uiFont->isHighRes() ? eng->hdToGameX(tw) : tw;

			if (GAME_IS_REMORSE) {
				// Remorse 231x70: red outer frame, black interior (3..227, 3..66)
				int tx = (_dims.width() - gameW) / 2;
				TextWidget *ask = new TextWidget(tx, 14, askStr, true, uiFontNum);
				ask->InitGump(this, false);

				Gump *yesBtn = new CruQuitButton(
					48, 41, 56, 20, yesStr, uiFontNum,
					TEX32_PACK_RGB(0x0A, 0x22, 0x0C), TEX32_PACK_RGB(0x16, 0x44, 0x1A),
					TEX32_PACK_RGB(0x20, 0x80, 0x28), TEX32_PACK_RGB(0x50, 0xFF, 0x60),
					TEX32_PACK_RGBA(0xFF, 0xFF, 0x80, 0xFF));
				yesBtn->InitGump(this);
				_yesWidget = yesBtn->getObjId();

				Gump *noBtn = new CruQuitButton(
					127, 41, 56, 20, noStr, uiFontNum,
					TEX32_PACK_RGB(0x0A, 0x22, 0x0C), TEX32_PACK_RGB(0x16, 0x44, 0x1A),
					TEX32_PACK_RGB(0x20, 0x80, 0x28), TEX32_PACK_RGB(0x50, 0xFF, 0x60),
					TEX32_PACK_RGBA(0xFF, 0xFF, 0x80, 0xFF));
				noBtn->InitGump(this);
				_noWidget = noBtn->getObjId();
			} else {
				// Regret 178x130: crimson inner screen at x=22..146 (center 84), y=26..95
				int screenLeft = 22, screenW = 125;
				int tx = screenLeft + (screenW - gameW) / 2;
				TextWidget *ask = new TextWidget(tx, 39, askStr, true, uiFontNum);
				ask->InitGump(this, false);

				Gump *yesBtn = new CruQuitButton(
					32, 68, 46, 20, yesStr, uiFontNum,
					TEX32_PACK_RGB(0x5A, 0x00, 0x00), TEX32_PACK_RGB(0xA8, 0x10, 0x10),
					TEX32_PACK_RGB(0xC0, 0x40, 0x40), TEX32_PACK_RGB(0xFF, 0xFF, 0x80),
					TEX32_PACK_RGBA(0xFF, 0xFF, 0x80, 0xFF));
				yesBtn->InitGump(this);
				_yesWidget = yesBtn->getObjId();

				Gump *noBtn = new CruQuitButton(
					91, 68, 46, 20, noStr, uiFontNum,
					TEX32_PACK_RGB(0x5A, 0x00, 0x00), TEX32_PACK_RGB(0xA8, 0x10, 0x10),
					TEX32_PACK_RGB(0xC0, 0x40, 0x40), TEX32_PACK_RGB(0xFF, 0xFF, 0x80),
					TEX32_PACK_RGBA(0xFF, 0xFF, 0x80, 0xFF));
				noBtn->InitGump(this);
				_noWidget = noBtn->getObjId();
			}

			if (_playSound) {
				AudioProcess *audioproc = AudioProcess::get_instance();
				audioproc->playSFX(_playSound, 0x10, _objId, 1);
			}
			return;
		}
	}

	if (_askShape != 0) {
		FrameID askshape(GameData::GUMPS, _askShape, 0);
		askshape = _TL_SHP_(askshape);

		Common::String askstr = Localization::uiText("Quit the game?", 6);
		bool localized = askstr != _TL_("Quit the game?");
		if (askshape._shapeNum == 0 || localized) {
			// In JP U8 (and when localized), the ask gump is replaced
			// with text confirming quit
			Gump *widget = new TextWidget(0, 0, askstr, true, 6); // CONSTANT!
			widget->InitGump(this, false);
			widget->setRelativePosition(TOP_CENTER, 0, 13);
		} else {
			const Shape *askShape = GameData::get_instance()->getShape(askshape);
			const ShapeFrame *sf = askShape->getFrame(askshape._frameNum);
			assert(sf);

			Gump *ask = new Gump(0, 0, sf->_width, sf->_height);
			ask->SetShape(askShape, askshape._frameNum);
			ask->InitGump(this);
			ask->setRelativePosition(TOP_CENTER, 0, 5);
		}
	}

	FrameID yesbutton_up(GameData::GUMPS, _yesShape, 0);
	FrameID yesbutton_down(GameData::GUMPS, _yesShape, 1);
	yesbutton_up = _TL_SHP_(yesbutton_up);
	yesbutton_down = _TL_SHP_(yesbutton_down);

	Gump *widget;
	widget = new ButtonWidget(0, 0, yesbutton_up, yesbutton_down);
	widget->InitGump(this);
	widget->setRelativePosition(TOP_LEFT, _buttonXOff, _buttonYOff);
	_yesWidget = widget->getObjId();

	FrameID nobutton_up(GameData::GUMPS, _noShape, 0);
	FrameID nobutton_down(GameData::GUMPS, _noShape, 1);
	nobutton_up = _TL_SHP_(nobutton_up);
	nobutton_down = _TL_SHP_(nobutton_down);

	widget = new ButtonWidget(0, 0, nobutton_up, nobutton_down);
	widget->InitGump(this);
	if (GAME_IS_REGRET)
		widget->setRelativePosition(TOP_LEFT, 108, _buttonYOff);
	else
		widget->setRelativePosition(TOP_RIGHT, -(int)_buttonXOff, _buttonYOff);
	_noWidget = widget->getObjId();

	if (_playSound) {
		AudioProcess *audioproc = AudioProcess::get_instance();
		audioproc->playSFX(_playSound, 0x10, _objId, 1);
	}
}


void QuitGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	Gump::PaintThis(surf, lerp_factor, scaled);
	if (_cruLocalized) {
		if (GAME_IS_REMORSE) {
			surf->fill32(TEX32_PACK_RGB(0x00, 0x00, 0x00), 3, 3, _dims.width() - 6, _dims.height() - 6);
		} else {
			surf->fill32(TEX32_PACK_RGB(0x88, 0x00, 0x00), 22, 26, 125, 70);
		}
	}
}

bool QuitGump::OnKeyDown(int key, int mod) {
	switch (key) {
	case Common::KEYCODE_ESCAPE: {
		Close();
	}
	break;
	default:
		break;
	}

	return true;
}

void QuitGump::ChildNotify(Gump *child, uint32 message) {
	ObjId cid = child->getObjId();
	if (message == ButtonWidget::BUTTON_CLICK || message == ButtonWidget::BUTTON_DOUBLE) {
		if (cid == _yesWidget) {
			Ultima8Engine::get_instance()->quitGame();
		} else if (cid == _noWidget) {
			Close();
		}
	}
}

bool QuitGump::OnTextInput(int unicode) {
	if (!(unicode & 0xFF80)) {
		char c = unicode & 0x7F;
		if (_TL_("Yy").find(c) != Common::String::npos) {
			Ultima8Engine::get_instance()->quitGame();
		} else if (_TL_("Nn").find(c) != Common::String::npos) {
			Close();
		}
	}
	return true;
}

//static
void QuitGump::verifyQuit() {
	ModalGump *gump = new QuitGump();
	gump->InitGump(0);
	gump->setRelativePosition(CENTER);
}

bool QuitGump::loadData(Common::ReadStream *rs) {
	warning("Trying to load ModalGump");
	return true;
}

void QuitGump::saveData(Common::WriteStream *ws) {
	warning("Trying to save ModalGump");
}

} // End of namespace Ultima8
} // End of namespace Ultima
