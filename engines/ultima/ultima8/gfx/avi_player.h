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

#ifndef ULTIMA8_GFX_AVIPLAYER_H
#define ULTIMA8_GFX_AVIPLAYER_H

#include "ultima/ultima8/gfx/movie_player.h"
#include "common/array.h"
#include "graphics/managed_surface.h"

namespace Video {
class AVIDecoder;
}

namespace Ultima {
namespace Ultima8 {

class AVIPlayer : public MoviePlayer {
public:
	//!
	//! Create a new player for the given stream at the given size.  Playback is
	//! automatically scaled up using the line-skip style from Crusader, unless
	//! noScale flag is set.
	//! If overridePal is set, use that as the palette instead of the AVI's one.
	//!
	AVIPlayer(Common::SeekableReadStream *rs, int width, int height, const byte *overridePal, bool noScale);
	~AVIPlayer();

	void run() override;
	void paint(RenderSurface *surf, int lerp) override;
	void paintComposited(RenderSurface *surf, int32 x, int32 y, int32 sx, int32 sy) override;

	void start() override;
	void stop() override;
	bool isPlaying() const override {
		return _playing;
	}

	int getFrameNo() const;

	// Adjust the offsets by the given values
	void setOffset(int xoff, int yoff) override;

private:
	struct CubicTap {
		int idx[4];
		int w[4]; // Q12 fixed-point weights summing to 4096
	};

	void extractSourceRgb(const Graphics::Surface *frame);
	void applyTemporalDenoise(int curFrameNo);
	void deblockSource4x4();
	void applyGuidedChromaAndTone();
	void refineDiagonal2x(int32 midW, int32 midH);
	void ensureCubicTables(int32 dstW, int32 dstH);
	void ensureBilinearTables(int32 midW, int32 midH, int32 dstW, int32 dstH);
	void ensureHqFrame(int32 dstW, int32 dstH, const Graphics::PixelFormat &dstFmt);
	void blitHqFrameClipped(RenderSurface *surf, int32 dx, int32 dy);

	bool _playing;
	Video::AVIDecoder *_decoder;
	Graphics::ManagedSurface _currentFrame;
	// Width and height of the area we've been given to play back in
	uint32 _width;
	uint32 _height;
	// Xoff and Yoff into that playback area
	uint32 _xoff;
	uint32 _yoff;
	bool _doubleSize;
	const byte *_overridePal;
	bool _pausedMusic;

	// Real-time FMV quality enhancement buffers (hq_movies option)
	uint32 _srcW;
	uint32 _srcH;
	uint32 _frameSerial;
	bool _hasDecodedFrame;
	bool _deblockedDirty;
	int _prevFrameNo;
	bool _hasPrevFrame;
	Common::Array<uint8> _srcRgb;
	Common::Array<uint8> _prevCleanRgb;
	Common::Array<uint8> _deblockedRgb;
	Common::Array<int16> _ycocgBuf;
	Common::Array<uint8> _chromaCleanRgb;
	Common::Array<uint8> _tmpRgb;
	Common::Array<uint8> _midRgb;
	Common::Array<uint32> _midPacked; // 0x00RRGGBB after 2x Mitchell + EDI + CAS

	Common::Array<CubicTap> _hTaps;
	Common::Array<CubicTap> _vTaps;
	int32 _tapsSrcW;
	int32 _tapsSrcH;
	int32 _tapsDstW;
	int32 _tapsDstH;

	// SWAR bilinear stretch tables (mid -> HD window)
	Common::Array<int32> _bx0;
	Common::Array<int32> _bx1;
	Common::Array<uint32> _bwx;
	Common::Array<int32> _by0;
	Common::Array<int32> _by1;
	Common::Array<uint32> _bwy;
	Common::Array<uint32> _hRowBuf0;
	Common::Array<uint32> _hRowBuf1;
	int32 _bilinMidW;
	int32 _bilinMidH;
	int32 _bilinDstW;
	int32 _bilinDstH;

	Graphics::ManagedSurface _hqFrame;
	uint32 _hqFrameSerial;

};

} // End of namespace Ultima8
} // End of namespace Ultima

#endif
