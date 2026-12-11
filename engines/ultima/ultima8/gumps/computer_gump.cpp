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

#include "ultima/ultima8/gumps/computer_gump.h"

#include "common/keyboard.h"
#include "common/str.h"
#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/gfx/fonts/rendered_text.h"
#include "ultima/ultima8/gfx/gump_shape_archive.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/gumps/gump_notify_process.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/misc/localization.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/usecode/uc_machine.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(ComputerGump)

static const int COMPUTER_FONT = 6;
static const int COMPUTER_GUMP_SHAPE = 30;
static const int COMPUTER_GUMP_SOUND = 0x33;
static const int MAX_LINE_LEN = 19;

static const int TEXT_XOFF = 44;
static const int TEXT_YOFF = 38;
static const int COMPUTER_TEXT_WIDTH = 164;
static const int COMPUTER_TEXT_HEIGHT = 145;

static uint32 utf8NextOffset(const Common::String &s, uint32 pos) {
	if (pos >= s.size())
		return s.size();
	uint8 c = static_cast<uint8>(s[pos]);
	uint32 step = 1;
	if (c >= 0xC2 && c <= 0xDF)
		step = 2;
	else if (c >= 0xE0 && c <= 0xEF)
		step = 3;
	else if (c >= 0xF0 && c <= 0xF4)
		step = 4;
	return MIN<uint32>(pos + step, s.size());
}

ComputerGump::ComputerGump()
	: ModalGump(), _curTextLine(0), _charOff(0), _nextCharTick(0), _paused(false), _curDisplayLine(0), _tick(0),
	  _utf8(false), _highResText(false), _lineHeight(9), _maxDisplayLines(ARRAYSIZE(_renderedLines)), _botYOff(0) {
	for (int i = 0; i < ARRAYSIZE(_renderedLines); i++) {
		_renderedLines[i] = nullptr;
	}
}

ComputerGump::ComputerGump(const Common::String &msg) :
	ModalGump(0, 0, 100, 100), _curTextLine(0), _curDisplayLine(0),
	_charOff(0), _nextCharTick(0), _paused(false), _tick(0),
	_utf8(false), _highResText(false), _lineHeight(9), _maxDisplayLines(ARRAYSIZE(_renderedLines)), _botYOff(0) {
	for (int i = 0; i < ARRAYSIZE(_renderedLines); i++) {
		_renderedLines[i] = nullptr;
	}

	Font *font = FontManager::get_instance()->getGameFont(COMPUTER_FONT, true, true);
	_utf8 = font && font->isUTF8();
	_highResText = _utf8 && font->isHighRes();

	if (_utf8) {
		Ultima8Engine *engine = Ultima8Engine::get_instance();
		int32 maxW = _highResText ? engine->gameToHDX(COMPUTER_TEXT_WIDTH) : COMPUTER_TEXT_WIDTH;
		int32 fontH = font->getHeight();
		int32 lineH = font->getBaselineSkip();
		int32 gameLineH = _highResText ? engine->hdToGameY(lineH) : lineH;
		_lineHeight = MAX<int>(12, gameLineH);
		_maxDisplayLines = CLIP<uint32>(COMPUTER_TEXT_HEIGHT / _lineHeight, 4, ARRAYSIZE(_renderedLines));

		// Split on '^' explicit line breaks, then wrap each paragraph by actual font width
		// while preserving '*' pause markers (same 1-byte width as space when measuring).
		uint32 pStart = 0;
		while (pStart <= msg.size()) {
			size_t caret = msg.find('^', pStart);
			Common::String para = (caret == Common::String::npos)
			                      ? msg.substr(pStart)
			                      : msg.substr(pStart, caret - pStart);
			if (para.empty()) {
				_textLines.push_back("");
			} else {
				Common::String meas = para;
				for (uint32 k = 0; k < meas.size(); k++) {
					if (meas[k] == '*')
						meas.setChar(' ', k);
				}
				uint32 pos = 0;
				while (pos < para.size()) {
					int32 tw = 0, th = 0;
					unsigned int remaining = 0;
					font->getTextSize(meas.substr(pos), tw, th, remaining,
					                  maxW, fontH, Font::TEXT_LEFT, false, false);
					if (remaining == 0 || pos + remaining >= para.size()) {
						_textLines.push_back(para.substr(pos));
						break;
					}
					// Safety: avoid zero progress
					uint32 adv = remaining;
					_textLines.push_back(para.substr(pos, adv));
					pos += adv;
					while (pos < para.size() && para[pos] == ' ')
						pos++;
				}
			}
			if (caret == Common::String::npos)
				break;
			pStart = caret + 1;
		}
		return;
	}

	// Split the string on ^ or flow to 20 char lines.
	debug("M '%s'", msg.c_str());
	uint32 start = 0;
	uint32 end = 0;
	for (uint32 i = 0; i < msg.size(); i++) {
		if (msg[i] == '^') {
			_textLines.push_back(msg.substr(start, end - start));
			debug("^ %d %d %d '%s'", i, start, end, _textLines.back().c_str());
			end = i + 1;
			start = i + 1;
			continue;
		}
		end++;
		if (end >= msg.size())
			break;
		if (end - start >= MAX_LINE_LEN) {
			while (end > start && msg[end] != ' ')
				end--;
			_textLines.push_back(msg.substr(start, end - start));
			debug("L %d %d %d '%s'", i, start, end, _textLines.back().c_str());
			i = end;
			end = i + 1;
			start = i + 1;
		}
	}
	if (start < msg.size())
		_textLines.push_back(msg.substr(start));
}

ComputerGump::~ComputerGump(void) {
	for (int i = 0; i < ARRAYSIZE(_renderedLines); i++) {
		if (_renderedLines[i])
			delete _renderedLines[i];
	}
}

void ComputerGump::InitGump(Gump *newparent, bool take_focus) {
	ModalGump::InitGump(newparent, take_focus);

	Shape *shape = GameData::get_instance()->getGumps()->
							getShape(COMPUTER_GUMP_SHAPE);
	if (!shape) {
		error("Couldn't load shape for computer");
		return;
	}

	const ShapeFrame *topFrame = shape->getFrame(0);
	const ShapeFrame *botFrame = shape->getFrame(1);
	if (!topFrame || !botFrame) {
		error("Couldn't load shape frames for computer");
		return;
	}

	_dims.left = 0;
	_dims.top = 0;
	_dims.setWidth(topFrame->_width);
	_dims.setHeight(topFrame->_height + botFrame->_height);

	// Paint the monitor frames in PaintThis rather than child gumps so
	// Gump::Paint saves HD text occlusion after the CRT background is drawn.
	SetShape(shape, 0);
	_botYOff = topFrame->_height;
}

void ComputerGump::run() {
	ModalGump::run();

	_tick++;
	if (_paused || _tick < _nextCharTick)
		return;

	bool playsound = nextChar();

	AudioProcess *audio = AudioProcess::get_instance();
	if (playsound && audio) {
		if (audio->isSFXPlaying(COMPUTER_GUMP_SOUND))
			audio->stopSFX(COMPUTER_GUMP_SOUND, 0);
		audio->playSFX(COMPUTER_GUMP_SOUND, 0x80, 0, 1);
	}
}


bool ComputerGump::nextChar() {
	Font *computerfont = FontManager::get_instance()->getGameFont(COMPUTER_FONT, true, true);

	if (_curTextLine >= _textLines.size()) {
		_paused = true;
		return false;
	}

	if (_charOff >= _textLines[_curTextLine].size()) {
		_curTextLine++;
		_curDisplayLine++;
		_charOff = 0;

		if (_curTextLine >= _textLines.size()) {
			_paused = true;
			return false;
		}
	}

	_nextCharTick = _tick + 2;

	Common::String display;
	if (_curDisplayLine == _maxDisplayLines - 1) {
		display = Localization::uiText("<MORE>", COMPUTER_FONT);
		_paused = true;
	} else {
		const Common::String &curline = _textLines[_curTextLine];
		if (_charOff < curline.size() && curline[_charOff] == '*') {
			_nextCharTick += 10;
			_charOff++;
			return false;
		}
		_charOff = _utf8 ? utf8NextOffset(curline, _charOff) : (_charOff + 1);
		for (uint32 i = 0; i < _charOff && i < curline.size(); i++) {
			char next = curline[i];
			if (next == '*')
				display += ' ';
			else
				display += next;
		}
	}

	// Render the new line
	unsigned int remaining;
	RenderedText *rendered = computerfont->renderText(display, remaining);

	if (_renderedLines[_curDisplayLine] != nullptr) {
		delete _renderedLines[_curDisplayLine];
	}
	_renderedLines[_curDisplayLine] = rendered;
	_renderedStrings[_curDisplayLine] = display;

	return true;
}

void ComputerGump::RenderSurfaceChanged() {
	ModalGump::RenderSurfaceChanged();
	setRelativePosition(CENTER);

	Font *font = FontManager::get_instance()->getGameFont(COMPUTER_FONT, true, true);
	_highResText = _utf8 && font && font->isHighRes();

	if (!font)
		return;

	for (int i = 0; i < ARRAYSIZE(_renderedLines); i++) {
		if (_renderedLines[i] != nullptr) {
			delete _renderedLines[i];
			unsigned int remaining;
			_renderedLines[i] = font->renderText(_renderedStrings[i], remaining);
		}
	}
}


void ComputerGump::PaintThis(RenderSurface *surf, int32 /*lerp_factor*/, bool /*scaled*/) {
	if (_shape) {
		surf->Paint(_shape, 0, 0, 0);
		surf->Paint(_shape, 1, 0, _botYOff);
	}
}

void ComputerGump::Paint(RenderSurface *surf, int32 lerp_factor, bool scaled) {
	ModalGump::Paint(surf, lerp_factor, scaled);
	if (scaled && _highResText)
		return;
	int baseY = 0;
	if (_utf8) {
		Font *font = FontManager::get_instance()->getGameFont(COMPUTER_FONT, true, false);
		if (font)
			baseY = font->getBaseline();
	}
	for (uint32 i = 0; i < _maxDisplayLines; i++) {
		if (_renderedLines[i] != nullptr)
			_renderedLines[i]->draw(surf, _x + TEXT_XOFF, _y + TEXT_YOFF + i * _lineHeight + baseY);
	}
}

void ComputerGump::PaintComposited(RenderSurface *surf, int32 lerp_factor, int32 sx, int32 sy) {
	if (!_highResText)
		return;
	Font *font = FontManager::get_instance()->getGameFont(COMPUTER_FONT, true, true);
	int baseY = font ? font->getBaseline() : 0;
	int32 x = 0, y = 0;
	GumpToScreenSpace(x, y, ROUND_BOTTOMRIGHT);
	for (uint32 i = 0; i < _maxDisplayLines; i++) {
		if (_renderedLines[i] != nullptr) {
			int32 dx = ScaleCoord(x + TEXT_XOFF, sx);
			int32 dy = ScaleCoord(y + TEXT_YOFF + i * _lineHeight, sy) + baseY;
			_renderedLines[i]->draw(surf, dx, dy);
		}
	}
}

void ComputerGump::nextScreen() {
	_nextCharTick = 0;
	_charOff = 0;
	_paused = false;
	if (!_utf8)
		_curTextLine++;
	_curDisplayLine = 0;

	for (int i = 0; i < ARRAYSIZE(_renderedLines); i++) {
		if (_renderedLines[i] != nullptr) {
			delete _renderedLines[i];
			_renderedLines[i] = nullptr;
		}
		_renderedStrings[i].clear();
	}

	if (_curTextLine >= _textLines.size())
		Close();
}

Gump *ComputerGump::onMouseDown(int button, int32 mx, int32 my) {
	if (_paused) {
		nextScreen();
	} else {
		// Not super efficient but it does the job.
		while (!_paused)
			nextChar();
	}
	return this;
}

bool ComputerGump::OnKeyDown(int key, int mod) {
	if (key == Common::KEYCODE_ESCAPE) {
		_paused = true;
		Close();
	}

	if (_paused) {
		nextScreen();
	} else {
		// Not super efficient but it does the job.
		while (!_paused)
			nextChar();
	}

	return true;
}

uint32 ComputerGump::I_readComputer(const uint8 *args, unsigned int /*argsize*/) {
	ARG_STRING(str);

	Localization *l10n = Localization::get_instance();
	Common::String display = (l10n && l10n->isActive()) ? l10n->translateComputer(str) : str;

	Gump *gump = new ComputerGump(display);
	gump->InitGump(0);
	gump->setRelativePosition(CENTER);

	// Usecode calls I_readComputer synchronously without emitting a suspend
	// opcode (e.g. Regret DATALINK immediately unpauses music / restores HUD,
	// and class 0x044D immediately calls KeypadGump::I_showKeypad). Wait until
	// the ComputerGump closes before resuming the calling process.
	Process *current = Kernel::get_instance()->getRunningProcess();
	if (current) {
		gump->CreateNotifier();
		current->waitFor(gump->GetNotifyProcess());
	}

	return 0;
}

void ComputerGump::saveData(Common::WriteStream *ws) {
	warning("Trying to save ModalGump");
}

bool ComputerGump::loadData(Common::ReadStream *rs, uint32 version) {
	warning("Trying to load ModalGump");

	return false;
}

} // End of namespace Ultima8
} // End of namespace Ultima
