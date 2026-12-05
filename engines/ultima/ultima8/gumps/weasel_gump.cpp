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

#include "common/system.h"
#include "ultima/ultima8/gumps/weasel_gump.h"
#include "ultima/ultima8/gumps/weasel_dat.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/gfx/palette.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/kernel/mouse.h"
#include "ultima/ultima8/gumps/widgets/button_widget.h"
#include "ultima/ultima8/gumps/widgets/text_widget.h"
#include "ultima/ultima8/gumps/movie_gump.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/item_factory.h"
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/misc/localization.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(WeaselGump)

static const uint16 WEASEL_CANT_BUY_SFXNO = 0xb0;
static const int WEASEL_FONT = 6;
static const int WEASEL_SHAPE_TOP = 22;

enum WeaselUiElements {
	kBtnLeft = 0,
	kBtnBlank = 1,
	kBtnRight = 2,
	kBtnYes = 3,
	kBtnNo = 4,
	kBtnBuy = 5,
	kBtnAmmo = 6,
	kBtnWeapons = 7,
	kBtnExit = 8,
	kTxtCredits = 9,
	kIconItem = 10,
	kTxtItemName = 11,
	kTxtItemCost = 12,
	kTxtItemPurch = 13,
	kTxtItemOwned = 14,
	kTxtQuestion = 15
};
// Coords and shapes for above list of buttons
static const int WEASEL_BTN_X[] = { 14,  76, 138,  18, 113,  20,  19,  19,  44};
static const int WEASEL_BTN_Y[] = {213, 213, 213, 237, 237, 280, 319, 319, 368};
static const int WEASEL_BTN_SHAPES[] = {13, 26, 14, 16, 15, 28, 27, 83, 29};
static const char *const WEASEL_BTN_KEYS[] = {
	nullptr, nullptr, nullptr, "YES", "NO", "BUY", "AMMO", "WEAPONS", "EXIT"
};

namespace {
class CruWeaselLabelButton : public ButtonWidget {
public:
	CruWeaselLabelButton(int x, int y, FrameID frame_up, FrameID frame_down,
	                     const Common::String &label, int fontNum)
		: ButtonWidget(x, y, frame_up, frame_down, false), _label(label), _fontNum(fontNum),
		  _labelWidget(nullptr), _lastPressed(false) {
	}

	void InitGump(Gump *newparent, bool take_focus = true) override {
		ButtonWidget::InitGump(newparent, take_focus);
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

		buildFrameMask(_shapeUp, _frameNumUp, gameW, gameH, false, _upMask);
		buildFrameMask(_shapeDown, _frameNumDown, gameW, gameH, true, _downMask);

		_lastPressed = (_frameNum == _frameNumDown);
		const FrameMask &m = _lastPressed ? _downMask : _upMask;
		_labelWidget = new TextWidget(m.textX, m.textY, _label, true, _fontNum);
		_labelWidget->InitGump(this, false);
	}

	Gump *onMouseDown(int button, int32 mx, int32 my) override {
		Gump *ret = ButtonWidget::onMouseDown(button, mx, my);
		syncLabelPosition();
		return ret;
	}

	void onMouseUp(int button, int32 mx, int32 my) override {
		ButtonWidget::onMouseUp(button, mx, my);
		syncLabelPosition();
	}

	void PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) override {
		syncLabelPosition();
		ButtonWidget::PaintThis(surf, lerp_factor, scaled);

		const FrameMask &m = (_frameNum == _frameNumDown) ? _downMask : _upMask;
		if (!m.spans.empty()) {
			for (const RowSpan &s : m.spans) {
				surf->fill32(m.faceRgb, s.x0, s.y, s.x1 - s.x0 + 1, 1);
			}
		} else {
			// Fallback if shape palette/frame could not be analyzed
			int insetX = 14;
			int insetY = 9;
			if (_dims.width() > insetX * 2 && _dims.height() > insetY * 2) {
				surf->fill32(m.faceRgb, insetX, insetY, _dims.width() - insetX * 2, _dims.height() - insetY * 2);
			}
		}
	}

	bool coversHighResText() const override { return true; }

private:
	struct RowSpan {
		int32 y;
		int32 x0;
		int32 x1;
	};
	struct FrameMask {
		Common::Array<RowSpan> spans;
		uint32 faceRgb = TEX32_PACK_RGB(0xEB, 0xEB, 0xEB);
		int32 textX = 10;
		int32 textY = 4;
	};

	void syncLabelPosition() {
		bool pressed = (_frameNum == _frameNumDown);
		if (_labelWidget && pressed != _lastPressed) {
			_lastPressed = pressed;
			const FrameMask &m = pressed ? _downMask : _upMask;
			_labelWidget->Move(m.textX, m.textY);
		}
	}

	void buildFrameMask(const Shape *shape, uint32 frameNum, int32 gameW, int32 gameH,
	                    bool isDown, FrameMask &out) const {
		out.spans.clear();
		out.faceRgb = isDown ? TEX32_PACK_RGB(0xDC, 0xDC, 0xDC) : TEX32_PACK_RGB(0xFA, 0xFA, 0xFA);
		out.textX = MAX<int32>(4, (_dims.width() - gameW) / 2);
		out.textY = MAX<int32>(2, (_dims.height() - gameH) / 2);

		if (!shape)
			return;
		const ShapeFrame *frame = shape->getFrame(frameNum);
		const Palette *pal = shape->getPalette();
		if (!frame || !pal || frame->_width <= 8 || frame->_height <= 8)
			return;

		const int32 w = frame->_width;
		const int32 h = frame->_height;
		const int32 total = w * h;
		Common::Array<byte> bright(total, 0);
		Common::Array<byte> visited(total, 0);

		for (int32 py = 0; py < h; ++py) {
			for (int32 px = 0; px < w; ++px) {
				int32 sx = px - frame->_xoff;
				int32 sy = py - frame->_yoff;
				if (!frame->hasPoint(sx, sy))
					continue;
				uint8 idx = frame->getPixel(sx, sy);
				byte r = 0, g = 0, b = 0;
				pal->get(idx, r, g, b);
				if (r >= 205 && g >= 205 && b >= 205)
					bright[py * w + px] = 1;
			}
		}

		// Find the largest 4-connected bright component (= exact button pill interior,
		// automatically sealed off from stray outer metallic bezel highlights).
		Common::Array<int32> bestComp;
		Common::Array<int32> curComp;
		Common::Array<int32> queue;
		const int32 dirs[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };

		for (int32 idx0 = 0; idx0 < total; ++idx0) {
			if (!bright[idx0] || visited[idx0])
				continue;
			curComp.clear();
			queue.clear();
			visited[idx0] = 1;
			queue.push_back(idx0);
			for (uint head = 0; head < queue.size(); ++head) {
				int32 cur = queue[head];
				curComp.push_back(cur);
				int32 cx = cur % w;
				int32 cy = cur / w;
				for (int d = 0; d < 4; ++d) {
					int32 nx = cx + dirs[d][0];
					int32 ny = cy + dirs[d][1];
					if (nx < 0 || nx >= w || ny < 0 || ny >= h)
						continue;
					int32 nidx = ny * w + nx;
					if (bright[nidx] && !visited[nidx]) {
						visited[nidx] = 1;
						queue.push_back(nidx);
					}
				}
			}
			if (curComp.size() > bestComp.size())
				bestComp = curComp;
		}

		if (bestComp.size() < 64)
			return;

		// Build per-row min/max X strictly from the largest bright component + average RGB
		Common::Array<int32> rowMin(h, w);
		Common::Array<int32> rowMax(h, -1);
		uint64 sumR = 0, sumG = 0, sumB = 0;
		for (int32 p : bestComp) {
			int32 px = p % w;
			int32 py = p / w;
			if (px < rowMin[py]) rowMin[py] = px;
			if (px > rowMax[py]) rowMax[py] = px;
			uint8 idx = frame->getPixel(px - frame->_xoff, py - frame->_yoff);
			byte r = 0, g = 0, b = 0;
			pal->get(idx, r, g, b);
			sumR += r;
			sumG += g;
			sumB += b;
		}

		byte avgR = (byte)(sumR / bestComp.size());
		byte avgG = (byte)(sumG / bestComp.size());
		byte avgB = (byte)(sumB / bestComp.size());
		out.faceRgb = TEX32_PACK_RGB(avgR, avgG, avgB);

		Common::Array<RowSpan> rawRows;
		for (int32 py = 0; py < h; ++py) {
			if (rowMax[py] >= rowMin[py])
				rawRows.push_back({ py, rowMin[py], rowMax[py] });
		}
		if (rawRows.size() < 5)
			return;

		// Compute area-weighted centroid of the pill face so text tracks up/down/diagonal shift exactly
		double weightSum = 0.0;
		double cxSum = 0.0;
		double cySum = 0.0;
		for (const RowSpan &r : rawRows) {
			double rw = (double)(r.x1 - r.x0 + 1);
			weightSum += rw;
			cxSum += ((double)(r.x0 + r.x1) * 0.5) * rw;
			cySum += (double)r.y * rw;
		}

		// Trim 1px top/bottom/sides to preserve the original 3D metallic pill bevel
		uint spanStart = 1;
		uint spanEnd = (rawRows.size() > 2) ? (rawRows.size() - 1) : rawRows.size();
		for (uint i = spanStart; i < spanEnd; ++i) {
			const RowSpan &r = rawRows[i];
			int32 lx = r.x0 + 1 - frame->_xoff;
			int32 rx = r.x1 - 1 - frame->_xoff;
			int32 ly = r.y - frame->_yoff;
			if (rx >= lx)
				out.spans.push_back({ ly, lx, rx });
		}

		if (weightSum > 0.0) {
			double cx = cxSum / weightSum - frame->_xoff;
			double cy = cySum / weightSum - frame->_yoff;
			out.textX = (int32)floor(cx - (double)gameW * 0.5 + 0.5);
			out.textY = (int32)floor(cy - (double)gameH * 0.5 + 0.5);
		}
	}

	Common::String _label;
	int _fontNum;
	TextWidget *_labelWidget;
	bool _lastPressed;
	FrameMask _upMask;
	FrameMask _downMask;
};
} // End of anonymous namespace

static const char *const FIRST_INTRO_MOVIE = "17A";
static const char *const INTRO_MOVIES[] = {"18A", "18B", "18C"};
static const char *const BUYMORE_MOVIES[] = {"21A", "21B"};
static const char *const CONFIRM_BUY_MOVIES[] = {"21A", "21B"};
static const char *const CANCELLED_PURCHASE_MOVIES[] = {"19C", "19D"};
static const char *const COMPLETED_PURCHASE_MOVIES[] = {"21C", "21D"};
static const char *const INSUFFICIENT_FUND_MOVIES[] = {"20C", "20D"};


namespace {
// A small container gump that doesn't do anything except pass notifications to the parent
class WeaselUIContainerGump : public Gump {
	void ChildNotify(Gump *child, uint32 message) override {
		_parent->ChildNotify(child, message);
	}
};

static void _closeIfExists(Gump *gump) {
	if (gump)
		gump->Close();
}

static const char *_getRandomMovie(const char *const *movies, int nmovies) {
	Common::RandomSource &rs = Ultima8Engine::get_instance()->getRandomSource();
	int offset = rs.getRandomNumber(nmovies - 1);
	return movies[offset];
}
}

bool WeaselGump::_playedIntroMovie = false;

WeaselGump::WeaselGump(uint16 level)
	: ModalGump(0, 0, 640, 480), _credits(0), _level(level),
	  _state(kWeaselStart), _curItem(0), _ammoMode(false), _focusIdx(-1), _lastUiMode(-1), _usedDpad(false),
	  _curItemCost(1), _curItemShape(0), _ui(nullptr), _movie(nullptr), _weaselDat(nullptr) {
	Mouse *mouse = Mouse::get_instance();
	mouse->pushMouseCursor(Mouse::MOUSE_HAND);
}

WeaselGump::~WeaselGump() {
}


void WeaselGump::Close(bool no_del) {
	Mouse *mouse = Mouse::get_instance();
	mouse->popMouseCursor();
	ModalGump::Close(no_del);
}

void WeaselGump::InitGump(Gump *newparent, bool take_focus) {
	ModalGump::InitGump(newparent, take_focus);
	setRelativePosition(CENTER);

	GumpShapeArchive *shapeArchive = GameData::get_instance()->getGumps();

	const Shape *top = shapeArchive->getShape(WEASEL_SHAPE_TOP);
	const Shape *midhi = shapeArchive->getShape(WEASEL_SHAPE_TOP + 1);
	const Shape *midlo = shapeArchive->getShape(WEASEL_SHAPE_TOP + 2);
	const Shape *bot = shapeArchive->getShape(WEASEL_SHAPE_TOP + 3);

	if (!top || !midhi || !midlo || !bot) {
		error("Couldn't load shapes for weasel");
		return;
	}

	const ShapeFrame *tFrame = top->getFrame(0);
	const ShapeFrame *mhFrame = midhi->getFrame(0);
	const ShapeFrame *mlFrame = midlo->getFrame(0);
	const ShapeFrame *bFrame = bot->getFrame(0);
	if (!tFrame || !mhFrame || !mlFrame || !bFrame) {
		error("Couldn't load shape frames for weasel");
		return;
	}

	_ui = new WeaselUIContainerGump();
	_ui->setDims(Common::Rect32(0, 0, mhFrame->_width,
					  tFrame->_height + mhFrame->_height + mlFrame->_height + bFrame->_height));
	_ui->InitGump(this, false);
	_ui->setRelativePosition(CENTER);

	Gump *tGump = new Gump(3, 0, tFrame->_width, tFrame->_height);
	tGump->SetShape(top, 0);
	tGump->InitGump(_ui, false);
	Gump *mhGump = new Gump(0, tFrame->_height, mhFrame->_width, mhFrame->_height);
	mhGump->SetShape(midhi, 0);
	mhGump->InitGump(_ui, false);
	Gump *mlGump = new Gump(5, tFrame->_height + mhFrame->_height, mlFrame->_width, mlFrame->_height);
	mlGump->SetShape(midlo, 0);
	mlGump->InitGump(_ui, false);
	Gump *bGump = new Gump(9, tFrame->_height + mhFrame->_height + mlFrame->_height, bFrame->_width, bFrame->_height);
	bGump->SetShape(bot, 0);
	bGump->InitGump(_ui, false);

	for (int i = 0; i < ARRAYSIZE(WEASEL_BTN_X); i++) {
		uint32 buttonShapeNum = WEASEL_BTN_SHAPES[i];
		const Shape *buttonShape = shapeArchive->getShape(buttonShapeNum);
		if (!buttonShape) {
			error("Couldn't load shape for weasel button %d", i);
			return;
		}

		const ShapeFrame *buttonFrame = buttonShape->getFrame(0);
		if (!buttonFrame || buttonShape->frameCount() != 2) {
			error("Couldn't load shape frame for weasel button %d", i);
			return;
		}

		FrameID frame_up(GameData::GUMPS, buttonShapeNum, 0);
		FrameID frame_down(GameData::GUMPS, buttonShapeNum, 1);
		Gump *widget = nullptr;
		if (WEASEL_BTN_KEYS[i]) {
			const int btnFontNum = (int)FontManager::CRU_WEASEL_BTN_FONT;
			Font *btnFont = FontManager::get_instance()->getGameFont(btnFontNum, true, true);
			Common::String label = Localization::uiText(WEASEL_BTN_KEYS[i], btnFontNum);
			if (btnFont && btnFont->isUTF8() && label != _TL_(WEASEL_BTN_KEYS[i])) {
				widget = new CruWeaselLabelButton(WEASEL_BTN_X[i], WEASEL_BTN_Y[i],
				                                  frame_up, frame_down, label, btnFontNum);
			}
		}
		if (!widget)
			widget = new ButtonWidget(WEASEL_BTN_X[i], WEASEL_BTN_Y[i], frame_up, frame_down, false);
		widget->InitGump(_ui, false);
		widget->SetIndex(i);
		// some buttons start hidden, the browsingMode() call below does that.
	}

	MainActor *av = getMainActor();
	assert(av);
	Item *item = av->getFirstItemWithShape(0x4ed, true);
	if (item)
		_credits = item->getQuality();

	_weaselDat = GameData::get_instance()->getWeaselDat(_level);
	if (!_weaselDat || _weaselDat->getNumItems() == 0)
		Close();
}

Gump *WeaselGump::playMovie(const Common::String &filename) {
	MovieGump *gump = MovieGump::CruMovieViewer(filename, 600, 450, nullptr, this, 0);
	if (!gump) {
		warning("Couldn't load flic %s", filename.c_str());
		return nullptr;
	}
	gump->CreateNotifier();
	return gump;
}

void WeaselGump::run() {
	ModalGump::run();
	// Don't do much while a movie is playing.
	if (_movie)
		return;
	_ui->UnhideGump();
	switch (_state) {
		case kWeaselStart:
			_state = kWeaselShowIntro;
			break;
		case kWeaselShowIntro: {
			if (_level == 2 && !_playedIntroMovie) {
				_movie = playMovie(FIRST_INTRO_MOVIE);
				_playedIntroMovie = true;
			} else {
				_movie = playMovie(_getRandomMovie(INTRO_MOVIES, ARRAYSIZE(INTRO_MOVIES)));
			}
			_state = kWeaselBrowsing;
			browsingMode(true);
			break;
		}
		case kWeaselCheckBuyMoreMovie:
			_movie = playMovie(_getRandomMovie(BUYMORE_MOVIES, ARRAYSIZE(BUYMORE_MOVIES)));
			_state = kWeaselCheckBuyMoreText;
			break;
		case kWeaselCheckBuyMoreText:
			checkBuyMore();
			break;
		case kWeaselClosing:
			Close();
			break;
		case kWeaselConfirmPurchaseMovie:
			_movie = playMovie(_getRandomMovie(CONFIRM_BUY_MOVIES, ARRAYSIZE(CONFIRM_BUY_MOVIES)));
			_state = kWeaselConfirmPurchaseText;
			break;
		case kWeaselConfirmPurchaseText:
			confirmPurchase();
			break;
		case kWeaselCancelledPurchaseMovie:
			browsingMode(true);
			_movie = playMovie(_getRandomMovie(CANCELLED_PURCHASE_MOVIES, ARRAYSIZE(CANCELLED_PURCHASE_MOVIES)));
			_state = kWeaselBrowsing;
			break;
		case kWeaselCompletedPurchase:
			_movie = playMovie(_getRandomMovie(COMPLETED_PURCHASE_MOVIES, ARRAYSIZE(COMPLETED_PURCHASE_MOVIES)));
			_state = kWeaselCheckBuyMoreText;
			break;
		case kWeaselInsufficientFunds:
			// TODO: how does it get to this situation?
			_movie = playMovie(_getRandomMovie(INSUFFICIENT_FUND_MOVIES, ARRAYSIZE(INSUFFICIENT_FUND_MOVIES)));
			break;
		case kWeaselBrowsing:
			_ui->UnhideGump();
		default:
			break;
	}
	if (_movie) {
		_ui->HideGump();
	}
}

void WeaselGump::PaintThis(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	Gump::PaintThis(surf, lerp_factor, scaled);
}

void WeaselGump::focusWeaselButton(int entry) {
	if (!_ui)
		return;
	Gump *btn = nullptr;
	switch (entry) {
	case kBtnBuy:     btn = _ui->FindGump(&FindByIndex<kBtnBuy>); break;
	case kBtnAmmo:    btn = _ui->FindGump(&FindByIndex<kBtnAmmo>); break;
	case kBtnWeapons: btn = _ui->FindGump(&FindByIndex<kBtnWeapons>); break;
	case kBtnExit:    btn = _ui->FindGump(&FindByIndex<kBtnExit>); break;
	case kBtnYes:     btn = _ui->FindGump(&FindByIndex<kBtnYes>); break;
	case kBtnNo:      btn = _ui->FindGump(&FindByIndex<kBtnNo>); break;
	default: break;
	}
	if (!btn || btn->IsHidden())
		return;
	Common::Rect32 dims = btn->getDims();
	int32 sx = dims.left + dims.width() / 2;
	int32 sy = dims.top + dims.height() / 2;
	btn->GumpToScreenSpace(sx, sy);
	Mouse::get_instance()->setMouseCoords(sx, sy);
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (engine)
		g_system->warpMouse(engine->gameToHDX(sx), engine->gameToHDY(sy));
}

bool WeaselGump::OnKeyDown(int key, int mod) {
	if (Gump::OnKeyDown(key, mod)) return true;
	if (_movie)
		return true;

	Ultima8Engine *engine = Ultima8Engine::get_instance();
	bool dpadNav = engine && engine->isUIDpadNav();

	if (_state == kWeaselBrowsing) {
		const int browseBtns[3] = { kBtnBuy, _ammoMode ? kBtnWeapons : kBtnAmmo, kBtnExit };
		switch (key) {
		case Common::KEYCODE_LEFT:
			prevItem();
			break;
		case Common::KEYCODE_RIGHT:
			nextItem();
			break;
		case Common::KEYCODE_UP:
			if (dpadNav) {
				_usedDpad = true;
				_focusIdx = (_focusIdx < 0) ? 0 : (_focusIdx + 2) % 3;
				focusWeaselButton(browseBtns[_focusIdx]);
			}
			break;
		case Common::KEYCODE_DOWN:
			if (dpadNav) {
				_usedDpad = true;
				_focusIdx = (_focusIdx < 0) ? 0 : (_focusIdx + 1) % 3;
				focusWeaselButton(browseBtns[_focusIdx]);
			}
			break;
		case Common::KEYCODE_RETURN:
		case Common::KEYCODE_KP_ENTER:
		case Common::KEYCODE_SPACE:
			if (dpadNav) {
				_usedDpad = true;
				int slot = (_focusIdx >= 0 && _focusIdx < 3) ? _focusIdx : 0;
				onButtonClick(browseBtns[slot]);
			}
			break;
		case Common::KEYCODE_TAB:
			if (dpadNav) {
				_usedDpad = true;
				onButtonClick(_ammoMode ? kBtnWeapons : kBtnAmmo);
			}
			break;
		case Common::KEYCODE_ESCAPE:
			if (dpadNav) {
				_usedDpad = true;
				checkClose();
			}
			break;
		default:
			break;
		}
	} else if (dpadNav && (_state == kWeaselConfirmPurchaseText || _state == kWeaselCheckBuyMoreText)) {
		const int ynBtns[2] = { kBtnYes, kBtnNo };
		switch (key) {
		case Common::KEYCODE_LEFT:
		case Common::KEYCODE_RIGHT:
		case Common::KEYCODE_UP:
		case Common::KEYCODE_DOWN:
			_usedDpad = true;
			_focusIdx = (_focusIdx < 0) ? 0 : (1 - (_focusIdx & 1));
			focusWeaselButton(ynBtns[_focusIdx]);
			break;
		case Common::KEYCODE_RETURN:
		case Common::KEYCODE_KP_ENTER:
		case Common::KEYCODE_SPACE: {
			_usedDpad = true;
			int slot = (_focusIdx >= 0 && _focusIdx < 2) ? _focusIdx : 0;
			onButtonClick(ynBtns[slot]);
			break;
		}
		case Common::KEYCODE_ESCAPE:
			_usedDpad = true;
			onButtonClick(kBtnNo);
			break;
		default:
			break;
		}
	}

	return true;
}

void WeaselGump::ChildNotify(Gump *child, uint32 message) {
	ButtonWidget *buttonWidget = dynamic_cast<ButtonWidget *>(child);
	MovieGump *movieGump = dynamic_cast<MovieGump *>(child);
	if (buttonWidget && message == ButtonWidget::BUTTON_CLICK) {
		onButtonClick(child->GetIndex());
	} else if (movieGump && message == Gump::GUMP_CLOSING) {
		// Movie has finished.
		_movie = nullptr;
	}
}

void WeaselGump::onButtonClick(int entry) {
	switch (entry) {
	case kBtnWeapons:
		_ammoMode = false;
		updateForAmmoMode();
		break;
	case kBtnAmmo:
		_ammoMode = true;
		updateForAmmoMode();
		break;
	case kBtnLeft:
		prevItem();
		break;
	case kBtnRight:
		nextItem();
		break;
	case kBtnBuy:
		buyItem();
		break;
	case kBtnExit:
		checkClose();
		break;
	case kBtnYes:
		if (_state == kWeaselConfirmPurchaseText)
			completePurchase();
		else if (_state == kWeaselCheckBuyMoreText)
			browsingMode(true);
		break;
	case kBtnNo:
		if (_state == kWeaselConfirmPurchaseText)
			abortPurchase();
		else if (_state == kWeaselCheckBuyMoreText)
			Close();
		break;
	case kBtnBlank:
	default:
		break;
	}
}

void WeaselGump::updateForAmmoMode() {
	Gump *ammobtn = _ui->FindGump(&FindByIndex<kBtnAmmo>);
	Gump *wpnbtn = _ui->FindGump(&FindByIndex<kBtnWeapons>);
	assert(ammobtn && wpnbtn);
	ammobtn->SetVisibility(!_ammoMode);
	wpnbtn->SetVisibility(_ammoMode);
	_curItem = 0;

	_weaselDat = GameData::get_instance()->getWeaselDat(_ammoMode ? 1 : _level);
	if (!_weaselDat || _weaselDat->getNumItems() == 0)
		Close();

	updateItemDisplay();
}


void WeaselGump::prevItem() {
	_curItem--;
	if (_curItem < 0)
		_curItem = _weaselDat->getNumItems() - 1;
	updateItemDisplay();
}

void WeaselGump::nextItem() {
	_curItem++;
	if (_curItem >= _weaselDat->getNumItems())
		_curItem = 0;
	updateItemDisplay();
}

void WeaselGump::buyItem() {
	bool freeShop = Ultima8Engine::get_instance()->isCheatFreeShop();
	if (freeShop || _curItemCost < _credits) {
		_purchases.push_back(_curItemShape);
		if (!freeShop)
			_credits -= _curItemCost;
	} else {
		AudioProcess::get_instance()->playSFX(WEASEL_CANT_BUY_SFXNO, 0x80, 0, 0);
	}
	updateItemDisplay();
}

void WeaselGump::confirmPurchase() {
	static const char *confirm = "Are you sure you want to buy this?";
	setYesNoQuestion(confirm);
}

void WeaselGump::checkClose() {
	if (_purchases.size()) {
		_state = kWeaselConfirmPurchaseMovie;
	} else {
		Close();
	}
}

void WeaselGump::completePurchase() {
	assert(_state == kWeaselConfirmPurchaseText);
	MainActor *av = getMainActor();
	uint16 mapno = av->getMapNum();
	assert(av);
	Item *item = av->getFirstItemWithShape(0x4ed, true);
	if (item)
		item->setQuality(_credits);
	for (const auto &purchase : _purchases) {
		Item *newitem = ItemFactory::createItem(purchase, 0, 0, 0, 0, mapno, 0, true);
		av->addItemCru(newitem, false);
	}
	_purchases.clear();
	_state = kWeaselCompletedPurchase;
}

void WeaselGump::checkBuyMore() {
	static const char *buymore = "Do you want anything else?";
	setYesNoQuestion(buymore);
}

void WeaselGump::setYesNoQuestion(const Common::String &msg) {
	browsingMode(false);
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtQuestion>));
	Common::String display = Localization::uiText(msg, WEASEL_FONT);
	TextWidget *textWidget = new TextWidget(30, 100, display, true, WEASEL_FONT, 150);
	textWidget->InitGump(_ui);
	textWidget->SetIndex(kTxtQuestion);
}

void WeaselGump::browsingMode(bool browsing) {
	_ui->UnhideGump();

	updateForAmmoMode();
	updateItemDisplay();

	// Note: all these searches are not super effieient but it's
	// not a time-sensitive function and the search is relatively short
	Gump *yesbtn = _ui->FindGump(&FindByIndex<kBtnYes>);
	Gump *nobtn = _ui->FindGump(&FindByIndex<kBtnNo>);
	Gump *qtxt = _ui->FindGump(&FindByIndex<kTxtQuestion>);

	Gump *buybtn = _ui->FindGump(&FindByIndex<kBtnBuy>);
	Gump *wpnbtn = _ui->FindGump(&FindByIndex<kBtnWeapons>);
	Gump *ammobtn = _ui->FindGump(&FindByIndex<kBtnAmmo>);
	Gump *exitbtn = _ui->FindGump(&FindByIndex<kBtnExit>);
	Gump *blankbtn = _ui->FindGump(&FindByIndex<kBtnBlank>);
	Gump *leftbtn = _ui->FindGump(&FindByIndex<kBtnLeft>);
	Gump *rightbtn = _ui->FindGump(&FindByIndex<kBtnRight>);
	Gump *credtxt = _ui->FindGump(&FindByIndex<kTxtCredits>);
	Gump *nametxt = _ui->FindGump(&FindByIndex<kTxtItemName>);
	Gump *costtxt = _ui->FindGump(&FindByIndex<kTxtItemCost>);
	Gump *purchtxt = _ui->FindGump(&FindByIndex<kTxtItemPurch>);
	Gump *ownedtxt = _ui->FindGump(&FindByIndex<kTxtItemOwned>);
	Gump *icon = _ui->FindGump(&FindByIndex<kIconItem>);

	yesbtn->SetVisibility(!browsing);
	nobtn->SetVisibility(!browsing);
	if (qtxt)
		qtxt->SetVisibility(!browsing);

	buybtn->SetVisibility(browsing);
	wpnbtn->SetVisibility(browsing && _ammoMode);
	ammobtn->SetVisibility(browsing && !_ammoMode);
	exitbtn->SetVisibility(browsing);
	blankbtn->SetVisibility(browsing);
	leftbtn->SetVisibility(browsing);
	rightbtn->SetVisibility(browsing);
	credtxt->SetVisibility(browsing);
	nametxt->SetVisibility(browsing);
	costtxt->SetVisibility(browsing);
	purchtxt->SetVisibility(browsing);
	ownedtxt->SetVisibility(browsing);
	icon->SetVisibility(browsing);

	int uiMode = browsing ? 1 : 0;
	if (uiMode != _lastUiMode) {
		_lastUiMode = uiMode;
		Ultima8Engine *engine = Ultima8Engine::get_instance();
		if (_usedDpad && engine && engine->isUIDpadNav()) {
			_focusIdx = 0;
			focusWeaselButton(browsing ? kBtnBuy : kBtnYes);
		} else {
			_focusIdx = -1;
		}
	}
}

void WeaselGump::abortPurchase() {
	assert(_state == kWeaselConfirmPurchaseText);
	_state = kWeaselCancelledPurchaseMovie;
	_purchases.clear();
}

int WeaselGump::purchasedCount(uint16 shape) const {
	int count = 0;
	for (const auto &purchase : _purchases) {
		 if (purchase == shape)
			 count++;
	}
	return count;
}

void WeaselGump::updateItemDisplay() {
	const Common::Array<WeaselDat::WeaselEntry> &items = _weaselDat->getItems();

	// should always have the item..
	assert(_curItem < (int)items.size());

	_curItemCost = items[_curItem]._cost;
	_curItemShape = items[_curItem]._shapeNo;

	const ShapeInfo *shapeinfo = GameData::get_instance()->getMainShapes()->getShapeInfo(_curItemShape);
	if (!shapeinfo || !shapeinfo->_weaponInfo) {
		warning("Weasel: no info for shape %d", _curItemShape);
		return;
	}
	const Shape *shape = GameData::get_instance()->getGumps()->getShape(shapeinfo->_weaponInfo->_displayGumpShape);

	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtCredits>));
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtItemName>));
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtItemCost>));
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtItemPurch>));
	_closeIfExists(_ui->FindGump(&FindByIndex<kTxtItemOwned>));
	_closeIfExists(_ui->FindGump(&FindByIndex<kIconItem>));

	Font *font = FontManager::get_instance()->getGameFont(WEASEL_FONT, true, true);
	int rowStep = (font && font->isUTF8()) ? 12 : 10;

	Localization *l10n = Localization::get_instance();
	Common::String credstr = Localization::uiText(Common::String::format("Credits:%d", _credits), WEASEL_FONT);
	TextWidget *textWidget = new TextWidget(30, 57, credstr, true, WEASEL_FONT);
	textWidget->InitGump(_ui);
	textWidget->SetIndex(kTxtCredits);

	const ShapeFrame *frame = shape->getFrame(shapeinfo->_weaponInfo->_displayGumpFrame);
	Gump *icon = new Gump(105 - frame->_xoff, 120 - frame->_yoff, 200, 200);
	icon->SetShape(shape, shapeinfo->_weaponInfo->_displayGumpFrame);
	icon->UpdateDimsFromShape();
	icon->setRelativePosition(CENTER);
	icon->InitGump(_ui, false);
	icon->SetIndex(kIconItem);

	bool freeShop = Ultima8Engine::get_instance()->isCheatFreeShop();
	Common::String coststr = Localization::uiText(Common::String::format("Cost:%d", freeShop ? 0 : _curItemCost), WEASEL_FONT);
	Common::String purchstr = Localization::uiText(Common::String::format("Purchased:%02d", purchasedCount(_curItemShape)), WEASEL_FONT);

	MainActor *av = getMainActor();
	const Item *item = av->getFirstItemWithShape(_curItemShape, true);
	int count = 0;
	if (item) {
		if (shapeinfo->_family == ShapeInfo::SF_CRUWEAPON) {
			count = 1;
		} else {
			count = item->getQuality();
		}
	}
	Common::String ownedstr = Localization::uiText(Common::String::format("Owned:%02d", count), WEASEL_FONT);
	Common::String itemName = (l10n && l10n->isActive())
	                          ? l10n->translateWeapon(shapeinfo->_weaponInfo->_name)
	                          : shapeinfo->_weaponInfo->_name;

	int baseRowY = (rowStep > 10 ? 156 : 161);
	TextWidget *nametxt = new TextWidget(27, baseRowY, itemName, true, WEASEL_FONT);
	nametxt->InitGump(_ui, false);
	nametxt->SetIndex(kTxtItemName);
	TextWidget *costtxt = new TextWidget(27, baseRowY + rowStep, coststr, true, WEASEL_FONT);
	costtxt->InitGump(_ui, false);
	costtxt->SetIndex(kTxtItemCost);
	TextWidget *purchtxt = new TextWidget(27, baseRowY + rowStep * 2, purchstr, true, WEASEL_FONT);
	purchtxt->InitGump(_ui, false);
	purchtxt->SetIndex(kTxtItemPurch);
	TextWidget *ownedtxt = new TextWidget(27, baseRowY + rowStep * 3, ownedstr, true, WEASEL_FONT);
	ownedtxt->InitGump(_ui, false);
	ownedtxt->SetIndex(kTxtItemOwned);
}

bool WeaselGump::OnTextInput(int unicode) {
	if (Gump::OnTextInput(unicode)) return true;

	return true;
}

//static
uint32 WeaselGump::I_showWeaselGump(const uint8 *args, unsigned int /*argsize*/) {
	ARG_UINT16(level);

	WeaselGump *gump = new WeaselGump(level);
	gump->InitGump(0);
	gump->setRelativePosition(CENTER);

	return 0;
}

} // End of namespace Ultima8
} // End of namespace Ultima
