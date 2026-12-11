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

#include "ultima/ultima8/gumps/cru_tactical_map_gump.h"

#include "backends/keymapper/keymapper.h"
#include "common/config-manager.h"
#include "common/scummsys.h"
#include "common/system.h"
#include "common/util.h"
#include "ultima/ultima8/gfx/fonts/font.h"
#include "ultima/ultima8/gfx/fonts/font_manager.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/gumps/cru_status_gump.h"
#include "ultima/ultima8/gumps/widgets/button_widget.h"
#include "ultima/ultima8/gumps/widgets/text_widget.h"
#include "ultima/ultima8/kernel/mouse.h"
#include "ultima/ultima8/misc/localization.h"
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/world/actors/actor.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/cru_tactical_map.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/world.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(CruTacticalMapHudGump)
DEFINE_RUNTIME_CLASSTYPE_CODE(CruTacticalMapGump)

namespace {

class TacticalMapButton : public ButtonWidget {
public:
	TacticalMapButton(int x, int y, int w, int h, const Common::String &label,
	                  int fontNum, uint32 fillNorm, uint32 fillHover,
	                  uint32 borderNorm, uint32 borderHover)
		: ButtonWidget(), _label(label), _fontNum(fontNum),
		  _fillNorm(fillNorm), _fillHover(fillHover),
		  _borderNorm(borderNorm), _borderHover(borderHover),
		  _hovered(false), _labelWidget(nullptr) {
		assignObjId();
		_x = x;
		_y = y;
		_dims.left = 0;
		_dims.top = 0;
		_dims.setWidth(w);
		_dims.setHeight(h);
		_flags |= FLAG_DONT_SAVE;
		_mouseOver = true;
	}

	void InitGump(Gump *newparent, bool take_focus = true) override {
		Gump::InitGump(newparent, take_focus);
		setLabel(_label);
	}

	void setLabel(const Common::String &text) {
		_label = text;
		if (_labelWidget) {
			RemoveChild(_labelWidget);
			_labelWidget->Close();
			_labelWidget = nullptr;
		}
		Font *font = FontManager::get_instance()->getGameFont(_fontNum, true, true);
		int32 gameW = 0, gameH = 10;
		if (font) {
			int32 tw = 0, th = 0;
			unsigned int rem = 0;
			font->getTextSize(_label, tw, th, rem);
			Ultima8Engine *eng = Ultima8Engine::get_instance();
			gameW = font->isHighRes() ? eng->hdToGameX(tw) : tw;
			gameH = font->isHighRes() ? eng->hdToGameY(th) : th;
		}
		int tx = MAX<int>(4, (_dims.width() - gameW) / 2);
		int ty = MAX<int>(1, (_dims.height() - gameH) / 2);
		_labelWidget = new TextWidget(tx, ty, _label, true, _fontNum);
		_labelWidget->InitGump(this, false);
		if (_hovered)
			_labelWidget->setBlendColour(TEX32_PACK_RGB(0xA0, 0xFF, 0xFF));
	}

	void setActiveStyle(bool active) {
		if (active) {
			_fillNorm = TEX32_PACK_RGB(0x10, 0x3E, 0x4C);
			_borderNorm = TEX32_PACK_RGB(0x38, 0xE0, 0xF0);
		} else {
			_fillNorm = TEX32_PACK_RGB(0x0A, 0x20, 0x2A);
			_borderNorm = TEX32_PACK_RGB(0x20, 0x6C, 0x7E);
		}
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
			_labelWidget->setBlendColour(TEX32_PACK_RGB(0xA0, 0xFF, 0xFF));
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
	uint32 _fillNorm;
	uint32 _fillHover;
	uint32 _borderNorm;
	uint32 _borderHover;
	bool _hovered;
	TextWidget *_labelWidget;
};

static void drawSciFiCornerBrackets(RenderSurface *surf, const Common::Rect32 &r,
                                    uint32 col, int len) {
	const int l = r.left;
	const int t = r.top;
	const int ri = r.right - 1;
	const int b = r.bottom - 1;
	// Top-left
	surf->drawLine32(col, l, t, l + len, t);
	surf->drawLine32(col, l, t, l, t + len);
	// Top-right
	surf->drawLine32(col, ri - len, t, ri, t);
	surf->drawLine32(col, ri, t, ri, t + len);
	// Bottom-left
	surf->drawLine32(col, l, b, l + len, b);
	surf->drawLine32(col, l, b - len, l, b);
	// Bottom-right
	surf->drawLine32(col, ri - len, b, ri, b);
	surf->drawLine32(col, ri, b - len, ri, b);
}

} // End of anonymous namespace

// ============================================================================
// CruTacticalMapHudGump (Top-Right Translucent Radar Minimap)
// ============================================================================

CruTacticalMapHudGump::CruTacticalMapHudGump()
	: Gump(0, 0, HUD_W, HUD_H, 0, FLAG_DONT_SAVE, LAYER_ABOVE_NORMAL) {
}

CruTacticalMapHudGump::~CruTacticalMapHudGump() {
}

void CruTacticalMapHudGump::updateHud() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || !GAME_IS_CRUSADER)
		return;
	Gump *desktop = engine->getDesktopGump();
	if (!desktop)
		return;

	CruTacticalMapHudGump *hud = dynamic_cast<CruTacticalMapHudGump *>(desktop->FindGump<CruTacticalMapHudGump>());
	if (engine->isTacticalMap()) {
		if (!hud) {
			hud = new CruTacticalMapHudGump();
			hud->InitGump(desktop, false);
		}
		Common::Rect32 desktopDims = desktop->getDims();
		hud->Move(MAX<int32>(0, desktopDims.width() - HUD_W - HUD_MARGIN), HUD_MARGIN);
	} else if (hud) {
		hud->Close();
	}
}

bool CruTacticalMapHudGump::shouldRender() const {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || !GAME_IS_CRUSADER || !engine->isTacticalMap() || !engine->isHudMinimapVisible())
		return false;
	if (engine->isCruStasis())
		return false;
	CruStatusGump *status = CruStatusGump::get_instance();
	if (!status || status->IsHidden())
		return false;
	Gump *desktop = engine->getDesktopGump();
	if (desktop && desktop->FindGump<ModalGump>())
		return false;
	const Actor *actor = getControlledActor();
	if (!actor)
		actor = getMainActor();
	if (!actor || actor->isDead())
		return false;
	World *world = World::get_instance();
	return world && world->getCurrentMap() != nullptr;
}

void CruTacticalMapHudGump::run() {
	Gump::run();

	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || !GAME_IS_CRUSADER || !engine->isTacticalMap())
		return;

	// Keep anchored to top-right even if resolution changes
	Gump *desktop = engine->getDesktopGump();
	if (desktop) {
		Common::Rect32 d = desktop->getDims();
		int32 targetX = MAX<int32>(0, d.width() - HUD_W - HUD_MARGIN);
		if (_x != targetX || _y != HUD_MARGIN)
			Move(targetX, HUD_MARGIN);
	}

	// Continuously record explored fog-of-war during normal play (even when HUD is hidden)
	CruStatusGump *status = CruStatusGump::get_instance();
	if (status && !status->IsHidden()) {
		CruTacticalMap *tmap = CruTacticalMap::get_instance();
		if (tmap)
			tmap->updateFromPlayer();
	}
}

void CruTacticalMapHudGump::PaintThis(RenderSurface *surf, int32 /*lerp_factor*/, bool /*scaled*/) {
	if (!shouldRender())
		return;

	CruTacticalMap *tmap = CruTacticalMap::get_instance();
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!tmap || !engine)
		return;

	const Actor *actor = getControlledActor();
	if (!actor)
		actor = getMainActor();
	if (!actor)
		return;

	Point3 pt = actor->getLocation();

	CruTacticalMap::RenderParams rp;
	rp.viewport = Common::Rect32(2, 2, _dims.width() - 2, _dims.height() - 2);
	rp.centerX = pt.x;
	rp.centerY = pt.y;
	rp.refZ = pt.z;
	rp.scale = 1.0f / 38.0f;
	rp.translucent = true;
	rp.showFullMap = engine->isTacticalMapReveal();
	rp.showRadar = engine->isTacticalMapRadar();
	rp.drawGrid = true;

	tmap->render(surf, rp);

	// Crisp sci-fi HUD frame & corner brackets
	surf->frameRect32(TEX32_PACK_RGB(0x1C, 0x6E, 0x80), Common::Rect32(1, 1, _dims.width() - 1, _dims.height() - 1));
	drawSciFiCornerBrackets(surf, Common::Rect32(0, 0, _dims.width(), _dims.height()),
	                        TEX32_PACK_RGB(0x48, 0xF0, 0xFF), 10);
}

// ============================================================================
// CruTacticalMapGump (Full Interactive Tactical Map Modal)
// ============================================================================

static constexpr float MIN_MAP_SCALE = 1.0f / 160.0f;
static constexpr float DEFAULT_MAP_SCALE = 1.0f / 52.0f;
static constexpr float MAX_MAP_SCALE = 1.0f / 20.0f;

CruTacticalMapGump::CruTacticalMapGump()
	: ModalGump(0, 0, 580, 420, 0, FLAG_DONT_SAVE | FLAG_PREVENT_SAVE, LAYER_MODAL, true),
	  _viewCenterX(0), _viewCenterY(0), _refZ(0), _scale(DEFAULT_MAP_SCALE),
	  _dragging(false), _dragLastMx(0), _dragLastMy(0),
	  _panUp(false), _panDown(false), _panLeft(false), _panRight(false),
	  _stickX(0), _stickY(0), _openTimeMs(0),
	  _l10nActive(false), _uiFont(6), _titleFont(6),
	  _titleWidget(nullptr), _btnFog(nullptr), _btnMinimap(nullptr), _btnRadar(nullptr),
	  _legendHeaderY(0), _legendHeaderH(12), _legendRowCount(0), _legendRowH(12) {
	memset(_legendRowY, 0, sizeof(_legendRowY));
}

CruTacticalMapGump::~CruTacticalMapGump() {
	if (g_system && g_system->getEventManager() && g_system->getEventManager()->getKeymapper()) {
		g_system->getEventManager()->getKeymapper()->setEnabled(true);
	}
}

CruTacticalMapGump *CruTacticalMapGump::getActive() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || !engine->getDesktopGump())
		return nullptr;
	return dynamic_cast<CruTacticalMapGump *>(engine->getDesktopGump()->FindGump<CruTacticalMapGump>());
}

void CruTacticalMapGump::toggle() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || !GAME_IS_CRUSADER)
		return;

	CruTacticalMapGump *existing = getActive();
	if (existing) {
		existing->Close();
		return;
	}

	if (!engine->isTacticalMap())
		return;
	if (!CruStatusGump::get_instance() || engine->isAvatarInStasis() || engine->isCruStasis())
		return;
	if (engine->getDesktopGump() && engine->getDesktopGump()->FindGump<ModalGump>())
		return;

	CruTacticalMap *tmap = CruTacticalMap::get_instance();
	if (tmap)
		tmap->updateFromPlayer(true);

	CruTacticalMapGump *gump = new CruTacticalMapGump();
	gump->InitGump(nullptr, true);
}

void CruTacticalMapGump::InitGump(Gump *newparent, bool take_focus) {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	Gump *desktop = engine ? engine->getDesktopGump() : nullptr;
	if (desktop) {
		Common::Rect32 d = desktop->getDims();
		int32 w = CLIP<int32>(d.width() - 40, 560, d.width() - 20);
		int32 h = CLIP<int32>(d.height() - 36, 400, d.height() - 20);
		_dims.left = 0;
		_dims.top = 0;
		_dims.setWidth(w);
		_dims.setHeight(h);
	}

	ModalGump::InitGump(newparent, take_focus);
	setRelativePosition(CENTER);

	Localization *l10n = Localization::get_instance();
	_l10nActive = (l10n && l10n->isActive());
	_uiFont = _l10nActive ? (int)FontManager::CRU_UI_WHITE_FONT : 6;
	_titleFont = _l10nActive ? (int)FontManager::CRU_UI_GREEN_FONT : 6;
	_openTimeMs = g_system ? g_system->getMillis() : 0;

	const int32 headerH = 28;
	const int32 footerH = 22;
	const int32 sideW = 152;
	const int32 pad = 8;

	_mapViewport = Common::Rect32(
		pad,
		headerH + pad,
		_dims.width() - sideW - pad * 2,
		_dims.height() - footerH - pad
	);
	_panelRect = Common::Rect32(
		_mapViewport.right + pad,
		headerH + pad,
		_dims.width() - pad,
		_dims.height() - footerH - pad
	);

	centerOnPlayer();
	rebuildUi();

	// Disable ScummVM's Keymapper/VirtualMouse while the tactical map modal is open
	// so raw gamepad left-stick, D-Pad, LB/RB, X/Y/B/L3/R3 flow directly into the map.
	if (g_system && g_system->getEventManager() && g_system->getEventManager()->getKeymapper()) {
		g_system->getEventManager()->getKeymapper()->setEnabled(false);
	}
}

void CruTacticalMapGump::RenderSurfaceChanged() {
	ModalGump::RenderSurfaceChanged();
	setRelativePosition(CENTER);
	rebuildUi();
}

void CruTacticalMapGump::Close(bool no_del) {
	_dragging = false;
	_panUp = _panDown = _panLeft = _panRight = false;
	_stickX = _stickY = 0;
	if (g_system && g_system->getEventManager() && g_system->getEventManager()->getKeymapper()) {
		g_system->getEventManager()->getKeymapper()->setEnabled(true);
	}
	ModalGump::Close(no_del);
}

void CruTacticalMapGump::centerOnPlayer() {
	const Actor *actor = getControlledActor();
	if (!actor)
		actor = getMainActor();
	if (actor) {
		Point3 pt = actor->getLocation();
		_viewCenterX = pt.x;
		_viewCenterY = pt.y;
		_refZ = pt.z;
	}
}

void CruTacticalMapGump::adjustZoom(float factor) {
	_scale = CLIP<float>(_scale * factor, MIN_MAP_SCALE, MAX_MAP_SCALE);
	updateTitleText();
}

int CruTacticalMapGump::getZoomPercent() const {
	return (int)floorf((_scale / DEFAULT_MAP_SCALE) * 100.0f + 0.5f);
}

void CruTacticalMapGump::updateTitleText() {
	if (_titleWidget) {
		RemoveChild(_titleWidget);
		_titleWidget->Close();
		_titleWidget = nullptr;
	}

	World *world = World::get_instance();
	CurrentMap *curMap = world ? world->getCurrentMap() : nullptr;
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	uint32 mapNum = curMap ? curMap->getNum() : 0;
	bool full = engine && engine->isTacticalMapReveal();
	const float zoomMult = _scale / DEFAULT_MAP_SCALE;

	Common::String title;
	if (_l10nActive) {
		title = Common::String::format(
			"\xE6\x88\xB0\xE8\xA1\x93\xE5\x9C\xB0\xE5\x9C\x96  \xE5\x8D\x80\xE5\x9F\x9F %u  [%s]  %.1fx",
			mapNum,
			full ? "\xE5\x85\xA8\xE5\x9C\x96\xE6\x8E\x83\xE6\x8F\x8F" : "\xE8\xBF\xB7\xE9\x9C\xA7\xE6\x8E\xA2\xE7\xB4\xA2",
			zoomMult);
	} else {
		title = Common::String::format(
			"TACTICAL MAP  SECTOR %u  [%s]  %.1fx",
			mapNum,
			full ? "FULL SCAN" : "FOG OF WAR",
			zoomMult);
	}

	_titleWidget = new TextWidget(12, 7, title, true, _titleFont);
	_titleWidget->InitGump(this, false);
}

void CruTacticalMapGump::rebuildUi() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	const bool revealOn = engine && engine->isTacticalMapReveal();
	const bool minimapOn = engine && engine->isHudMinimapVisible();
	const bool radarOn = engine && engine->isTacticalMapRadar();

	const uint32 fillNorm = TEX32_PACK_RGB(0x0A, 0x20, 0x2A);
	const uint32 fillHover = TEX32_PACK_RGB(0x16, 0x4E, 0x60);
	const uint32 borderNorm = TEX32_PACK_RGB(0x20, 0x6C, 0x7E);
	const uint32 borderHover = TEX32_PACK_RGB(0x48, 0xF0, 0xFF);

	updateTitleText();

	// Close button at top-right of title bar
	const Common::String closeTxt = _l10nActive ? "X \xE9\x97\x9C\xE9\x96\x89" : "X CLOSE";
	TacticalMapButton *closeBtn = new TacticalMapButton(
		_dims.width() - 78, 5, 70, 20, closeTxt, _uiFont,
		TEX32_PACK_RGB(0x28, 0x10, 0x14), TEX32_PACK_RGB(0x58, 0x18, 0x20),
		TEX32_PACK_RGB(0x90, 0x38, 0x40), TEX32_PACK_RGB(0xFF, 0x60, 0x60));
	closeBtn->SetIndex(BTN_CLOSE);
	closeBtn->InitGump(this, false);

	// Right panel controls
	const int32 px = _panelRect.left + 6;
	const int32 pw = _panelRect.width() - 12;
	int32 py = _panelRect.top + 8;
	const int32 btnH = 22;
	const int32 gap = 6;

	// Fog / Full map toggle button
	const Common::String fogTxt = _l10nActive
		? (revealOn ? "[F/Y] \xE5\x85\xA8\xE5\x9C\x96\xE9\xA1\xAF\xE7\xA4\xBA" : "[F/Y] \xE6\x8E\xA2\xE7\xB4\xA2\xE8\xBF\xB7\xE9\x9C\xA7")
		: (revealOn ? "[F/Y] FULL MAP" : "[F/Y] FOG MODE");
	TacticalMapButton *fogBtn = new TacticalMapButton(
		px, py, pw, btnH, fogTxt, _uiFont, fillNorm, fillHover, borderNorm, borderHover);
	fogBtn->setActiveStyle(revealOn);
	fogBtn->SetIndex(BTN_TOGGLE_FOG);
	fogBtn->InitGump(this, false);
	_btnFog = fogBtn;
	py += btnH + gap;

	// Top-right HUD minimap toggle button
	const Common::String miniTxt = _l10nActive
		? (minimapOn ? "[H/X] \xE5\xB0\x8F\xE5\x9C\xB0\xE5\x9C\x96\xEF\xBC\x9A\xE9\x96\x8B" : "[H/X] \xE5\xB0\x8F\xE5\x9C\xB0\xE5\x9C\x96\xEF\xBC\x9A\xE9\x97\x9C")
		: (minimapOn ? "[H/X] HUD: ON" : "[H/X] HUD: OFF");
	TacticalMapButton *miniBtn = new TacticalMapButton(
		px, py, pw, btnH, miniTxt, _uiFont, fillNorm, fillHover, borderNorm, borderHover);
	miniBtn->setActiveStyle(minimapOn);
	miniBtn->SetIndex(BTN_TOGGLE_MINIMAP);
	miniBtn->InitGump(this, false);
	_btnMinimap = miniBtn;
	py += btnH + gap;

	// Radar enemy/NPC toggle button
	const Common::String radarTxt = _l10nActive
		? (radarOn ? "[R/R3] \xE9\x9B\xB7\xE9\x81\x94\xE8\xA8\x8A\xE8\x99\x9F\xEF\xBC\x9A\xE9\x96\x8B" : "[R/R3] \xE9\x9B\xB7\xE9\x81\x94\xE8\xA8\x8A\xE8\x99\x9F\xEF\xBC\x9A\xE9\x97\x9C")
		: (radarOn ? "[R/R3] RADAR: ON" : "[R/R3] RADAR: OFF");
	TacticalMapButton *radarBtn = new TacticalMapButton(
		px, py, pw, btnH, radarTxt, _uiFont, fillNorm, fillHover, borderNorm, borderHover);
	radarBtn->setActiveStyle(radarOn);
	radarBtn->SetIndex(BTN_TOGGLE_RADAR);
	radarBtn->InitGump(this, false);
	_btnRadar = radarBtn;
	py += btnH + gap;

	// Center on player button
	const Common::String centerTxt = _l10nActive ? "[C/L3] \xE7\xBD\xAE\xE4\xB8\xAD\xE5\x9B\x9E\xE4\xB8\xBB\xE8\xA7\x92" : "[C/L3] CENTER";
	TacticalMapButton *centerBtn = new TacticalMapButton(
		px, py, pw, btnH, centerTxt, _uiFont, fillNorm, fillHover, borderNorm, borderHover);
	centerBtn->SetIndex(BTN_CENTER);
	centerBtn->InitGump(this, false);
	py += btnH + gap;

	// Zoom + / - side-by-side buttons
	const int32 halfW = (pw - 4) / 2;
	TacticalMapButton *zoomInBtn = new TacticalMapButton(
		px, py, halfW, btnH, _l10nActive ? "[+] \xE6\x94\xBE\xE5\xA4\xA7" : "[+] IN",
		_uiFont, fillNorm, fillHover, borderNorm, borderHover);
	zoomInBtn->SetIndex(BTN_ZOOM_IN);
	zoomInBtn->InitGump(this, false);

	TacticalMapButton *zoomOutBtn = new TacticalMapButton(
		px + halfW + 4, py, pw - halfW - 4, btnH, _l10nActive ? "[-] \xE7\xB8\xAE\xE5\xB0\x8F" : "[-] OUT",
		_uiFont, fillNorm, fillHover, borderNorm, borderHover);
	zoomOutBtn->SetIndex(BTN_ZOOM_OUT);
	zoomOutBtn->InitGump(this, false);
	py += btnH + 14;

	// Measure exact font heights so legend swatches align dead-center with text
	auto measureFontH = [engine](int fontNum, const char *sample) -> int32 {
		Font *f = FontManager::get_instance()->getGameFont(fontNum, true, true);
		if (!f)
			return 12;
		int32 tw = 0, th = 0;
		unsigned int rem = 0;
		f->getTextSize(sample, tw, th, rem);
		return f->isHighRes() ? engine->hdToGameY(th) : th;
	};
	_legendHeaderH = measureFontH(_titleFont, _l10nActive ? "\xE6\x88\xB0\xE8\xA1\x93\xE5\x9C\x96\xE4\xBE\x8B" : "LEGEND");
	_legendRowH = measureFontH(_uiFont, _l10nActive ? "\xE4\xB8\xBB\xE8\xA7\x92" : "Silencer");

	// Legend header & labels (matching accent bar & colored swatches drawn in PaintThis)
	_legendHeaderY = py;
	const Common::String legendTitle = _l10nActive ? "\xE6\x88\xB0\xE8\xA1\x93\xE5\x9C\x96\xE4\xBE\x8B" : "LEGEND";
	TextWidget *legHdr = new TextWidget(px + 12, py, legendTitle, true, _titleFont);
	legHdr->InitGump(this, false);
	py += MAX<int32>(_legendHeaderH + 6, 20);

	const char *legendZh[] = {
		"\xE4\xB8\xBB\xE8\xA7\x92\xEF\xBC\x88\xE9\x9D\x9C\xE9\xBB\x98\xE8\x80\x85\xEF\xBC\x89",
		"\xE7\x89\x86\xE5\xA3\x81\xEF\xBC\x8F\xE6\x8E\xA9\xE9\xAB\x94",
		"\xE5\x8D\xB1\xE9\x9A\xAA\xEF\xBC\x8F\xE9\x9B\xB7\xE5\xB0\x84",
		"\xE7\xB5\x82\xE7\xAB\xAF\xEF\xBC\x8F\xE6\xA9\x9F\xE9\x97\x9C",
		"\xE5\x82\xB3\xE9\x80\x81\xE9\xBB\x9E\xEF\xBC\x8F\xE9\x9B\xBB\xE6\xA2\xAF",
		"\xE6\x95\xB5\xE4\xBA\xBA\xEF\xBC\x8F\xE7\xA0\xB2\xE5\xA1\x94",
		"\xE5\x8F\x8B\xE6\x96\xB9\xE4\xBA\xBA\xE5\x93\xA1"
	};
	const char *legendEn[] = {
		"Silencer",
		"Walls / Cover",
		"Hazards",
		"Terminals / Doors",
		"Teleporters",
		"Hostiles",
		"Friendlies"
	};
	_legendRowCount = 0;
	const int32 rowStep = MAX<int32>(_legendRowH + 5, 18);
	for (int i = 0; i < 7; ++i) {
		if (py + _legendRowH > _panelRect.bottom - 4)
			break;
		_legendRowY[i] = py;
		_legendRowCount = i + 1;
		TextWidget *lw = new TextWidget(px + 16, py, _l10nActive ? legendZh[i] : legendEn[i], true, _uiFont);
		lw->InitGump(this, false);
		py += rowStep;
	}

	// Footer control hint
	const Common::String hint = _l10nActive
		? "\xE6\x8B\x96\xE6\x9B\xB3/WASD/\xE5\xB7\xA6\xE6\x90\x96\xE6\xA1\xBF:\xE7\xA7\xBB\xE5\x8B\x95  \xE6\xBB\xBE\xE8\xBC\xAA/\xC2\xB1/LB\xC2\xB7RB:\xE7\xB8\xAE\xE6\x94\xBE  F/Y:\xE8\xBF\xB7\xE9\x9C\xA7  H/X:\xE5\xB0\x8F\xE5\x9C\xB0\xE5\x9C\x96  Tab/Esc/B:\xE9\x97\x9C\xE9\x96\x89"
		: "Drag/WASD/L-Stick: Pan  Wheel/+-/LB-RB: Zoom  F/Y: Fog  H/X: HUD  Tab/Esc/B: Close";
	TextWidget *hintW = new TextWidget(10, _dims.height() - 18, hint, true, _uiFont);
	hintW->InitGump(this, false);
}

void CruTacticalMapGump::toggleFogMode() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine)
		return;
	bool next = !engine->isTacticalMapReveal();
	engine->setTacticalMapReveal(next);
	ConfMan.setBool("tactical_map_reveal", next);
	if (_btnFog) {
		TacticalMapButton *b = static_cast<TacticalMapButton *>(_btnFog);
		b->setActiveStyle(next);
		b->setLabel(_l10nActive
			? (next ? "[F/Y] \xE5\x85\xA8\xE5\x9C\x96\xE9\xA1\xAF\xE7\xA4\xBA" : "[F/Y] \xE6\x8E\xA2\xE7\xB4\xA2\xE8\xBF\xB7\xE9\x9C\xA7")
			: (next ? "[F/Y] FULL MAP" : "[F/Y] FOG MODE"));
	}
	updateTitleText();
}

void CruTacticalMapGump::toggleMinimapHud() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine)
		return;
	bool next = !engine->isHudMinimapVisible();
	engine->setHudMinimapVisible(next);
	if (_btnMinimap) {
		TacticalMapButton *b = static_cast<TacticalMapButton *>(_btnMinimap);
		b->setActiveStyle(next);
		b->setLabel(_l10nActive
			? (next ? "[H/X] \xE5\xB0\x8F\xE5\x9C\xB0\xE5\x9C\x96\xEF\xBC\x9A\xE9\x96\x8B" : "[H/X] \xE5\xB0\x8F\xE5\x9C\xB0\xE5\x9C\x96\xEF\xBC\x9A\xE9\x97\x9C")
			: (next ? "[H/X] HUD: ON" : "[H/X] HUD: OFF"));
	}
}

void CruTacticalMapGump::toggleRadarMode() {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine)
		return;
	bool next = !engine->isTacticalMapRadar();
	engine->setTacticalMapRadar(next);
	ConfMan.setBool("tactical_map_radar", next);
	if (_btnRadar) {
		TacticalMapButton *b = static_cast<TacticalMapButton *>(_btnRadar);
		b->setActiveStyle(next);
		b->setLabel(_l10nActive
			? (next ? "[R/R3] \xE9\x9B\xB7\xE9\x81\x94\xE8\xA8\x8A\xE8\x99\x9F\xEF\xBC\x9A\xE9\x96\x8B" : "[R/R3] \xE9\x9B\xB7\xE9\x81\x94\xE8\xA8\x8A\xE8\x99\x9F\xEF\xBC\x9A\xE9\x97\x9C")
			: (next ? "[R/R3] RADAR: ON" : "[R/R3] RADAR: OFF"));
	}
}

void CruTacticalMapGump::ChildNotify(Gump *child, uint32 message) {
	if (!child || message != ButtonWidget::BUTTON_CLICK)
		return;

	switch (child->GetIndex()) {
	case BTN_CLOSE:
		Close();
		break;
	case BTN_TOGGLE_FOG:
		toggleFogMode();
		break;
	case BTN_TOGGLE_MINIMAP:
		toggleMinimapHud();
		break;
	case BTN_TOGGLE_RADAR:
		toggleRadarMode();
		break;
	case BTN_CENTER:
		centerOnPlayer();
		break;
	case BTN_ZOOM_IN:
		adjustZoom(1.25f);
		break;
	case BTN_ZOOM_OUT:
		adjustZoom(0.8f);
		break;
	default:
		break;
	}
}

void CruTacticalMapGump::run() {
	ModalGump::run();

	// Handle mouse dragging smoothly
	if (_dragging) {
		Mouse *mouse = Mouse::get_instance();
		if (mouse) {
			int32 mx = 0, my = 0;
			mouse->getMouseCoords(mx, my);
			ScreenSpaceToGump(mx, my);
			int32 dx = mx - _dragLastMx;
			int32 dy = my - _dragLastMy;
			if (dx != 0 || dy != 0) {
				int32 dwx = 0, dwy = 0;
				CruTacticalMap::screenDeltaToWorld(-dx, -dy, _scale, dwx, dwy);
				_viewCenterX = CLIP<int32>(_viewCenterX + dwx, 0, 65535);
				_viewCenterY = CLIP<int32>(_viewCenterY + dwy, 0, 65535);
				_dragLastMx = mx;
				_dragLastMy = my;
			}
		}
	}

	// Continuous keyboard + gamepad left-stick panning
	int32 panPxX = 0;
	int32 panPxY = 0;
	const int32 keySpeed = 10;
	if (_panLeft) panPxX -= keySpeed;
	if (_panRight) panPxX += keySpeed;
	if (_panUp) panPxY -= keySpeed;
	if (_panDown) panPxY += keySpeed;

	const int32 deadzone = 8000;
	if (ABS(_stickX) > deadzone)
		panPxX += (int32)((float)_stickX / 32768.0f * 14.0f);
	if (ABS(_stickY) > deadzone)
		panPxY += (int32)((float)_stickY / 32768.0f * 14.0f);

	if (panPxX != 0 || panPxY != 0) {
		int32 dwx = 0, dwy = 0;
		CruTacticalMap::screenDeltaToWorld(panPxX, panPxY, _scale, dwx, dwy);
		_viewCenterX = CLIP<int32>(_viewCenterX + dwx, 0, 65535);
		_viewCenterY = CLIP<int32>(_viewCenterY + dwy, 0, 65535);
	}
}

void CruTacticalMapGump::PaintThis(RenderSurface *surf, int32 /*lerp_factor*/, bool /*scaled*/) {
	const int32 w = _dims.width();
	const int32 h = _dims.height();

	// Opaque dark sci-fi command window background
	surf->fill32(TEX32_PACK_RGB(0x06, 0x12, 0x18), 0, 0, w, h);
	// Title bar band
	surf->fill32(TEX32_PACK_RGB(0x0A, 0x22, 0x2C), 2, 2, w - 4, 26);
	// Footer bar band
	surf->fill32(TEX32_PACK_RGB(0x08, 0x1A, 0x22), 2, h - 22, w - 4, 20);
	// Side panel background
	surf->fill32(TEX32_PACK_RGB(0x08, 0x18, 0x20), _panelRect);
	surf->frameRect32(TEX32_PACK_RGB(0x18, 0x58, 0x6A), _panelRect);

	// Outer double border + glowing sci-fi corners
	surf->frameRect32(TEX32_PACK_RGB(0x1C, 0x6E, 0x80), Common::Rect32(1, 1, w - 1, h - 1));
	drawSciFiCornerBrackets(surf, Common::Rect32(0, 0, w, h), TEX32_PACK_RGB(0x48, 0xF0, 0xFF), 14);
	surf->drawLine32(TEX32_PACK_RGB(0x20, 0x7A, 0x8E), 2, 28, w - 3, 28);
	surf->drawLine32(TEX32_PACK_RGB(0x18, 0x58, 0x6A), 2, h - 22, w - 3, h - 22);

	// Main blueprint canvas
	CruTacticalMap *tmap = CruTacticalMap::get_instance();
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (tmap && engine) {
		CruTacticalMap::RenderParams rp;
		rp.viewport = Common::Rect32(_mapViewport.left + 1, _mapViewport.top + 1,
		                             _mapViewport.right - 1, _mapViewport.bottom - 1);
		rp.centerX = _viewCenterX;
		rp.centerY = _viewCenterY;
		rp.refZ = _refZ;
		rp.scale = _scale;
		rp.translucent = false;
		rp.showFullMap = engine->isTacticalMapReveal();
		rp.showRadar = engine->isTacticalMapRadar();
		rp.drawGrid = true;

		tmap->render(surf, rp);
	}
	surf->frameRect32(TEX32_PACK_RGB(0x2A, 0x98, 0xAE), _mapViewport);
	drawSciFiCornerBrackets(surf, _mapViewport, TEX32_PACK_RGB(0x50, 0xF8, 0xFF), 10);

	// Draw legend header accent block & matching vertically-centered color swatches
	const int32 hdrAccentSize = 7;
	const int32 hdrAccentY = _legendHeaderY + (_legendHeaderH - hdrAccentSize) / 2;
	surf->fill32(TEX32_PACK_RGB(0x30, 0xF0, 0x40), _panelRect.left + 8, hdrAccentY, hdrAccentSize, hdrAccentSize);

	const int32 sx = _panelRect.left + 10;
	const uint32 swatches[7] = {
		TEX32_PACK_RGB(0xFF, 0xFF, 0xFF), // Silencer
		TEX32_PACK_RGB(0x48, 0xF0, 0xFF), // Walls
		TEX32_PACK_RGB(0xFF, 0x64, 0x24), // Hazards
		TEX32_PACK_RGB(0xFF, 0xC0, 0x38), // Terminals / Doors
		TEX32_PACK_RGB(0xE8, 0x48, 0xFF), // Teleporters
		TEX32_PACK_RGB(0xFF, 0x38, 0x38), // Hostiles
		TEX32_PACK_RGB(0x38, 0xF8, 0x78)  // Friendlies
	};
	for (int i = 0; i < _legendRowCount; ++i) {
		const int32 cy = _legendRowY[i] + _legendRowH / 2;
		if (i == 4 || i == 5) {
			// Diamond swatch for teleporters & hostiles, centered on cy
			const int32 cx = sx + 3;
			surf->drawLine32(swatches[i], cx, cy - 3, cx + 3, cy);
			surf->drawLine32(swatches[i], cx + 3, cy, cx, cy + 3);
			surf->drawLine32(swatches[i], cx, cy + 3, cx - 3, cy);
			surf->drawLine32(swatches[i], cx - 3, cy, cx, cy - 3);
			surf->fill32(swatches[i], cx - 1, cy - 1, 3, 3);
		} else {
			surf->fill32(swatches[i], sx, cy - 3, 7, 7);
		}
	}
}

bool CruTacticalMapGump::OnKeyDown(int key, int /*mod*/) {
	switch (key) {
	case Common::KEYCODE_ESCAPE:
	case Common::KEYCODE_TAB:
		Close();
		return true;
	case Common::KEYCODE_w:
	case Common::KEYCODE_UP:
		_panUp = true;
		return true;
	case Common::KEYCODE_s:
	case Common::KEYCODE_DOWN:
		_panDown = true;
		return true;
	case Common::KEYCODE_a:
	case Common::KEYCODE_LEFT:
		_panLeft = true;
		return true;
	case Common::KEYCODE_d:
	case Common::KEYCODE_RIGHT:
		_panRight = true;
		return true;
	case Common::KEYCODE_PLUS:
	case Common::KEYCODE_EQUALS:
	case Common::KEYCODE_KP_PLUS:
		adjustZoom(1.25f);
		return true;
	case Common::KEYCODE_MINUS:
	case Common::KEYCODE_KP_MINUS:
		adjustZoom(0.8f);
		return true;
	case Common::KEYCODE_c:
	case Common::KEYCODE_SPACE:
		centerOnPlayer();
		return true;
	case Common::KEYCODE_f:
		toggleFogMode();
		return true;
	case Common::KEYCODE_h:
	case Common::KEYCODE_n:
		toggleMinimapHud();
		return true;
	case Common::KEYCODE_r:
		toggleRadarMode();
		return true;
	default:
		return true;
	}
}

bool CruTacticalMapGump::OnKeyUp(int key) {
	switch (key) {
	case Common::KEYCODE_w:
	case Common::KEYCODE_UP:
		_panUp = false;
		return true;
	case Common::KEYCODE_s:
	case Common::KEYCODE_DOWN:
		_panDown = false;
		return true;
	case Common::KEYCODE_a:
	case Common::KEYCODE_LEFT:
		_panLeft = false;
		return true;
	case Common::KEYCODE_d:
	case Common::KEYCODE_RIGHT:
		_panRight = false;
		return true;
	default:
		return false;
	}
}

Gump *CruTacticalMapGump::onMouseDown(int button, int32 mx, int32 my) {
	Gump *handled = Gump::onMouseDown(button, mx, my);
	if (handled && handled != this)
		return handled;

	if (button == Mouse::BUTTON_LEFT && _mapViewport.contains(mx, my)) {
		_dragging = true;
		_dragLastMx = mx;
		_dragLastMy = my;
		return this;
	}
	if (button == Mouse::BUTTON_RIGHT) {
		centerOnPlayer();
		return this;
	}
	return this;
}

void CruTacticalMapGump::onMouseUp(int button, int32 /*mx*/, int32 /*my*/) {
	if (button == Mouse::BUTTON_LEFT)
		_dragging = false;
}

void CruTacticalMapGump::onMouseWheel(int dir) {
	if (dir > 0)
		adjustZoom(1.20f);
	else if (dir < 0)
		adjustZoom(1.0f / 1.20f);
}

bool CruTacticalMapGump::onJoyButtonDown(uint8 button) {
	// Guard against accidental instant close on the same press tick
	uint32 now = g_system ? g_system->getMillis() : 0;

	switch (button) {
	case Common::JOYSTICK_BUTTON_BACK:
	case Common::JOYSTICK_BUTTON_B:
	case Common::JOYSTICK_BUTTON_START:
		if (now - _openTimeMs >= 150)
			Close();
		return true;
	case Common::JOYSTICK_BUTTON_Y:
		toggleFogMode();
		return true;
	case Common::JOYSTICK_BUTTON_X:
		toggleMinimapHud();
		return true;
	case Common::JOYSTICK_BUTTON_LEFT_STICK:
	case Common::JOYSTICK_BUTTON_A:
		centerOnPlayer();
		return true;
	case Common::JOYSTICK_BUTTON_RIGHT_STICK:
		toggleRadarMode();
		return true;
	case Common::JOYSTICK_BUTTON_RIGHT_SHOULDER:
		adjustZoom(1.25f);
		return true;
	case Common::JOYSTICK_BUTTON_LEFT_SHOULDER:
		adjustZoom(0.8f);
		return true;
	case Common::JOYSTICK_BUTTON_DPAD_UP:
		_panUp = true;
		return true;
	case Common::JOYSTICK_BUTTON_DPAD_DOWN:
		_panDown = true;
		return true;
	case Common::JOYSTICK_BUTTON_DPAD_LEFT:
		_panLeft = true;
		return true;
	case Common::JOYSTICK_BUTTON_DPAD_RIGHT:
		_panRight = true;
		return true;
	default:
		return false;
	}
}

bool CruTacticalMapGump::onJoyButtonUp(uint8 button) {
	switch (button) {
	case Common::JOYSTICK_BUTTON_DPAD_UP:
		_panUp = false;
		return true;
	case Common::JOYSTICK_BUTTON_DPAD_DOWN:
		_panDown = false;
		return true;
	case Common::JOYSTICK_BUTTON_DPAD_LEFT:
		_panLeft = false;
		return true;
	case Common::JOYSTICK_BUTTON_DPAD_RIGHT:
		_panRight = false;
		return true;
	default:
		return false;
	}
}

bool CruTacticalMapGump::onJoyAxis(uint8 axis, int16 position) {
	if (axis == Common::JOYSTICK_AXIS_LEFT_STICK_X) {
		_stickX = position;
		return true;
	}
	if (axis == Common::JOYSTICK_AXIS_LEFT_STICK_Y) {
		_stickY = position;
		return true;
	}
	return false;
}

} // End of namespace Ultima8
} // End of namespace Ultima
