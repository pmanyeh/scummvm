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
#include "ultima/ultima8/ultima8.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/shape_info.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/misc/direction_util.h"
#include "ultima/ultima8/world/actors/actor.h"
#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/item.h"
#include "ultima/ultima8/world/map_glob.h"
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

static bool computeFootpadBounds(const Point3 &pt, const ShapeInfo *si,
                                 int32 xd, int32 yd, int32 zd,
                                 int32 &x0, int32 &y0, int32 &x1, int32 &y1) {
	if (xd <= 0 && yd <= 0)
		return false;

	if (xd <= 0) {
		// Flat vertical wall/door/cutaway panel aligned along Y (sx == 0 in TYPEFLAG.DAT)
		if (!si->is_solid() || zd < 8)
			return false;
		x0 = pt.x - 16;
		x1 = pt.x;
	} else {
		x0 = pt.x - xd;
		x1 = pt.x;
	}

	if (yd <= 0) {
		// Flat vertical wall/door/cutaway panel aligned along X (sy == 0 in TYPEFLAG.DAT)
		if (!si->is_solid() || zd < 8)
			return false;
		y0 = pt.y - 16;
		y1 = pt.y;
	} else {
		y0 = pt.y - yd;
		y1 = pt.y;
	}

	return true;
}

void CruTacticalMap::addFloorQuadClipped(Common::Array<QuadItem> &dst, const byte *fog, bool showFullMap,
                                         int32 x0, int32 y0, int32 x1, int32 y1) {
	if (showFullMap || !fog) {
		dst.push_back({ x0, y0, x1, y1 });
		return;
	}

	const int32 cx0 = MAX<int32>(0, x0 / FOW_CELL_SIZE);
	const int32 cx1 = MIN<int32>(FOW_GRID - 1, (x1 - 1) / FOW_CELL_SIZE);
	const int32 cy0 = MAX<int32>(0, y0 / FOW_CELL_SIZE);
	const int32 cy1 = MIN<int32>(FOW_GRID - 1, (y1 - 1) / FOW_CELL_SIZE);
	if (cx0 > cx1 || cy0 > cy1)
		return;

	if (cx0 == cx1 && cy0 == cy1) {
		const int32 bit = cy0 * FOW_GRID + cx0;
		if (fog[bit >> 3] & (1u << (bit & 7)))
			dst.push_back({ x0, y0, x1, y1 });
		return;
	}

	// Subdivide large Crusader floor tiles (e.g. 512x512) into maximal horizontal runs
	// of explored 64x64 FOW cells so tiles straddling solid walls never protrude past them.
	for (int32 cy = cy0; cy <= cy1; ++cy) {
		const int32 ry0 = MAX<int32>(y0, cy * FOW_CELL_SIZE);
		const int32 ry1 = MIN<int32>(y1, (cy + 1) * FOW_CELL_SIZE);
		if (ry0 >= ry1)
			continue;

		int32 runStart = -1;
		for (int32 cx = cx0; cx <= cx1 + 1; ++cx) {
			bool vis = false;
			if (cx <= cx1) {
				const int32 bit = cy * FOW_GRID + cx;
				vis = (fog[bit >> 3] & (1u << (bit & 7))) != 0;
			}
			if (vis && runStart < 0) {
				runStart = cx;
			} else if (!vis && runStart >= 0) {
				const int32 rx0 = MAX<int32>(x0, runStart * FOW_CELL_SIZE);
				const int32 rx1 = MIN<int32>(x1, cx * FOW_CELL_SIZE);
				if (rx0 < rx1)
					dst.push_back({ rx0, ry0, rx1, ry1 });
				runStart = -1;
			}
		}
	}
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

	auto stampBlocker = [&](const Point3 &pt, const ShapeInfo *si, int32 xd, int32 yd, int32 zd) {
		if (!si || si->is_editor() || si->is_translucent() || !si->is_solid())
			return;

		// Crusader South/East cutaway room boundary walls (e.g. shapes 1389/1395) are solid
		// zero-thickness vertical strips with sz==1 (zd==8) and no SI_LAND flag at floor level.
		const bool isCutawayRoomEdge = (!si->is_land() && zd >= 8 && zd < 20 &&
		                                ((xd <= 0 && yd >= 64) || (yd <= 0 && xd >= 64)));
		if (zd < 20 && !isCutawayRoomEdge)
			return;

		// Only tall walls/doors intersecting Silencer's torso/eye height (or floor-level cutaway edges) block LOS
		const int32 z0 = pt.z;
		const int32 z1 = pt.z + zd;
		if (isCutawayRoomEdge) {
			if (z0 > worldZ + 24 || z1 < worldZ - 8)
				return;
		} else {
			if (z0 >= worldZ + 44 || z1 < worldZ + 16)
				return;
		}

		int32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
		if (!computeFootpadBounds(pt, si, xd, yd, zd, x0, y0, x1, y1))
			return;

		// Crusader world coordinates place walls at [32*a - 2 .. 32*b - 2].
		// Trim 4 units inside each edge when snapping to the 32-unit blocker grid so
		// South (+Y) and East (+X) walls don't spill 30 units into the room's open cell.
		int32 gx0 = ((x0 + 4) / BLOCKER_CELL) - originGx + BLOCKER_HALF;
		int32 gx1 = ((x1 - 5) / BLOCKER_CELL) - originGx + BLOCKER_HALF;
		int32 gy0 = ((y0 + 4) / BLOCKER_CELL) - originGy + BLOCKER_HALF;
		int32 gy1 = ((y1 - 5) / BLOCKER_CELL) - originGy + BLOCKER_HALF;
		if (gx1 < gx0) gx1 = gx0;
		if (gy1 < gy0) gy1 = gy0;

		gx0 = CLIP<int32>(gx0, 0, BLOCKER_DIM - 1);
		gx1 = CLIP<int32>(gx1, 0, BLOCKER_DIM - 1);
		gy0 = CLIP<int32>(gy0, 0, BLOCKER_DIM - 1);
		gy1 = CLIP<int32>(gy1, 0, BLOCKER_DIM - 1);

		for (int32 gy = gy0; gy <= gy1; ++gy) {
			byte *row = blockers + gy * BLOCKER_DIM;
			for (int32 gx = gx0; gx <= gx1; ++gx)
				row[gx] = 1;
		}
	};

	GameData *gamedata = GameData::get_instance();
	MainShapeArchive *mainShapes = gamedata ? gamedata->getMainShapes() : nullptr;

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
				if (!si)
					continue;

				// Read-only expansion of unexpanded GlobEggs near chunk edges
				if (si->_family == ShapeInfo::SF_GLOBEGG && !item->hasFlags(Item::FLG_FASTAREA)) {
					if (gamedata && mainShapes) {
						const MapGlob *glob = gamedata->getGlob(item->getQuality());
						if (glob) {
							Point3 gpt = item->getLocation();
							const int32 baseX = (gpt.x & ~0x3FF);
							const int32 baseY = (gpt.y & ~0x3FF);
							for (const GlobItem &gi : glob->getContents()) {
								const ShapeInfo *gsi = mainShapes->getShapeInfo(gi.shape);
								if (!gsi)
									continue;
								Point3 ipt(baseX + (gi.x << 2) + 2, baseY + (gi.y << 2) + 2, gpt.z + gi.z);
								int32 xd = 0, yd = 0, zd = 0;
								gsi->getFootpadWorld(xd, yd, zd, 0);
								stampBlocker(ipt, gsi, xd, yd, zd);
							}
						}
					}
					continue;
				}

				if (dynamic_cast<const Actor *>(item))
					continue;

				Point3 pt = item->getLocation();
				int32 xd = 0, yd = 0, zd = 0;
				item->getFootpadWorld(xd, yd, zd);
				stampBlocker(pt, si, xd, yd, zd);
			}
		}
	}

	// Ensure Silencer's own cell is never self-blocked
	blockers[BLOCKER_HALF * BLOCKER_DIM + BLOCKER_HALF] = 0;
	setFogWorld(fog, worldX, worldY);

	// Precompute 360 unit ray directions (every 1 degree)
	static bool trigReady = false;
	static constexpr int NUM_RAYS = 360;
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

	const float maxDist = (float)radius;
	const float cellStartX = (float)(originGx * BLOCKER_CELL);
	const float cellStartY = (float)(originGy * BLOCKER_CELL);

	// Exact 2D grid DDA traversal: visits every 32-unit cell along each ray without skipping
	// thin walls or squeezing through diagonally touching wall corners.
	for (int i = 0; i < NUM_RAYS; ++i) {
		const float dx = rayCos[i];
		const float dy = raySin[i];

		int32 gx = BLOCKER_HALF;
		int32 gy = BLOCKER_HALF;

		const int32 stepX = (dx >= 0.0f) ? 1 : -1;
		const int32 stepY = (dy >= 0.0f) ? 1 : -1;

		const float absDx = fabsf(dx);
		const float absDy = fabsf(dy);
		const float tDeltaX = (absDx > 1e-6f) ? ((float)BLOCKER_CELL / absDx) : 1e30f;
		const float tDeltaY = (absDy > 1e-6f) ? ((float)BLOCKER_CELL / absDy) : 1e30f;

		float tMaxX = 1e30f;
		if (dx > 1e-6f)
			tMaxX = (cellStartX + (float)BLOCKER_CELL - (float)worldX) / dx;
		else if (dx < -1e-6f)
			tMaxX = ((float)worldX - cellStartX) / (-dx);

		float tMaxY = 1e30f;
		if (dy > 1e-6f)
			tMaxY = (cellStartY + (float)BLOCKER_CELL - (float)worldY) / dy;
		else if (dy < -1e-6f)
			tMaxY = ((float)worldY - cellStartY) / (-dy);

		float t = 0.0f;
		while (t <= maxDist) {
			int32 nextGx = gx;
			int32 nextGy = gy;
			if (fabsf(tMaxX - tMaxY) < 0.05f) {
				// Diagonal corner crossing: stop if both adjacent orthogonal cells are solid walls
				const int32 cx = gx + stepX;
				const int32 cy = gy + stepY;
				if (cx < 0 || cx >= BLOCKER_DIM || cy < 0 || cy >= BLOCKER_DIM)
					break;
				if (blockers[gy * BLOCKER_DIM + cx] && blockers[cy * BLOCKER_DIM + gx])
					break;
				t = tMaxX;
				tMaxX += tDeltaX;
				tMaxY += tDeltaY;
				nextGx = cx;
				nextGy = cy;
			} else if (tMaxX < tMaxY) {
				t = tMaxX;
				tMaxX += tDeltaX;
				nextGx = gx + stepX;
			} else {
				t = tMaxY;
				tMaxY += tDeltaY;
				nextGy = gy + stepY;
			}

			if (t > maxDist)
				break;
			if (nextGx < 0 || nextGx >= BLOCKER_DIM || nextGy < 0 || nextGy >= BLOCKER_DIM)
				break;

			if (blockers[nextGy * BLOCKER_DIM + nextGx]) {
				// Solid wall or closed door hit: stop immediately WITHOUT marking the blocker
				// cell itself in the 64-unit fog grid so nothing behind the wall can bleed through.
				break;
			}

			gx = nextGx;
			gy = nextGy;
			const int32 cellWx = (originGx + gx - BLOCKER_HALF) * BLOCKER_CELL + (BLOCKER_CELL / 2);
			const int32 cellWy = (originGy + gy - BLOCKER_HALF) * BLOCKER_CELL + (BLOCKER_CELL / 2);
			setFogWorld(fog, cellWx, cellWy);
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

	const int32 dx = x1 - x0;
	const int32 dy = y1 - y0;
	const int32 mx = (x0 + x1) / 2;
	const int32 my = (y0 + y1) / 2;

	// Probe just outside the wall's actual outer faces (x0/x1 or y0/y1) so South/East
	// and North/West walls are treated symmetrically, while sampling interior points along
	// the wall length so long walls appear as soon as any portion faces an explored room
	// without leaking perpendicular walls hidden behind them.
	if (dx > dy) {
		// Wall oriented along X: its two room-facing sides are y0 (-Y) and y1 (+Y)
		auto probeX = [fog, y0, y1, my](int32 px) -> bool {
			return testFogWorld(fog, px, my) ||
			       testFogWorld(fog, px, y0 - 24) ||
			       testFogWorld(fog, px, y1 + 24);
		};
		if (probeX(mx))
			return true;
		for (int32 px = x0 + 32; px <= x1 - 32; px += FOW_CELL_SIZE) {
			if (probeX(px))
				return true;
		}
		return false;
	} else if (dy > dx) {
		// Wall oriented along Y: its two room-facing sides are x0 (-X) and x1 (+X)
		auto probeY = [fog, x0, x1, mx](int32 py) -> bool {
			return testFogWorld(fog, mx, py) ||
			       testFogWorld(fog, x0 - 24, py) ||
			       testFogWorld(fog, x1 + 24, py);
		};
		if (probeY(my))
			return true;
		for (int32 py = y0 + 32; py <= y1 - 32; py += FOW_CELL_SIZE) {
			if (probeY(py))
				return true;
		}
		return false;
	} else {
		// Square pillar / crate / corner post: probe all 4 adjacent faces
		return testFogWorld(fog, mx, my) ||
		       testFogWorld(fog, x0 - 24, my) ||
		       testFogWorld(fog, x1 + 24, my) ||
		       testFogWorld(fog, mx, y0 - 24) ||
		       testFogWorld(fog, mx, y1 + 24);
	}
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

static inline void fillClippedRect(RenderSurface *surf, const Common::Rect32 &clip,
                                   uint32 col, int32 x0, int32 y0, int32 x1, int32 y1,
                                   bool blended = false) {
	const int32 l = MAX<int32>(x0, clip.left);
	const int32 t = MAX<int32>(y0, clip.top);
	const int32 r = MIN<int32>(x1, clip.right);
	const int32 b = MIN<int32>(y1, clip.bottom);
	if (l >= r || t >= b)
		return;
	Common::Rect32 rect(l, t, r, b);
	if (blended)
		surf->fillBlended(col, rect);
	else
		surf->fill32(col, rect);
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
		uint32 c = drawOutline ? outlineCol : fillCol;
		fillClippedRect(surf, clip, c, minX, minY, maxX + 1, maxY + 1, blended && !drawOutline);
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
	// Project Crusader's 16-way world direction through the exact same 45-degree 2:1
	// isometric transform as worldToScreen() so the arrow aligns with Silencer's facing.
	const float wdx = (float)Direction_XFactor((Direction)d);
	const float wdy = (float)Direction_YFactor((Direction)d);
	float fx = wdx - wdy;
	float fy = (wdx + wdy) * 0.5f;
	const float len = sqrtf(fx * fx + fy * fy);
	if (len > 1e-4f) {
		fx /= len;
		fy /= len;
	} else {
		fx = 0.0f;
		fy = -1.0f;
	}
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

	fillClippedRect(surf, clip, arrowCore, px - 1, py - 1, px + 2, py + 2);
}

static bool isCombatActivity(uint16 act) {
	// Crusader combat / guard / attack / rolling-thunder activities (Actor::setActivityCru)
	return act == 5 || act == 8 || act == 9 || act == 10 || act == 11 || act == 12 || act == 13;
}

static bool isHostileCrusaderActor(const Actor *actor, uint32 mapNum) {
	if (!actor || actor == getMainActor())
		return false;
	if (actor->hasActorFlags(Actor::ACT_SURRENDERED))
		return false;
	if (actor->isInCombat())
		return true;

	// Rebel Base (Map 40 in No Remorse) NPCs are allies unless actively in combat
	if (GAME_IS_REMORSE && mapNum == 40)
		return false;

	// Armed combatants and automated turret actors (Sentury, Gun Boy, Rail Boy, Pop Up Blaster)
	if (actor->getActiveWeapon() != 0)
		return true;
	const uint32 sh = actor->getShape();
	if (sh == 0x01CD || sh == 0x04C8 || sh == 0x05E6 || sh == 0x05BA)
		return true;

	// Combat current or alert/combat default activity
	if (isCombatActivity(actor->getCurrentActivityNo()) ||
	    isCombatActivity(actor->getDefaultActivity(0)) ||
	    isCombatActivity(actor->getDefaultActivity(1)) ||
	    isCombatActivity(actor->getDefaultActivity(2))) {
		return true;
	}

	return false;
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

	GameData *gamedata = GameData::get_instance();
	MainShapeArchive *mainShapes = gamedata ? gamedata->getMainShapes() : nullptr;

	auto classifyGeometry = [&](const Point3 &pt, const ShapeInfo *si, int32 xd, int32 yd, int32 zd,
	                            bool isBroken, bool allowSelectable) {
		if (!si || si->is_editor())
			return;

		const int32 z0 = pt.z;
		const int32 z1 = pt.z + zd;

		// Exclude overhead roofs / upper ceilings above current floor
		if (z0 >= refZ + 48)
			return;
		if (si->is_roof() && z0 >= refZ + 20)
			return;

		int32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
		if (!computeFootpadBounds(pt, si, xd, yd, zd, x0, y0, x1, y1))
			return;

		const int32 midX = (x0 + x1) / 2;
		const int32 midY = (y0 + y1) / 2;

		// Interactive selectable terminals / switches / doors
		// (exclude loose pickups, corpses/loot containers, NPC shapes, and broken objects)
		if (allowSelectable && (si->_flags & ShapeInfo::SI_CRU_SELECTABLE) && !isBroken &&
		    z0 < refZ + 48 && z1 >= refZ - 16) {
			const bool isExcludedSelectable = (si->_family == ShapeInfo::SF_CRUWEAPON ||
			                                   si->_family == ShapeInfo::SF_CRUAMMO ||
			                                   si->_family == ShapeInfo::SF_CRUBOMB ||
			                                   si->_family == ShapeInfo::SF_CRUINVITEM ||
			                                   si->_family == ShapeInfo::SF_CONTAINER ||
			                                   si->_family == ShapeInfo::SF_MONSTEREGG ||
			                                   (si->_flags & ShapeInfo::SI_CRU_NPC) != 0);
			if (!isExcludedSelectable && (params.showFullMap || testFogWorld(fog, midX, midY))) {
				_selectables.push_back({ midX, midY });
			}
		}

		// Lower-level walkable/water geometry (dimmed for depth context; excludes non-LAND void slabs like shape 15)
		if (z1 < refZ - 12) {
			if (si->is_land() || si->is_sea()) {
				addFloorQuadClipped(_lowerFloors, fog, params.showFullMap, x0, y0, x1, y1);
			}
			return;
		}

		// Current-floor classification
		// Include Crusader South/East cutaway walls & room edges (sz==1 / zd==8 thin elongated solid strips)
		const int32 wdx = x1 - x0;
		const int32 wdy = y1 - y0;
		const bool isCutawayWall = (si->is_solid() && zd >= 8 &&
		                            ((wdx <= 32 && wdy >= 64) || (wdy <= 32 && wdx >= 64)));
		if (si->is_damaging()) {
			addFloorQuadClipped(_hazards, fog, params.showFullMap, x0, y0, x1, y1);
		} else if (si->is_sea()) {
			addFloorQuadClipped(_sea, fog, params.showFullMap, x0, y0, x1, y1);
		} else if ((si->is_solid() && zd > 8) || isCutawayWall) {
			if (!params.showFullMap && !isWallExplored(fog, x0, y0, x1, y1))
				return;
			const QuadItem q = { x0, y0, x1, y1 };
			if (zd >= 28)
				_tallWalls.push_back(q);
			else
				_lowWalls.push_back(q);
		} else if (si->is_land()) {
			addFloorQuadClipped(_floors, fog, params.showFullMap, x0, y0, x1, y1);
		}
	};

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

				// Read-only expansion of unexpanded GlobEggs outside the fast area
				// so distant explored rooms retain their walls/floors when panning the full map.
				if (si->_family == ShapeInfo::SF_GLOBEGG && !item->hasFlags(Item::FLG_FASTAREA)) {
					if (gamedata && mainShapes) {
						const MapGlob *glob = gamedata->getGlob(item->getQuality());
						if (glob) {
							Point3 gpt = item->getLocation();
							const int32 baseX = (gpt.x & ~0x3FF);
							const int32 baseY = (gpt.y & ~0x3FF);
							for (const GlobItem &gi : glob->getContents()) {
								const ShapeInfo *gsi = mainShapes->getShapeInfo(gi.shape);
								if (!gsi)
									continue;
								Point3 ipt(baseX + (gi.x << 2) + 2, baseY + (gi.y << 2) + 2, gpt.z + gi.z);
								int32 xd = 0, yd = 0, zd = 0;
								gsi->getFootpadWorld(xd, yd, zd, 0);
								classifyGeometry(ipt, gsi, xd, yd, zd, false, false);
							}
						}
					}
					continue;
				}

				Point3 pt = item->getLocation();
				int32 xd = 0, yd = 0, zd = 0;
				item->getFootpadWorld(xd, yd, zd);

				const int32 midX = pt.x - xd / 2;
				const int32 midY = pt.y - yd / 2;
				const int32 z0 = pt.z;
				const int32 z1 = pt.z + zd;

				// Teleporters / Elevators / Level Exits (check BEFORE editor/invisible skip)
				if (si->_family == ShapeInfo::SF_TELEPORTEGG) {
					if (params.showFullMap || testFogWorld(fog, midX, midY)) {
						const TeleportEgg *te = dynamic_cast<const TeleportEgg *>(item);
						if (te && te->isTeleporter() && z0 < refZ + 56 && z1 >= refZ - 24) {
							_teleporters.push_back({ midX, midY });
						}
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
					    z0 < refZ + 56 && z1 >= refZ - 32 &&
					    (params.showFullMap || testFogWorld(fog, midX, midY))) {
						const bool hostile = isHostileCrusaderActor(actor, mapNum);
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

				classifyGeometry(pt, si, xd, yd, zd, item->hasFlags(Item::FLG_BROKEN), true);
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
			fillClippedRect(surf, vp, selCol, sx - selRad, sy - selRad, sx + selRad + 1, sy + selRad + 1);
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
			fillClippedRect(surf, vp, tpInner, sx - 1, sy - 1, sx + 2, sy + 2);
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
				fillClippedRect(surf, vp, friendlyCol, sx - npcRad, sy - npcRad, sx + npcRad + 1, sy + npcRad + 1);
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
				fillClippedRect(surf, vp, enemyCore, sx - 1, sy - 1, sx + 2, sy + 2);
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
