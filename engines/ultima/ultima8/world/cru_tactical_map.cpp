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

#include "ultima/ultima8/world/cru_tactical_map.h"

#include "common/savefile.h"
#include "common/scummsys.h"
#include "common/system.h"
#include "common/util.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/shape_info.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/world/actors/actor.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/item.h"
#include "ultima/ultima8/world/teleport_egg.h"
#include "ultima/ultima8/world/world.h"

namespace Ultima {
namespace Ultima8 {

CruTacticalMap *CruTacticalMap::_instance = nullptr;

static const uint32 SIDECAR_MAGIC = MKTAG('C', 'F', 'O', 'W');
static const uint32 SIDECAR_VERSION = 2;

CruTacticalMap::CruTacticalMap()
	: _lastLosMap(0xFFFFFFFFu), _lastLosX(-99999), _lastLosY(-99999),
	  _lastLosZ(-99999), _lastLosTimeMs(0) {
	_instance = this;
}

CruTacticalMap::~CruTacticalMap() {
	clear();
	if (_instance == this)
		_instance = nullptr;
}

void CruTacticalMap::clear() {
	for (auto &it : _fogMaps) {
		delete[] it._value;
	}
	_fogMaps.clear();
	_lastLosMap = 0xFFFFFFFFu;
	_lastLosX = -99999;
	_lastLosY = -99999;
	_lastLosZ = -99999;
	_lastLosTimeMs = 0;
}

byte *CruTacticalMap::getOrCreateFog(uint32 mapNum) {
	if (_fogMaps.contains(mapNum))
		return _fogMaps[mapNum];

	byte *buf = new byte[FOW_BYTES];
	memset(buf, 0, FOW_BYTES);
	_fogMaps[mapNum] = buf;
	return buf;
}

const byte *CruTacticalMap::getFog(uint32 mapNum) const {
	if (!_fogMaps.contains(mapNum))
		return nullptr;
	return _fogMaps.getVal(mapNum);
}

inline void CruTacticalMap::setFogWorld(byte *fog, int32 wx, int32 wy) {
	const int32 cx = wx / FOW_CELL_SIZE;
	const int32 cy = wy / FOW_CELL_SIZE;
	if (cx < 0 || cx >= FOW_GRID || cy < 0 || cy >= FOW_GRID)
		return;
	const int32 bit = cy * FOW_GRID + cx;
	fog[bit >> 3] |= (byte)(1u << (bit & 7));
}

inline bool CruTacticalMap::testFogWorld(const byte *fog, int32 wx, int32 wy) {
	if (!fog)
		return false;
	const int32 cx = wx / FOW_CELL_SIZE;
	const int32 cy = wy / FOW_CELL_SIZE;
	if (cx < 0 || cx >= FOW_GRID || cy < 0 || cy >= FOW_GRID)
		return false;
	const int32 bit = cy * FOW_GRID + cx;
	return (fog[bit >> 3] & (1u << (bit & 7))) != 0;
}

void CruTacticalMap::revealLineOfSight(const CurrentMap &curMap,
                                       int32 worldX, int32 worldY, int32 worldZ,
                                       int32 radius) {
	byte *fog = getOrCreateFog(curMap.getNum());

	// Local 32-world-unit blocker grid around Silencer so thin walls & closed doors
	// block sight accurately without leaking rays across corners or doorways.
	static constexpr int BLOCKER_CELL = 32;
	static constexpr int BLOCKER_HALF = 42; // 42 * 32 = 1344 >= DEFAULT_REVEAL_RADIUS
	static constexpr int BLOCKER_DIM = BLOCKER_HALF * 2 + 1; // 85x85 = 7225 bytes
	byte blockers[BLOCKER_DIM * BLOCKER_DIM];
	memset(blockers, 0, sizeof(blockers));

	const int32 originGx = worldX / BLOCKER_CELL;
	const int32 originGy = worldY / BLOCKER_CELL;

	const int32 chunkSize = (int32)curMap.getChunkSize();
	const int32 minCx = CLIP<int32>((worldX - radius) / chunkSize - 1, 0, MAP_NUM_CHUNKS - 1);
	const int32 maxCx = CLIP<int32>((worldX + radius) / chunkSize + 1, 0, MAP_NUM_CHUNKS - 1);
	const int32 minCy = CLIP<int32>((worldY - radius) / chunkSize - 1, 0, MAP_NUM_CHUNKS - 1);
	const int32 maxCy = CLIP<int32>((worldY + radius) / chunkSize + 1, 0, MAP_NUM_CHUNKS - 1);

	for (int32 cy = minCy; cy <= maxCy; ++cy) {
		for (int32 cx = minCx; cx <= maxCx; ++cx) {
			const Common::List<Item *> *items = curMap.getItemList(cx, cy);
			if (!items || items->empty())
				continue;

			for (const Item *item : *items) {
				if (!item)
					continue;
				if (item->hasFlags(Item::FLG_CONTAINED | Item::FLG_EQUIPPED | Item::FLG_INVISIBLE))
					continue;
				const ShapeInfo *si = item->getShapeInfo();
				if (!si || si->is_editor() || si->is_translucent() || !si->is_solid())
					continue;
				if (dynamic_cast<const Actor *>(item))
					continue;

				Point3 pt = item->getLocation();
				int32 xd = 0, yd = 0, zd = 0;
				item->getFootpadWorld(xd, yd, zd);
				if (xd <= 0 || yd <= 0 || zd < 20)
					continue;

				// Only tall walls and closed doors intersecting Silencer's torso/eye height block LOS
				const int32 z0 = pt.z;
				const int32 z1 = pt.z + zd;
				if (z0 >= worldZ + 44 || z1 < worldZ + 16)
					continue;

				const int32 x0 = pt.x - xd;
				const int32 y0 = pt.y - yd;
				const int32 x1 = pt.x;
				const int32 y1 = pt.y;

				int32 gx0 = (x0 / BLOCKER_CELL) - originGx + BLOCKER_HALF;
				int32 gx1 = ((x1 - 1) / BLOCKER_CELL) - originGx + BLOCKER_HALF;
				int32 gy0 = (y0 / BLOCKER_CELL) - originGy + BLOCKER_HALF;
				int32 gy1 = ((y1 - 1) / BLOCKER_CELL) - originGy + BLOCKER_HALF;

				gx0 = CLIP<int32>(gx0, 0, BLOCKER_DIM - 1);
				gx1 = CLIP<int32>(gx1, 0, BLOCKER_DIM - 1);
				gy0 = CLIP<int32>(gy0, 0, BLOCKER_DIM - 1);
				gy1 = CLIP<int32>(gy1, 0, BLOCKER_DIM - 1);

				for (int32 gy = gy0; gy <= gy1; ++gy) {
					byte *row = blockers + gy * BLOCKER_DIM;
					for (int32 gx = gx0; gx <= gx1; ++gx)
						row[gx] = 1;
				}
			}
		}
	}

	// Ensure Silencer's own cell is never self-blocked
	blockers[BLOCKER_HALF * BLOCKER_DIM + BLOCKER_HALF] = 0;
	setFogWorld(fog, worldX, worldY);

	// Precompute 180 unit ray directions (every 2 degrees)
	static bool trigReady = false;
	static constexpr int NUM_RAYS = 180;
	static float rayCos[NUM_RAYS];
	static float raySin[NUM_RAYS];
	if (!trigReady) {
		for (int i = 0; i < NUM_RAYS; ++i) {
			float ang = (float)i * (2.0f * (float)M_PI / (float)NUM_RAYS);
			rayCos[i] = cosf(ang);
			raySin[i] = sinf(ang);
		}
		trigReady = true;
	}

	const float step = 20.0f;
	const int maxSteps = (int)((float)radius / step);

	for (int i = 0; i < NUM_RAYS; ++i) {
		const float dx = rayCos[i] * step;
		const float dy = raySin[i] * step;
		float rx = (float)worldX;
		float ry = (float)worldY;

		for (int s = 1; s <= maxSteps; ++s) {
			rx += dx;
			ry += dy;
			const int32 wx = (int32)rx;
			const int32 wy = (int32)ry;

			const int32 gx = (wx / BLOCKER_CELL) - originGx + BLOCKER_HALF;
			const int32 gy = (wy / BLOCKER_CELL) - originGy + BLOCKER_HALF;
			if (gx < 0 || gx >= BLOCKER_DIM || gy < 0 || gy >= BLOCKER_DIM)
				break;

			if (blockers[gy * BLOCKER_DIM + gx]) {
				// Reveal the facing wall/closed door itself, then STOP the ray
				// so nothing behind the wall or closed door is revealed.
				setFogWorld(fog, wx, wy);
				break;
			}

			setFogWorld(fog, wx, wy);
		}
	}
}

void CruTacticalMap::updateFromPlayer(bool force) {
	World *world = World::get_instance();
	if (!world)
		return;
	CurrentMap *curMap = world->getCurrentMap();
	if (!curMap)
		return;
	const Actor *actor = getControlledActor();
	if (!actor)
		actor = getMainActor();
	if (!actor || actor->isDead())
		return;

	Point3 pt = actor->getLocation();
	if (pt.x <= 0 && pt.y <= 0)
		return;

	const uint32 mapNum = curMap->getNum();
	const uint32 now = g_system ? g_system->getMillis() : 0;
	const bool moved = (mapNum != _lastLosMap ||
	                    ABS(pt.x - _lastLosX) >= 16 ||
	                    ABS(pt.y - _lastLosY) >= 16 ||
	                    ABS(pt.z - _lastLosZ) >= 12);
	const bool periodicRefresh = (now - _lastLosTimeMs >= 250);

	if (!force && !moved && !periodicRefresh)
		return;

	revealLineOfSight(*curMap, pt.x, pt.y, pt.z, DEFAULT_REVEAL_RADIUS);
	_lastLosMap = mapNum;
	_lastLosX = pt.x;
	_lastLosY = pt.y;
	_lastLosZ = pt.z;
	_lastLosTimeMs = now;
}

bool CruTacticalMap::isExplored(uint32 mapNum, int32 worldX, int32 worldY) const {
	return testFogWorld(getFog(mapNum), worldX, worldY);
}

bool CruTacticalMap::isWallExplored(const byte *fog, int32 x0, int32 y0, int32 x1, int32 y1) const {
	if (!fog)
		return false;
	const int32 mx = (x0 + x1) / 2;
	const int32 my = (y0 + y1) / 2;
	if (testFogWorld(fog, mx, my))
		return true;
	// For elongated wall/door segments, check quarter points along the footpad
	// so the visible face of a wall segment renders completely without leaking behind it.
	if (x1 - x0 > FOW_CELL_SIZE || y1 - y0 > FOW_CELL_SIZE) {
		const int32 qx1 = x0 + (x1 - x0) / 4;
		const int32 qx3 = x1 - (x1 - x0) / 4;
		const int32 qy1 = y0 + (y1 - y0) / 4;
		const int32 qy3 = y1 - (y1 - y0) / 4;
		return testFogWorld(fog, qx1, qy1) || testFogWorld(fog, qx3, qy3) ||
		       testFogWorld(fog, qx1, qy3) || testFogWorld(fog, qx3, qy1);
	}
	return false;
}

Common::String CruTacticalMap::getSidecarFilename(const Common::String &targetName, int slot) {
	return Common::String::format("%s_fow.%03d.bin", targetName.c_str(), slot);
}

void CruTacticalMap::saveSidecar(const Common::String &targetName, int slot) const {
	if (targetName.empty() || slot < 0 || _fogMaps.empty())
		return;

	Common::SaveFileManager *saveMan = g_system ? g_system->getSavefileManager() : nullptr;
	if (!saveMan)
		return;

	Common::String fname = getSidecarFilename(targetName, slot);
	Common::OutSaveFile *out = saveMan->openForSaving(fname, true);
	if (!out)
		return;

	// Count maps that have at least one explored bit
	struct CroppedMap {
		uint32 mapNum;
		uint16 bx0, by0, bx1, by1; // byte column range [bx0, bx1], row range [by0, by1]
		const byte *fog;
	};
	Common::Array<CroppedMap> mapsToSave;
	const int rowBytes = FOW_GRID / 8;

	for (const auto &it : _fogMaps) {
		const byte *fog = it._value;
		int minBx = rowBytes, maxBx = -1, minY = FOW_GRID, maxY = -1;
		for (int y = 0; y < FOW_GRID; ++y) {
			const byte *row = fog + y * rowBytes;
			for (int bx = 0; bx < rowBytes; ++bx) {
				if (row[bx]) {
					if (bx < minBx) minBx = bx;
					if (bx > maxBx) maxBx = bx;
					if (y < minY) minY = y;
					if (y > maxY) maxY = y;
				}
			}
		}
		if (maxBx >= minBx && maxY >= minY) {
			mapsToSave.push_back({ it._key, (uint16)minBx, (uint16)minY, (uint16)maxBx, (uint16)maxY, fog });
		}
	}

	out->writeUint32BE(SIDECAR_MAGIC);
	out->writeUint32LE(SIDECAR_VERSION);
	out->writeUint32LE((uint32)mapsToSave.size());
	for (const auto &m : mapsToSave) {
		out->writeUint32LE(m.mapNum);
		out->writeUint16LE(m.bx0);
		out->writeUint16LE(m.by0);
		out->writeUint16LE(m.bx1);
		out->writeUint16LE(m.by1);
		const uint32 spanBytes = (uint32)(m.bx1 - m.bx0 + 1);
		for (uint16 y = m.by0; y <= m.by1; ++y) {
			out->write(m.fog + (uint32)y * rowBytes + m.bx0, spanBytes);
		}
	}
	out->finalize();
	delete out;
}

void CruTacticalMap::loadSidecar(const Common::String &targetName, int slot) {
	clear();

	if (targetName.empty() || slot < 0)
		return;

	Common::SaveFileManager *saveMan = g_system ? g_system->getSavefileManager() : nullptr;
	if (!saveMan)
		return;

	Common::String fname = getSidecarFilename(targetName, slot);
	Common::InSaveFile *in = saveMan->openForLoading(fname);
	if (!in) {
		// Fail-open cleanly when loading vanilla/old saves without fog sidecar
		updateFromPlayer(true);
		return;
	}

	uint32 magic = in->readUint32BE();
	uint32 version = in->readUint32LE();
	if (in->eos() || in->err() || magic != SIDECAR_MAGIC || version != SIDECAR_VERSION) {
		delete in;
		updateFromPlayer(true);
		return;
	}

	uint32 count = in->readUint32LE();
	if (count > 256) {
		delete in;
		updateFromPlayer(true);
		return;
	}

	const int rowBytes = FOW_GRID / 8;
	for (uint32 i = 0; i < count; ++i) {
		uint32 mapNum = in->readUint32LE();
		uint16 bx0 = in->readUint16LE();
		uint16 by0 = in->readUint16LE();
		uint16 bx1 = in->readUint16LE();
		uint16 by1 = in->readUint16LE();
		if (in->eos() || in->err() || bx0 > bx1 || by0 > by1 || bx1 >= rowBytes || by1 >= FOW_GRID) {
			clear();
			break;
		}
		byte *buf = getOrCreateFog(mapNum);
		const uint32 spanBytes = (uint32)(bx1 - bx0 + 1);
		bool ok = true;
		for (uint16 y = by0; y <= by1; ++y) {
			if (in->read(buf + (uint32)y * rowBytes + bx0, spanBytes) != spanBytes) {
				ok = false;
				break;
			}
		}
		if (!ok) {
			clear();
			break;
		}
	}

	delete in;
	updateFromPlayer(true);
}

void CruTacticalMap::worldToScreen(int32 wx, int32 wy, int32 centerX, int32 centerY,
                                   int32 vpCx, int32 vpCy, float scale, int32 &sx, int32 &sy) {
	const float du = (float)((wx - centerX) - (wy - centerY));
	const float dv = (float)((wx - centerX) + (wy - centerY));
	sx = vpCx + (int32)floorf(du * scale + 0.5f);
	sy = vpCy + (int32)floorf(dv * scale * 0.5f + 0.5f);
}

void CruTacticalMap::screenDeltaToWorld(int32 dx, int32 dy, float scale, int32 &dwx, int32 &dwy) {
	if (scale <= 0.00001f) {
		dwx = 0;
		dwy = 0;
		return;
	}
	const float du = (float)dx / scale;
	const float dv = (float)(dy * 2) / scale;
	dwx = (int32)floorf((du + dv) * 0.5f + 0.5f);
	dwy = (int32)floorf((dv - du) * 0.5f + 0.5f);
}

void CruTacticalMap::drawClippedLine(RenderSurface *surf, const Common::Rect32 &clip,
                                     uint32 rgb, int32 x0, int32 y0, int32 x1, int32 y1) {
	const int32 minX = clip.left;
	const int32 minY = clip.top;
	const int32 maxX = clip.right - 1;
	const int32 maxY = clip.bottom - 1;
	if (minX > maxX || minY > maxY)
		return;

	auto outCode = [minX, minY, maxX, maxY](int32 x, int32 y) -> int {
		int code = 0;
		if (x < minX) code |= 1;
		else if (x > maxX) code |= 2;
		if (y < minY) code |= 4;
		else if (y > maxY) code |= 8;
		return code;
	};

	int c0 = outCode(x0, y0);
	int c1 = outCode(x1, y1);

	while (true) {
		if ((c0 | c1) == 0) {
			surf->drawLine32(rgb, x0, y0, x1, y1);
			return;
		}
		if ((c0 & c1) != 0)
			return;

		int out = c0 ? c0 : c1;
		int32 x = 0, y = 0;
		if (out & 8) {
			y = maxY;
			x = (y1 != y0) ? x0 + (int32)((int64)(x1 - x0) * (maxY - y0) / (y1 - y0)) : x0;
		} else if (out & 4) {
			y = minY;
			x = (y1 != y0) ? x0 + (int32)((int64)(x1 - x0) * (minY - y0) / (y1 - y0)) : x0;
		} else if (out & 2) {
			x = maxX;
			y = (x1 != x0) ? y0 + (int32)((int64)(y1 - y0) * (maxX - x0) / (x1 - x0)) : y0;
		} else {
			x = minX;
			y = (x1 != x0) ? y0 + (int32)((int64)(y1 - y0) * (minX - x0) / (x1 - x0)) : y0;
		}

		if (out == c0) {
			x0 = x;
			y0 = y;
			c0 = outCode(x0, y0);
		} else {
			x1 = x;
			y1 = y;
			c1 = outCode(x1, y1);
		}
	}
}

void CruTacticalMap::fillIsoQuad(RenderSurface *surf, const Common::Rect32 &clip,
                                 const QuadItem &q, int32 centerX, int32 centerY,
                                 int32 vpCx, int32 vpCy, float scale,
                                 uint32 fillCol, bool blended,
                                 bool drawOutline, uint32 outlineCol) {
	// 4 corners in screen-space clockwise order: Top(x0,y0), Right(x1,y0), Bottom(x1,y1), Left(x0,y1)
	int32 vx[4], vy[4];
	worldToScreen(q.x0, q.y0, centerX, centerY, vpCx, vpCy, scale, vx[0], vy[0]);
	worldToScreen(q.x1, q.y0, centerX, centerY, vpCx, vpCy, scale, vx[1], vy[1]);
	worldToScreen(q.x1, q.y1, centerX, centerY, vpCx, vpCy, scale, vx[2], vy[2]);
	worldToScreen(q.x0, q.y1, centerX, centerY, vpCx, vpCy, scale, vx[3], vy[3]);

	const int32 minX = MIN(MIN(vx[0], vx[1]), MIN(vx[2], vx[3]));
	const int32 maxX = MAX(MAX(vx[0], vx[1]), MAX(vx[2], vx[3]));
	const int32 minY = MIN(MIN(vy[0], vy[1]), MIN(vy[2], vy[3]));
	const int32 maxY = MAX(MAX(vy[0], vy[1]), MAX(vy[2], vy[3]));

	if (maxX < clip.left || minX >= clip.right || maxY < clip.top || minY >= clip.bottom)
		return;

	// Tiny sub-pixel or 1px item: draw directly as a clipped 1-2px rect
	if (maxX - minX <= 1 && maxY - minY <= 1) {
		Common::Rect32 r(MAX(minX, clip.left), MAX(minY, clip.top),
		                 MIN(maxX + 1, clip.right), MIN(maxY + 1, clip.bottom));
		if (!r.isEmpty()) {
			uint32 c = drawOutline ? outlineCol : fillCol;
			if (blended && !drawOutline)
				surf->fillBlended(c, r);
			else
				surf->fill32(c, r);
		}
		return;
	}

	// Scanline fill convex quad (4 edges: 0->1, 1->2, 2->3, 3->0)
	const int32 yStart = MAX(minY, clip.top);
	const int32 yEnd = MIN(maxY, clip.bottom - 1);

	for (int32 y = yStart; y <= yEnd; ++y) {
		int32 xl = clip.right;
		int32 xr = clip.left - 1;
		for (int e = 0; e < 4; ++e) {
			const int n = (e + 1) & 3;
			const int32 ay = vy[e];
			const int32 by = vy[n];
			if (ay == by) {
				if (ay == y) {
					xl = MIN(xl, MIN(vx[e], vx[n]));
					xr = MAX(xr, MAX(vx[e], vx[n]));
				}
				continue;
			}
			const int32 loY = MIN(ay, by);
			const int32 hiY = MAX(ay, by);
			if (y < loY || y > hiY)
				continue;
			const int32 ix = vx[e] + (int32)((int64)(vx[n] - vx[e]) * (y - ay) / (by - ay));
			if (ix < xl) xl = ix;
			if (ix > xr) xr = ix;
		}
		if (xl <= xr) {
			const int32 cl = MAX(xl, clip.left);
			const int32 cr = MIN(xr + 1, clip.right);
			if (cl < cr) {
				Common::Rect32 span(cl, y, cr, y + 1);
				if (blended)
					surf->fillBlended(fillCol, span);
				else
					surf->fill32(fillCol, span);
			}
		}
	}

	if (drawOutline) {
		drawClippedLine(surf, clip, outlineCol, vx[0], vy[0], vx[1], vy[1]);
		drawClippedLine(surf, clip, outlineCol, vx[1], vy[1], vx[2], vy[2]);
		drawClippedLine(surf, clip, outlineCol, vx[2], vy[2], vx[3], vy[3]);
		drawClippedLine(surf, clip, outlineCol, vx[3], vy[3], vx[0], vy[0]);
	}
}

void CruTacticalMap::drawPlayerArrow(RenderSurface *surf, const Common::Rect32 &clip,
                                     int32 px, int32 py, Direction dir, int32 size) {
	int d = (int)dir;
	if (d < 0 || d > 15)
		d = 0;
	const float theta = (float)d * (2.0f * (float)M_PI / 16.0f);
	const float fx = sinf(theta);
	const float fy = -cosf(theta);
	const float rx = -fy;
	const float ry = fx;

	const int32 tipX = px + (int32)floorf(fx * (float)size + 0.5f);
	const int32 tipY = py + (int32)floorf(fy * (float)size + 0.5f);
	const int32 wingDist = (size * 6) / 10;
	const int32 wingBack = (size * 5) / 10;
	const int32 leftX = px + (int32)floorf((-fx * wingBack + rx * wingDist) + 0.5f);
	const int32 leftY = py + (int32)floorf((-fy * wingBack + ry * wingDist) + 0.5f);
	const int32 rightX = px + (int32)floorf((-fx * wingBack - rx * wingDist) + 0.5f);
	const int32 rightY = py + (int32)floorf((-fy * wingBack - ry * wingDist) + 0.5f);

	const uint32 arrowGlow = TEX32_PACK_RGB(0x50, 0xFF, 0xD0);
	const uint32 arrowCore = TEX32_PACK_RGB(0xFF, 0xFF, 0xFF);

	drawClippedLine(surf, clip, arrowGlow, tipX, tipY, leftX, leftY);
	drawClippedLine(surf, clip, arrowGlow, tipX, tipY, rightX, rightY);
	drawClippedLine(surf, clip, arrowGlow, leftX, leftY, px, py);
	drawClippedLine(surf, clip, arrowGlow, rightX, rightY, px, py);
	drawClippedLine(surf, clip, arrowCore, px, py, tipX, tipY);

	Common::Rect32 centerDot(MAX(px - 1, clip.left), MAX(py - 1, clip.top),
	                         MIN(px + 2, clip.right), MIN(py + 2, clip.bottom));
	if (!centerDot.isEmpty())
		surf->fill32(arrowCore, centerDot);
}

void CruTacticalMap::render(RenderSurface *surf, const RenderParams &params) {
	if (!surf || params.viewport.isEmpty() || params.scale <= 0.00001f)
		return;

	World *world = World::get_instance();
	CurrentMap *curMap = world ? world->getCurrentMap() : nullptr;
	if (!curMap)
		return;

	const Common::Rect32 &vp = params.viewport;
	const int32 vpCx = (vp.left + vp.right) / 2;
	const int32 vpCy = (vp.top + vp.bottom) / 2;

	// 1. Backdrop
	if (params.translucent) {
		surf->fillBlended(TEX32_PACK_RGBA(0x04, 0x10, 0x16, 0xBC), vp);
	} else {
		surf->fill32(TEX32_PACK_RGB(0x04, 0x0E, 0x14), vp);
	}

	// Optional subtle tactical blueprint grid
	if (params.drawGrid) {
		const uint32 gridCol = params.translucent
			? TEX32_PACK_RGB(0x0E, 0x26, 0x30)
			: TEX32_PACK_RGB(0x0B, 0x20, 0x2C);
		if (params.translucent) {
			drawClippedLine(surf, vp, gridCol, vp.left + 2, vpCy, vp.right - 3, vpCy);
			drawClippedLine(surf, vp, gridCol, vpCx, vp.top + 2, vpCx, vp.bottom - 3);
		} else {
			const int32 gridStep = 32;
			for (int32 gx = vp.left + gridStep; gx < vp.right; gx += gridStep)
				drawClippedLine(surf, vp, gridCol, gx, vp.top, gx, vp.bottom - 1);
			for (int32 gy = vp.top + gridStep; gy < vp.bottom; gy += gridStep)
				drawClippedLine(surf, vp, gridCol, vp.left, gy, vp.right - 1, gy);
		}
	}

	// 2. Determine visible world chunk range from viewport corners
	const int32 halfW = vp.width() / 2 + 8;
	const int32 halfH = vp.height() / 2 + 8;
	int32 cwx[4], cwy[4];
	const int32 cornerDx[4] = { -halfW, halfW, halfW, -halfW };
	const int32 cornerDy[4] = { -halfH, -halfH, halfH, halfH };
	for (int i = 0; i < 4; ++i) {
		int32 dwx = 0, dwy = 0;
		screenDeltaToWorld(cornerDx[i], cornerDy[i], params.scale, dwx, dwy);
		cwx[i] = params.centerX + dwx;
		cwy[i] = params.centerY + dwy;
	}

	const int32 minWx = MIN(MIN(cwx[0], cwx[1]), MIN(cwx[2], cwx[3]));
	const int32 maxWx = MAX(MAX(cwx[0], cwx[1]), MAX(cwx[2], cwx[3]));
	const int32 minWy = MIN(MIN(cwy[0], cwy[1]), MIN(cwy[2], cwy[3]));
	const int32 maxWy = MAX(MAX(cwy[0], cwy[1]), MAX(cwy[2], cwy[3]));

	const int32 chunkSize = (int32)curMap->getChunkSize();
	const int32 minCx = CLIP<int32>(minWx / chunkSize - 1, 0, MAP_NUM_CHUNKS - 1);
	const int32 maxCx = CLIP<int32>(maxWx / chunkSize + 1, 0, MAP_NUM_CHUNKS - 1);
	const int32 minCy = CLIP<int32>(minWy / chunkSize - 1, 0, MAP_NUM_CHUNKS - 1);
	const int32 maxCy = CLIP<int32>(maxWy / chunkSize + 1, 0, MAP_NUM_CHUNKS - 1);

	const uint32 mapNum = curMap->getNum();
	const byte *fog = params.showFullMap ? nullptr : getFog(mapNum);

	const Actor *controlled = getControlledActor();
	if (!controlled)
		controlled = getMainActor();
	const Point3 playerPt = controlled ? controlled->getLocation() : Point3(params.centerX, params.centerY, params.refZ);
	const uint16 playerAlign = controlled ? controlled->getAlignment() : 0;
	const int64 radarR2 = (int64)RADAR_SENSOR_RADIUS * (int64)RADAR_SENSOR_RADIUS;

	_lowerFloors.clear();
	_floors.clear();
	_hazards.clear();
	_sea.clear();
	_lowWalls.clear();
	_tallWalls.clear();
	_selectables.clear();
	_teleporters.clear();
	_enemies.clear();
	_friendlies.clear();

	const int32 refZ = params.refZ;

	// 3. Collect and classify items in visible chunks
	for (int32 cy = minCy; cy <= maxCy; ++cy) {
		for (int32 cx = minCx; cx <= maxCx; ++cx) {
			const Common::List<Item *> *items = curMap->getItemList(cx, cy);
			if (!items || items->empty())
				continue;

			for (const Item *item : *items) {
				if (!item)
					continue;
				if (item->hasFlags(Item::FLG_CONTAINED | Item::FLG_EQUIPPED))
					continue;

				const ShapeInfo *si = item->getShapeInfo();
				if (!si)
					continue;

				Point3 pt = item->getLocation();
				int32 xd = 0, yd = 0, zd = 0;
				item->getFootpadWorld(xd, yd, zd);

				const int32 x0 = pt.x - xd;
				const int32 y0 = pt.y - yd;
				const int32 x1 = pt.x;
				const int32 y1 = pt.y;
				const int32 midX = (x0 + x1) / 2;
				const int32 midY = (y0 + y1) / 2;
				const int32 z0 = pt.z;
				const int32 z1 = pt.z + zd;

				// Fog-of-war visibility check:
				// - Tall walls/closed doors use wall check so the facing side appears cleanly.
				// - Floors/items/actors strictly require their center cell to be LOS-explored
				//   so rooms behind closed doors or walls never bleed through!
				const bool isWallLike = (si->is_solid() && zd > 8);
				if (!params.showFullMap) {
					bool vis = isWallLike
						? isWallExplored(fog, x0, y0, x1, y1)
						: testFogWorld(fog, midX, midY);
					if (!vis)
						continue;
				}

				// Teleporters / Elevators / Level Exits (check BEFORE editor/invisible skip)
				if (si->_family == ShapeInfo::SF_TELEPORTEGG) {
					const TeleportEgg *te = dynamic_cast<const TeleportEgg *>(item);
					if (te && te->isTeleporter() && z0 < refZ + 56 && z1 >= refZ - 24) {
						_teleporters.push_back({ midX, midY });
					}
					continue;
				}

				if (si->is_editor() || item->hasFlags(Item::FLG_INVISIBLE))
					continue;

				// Actors (enemies & friendly NPCs)
				const Actor *actor = dynamic_cast<const Actor *>(item);
				if (actor) {
					if (params.showRadar && actor != controlled &&
					    !actor->hasActorFlags(Actor::ACT_DEAD | Actor::ACT_FEIGNDEATH) &&
					    z0 < refZ + 56 && z1 >= refZ - 32) {
						const bool hostile = (actor->getEnemyAlignment() & playerAlign) != 0;
						if (hostile) {
							const int64 dx = (int64)midX - playerPt.x;
							const int64 dy = (int64)midY - playerPt.y;
							if (dx * dx + dy * dy <= radarR2)
								_enemies.push_back({ midX, midY });
						} else {
							_friendlies.push_back({ midX, midY });
						}
					}
					continue;
				}

				// Exclude overhead roofs / upper ceilings above current floor
				if (z0 >= refZ + 48)
					continue;
				if (si->is_roof() && z0 >= refZ + 20)
					continue;

				// Interactive selectable terminals / switches / doors
				// (exclude loose pickups, corpses/loot containers, NPC shapes, and broken objects)
				const bool isExcludedSelectable = (si->_family == ShapeInfo::SF_CRUWEAPON ||
				                                   si->_family == ShapeInfo::SF_CRUAMMO ||
				                                   si->_family == ShapeInfo::SF_CRUBOMB ||
				                                   si->_family == ShapeInfo::SF_CRUINVITEM ||
				                                   si->_family == ShapeInfo::SF_CONTAINER ||
				                                   si->_family == ShapeInfo::SF_MONSTEREGG ||
				                                   (si->_flags & ShapeInfo::SI_CRU_NPC) != 0 ||
				                                   item->hasFlags(Item::FLG_BROKEN));
				if ((si->_flags & ShapeInfo::SI_CRU_SELECTABLE) && !isExcludedSelectable &&
				    z0 < refZ + 48 && z1 >= refZ - 16) {
					_selectables.push_back({ midX, midY });
				}

				if (xd <= 0 || yd <= 0)
					continue;

				const QuadItem q = { x0, y0, x1, y1 };

				// Lower-level geometry (dimmed for depth context)
				if (z1 < refZ - 12) {
					if (si->is_land() || si->is_sea() || (si->is_solid() && zd <= 12 && xd >= 32 && yd >= 32)) {
						_lowerFloors.push_back(q);
					}
					continue;
				}

				// Current-floor classification
				if (si->is_damaging()) {
					_hazards.push_back(q);
				} else if (si->is_sea()) {
					_sea.push_back(q);
				} else if (si->is_solid() && zd > 8) {
					if (zd >= 28)
						_tallWalls.push_back(q);
					else
						_lowWalls.push_back(q);
				} else if (si->is_land() || (si->is_solid() && zd <= 8 && xd >= 32 && yd >= 32)) {
					_floors.push_back(q);
				}
			}
		}
	}

	// 4. Layered Sci-Fi Blueprint Rendering
	const bool blendFloors = params.translucent;
	const uint32 lowerFloorCol = blendFloors
		? TEX32_PACK_RGBA(0x0A, 0x24, 0x30, 0x70)
		: TEX32_PACK_RGB(0x0A, 0x22, 0x2E);
	const uint32 floorCol = blendFloors
		? TEX32_PACK_RGBA(0x10, 0x3A, 0x4A, 0xA8)
		: TEX32_PACK_RGB(0x11, 0x3A, 0x4C);
	const uint32 seaCol = blendFloors
		? TEX32_PACK_RGBA(0x0A, 0x30, 0x60, 0xB8)
		: TEX32_PACK_RGB(0x0C, 0x34, 0x64);
	const uint32 hazardCol = blendFloors
		? TEX32_PACK_RGBA(0xD8, 0x48, 0x18, 0xD0)
		: TEX32_PACK_RGB(0xE0, 0x48, 0x18);
	const uint32 lowWallFill = blendFloors
		? TEX32_PACK_RGBA(0x1C, 0x5A, 0x6E, 0xC8)
		: TEX32_PACK_RGB(0x1B, 0x56, 0x6A);
	const uint32 lowWallEdge = TEX32_PACK_RGB(0x30, 0x9C, 0xB8);
	const uint32 tallWallFill = blendFloors
		? TEX32_PACK_RGBA(0x1A, 0x68, 0x80, 0xE0)
		: TEX32_PACK_RGB(0x1C, 0x64, 0x7C);
	const uint32 tallWallEdge = TEX32_PACK_RGB(0x48, 0xF0, 0xFF);

	for (const auto &q : _lowerFloors)
		fillIsoQuad(surf, vp, q, params.centerX, params.centerY, vpCx, vpCy, params.scale,
		            lowerFloorCol, blendFloors, false, 0);

	for (const auto &q : _sea)
		fillIsoQuad(surf, vp, q, params.centerX, params.centerY, vpCx, vpCy, params.scale,
		            seaCol, blendFloors, false, 0);

	for (const auto &q : _floors)
		fillIsoQuad(surf, vp, q, params.centerX, params.centerY, vpCx, vpCy, params.scale,
		            floorCol, blendFloors, false, 0);

	for (const auto &q : _hazards)
		fillIsoQuad(surf, vp, q, params.centerX, params.centerY, vpCx, vpCy, params.scale,
		            hazardCol, blendFloors, true, TEX32_PACK_RGB(0xFF, 0x78, 0x30));

	for (const auto &q : _lowWalls)
		fillIsoQuad(surf, vp, q, params.centerX, params.centerY, vpCx, vpCy, params.scale,
		            lowWallFill, blendFloors, true, lowWallEdge);

	for (const auto &q : _tallWalls)
		fillIsoQuad(surf, vp, q, params.centerX, params.centerY, vpCx, vpCy, params.scale,
		            tallWallFill, blendFloors, true, tallWallEdge);

	// 5. Interactive markers (amber squares)
	const uint32 selCol = TEX32_PACK_RGB(0xFF, 0xC0, 0x38);
	const int32 selRad = params.translucent ? 1 : 2;
	for (const auto &m : _selectables) {
		int32 sx = 0, sy = 0;
		worldToScreen(m.x, m.y, params.centerX, params.centerY, vpCx, vpCy, params.scale, sx, sy);
		if (sx >= vp.left && sx < vp.right && sy >= vp.top && sy < vp.bottom) {
			Common::Rect32 r(MAX(sx - selRad, vp.left), MAX(sy - selRad, vp.top),
			                 MIN(sx + selRad + 1, vp.right), MIN(sy + selRad + 1, vp.bottom));
			if (!r.isEmpty())
				surf->fill32(selCol, r);
		}
	}

	// 6. Teleporters / elevators (magenta diamonds)
	const uint32 tpOuter = TEX32_PACK_RGB(0xE8, 0x48, 0xFF);
	const uint32 tpInner = TEX32_PACK_RGB(0xFF, 0xC8, 0xFF);
	const int32 tpRad = params.translucent ? 3 : 4;
	for (const auto &m : _teleporters) {
		int32 sx = 0, sy = 0;
		worldToScreen(m.x, m.y, params.centerX, params.centerY, vpCx, vpCy, params.scale, sx, sy);
		if (sx >= vp.left - tpRad && sx < vp.right + tpRad && sy >= vp.top - tpRad && sy < vp.bottom + tpRad) {
			drawClippedLine(surf, vp, tpOuter, sx, sy - tpRad, sx + tpRad, sy);
			drawClippedLine(surf, vp, tpOuter, sx + tpRad, sy, sx, sy + tpRad);
			drawClippedLine(surf, vp, tpOuter, sx, sy + tpRad, sx - tpRad, sy);
			drawClippedLine(surf, vp, tpOuter, sx - tpRad, sy, sx, sy - tpRad);
			Common::Rect32 core(MAX(sx - 1, vp.left), MAX(sy - 1, vp.top),
			                    MIN(sx + 2, vp.right), MIN(sy + 2, vp.bottom));
			if (!core.isEmpty())
				surf->fill32(tpInner, core);
		}
	}

	// 7. Radar actors: friendlies (green) & enemies (red)
	if (params.showRadar) {
		const uint32 friendlyCol = TEX32_PACK_RGB(0x38, 0xF8, 0x78);
		const int32 npcRad = params.translucent ? 1 : 2;
		for (const auto &m : _friendlies) {
			int32 sx = 0, sy = 0;
			worldToScreen(m.x, m.y, params.centerX, params.centerY, vpCx, vpCy, params.scale, sx, sy);
			if (sx >= vp.left && sx < vp.right && sy >= vp.top && sy < vp.bottom) {
				Common::Rect32 r(MAX(sx - npcRad, vp.left), MAX(sy - npcRad, vp.top),
				                 MIN(sx + npcRad + 1, vp.right), MIN(sy + npcRad + 1, vp.bottom));
				if (!r.isEmpty())
					surf->fill32(friendlyCol, r);
			}
		}

		const uint32 enemyCol = TEX32_PACK_RGB(0xFF, 0x38, 0x38);
		const uint32 enemyCore = TEX32_PACK_RGB(0xFF, 0xD0, 0xA0);
		const int32 enRad = params.translucent ? 2 : 3;
		for (const auto &m : _enemies) {
			int32 sx = 0, sy = 0;
			worldToScreen(m.x, m.y, params.centerX, params.centerY, vpCx, vpCy, params.scale, sx, sy);
			if (sx >= vp.left - enRad && sx < vp.right + enRad && sy >= vp.top - enRad && sy < vp.bottom + enRad) {
				drawClippedLine(surf, vp, enemyCol, sx, sy - enRad, sx + enRad, sy);
				drawClippedLine(surf, vp, enemyCol, sx + enRad, sy, sx, sy + enRad);
				drawClippedLine(surf, vp, enemyCol, sx, sy + enRad, sx - enRad, sy);
				drawClippedLine(surf, vp, enemyCol, sx - enRad, sy, sx, sy - enRad);
				Common::Rect32 core(MAX(sx - 1, vp.left), MAX(sy - 1, vp.top),
				                    MIN(sx + 2, vp.right), MIN(sy + 2, vp.bottom));
				if (!core.isEmpty())
					surf->fill32(enemyCore, core);
			}
		}
	}

	// 8. Player Silencer marker (always on top)
	if (controlled && !controlled->isDead()) {
		int32 px = 0, py = 0;
		worldToScreen(playerPt.x, playerPt.y, params.centerX, params.centerY, vpCx, vpCy, params.scale, px, py);
		if (px >= vp.left - 8 && px < vp.right + 8 && py >= vp.top - 8 && py < vp.bottom + 8) {
			drawPlayerArrow(surf, vp, px, py, controlled->getDir(), params.translucent ? 6 : 8);
		}
	}
}

} // End of namespace Ultima8
} // End of namespace Ultima
