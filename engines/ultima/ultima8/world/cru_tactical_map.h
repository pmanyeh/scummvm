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

#ifndef ULTIMA8_WORLD_CRU_TACTICAL_MAP_H
#define ULTIMA8_WORLD_CRU_TACTICAL_MAP_H

#include "common/array.h"
#include "common/hashmap.h"
#include "common/rect.h"
#include "common/str.h"
#include "ultima/ultima8/misc/common_types.h"
#include "ultima/ultima8/misc/direction.h"

namespace Ultima {
namespace Ultima8 {

class CurrentMap;
class RenderSurface;

/**
 * Runtime-only tactical map data (per-map wall/door line-of-sight fog-of-war
 * bitmasks with optional external sidecar persistence) and 45-degree isometric
 * sci-fi blueprint renderer for Crusader: No Remorse / No Regret.
 *
 * Never modifies game data or ScummVM savegame binary streams.
 */
class CruTacticalMap {
public:
	static constexpr int FOW_GRID = 1024;          //!< 1024x1024 cells covering 65536x65536 world
	static constexpr int FOW_CELL_SIZE = 64;       //!< 64 world units per fog cell (half a floor tile)
	static constexpr int FOW_BYTES = (FOW_GRID * FOW_GRID) / 8; //!< 128 KB in RAM per visited map
	static constexpr int DEFAULT_REVEAL_RADIUS = 1280; //!< Max LOS sight radius around Silencer
	static constexpr int RADAR_SENSOR_RADIUS = 2400;   //!< Enemy sensor detection radius

	struct RenderParams {
		Common::Rect32 viewport;
		int32 centerX;
		int32 centerY;
		int32 refZ;
		float scale;       //!< Pixels per world unit along isometric screen X
		bool translucent;  //!< True for HUD minimap, false for opaque full map modal
		bool showFullMap;  //!< Ignore fog-of-war mask when true
		bool showRadar;    //!< Render enemy/NPC radar signals when true
		bool drawGrid;     //!< Render subtle tactical grid / radar rings
	};

	CruTacticalMap();
	~CruTacticalMap();

	static CruTacticalMap *get_instance() {
		return _instance;
	}

	//! Clear all in-memory fog-of-war data (called on new game / engine reset)
	void clear();

	//! Reveal line-of-sight visible region around world position (x, y, z) on mapNum
	void revealLineOfSight(const CurrentMap &curMap, int32 worldX, int32 worldY, int32 worldZ,
	                       int32 radius = DEFAULT_REVEAL_RADIUS);

	//! Reveal around the currently controlled actor on the current map
	void updateFromPlayer(bool force = false);

	//! Check whether world coordinate (worldX, worldY) has been explored on mapNum
	bool isExplored(uint32 mapNum, int32 worldX, int32 worldY) const;

	//! Save all fog-of-war bitmasks to external sidecar file (<target>_fow.<slot>.bin)
	void saveSidecar(const Common::String &targetName, int slot) const;

	//! Load fog-of-war bitmasks from external sidecar file (fail-open if absent)
	void loadSidecar(const Common::String &targetName, int slot);

	//! Render the 45-degree isometric sci-fi blueprint into surf within params.viewport
	void render(RenderSurface *surf, const RenderParams &params);

	//! Convert screen delta (dx, dy) in pixels into world delta (dwx, dwy) at given scale
	static void screenDeltaToWorld(int32 dx, int32 dy, float scale, int32 &dwx, int32 &dwy);

private:
	struct QuadItem {
		int32 x0, y0, x1, y1;
	};
	struct PointMarker {
		int32 x, y;
	};

	static CruTacticalMap *_instance;

	Common::HashMap<uint32, byte *> _fogMaps;

	// LOS throttle state (re-runs immediately on move or periodically for opening doors)
	uint32 _lastLosMap;
	int32 _lastLosX;
	int32 _lastLosY;
	int32 _lastLosZ;
	uint32 _lastLosTimeMs;

	// Reusable scratch buffers to avoid per-frame allocations
	Common::Array<QuadItem> _lowerFloors;
	Common::Array<QuadItem> _floors;
	Common::Array<QuadItem> _hazards;
	Common::Array<QuadItem> _sea;
	Common::Array<QuadItem> _lowWalls;
	Common::Array<QuadItem> _tallWalls;
	Common::Array<PointMarker> _selectables;
	Common::Array<PointMarker> _teleporters;
	Common::Array<PointMarker> _enemies;
	Common::Array<PointMarker> _friendlies;

	byte *getOrCreateFog(uint32 mapNum);
	const byte *getFog(uint32 mapNum) const;
	static inline void setFogWorld(byte *fog, int32 wx, int32 wy);
	static inline bool testFogWorld(const byte *fog, int32 wx, int32 wy);
	bool isWallExplored(const byte *fog, int32 x0, int32 y0, int32 x1, int32 y1) const;
	static void addFloorQuadClipped(Common::Array<QuadItem> &dst, const byte *fog, bool showFullMap,
	                                int32 x0, int32 y0, int32 x1, int32 y1);

	static Common::String getSidecarFilename(const Common::String &targetName, int slot);

	static void worldToScreen(int32 wx, int32 wy, int32 centerX, int32 centerY,
	                          int32 vpCx, int32 vpCy, float scale, int32 &sx, int32 &sy);

	static void drawClippedLine(RenderSurface *surf, const Common::Rect32 &clip,
	                            uint32 rgb, int32 x0, int32 y0, int32 x1, int32 y1);
	static void fillIsoQuad(RenderSurface *surf, const Common::Rect32 &clip,
	                        const QuadItem &q, int32 centerX, int32 centerY,
	                        int32 vpCx, int32 vpCy, float scale,
	                        uint32 fillCol, bool blended,
	                        bool drawOutline, uint32 outlineCol);
	static void drawPlayerArrow(RenderSurface *surf, const Common::Rect32 &clip,
	                            int32 px, int32 py, Direction dir, int32 size);
};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
