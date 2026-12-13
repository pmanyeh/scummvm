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

#include "ultima/ultima8/audio/music_process.h"
#include "ultima/ultima8/gfx/avi_player.h"
#include "ultima/ultima8/gfx/render_surface.h"
#include "ultima/ultima8/gfx/texture.h"
#include "ultima/ultima8/ultima8.h"
#include "video/avi_decoder.h"

#include <math.h>

namespace Ultima {
namespace Ultima8 {

namespace {

#define HQ_ABS(v) ((v) < 0 ? -(v) : (v))
#define HQ_CLAMP_U8(v) ((uint8)((v) < 0 ? 0 : ((v) > 255 ? 255 : (v))))

static inline int32 scaleCoord16(int32 c, int32 factor) {
	return (int32)((((int64)c * factor) + (1 << 15)) >> 16);
}

static inline double mitchellWeight(double x) {
	if (x < 0.0)
		x = -x;
	if (x < 1.0)
		return ((21.0 * x - 36.0) * x * x + 16.0) / 18.0;
	if (x < 2.0)
		return (((-7.0 * x + 36.0) * x - 60.0) * x + 32.0) / 18.0;
	return 0.0;
}

#define HQ_DEBLOCK_EDGE4(p0, p1, q0, q1) do { \
	const int _yp0 = ((int)(p0)[0] + ((int)(p0)[1] << 1) + (int)(p0)[2]) >> 2; \
	const int _yp1 = ((int)(p1)[0] + ((int)(p1)[1] << 1) + (int)(p1)[2]) >> 2; \
	const int _yq0 = ((int)(q0)[0] + ((int)(q0)[1] << 1) + (int)(q0)[2]) >> 2; \
	const int _yq1 = ((int)(q1)[0] + ((int)(q1)[1] << 1) + (int)(q1)[2]) >> 2; \
	const int _dS = _yq0 - _yp1; \
	if (HQ_ABS(_dS) < 28) { \
		const int _dP = _yp1 - _yp0; \
		const int _dQ = _yq1 - _yq0; \
		if (HQ_ABS(_dP) < 18 && HQ_ABS(_dQ) < 18) { \
			const int _rS = (int)(q0)[0] - (int)(p1)[0]; \
			const int _gS = (int)(q0)[1] - (int)(p1)[1]; \
			const int _bS = (int)(q0)[2] - (int)(p1)[2]; \
			const int _aRS = HQ_ABS(_rS), _aGS = HQ_ABS(_gS), _aBS = HQ_ABS(_bS); \
			const int _dcS = (_aRS > _aGS ? (_aRS > _aBS ? _aRS : _aBS) : (_aGS > _aBS ? _aGS : _aBS)); \
			if (_dcS < 36) { \
				const int _rP = (int)(p1)[0] - (int)(p0)[0], _gP = (int)(p1)[1] - (int)(p0)[1], _bP = (int)(p1)[2] - (int)(p0)[2]; \
				const int _rQ = (int)(q1)[0] - (int)(q0)[0], _gQ = (int)(q1)[1] - (int)(q0)[1], _bQ = (int)(q1)[2] - (int)(q0)[2]; \
				const int _dcP = MAX(HQ_ABS(_rP), MAX(HQ_ABS(_gP), HQ_ABS(_bP))); \
				const int _dcQ = MAX(HQ_ABS(_rQ), MAX(HQ_ABS(_gQ), HQ_ABS(_bQ))); \
				if (_dcP < 24 && _dcQ < 24) { \
					const bool _smoothOuter = (_dcP < 12 && _dcQ < 12); \
					for (int _c = 0; _c < 3; ++_c) { \
						const int _diff = (int)(q0)[_c] - (int)(p1)[_c]; \
						int _delta = (_diff * 3 + (_diff >= 0 ? 5 : -5)) / 10; \
						if (_delta > 10) _delta = 10; \
						else if (_delta < -10) _delta = -10; \
						const int _np1 = (int)(p1)[_c] + _delta; \
						const int _nq0 = (int)(q0)[_c] - _delta; \
						(p1)[_c] = HQ_CLAMP_U8(_np1); \
						(q0)[_c] = HQ_CLAMP_U8(_nq0); \
						if (_smoothOuter) { \
							const int _od = _delta / 2; \
							const int _np0 = (int)(p0)[_c] + _od; \
							const int _nq1 = (int)(q1)[_c] - _od; \
							(p0)[_c] = HQ_CLAMP_U8(_np0); \
							(q1)[_c] = HQ_CLAMP_U8(_nq1); \
						} \
					} \
				} \
			} \
		} \
	} \
} while (0)

static const uint8 *getCasGainLut() {
	static uint8 lut[256];
	static bool initialized = false;
	if (!initialized) {
		for (int r = 0; r < 256; ++r) {
			if (r <= 6)
				lut[r] = 0;
			else if (r < 24)
				lut[r] = (uint8)(((r - 6) * 96) / 18);
			else if (r <= 120)
				lut[r] = 96;
			else {
				int v = 96 - ((r - 120) * 60) / 135;
				lut[r] = (uint8)(v < 36 ? 36 : v);
			}
		}
		initialized = true;
	}
	return lut;
}

static const uint8 *getChromaRangeLut() {
	static uint8 lut[256];
	static bool initialized = false;
	if (!initialized) {
		for (int d = 0; d < 256; ++d) {
			if (d <= 5)
				lut[d] = 16;
			else if (d <= 10)
				lut[d] = 12;
			else if (d <= 16)
				lut[d] = 6;
			else if (d <= 24)
				lut[d] = 2;
			else
				lut[d] = 0;
		}
		initialized = true;
	}
	return lut;
}

static const uint32 *getRecipQ16Lut() {
	static uint32 lut[256];
	static bool initialized = false;
	if (!initialized) {
		lut[0] = 0;
		for (int s = 1; s < 256; ++s) {
			lut[s] = (uint32)((65536 + (s >> 1)) / s);
		}
		initialized = true;
	}
	return lut;
}

static const uint8 *getFilmToneLut() {
	static uint8 lut[256];
	static bool initialized = false;
	if (!initialized) {
		const double twoPi = 6.28318530717958647692;
		for (int y = 0; y < 256; ++y) {
			const double t = (double)y / 255.0;
			const double v = (double)y - 5.5 * sin(twoPi * t);
			const int iv = (int)floor(v + 0.5);
			lut[y] = HQ_CLAMP_U8(iv);
		}
		lut[0] = 0;
		lut[255] = 255;
		initialized = true;
	}
	return lut;
}

} // End of anonymous namespace

AVIPlayer::AVIPlayer(Common::SeekableReadStream *rs, int width, int height, const byte *overridePal, bool noScale)
	: MoviePlayer(), _playing(false), _width(width), _height(height),
	  _doubleSize(false), _pausedMusic(false), _overridePal(overridePal),
	  _srcW(0), _srcH(0), _frameSerial(0), _hasDecodedFrame(false), _deblockedDirty(false),
	  _prevFrameNo(-1), _hasPrevFrame(false),
	  _tapsSrcW(0), _tapsSrcH(0), _tapsDstW(0), _tapsDstH(0),
	  _bilinMidW(0), _bilinMidH(0), _bilinDstW(0), _bilinDstH(0),
	  _hqFrameSerial(0) {
	_decoder = new Video::AVIDecoder();
	_decoder->loadStream(rs);
	uint32 vidWidth = _decoder->getWidth();
	uint32 vidHeight = _decoder->getHeight();
	const uint32 baseW = MIN<uint32>(_width, 640);
	const uint32 baseH = MIN<uint32>(_height, 480);
	if (vidWidth <= baseW / 2 && vidHeight <= baseH / 2 && !noScale) {
		_doubleSize = true;
		vidHeight *= 2;
		vidWidth *= 2;
	}
	_xoff = _width / 2 - (vidWidth / 2);
	_yoff = _height / 2 - (vidHeight / 2);
	_currentFrame.create(vidWidth, vidHeight, _decoder->getPixelFormat());
	_currentFrame.fillRect(Common::Rect(0, 0, vidWidth, vidHeight),
						   _decoder->getPixelFormat().RGBToColor(0, 0, 0));
	if (_currentFrame.format.bytesPerPixel == 1)
		_currentFrame.setTransparentColor(0);
}

AVIPlayer::~AVIPlayer() {
	delete _decoder;
}

void AVIPlayer::start() {
	MusicProcess *music = MusicProcess::get_instance();
	if (music && music->isPlaying()) {
		music->pauseMusic();
		_pausedMusic = true;
	}

	_playing = true;
	_hasPrevFrame = false;
	_prevFrameNo = -1;
	_decoder->start();
}

void AVIPlayer::stop() {
	MusicProcess *music = MusicProcess::get_instance();
	if (music && _pausedMusic) {
		music->unpauseMusic();
		_pausedMusic = false;
	}

	_playing = false;
	_hasPrevFrame = false;
	_prevFrameNo = -1;
	_decoder->stop();
}

void AVIPlayer::extractSourceRgb(const Graphics::Surface *frame) {
	const uint32 w = frame->w;
	const uint32 h = frame->h;
	_srcW = w;
	_srcH = h;
	_srcRgb.resize(w * h * 3);

	uint8 *dst = _srcRgb.begin();
	const int bpp = frame->format.bytesPerPixel;

	if (bpp == 1) {
		const byte *pal = _overridePal ? _overridePal : _decoder->getPalette();
		for (uint32 y = 0; y < h; ++y) {
			const uint8 *srcRow = static_cast<const uint8 *>(frame->getBasePtr(0, y));
			for (uint32 x = 0; x < w; ++x) {
				const uint8 idx = srcRow[x];
				if (idx == 0 || !pal) {
					dst[0] = 0;
					dst[1] = 0;
					dst[2] = 0;
				} else {
					dst[0] = pal[idx * 3 + 0];
					dst[1] = pal[idx * 3 + 1];
					dst[2] = pal[idx * 3 + 2];
				}
				dst += 3;
			}
		}
	} else if (bpp == 2 && frame->format.rLoss <= 3 && frame->format.gLoss <= 3 && frame->format.bLoss <= 3) {
		const Graphics::PixelFormat &fmt = frame->format;
		const uint32 rShift = fmt.rShift, gShift = fmt.gShift, bShift = fmt.bShift;
		const uint32 rLoss = fmt.rLoss, gLoss = fmt.gLoss, bLoss = fmt.bLoss;
		const uint32 rMask = 0xFFu >> rLoss, gMask = 0xFFu >> gLoss, bMask = 0xFFu >> bLoss;
		const uint32 rRep = 8u - rLoss - rLoss;
		const uint32 gRep = 8u - gLoss - gLoss;
		const uint32 bRep = 8u - bLoss - bLoss;
		for (uint32 y = 0; y < h; ++y) {
			const uint16 *srcRow = static_cast<const uint16 *>(frame->getBasePtr(0, y));
			for (uint32 x = 0; x < w; ++x) {
				const uint32 px = srcRow[x];
				const uint32 rv = (px >> rShift) & rMask;
				const uint32 gv = (px >> gShift) & gMask;
				const uint32 bv = (px >> bShift) & bMask;
				dst[0] = (uint8)((rv << rLoss) | (rv >> rRep));
				dst[1] = (uint8)((gv << gLoss) | (gv >> gRep));
				dst[2] = (uint8)((bv << bLoss) | (bv >> bRep));
				dst += 3;
			}
		}
	} else if (bpp == 4 && frame->format.rLoss == 0 && frame->format.gLoss == 0 && frame->format.bLoss == 0) {
		const Graphics::PixelFormat &fmt = frame->format;
		const uint32 rShift = fmt.rShift, gShift = fmt.gShift, bShift = fmt.bShift;
		for (uint32 y = 0; y < h; ++y) {
			const uint32 *srcRow = static_cast<const uint32 *>(frame->getBasePtr(0, y));
			for (uint32 x = 0; x < w; ++x) {
				const uint32 px = srcRow[x];
				dst[0] = (uint8)((px >> rShift) & 0xFFu);
				dst[1] = (uint8)((px >> gShift) & 0xFFu);
				dst[2] = (uint8)((px >> bShift) & 0xFFu);
				dst += 3;
			}
		}
	} else {
		const Graphics::PixelFormat &fmt = frame->format;
		for (uint32 y = 0; y < h; ++y) {
			for (uint32 x = 0; x < w; ++x) {
				fmt.colorToRGB(frame->getPixel(x, y), dst[0], dst[1], dst[2]);
				dst += 3;
			}
		}
	}

	_hasDecodedFrame = true;
	_frameSerial++;
	_deblockedDirty = true;
}

void AVIPlayer::deblockSource4x4() {
	_deblockedRgb.resize(_srcRgb.size());
	if (!_srcRgb.empty())
		memcpy(_deblockedRgb.begin(), _srcRgb.begin(), _srcRgb.size());
	if (_srcW < 8 || _srcH < 8)
		return;

	uint8 *base = _deblockedRgb.begin();
	const uint32 stride = _srcW * 3;

	// Vertical 4x4 block seams (x = 4, 8, 12, ...)
	for (uint32 y = 0; y < _srcH; ++y) {
		uint8 *row = base + y * stride;
		for (uint32 x = 4; x + 1 < _srcW; x += 4) {
			uint8 *p0 = row + (x - 2) * 3;
			uint8 *p1 = p0 + 3;
			uint8 *q0 = p1 + 3;
			uint8 *q1 = q0 + 3;
			HQ_DEBLOCK_EDGE4(p0, p1, q0, q1);
		}
	}

	// Horizontal 4x4 block seams (y = 4, 8, 12, ...)
	for (uint32 y = 4; y + 1 < _srcH; y += 4) {
		uint8 *rowM2 = base + (y - 2) * stride;
		uint8 *rowM1 = base + (y - 1) * stride;
		uint8 *row0  = base + y * stride;
		uint8 *rowP1 = base + (y + 1) * stride;
		for (uint32 x = 0; x < _srcW; ++x) {
			const uint32 off = x * 3;
			uint8 *p0 = rowM2 + off;
			uint8 *p1 = rowM1 + off;
			uint8 *q0 = row0 + off;
			uint8 *q1 = rowP1 + off;
			HQ_DEBLOCK_EDGE4(p0, p1, q0, q1);
		}
	}
}

void AVIPlayer::ensureCubicTables(int32 dstW, int32 dstH) {
	if (_tapsSrcW == (int32)_srcW && _tapsSrcH == (int32)_srcH &&
	    _tapsDstW == dstW && _tapsDstH == dstH)
		return;

	auto buildTable = [](int32 srcLen, int32 dstLen, Common::Array<CubicTap> &table) {
		table.resize(dstLen);
		const double ratio = (double)srcLen / (double)dstLen;
		for (int32 d = 0; d < dstLen; ++d) {
			const double srcPos = ((double)d + 0.5) * ratio - 0.5;
			const int32 base = (int32)floor(srcPos);
			const double frac = srcPos - (double)base;

			double fw[4];
			double sum = 0.0;
			for (int k = 0; k < 4; ++k) {
				int32 idx = base + k - 1;
				if (idx < 0)
					idx = 0;
				else if (idx >= srcLen)
					idx = srcLen - 1;
				table[d].idx[k] = idx;
				fw[k] = mitchellWeight(frac - (double)(k - 1));
				sum += fw[k];
			}

			int wSum = 0;
			for (int k = 0; k < 4; ++k) {
				const double norm = (sum != 0.0) ? (fw[k] / sum) : (k == 1 ? 1.0 : 0.0);
				const int iw = (int)floor(norm * 4096.0 + 0.5);
				table[d].w[k] = iw;
				wSum += iw;
			}
			// Keep exact Q12 unity sum (no brightness drift)
			table[d].w[1] += 4096 - wSum;
		}
	};

	buildTable(_srcW, dstW, _hTaps);
	buildTable(_srcH, dstH, _vTaps);
	_tapsSrcW = _srcW;
	_tapsSrcH = _srcH;
	_tapsDstW = dstW;
	_tapsDstH = dstH;
}

void AVIPlayer::ensureBilinearTables(int32 midW, int32 midH, int32 dstW, int32 dstH) {
	if (_bilinMidW == midW && _bilinMidH == midH && _bilinDstW == dstW && _bilinDstH == dstH)
		return;

	auto buildAxis = [](int32 srcLen, int32 dstLen,
	                    Common::Array<int32> &i0, Common::Array<int32> &i1, Common::Array<uint32> &w) {
		i0.resize(dstLen);
		i1.resize(dstLen);
		w.resize(dstLen);
		const double ratio = (double)srcLen / (double)dstLen;
		for (int32 d = 0; d < dstLen; ++d) {
			double pos = ((double)d + 0.5) * ratio - 0.5;
			if (pos < 0.0)
				pos = 0.0;
			else if (pos > (double)(srcLen - 1))
				pos = (double)(srcLen - 1);
			const int32 p0 = (int32)pos;
			const int32 p1 = (p0 + 1 < srcLen) ? (p0 + 1) : p0;
			int32 wt = (int32)((pos - (double)p0) * 256.0 + 0.5);
			if (wt < 0)
				wt = 0;
			else if (wt > 256)
				wt = 256;
			i0[d] = p0;
			i1[d] = p1;
			w[d] = (uint32)wt;
		}
	};

	buildAxis(midW, dstW, _bx0, _bx1, _bwx);
	buildAxis(midH, dstH, _by0, _by1, _bwy);
	_hRowBuf0.resize(dstW);
	_hRowBuf1.resize(dstW);
	_bilinMidW = midW;
	_bilinMidH = midH;
	_bilinDstW = dstW;
	_bilinDstH = dstH;
}

void AVIPlayer::applyTemporalDenoise(int curFrameNo) {
	const uint32 bytes = _srcRgb.size();
	if (bytes == 0)
		return;

	if (!_hasPrevFrame || _prevCleanRgb.size() != bytes ||
	    curFrameNo <= _prevFrameNo || curFrameNo - _prevFrameNo > 2) {
		_prevCleanRgb.resize(bytes);
		memcpy(_prevCleanRgb.begin(), _srcRgb.begin(), bytes);
		_hasPrevFrame = true;
		_prevFrameNo = curFrameNo;
		return;
	}

	uint8 *curr = _srcRgb.begin();
	uint8 *prev = _prevCleanRgb.begin();
	const uint32 pixelCount = _srcW * _srcH;

	// Fast scene-cut check (sample every 4th pixel) to avoid any ghosting across cuts/flashes
	uint32 diffSum = 0;
	uint32 samples = 0;
	for (uint32 i = 0; i < pixelCount; i += 4) {
		const uint32 off = i * 3;
		const int dr = (int)curr[off + 0] - (int)prev[off + 0];
		const int dg = (int)curr[off + 1] - (int)prev[off + 1];
		const int db = (int)curr[off + 2] - (int)prev[off + 2];
		const int yd = (dr + (dg << 1) + db) >> 2;
		diffSum += (uint32)HQ_ABS(yd);
		samples++;
	}
	if (samples > 0 && diffSum > samples * 20u) {
		memcpy(prev, curr, bytes);
		_prevFrameNo = curFrameNo;
		return;
	}

	// Motion-adaptive static mosquito-noise stabilizer (zero blur on moving subjects)
	for (uint32 off = 0; off < bytes; off += 3) {
		const int r0 = curr[off + 0], g0 = curr[off + 1], b0 = curr[off + 2];
		const int r1 = prev[off + 0], g1 = prev[off + 1], b1 = prev[off + 2];
		const int dr = r0 - r1;
		const int dg = g0 - g1;
		const int db = b0 - b1;
		const int adr = HQ_ABS(dr);
		const int adg = HQ_ABS(dg);
		const int adb = HQ_ABS(db);
		const int maxD = (adr > adg ? (adr > adb ? adr : adb) : (adg > adb ? adg : adb));
		const int yd = (dr + (dg << 1) + db) >> 2;
		const int yDiff = HQ_ABS(yd);

		if (maxD <= 8 && yDiff <= 6) {
			// Static background: 75% current + 25% previous
			const uint8 nr = (uint8)((r0 * 3 + r1 + 2) >> 2);
			const uint8 ng = (uint8)((g0 * 3 + g1 + 2) >> 2);
			const uint8 nb = (uint8)((b0 * 3 + b1 + 2) >> 2);
			curr[off + 0] = prev[off + 0] = nr;
			curr[off + 1] = prev[off + 1] = ng;
			curr[off + 2] = prev[off + 2] = nb;
		} else if (maxD <= 14 && yDiff <= 10) {
			// Subtle transition: 87.5% current + 12.5% previous
			const uint8 nr = (uint8)((r0 * 7 + r1 + 4) >> 3);
			const uint8 ng = (uint8)((g0 * 7 + g1 + 4) >> 3);
			const uint8 nb = (uint8)((b0 * 7 + b1 + 4) >> 3);
			curr[off + 0] = prev[off + 0] = nr;
			curr[off + 1] = prev[off + 1] = ng;
			curr[off + 2] = prev[off + 2] = nb;
		} else {
			// Motion / detail change: 100% current (zero ghosting)
			prev[off + 0] = (uint8)r0;
			prev[off + 1] = (uint8)g0;
			prev[off + 2] = (uint8)b0;
		}
	}

	_prevFrameNo = curFrameNo;
}

void AVIPlayer::applyGuidedChromaAndTone() {
	const uint32 w = _srcW;
	const uint32 h = _srcH;
	const uint32 count = w * h;
	_ycocgBuf.resize(count * 3);
	_chromaCleanRgb.resize(count * 3);

	const uint8 *src = _deblockedRgb.begin();
	int16 *yc = _ycocgBuf.begin();

	// Lossless integer RGB -> YCoCg (exact bit-shift reversible)
	for (uint32 i = 0; i < count; ++i) {
		const uint32 off = i * 3;
		const int r = src[off + 0];
		const int g = src[off + 1];
		const int b = src[off + 2];
		const int co = r - b;
		const int t  = b + (co >> 1);
		const int cg = g - t;
		const int y  = t + (cg >> 1);
		yc[off + 0] = (int16)y;
		yc[off + 1] = (int16)co;
		yc[off + 2] = (int16)cg;
	}

	const uint8 *rangeLut = getChromaRangeLut();
	const uint32 *recipQ16 = getRecipQ16Lut();
	const uint8 *filmTone = getFilmToneLut();
	uint8 *dst = _chromaCleanRgb.begin();
	const uint32 rowStride = w * 3;

	// Luma-guided 5-tap cross bilateral chroma filter + gentle CRT-to-LCD film tone curve.
	// Smooths 4x4 Xxan chroma blocks while keeping fine 1px eyes/text sharp and zero-bleed.
	for (uint32 y = 0; y < h; ++y) {
		const int16 *rowC = yc + y * rowStride;
		uint8 *outRow = dst + y * rowStride;
		const bool innerY = (y > 0 && y + 1 < h);
		const int16 *rowU = innerY ? (rowC - rowStride) : rowC;
		const int16 *rowD = innerY ? (rowC + rowStride) : rowC;

		for (uint32 x = 0; x < w; ++x) {
			const uint32 off = x * 3;
			const int cy  = rowC[off + 0];
			const int cco = rowC[off + 1];
			const int ccg = rowC[off + 2];

			int coOut = cco;
			int cgOut = ccg;

			if (innerY && x > 0 && x + 1 < w) {
				int wSum = 32; // center spatial weight 2 * range weight 16
				int sumCo = cco * 32;
				int sumCg = ccg * 32;

				const int16 *n0 = rowU + off;
				const int16 *n1 = rowD + off;
				const int16 *n2 = rowC + off - 3;
				const int16 *n3 = rowC + off + 3;

				int dy, rw, dco, dcg;
				dy = n0[0] - cy; rw = rangeLut[HQ_ABS(dy)];
				if (rw) { dco = n0[1] - cco; dcg = n0[2] - ccg; if (HQ_ABS(dco) + HQ_ABS(dcg) < 64) { const int wt = rw << 1; wSum += wt; sumCo += n0[1] * wt; sumCg += n0[2] * wt; } }
				dy = n1[0] - cy; rw = rangeLut[HQ_ABS(dy)];
				if (rw) { dco = n1[1] - cco; dcg = n1[2] - ccg; if (HQ_ABS(dco) + HQ_ABS(dcg) < 64) { const int wt = rw << 1; wSum += wt; sumCo += n1[1] * wt; sumCg += n1[2] * wt; } }
				dy = n2[0] - cy; rw = rangeLut[HQ_ABS(dy)];
				if (rw) { dco = n2[1] - cco; dcg = n2[2] - ccg; if (HQ_ABS(dco) + HQ_ABS(dcg) < 64) { const int wt = rw << 1; wSum += wt; sumCo += n2[1] * wt; sumCg += n2[2] * wt; } }
				dy = n3[0] - cy; rw = rangeLut[HQ_ABS(dy)];
				if (rw) { dco = n3[1] - cco; dcg = n3[2] - ccg; if (HQ_ABS(dco) + HQ_ABS(dcg) < 64) { const int wt = rw << 1; wSum += wt; sumCo += n3[1] * wt; sumCg += n3[2] * wt; } }

				const uint32 inv = recipQ16[wSum];
				coOut = (sumCo >= 0)
				            ? (int)(((uint32)sumCo * inv + 32768u) >> 16)
				            : -(int)(((uint32)(-sumCo) * inv + 32768u) >> 16);
				cgOut = (sumCg >= 0)
				            ? (int)(((uint32)sumCg * inv + 32768u) >> 16)
				            : -(int)(((uint32)(-sumCg) * inv + 32768u) >> 16);
			}

			const int yOut = filmTone[HQ_CLAMP_U8(cy)];
			if (yOut >= 16 && yOut <= 240) {
				// Subtle +6% saturation lift in midtones to offset washed 1995 CRT capture
				coOut = (coOut * 17) >> 4;
				cgOut = (cgOut * 17) >> 4;
			}

			// Inverse YCoCg -> RGB
			const int t = yOut - (cgOut >> 1);
			const int g = cgOut + t;
			const int b = t - (coOut >> 1);
			const int r = b + coOut;
			outRow[off + 0] = HQ_CLAMP_U8(r);
			outRow[off + 1] = HQ_CLAMP_U8(g);
			outRow[off + 2] = HQ_CLAMP_U8(b);
		}
	}
}

void AVIPlayer::refineDiagonal2x(int32 midW, int32 midH) {
	if (midW != (int32)_srcW * 2 || midH != (int32)_srcH * 2 || _srcW < 3 || _srcH < 3)
		return;

	const uint8 *srcBase = _chromaCleanRgb.begin();
	uint8 *midBase = _midRgb.begin();
	const uint32 srcStride = _srcW * 3;
	const uint32 midStride = (uint32)midW * 3;

	for (uint32 y = 0; y + 1 < _srcH; ++y) {
		const uint8 *sRow0 = srcBase + y * srcStride;
		const uint8 *sRow1 = sRow0 + srcStride;
		uint8 *mRow1 = midBase + (y * 2 + 1) * midStride;
		uint8 *mRow2 = mRow1 + midStride;

		for (uint32 x = 0; x + 1 < _srcW; ++x) {
			const uint8 *A = sRow0 + x * 3;
			const uint8 *B = A + 3;
			const uint8 *C = sRow1 + x * 3;
			const uint8 *D = C + 3;

			const int yA = ((int)A[0] + ((int)A[1] << 1) + (int)A[2]) >> 2;
			const int yB = ((int)B[0] + ((int)B[1] << 1) + (int)B[2]) >> 2;
			const int yC = ((int)C[0] + ((int)C[1] << 1) + (int)C[2]) >> 2;
			const int yD = ((int)D[0] + ((int)D[1] << 1) + (int)D[2]) >> 2;

			const int dM = yA - yD;
			const int dA = yB - yC;
			const int gMain = HQ_ABS(dM);
			const int gAnti = HQ_ABS(dA);

			if (gAnti - gMain > 20 && gMain < 28) {
				int alpha = ((gAnti - gMain - 20) * 128) / 44;
				if (alpha > 128)
					alpha = 128;
				const int invA = 256 - alpha;
				uint8 *pTL = mRow1 + (x * 2 + 1) * 3;
				uint8 *pBR = mRow2 + (x * 2 + 2) * 3;
				for (int c = 0; c < 3; ++c) {
					const int dTL = ((int)A[c] * 3 + (int)D[c] + 2) >> 2;
					const int dBR = ((int)A[c] + (int)D[c] * 3 + 2) >> 2;
					pTL[c] = (uint8)((pTL[c] * invA + dTL * alpha + 128) >> 8);
					pBR[c] = (uint8)((pBR[c] * invA + dBR * alpha + 128) >> 8);
				}
			} else if (gMain - gAnti > 20 && gAnti < 28) {
				int alpha = ((gMain - gAnti - 20) * 128) / 44;
				if (alpha > 128)
					alpha = 128;
				const int invA = 256 - alpha;
				uint8 *pTR = mRow1 + (x * 2 + 2) * 3;
				uint8 *pBL = mRow2 + (x * 2 + 1) * 3;
				for (int c = 0; c < 3; ++c) {
					const int dTR = ((int)B[c] * 3 + (int)C[c] + 2) >> 2;
					const int dBL = ((int)B[c] + (int)C[c] * 3 + 2) >> 2;
					pTR[c] = (uint8)((pTR[c] * invA + dTR * alpha + 128) >> 8);
					pBL[c] = (uint8)((pBL[c] * invA + dBL * alpha + 128) >> 8);
				}
			}
		}
	}
}

void AVIPlayer::ensureHqFrame(int32 dstW, int32 dstH, const Graphics::PixelFormat &dstFmt) {
	if (dstW <= 0 || dstH <= 0 || !_hasDecodedFrame || _srcW == 0 || _srcH == 0)
		return;

	if (_hqFrameSerial == _frameSerial && _hqFrame.w == dstW && _hqFrame.h == dstH && _hqFrame.format == dstFmt)
		return;

	if (_hqFrame.w != dstW || _hqFrame.h != dstH || _hqFrame.format != dstFmt) {
		_hqFrame.create(dstW, dstH, dstFmt);
	}

	// Native high-res AVIs (e.g. 640x480 T01.AVI company logo, 6x more source pixels
	// than 320x166 cutscenes and already scanline-free) skip the heavy low-res filters
	// and go straight to fast SWAR bilinear HD scaling with subtle film tone.
	const bool nativeHiRes = (_srcW > 320 || _srcH > 240);
	int32 midW, midH;

	if (nativeHiRes) {
		midW = (int32)_srcW;
		midH = (int32)_srcH;
		const uint32 count = _srcW * _srcH;
		_midPacked.resize(count);
		const uint8 *src = _srcRgb.begin();
		uint32 *out = _midPacked.begin();
		for (uint32 i = 0; i < count; ++i) {
			const uint32 off = i * 3;
			out[i] = ((uint32)src[off + 0] << 16) | ((uint32)src[off + 1] << 8) | (uint32)src[off + 2];
		}
		_deblockedDirty = false;
	} else {
		if (_deblockedDirty) {
			deblockSource4x4();
			applyGuidedChromaAndTone();
			_deblockedDirty = false;
		}

		// Stage 1: Cap Mitchell-Netravali + EDI + CAS working size to 2x native (<= 640x480).
		// Running CAS at 2x is both 6x-15x faster than at 1080p/4K and sits at the ideal
		// 0.5-source-pixel sharpening scale for 90s FMV detail.
		midW = (dstW > (int32)_srcW) ? MIN(dstW, (int32)_srcW * 2) : dstW;
		midH = (dstH > (int32)_srcH) ? MIN(dstH, (int32)_srcH * 2) : dstH;

		const uint8 *midRgbPtr = nullptr;
		const bool cubicUpscaled = (midW > (int32)_srcW || midH > (int32)_srcH);

		if (midW == (int32)_srcW && midH == (int32)_srcH) {
			midRgbPtr = _chromaCleanRgb.begin();
		} else {
			ensureCubicTables(midW, midH);

			// Horizontal pass: _srcW x _srcH -> midW x _srcH
			const uint32 srcStride = _srcW * 3;
			const uint32 midStride = (uint32)midW * 3;
			_tmpRgb.resize(midStride * _srcH);
			const uint8 *srcBase = _chromaCleanRgb.begin();
			uint8 *tmpBase = _tmpRgb.begin();
			const CubicTap *hTaps = _hTaps.begin();

			for (uint32 y = 0; y < _srcH; ++y) {
				const uint8 *srcRow = srcBase + y * srcStride;
				uint8 *dstRow = tmpBase + y * midStride;
				for (int32 x = 0; x < midW; ++x) {
					const CubicTap &t = hTaps[x];
					const uint8 *p0 = srcRow + t.idx[0] * 3;
					const uint8 *p1 = srcRow + t.idx[1] * 3;
					const uint8 *p2 = srcRow + t.idx[2] * 3;
					const uint8 *p3 = srcRow + t.idx[3] * 3;
					const int w0 = t.w[0], w1 = t.w[1], w2 = t.w[2], w3 = t.w[3];

					int r = (p0[0] * w0 + p1[0] * w1 + p2[0] * w2 + p3[0] * w3 + 2048) >> 12;
					int g = (p0[1] * w0 + p1[1] * w1 + p2[1] * w2 + p3[1] * w3 + 2048) >> 12;
					int b = (p0[2] * w0 + p1[2] * w1 + p2[2] * w2 + p3[2] * w3 + 2048) >> 12;
					dstRow[0] = (uint8)(r < 0 ? 0 : (r > 255 ? 255 : r));
					dstRow[1] = (uint8)(g < 0 ? 0 : (g > 255 ? 255 : g));
					dstRow[2] = (uint8)(b < 0 ? 0 : (b > 255 ? 255 : b));
					dstRow += 3;
				}
			}

			// Vertical pass: midW x _srcH -> midW x midH
			_midRgb.resize(midStride * (uint32)midH);
			uint8 *midBase = _midRgb.begin();
			const CubicTap *vTaps = _vTaps.begin();
			for (int32 y = 0; y < midH; ++y) {
				const CubicTap &t = vTaps[y];
				const uint8 *r0 = tmpBase + (uint32)t.idx[0] * midStride;
				const uint8 *r1 = tmpBase + (uint32)t.idx[1] * midStride;
				const uint8 *r2 = tmpBase + (uint32)t.idx[2] * midStride;
				const uint8 *r3 = tmpBase + (uint32)t.idx[3] * midStride;
				uint8 *dstRow = midBase + (uint32)y * midStride;
				const int w0 = t.w[0], w1 = t.w[1], w2 = t.w[2], w3 = t.w[3];

				for (uint32 i = 0; i < midStride; i += 3) {
					const int v0 = (r0[i + 0] * w0 + r1[i + 0] * w1 + r2[i + 0] * w2 + r3[i + 0] * w3 + 2048) >> 12;
					const int v1 = (r0[i + 1] * w0 + r1[i + 1] * w1 + r2[i + 1] * w2 + r3[i + 1] * w3 + 2048) >> 12;
					const int v2 = (r0[i + 2] * w0 + r1[i + 2] * w1 + r2[i + 2] * w2 + r3[i + 2] * w3 + 2048) >> 12;
					dstRow[i + 0] = HQ_CLAMP_U8(v0);
					dstRow[i + 1] = HQ_CLAMP_U8(v1);
					dstRow[i + 2] = HQ_CLAMP_U8(v2);
				}
			}

			// Edge-directed diagonal anti-stairstepping refinement on 2x grid
			refineDiagonal2x(midW, midH);

			midRgbPtr = midBase;
		}

		// Stage 2: Halo-free CAS-lite sharpening at midW x midH, packed directly to 0x00RRGGBB
		_midPacked.resize((uint32)midW * (uint32)midH);
		uint32 *midPackedBase = _midPacked.begin();
		const uint32 midStride = (uint32)midW * 3;
		const bool doSharpen = (cubicUpscaled || dstW > midW || dstH > midH) && midW >= 3 && midH >= 3;
		const uint8 *casGain = getCasGainLut();

		for (int32 y = 0; y < midH; ++y) {
			const uint8 *rowC = midRgbPtr + (uint32)y * midStride;
			uint32 *outRow = midPackedBase + (uint32)y * (uint32)midW;
			if (!doSharpen || y == 0 || y + 1 == midH) {
				const uint8 *p = rowC;
				for (int32 x = 0; x < midW; ++x, p += 3) {
					outRow[x] = ((uint32)p[0] << 16) | ((uint32)p[1] << 8) | (uint32)p[2];
				}
				continue;
			}

			const uint8 *rowU = rowC - midStride;
			const uint8 *rowD = rowC + midStride;
			outRow[0] = ((uint32)rowC[0] << 16) | ((uint32)rowC[1] << 8) | (uint32)rowC[2];

			for (int32 x = 1; x + 1 < midW; ++x) {
				const uint32 off = (uint32)x * 3;
				const uint8 *e = rowC + off;
				const uint8 *t = rowU + off;
				const uint8 *b = rowD + off;
				const uint8 *l = e - 3;
				const uint8 *r = e + 3;

				const int ye = ((int)e[0] + ((int)e[1] << 1) + (int)e[2]) >> 2;
				const int yt = ((int)t[0] + ((int)t[1] << 1) + (int)t[2]) >> 2;
				const int yb = ((int)b[0] + ((int)b[1] << 1) + (int)b[2]) >> 2;
				const int yl = ((int)l[0] + ((int)l[1] << 1) + (int)l[2]) >> 2;
				const int yr = ((int)r[0] + ((int)r[1] << 1) + (int)r[2]) >> 2;

				int lMin = ye, lMax = ye;
				if (yt < lMin) lMin = yt; else if (yt > lMax) lMax = yt;
				if (yb < lMin) lMin = yb; else if (yb > lMax) lMax = yb;
				if (yl < lMin) lMin = yl; else if (yl > lMax) lMax = yl;
				if (yr < lMin) lMin = yr; else if (yr > lMax) lMax = yr;

				const int k = casGain[lMax - lMin];
				if (k == 0) {
					outRow[x] = ((uint32)e[0] << 16) | ((uint32)e[1] << 8) | (uint32)e[2];
					continue;
				}

				const int avgY = (yt + yb + yl + yr + 2) >> 2;
				int delta = ((ye - avgY) * k) >> 8;
				if (ye + delta < lMin)
					delta = lMin - ye;
				else if (ye + delta > lMax)
					delta = lMax - ye;

				const int nr = (int)e[0] + delta;
				const int ng = (int)e[1] + delta;
				const int nb = (int)e[2] + delta;
				outRow[x] = ((uint32)HQ_CLAMP_U8(nr) << 16) |
				            ((uint32)HQ_CLAMP_U8(ng) << 8) |
				            (uint32)HQ_CLAMP_U8(nb);
			}

			const uint8 *last = rowC + (uint32)(midW - 1) * 3;
			outRow[midW - 1] = ((uint32)last[0] << 16) | ((uint32)last[1] << 8) | (uint32)last[2];
		}
	}

	uint32 *midPackedBase = _midPacked.begin();

	// Stage 3: Ultra-fast L1-cached SWAR bilinear stretch (midW x midH -> dstW x dstH)
	const int dstBpp = dstFmt.bytesPerPixel;
	const bool fast32 = (dstBpp == 4 && dstFmt.rLoss == 0 && dstFmt.gLoss == 0 && dstFmt.bLoss == 0);
	const uint32 aMask = (dstFmt.aLoss < 8) ? ((0xFFu >> dstFmt.aLoss) << dstFmt.aShift) : 0u;
	const bool directXRGB = fast32 && (dstFmt.rShift == 16 && dstFmt.gShift == 8 && dstFmt.bShift == 0);
	const uint32 rS = dstFmt.rShift, gS = dstFmt.gShift, bS = dstFmt.bShift;

	if (dstW == midW && dstH == midH) {
		for (int32 y = 0; y < dstH; ++y) {
			const uint32 *srcRow = midPackedBase + (uint32)y * (uint32)midW;
			if (directXRGB) {
				uint32 *out = static_cast<uint32 *>(_hqFrame.getBasePtr(0, y));
				for (int32 x = 0; x < dstW; ++x)
					out[x] = srcRow[x] | aMask;
			} else if (fast32) {
				uint32 *out = static_cast<uint32 *>(_hqFrame.getBasePtr(0, y));
				for (int32 x = 0; x < dstW; ++x) {
					const uint32 px = srcRow[x];
					out[x] = (((px >> 16) & 0xFFu) << rS) | (((px >> 8) & 0xFFu) << gS) | ((px & 0xFFu) << bS) | aMask;
				}
			} else if (dstBpp == 2) {
				uint16 *out = static_cast<uint16 *>(_hqFrame.getBasePtr(0, y));
				for (int32 x = 0; x < dstW; ++x) {
					const uint32 px = srcRow[x];
					out[x] = (uint16)dstFmt.RGBToColor((px >> 16) & 0xFFu, (px >> 8) & 0xFFu, px & 0xFFu);
				}
			} else {
				for (int32 x = 0; x < dstW; ++x) {
					const uint32 px = srcRow[x];
					_hqFrame.setPixel(x, y, dstFmt.RGBToColor((px >> 16) & 0xFFu, (px >> 8) & 0xFFu, px & 0xFFu));
				}
			}
		}
		_hqFrameSerial = _frameSerial;
		return;
	}

	ensureBilinearTables(midW, midH, dstW, dstH);

	const int32 *bx0 = _bx0.begin();
	const int32 *bx1 = _bx1.begin();
	const uint32 *bwx = _bwx.begin();
	const int32 *by0 = _by0.begin();
	const int32 *by1 = _by1.begin();
	const uint32 *bwy = _bwy.begin();

	uint32 *row0 = _hRowBuf0.begin();
	uint32 *row1 = _hRowBuf1.begin();
	int32 curY0 = -1;
	int32 curY1 = -1;

	const uint32 rowAlpha = directXRGB ? aMask : 0u;
	auto fillHorizRow = [&](int32 sy, uint32 *dstRow) {
		const uint32 *srcRow = midPackedBase + (uint32)sy * (uint32)midW;
		for (int32 x = 0; x < dstW; ++x) {
			const uint32 wx = bwx[x];
			const uint32 iwx = 256u - wx;
			const uint32 p0 = srcRow[bx0[x]];
			const uint32 p1 = srcRow[bx1[x]];
			const uint32 rb = (((p0 & 0x00FF00FFu) * iwx + (p1 & 0x00FF00FFu) * wx) >> 8) & 0x00FF00FFu;
			const uint32 g  = (((p0 & 0x0000FF00u) * iwx + (p1 & 0x0000FF00u) * wx) >> 8) & 0x0000FF00u;
			dstRow[x] = rb | g | rowAlpha;
		}
	};

	for (int32 y = 0; y < dstH; ++y) {
		const int32 sy0 = by0[y];
		const int32 sy1 = by1[y];

		if (sy0 != curY0) {
			if (sy0 == curY1) {
				uint32 *tmpPtr = row0;
				row0 = row1;
				row1 = tmpPtr;
				curY0 = curY1;
				curY1 = -1;
			} else {
				fillHorizRow(sy0, row0);
				curY0 = sy0;
			}
		}

		const uint32 wy = bwy[y];
		const uint32 *rB = row0;
		if (sy1 != sy0 && wy != 0) {
			if (sy1 != curY1) {
				fillHorizRow(sy1, row1);
				curY1 = sy1;
			}
			rB = row1;
		}

		const uint32 iwy = 256u - wy;

		if (directXRGB) {
			uint32 *out = static_cast<uint32 *>(_hqFrame.getBasePtr(0, y));
			if (sy1 == sy0 || wy == 0) {
				memcpy(out, row0, (uint32)dstW * sizeof(uint32));
			} else if (wy == 256u) {
				memcpy(out, rB, (uint32)dstW * sizeof(uint32));
			} else {
				int32 x = 0;
				for (; x + 3 < dstW; x += 4) {
					const uint32 p0_0 = row0[x + 0], p1_0 = rB[x + 0];
					const uint32 p0_1 = row0[x + 1], p1_1 = rB[x + 1];
					const uint32 p0_2 = row0[x + 2], p1_2 = rB[x + 2];
					const uint32 p0_3 = row0[x + 3], p1_3 = rB[x + 3];
					out[x + 0] = ((((p0_0 & 0x00FF00FFu) * iwy + (p1_0 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu) |
					             ((((p0_0 & 0x0000FF00u) * iwy + (p1_0 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u) | aMask;
					out[x + 1] = ((((p0_1 & 0x00FF00FFu) * iwy + (p1_1 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu) |
					             ((((p0_1 & 0x0000FF00u) * iwy + (p1_1 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u) | aMask;
					out[x + 2] = ((((p0_2 & 0x00FF00FFu) * iwy + (p1_2 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu) |
					             ((((p0_2 & 0x0000FF00u) * iwy + (p1_2 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u) | aMask;
					out[x + 3] = ((((p0_3 & 0x00FF00FFu) * iwy + (p1_3 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu) |
					             ((((p0_3 & 0x0000FF00u) * iwy + (p1_3 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u) | aMask;
				}
				for (; x < dstW; ++x) {
					const uint32 p0 = row0[x];
					const uint32 p1 = rB[x];
					const uint32 rb = (((p0 & 0x00FF00FFu) * iwy + (p1 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu;
					const uint32 g  = (((p0 & 0x0000FF00u) * iwy + (p1 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u;
					out[x] = rb | g | aMask;
				}
			}
		} else if (fast32) {
			uint32 *out = static_cast<uint32 *>(_hqFrame.getBasePtr(0, y));
			int32 x = 0;
			for (; x + 3 < dstW; x += 4) {
				const uint32 p0_0 = row0[x + 0], p1_0 = rB[x + 0];
				const uint32 p0_1 = row0[x + 1], p1_1 = rB[x + 1];
				const uint32 p0_2 = row0[x + 2], p1_2 = rB[x + 2];
				const uint32 p0_3 = row0[x + 3], p1_3 = rB[x + 3];
				const uint32 rb0 = (((p0_0 & 0x00FF00FFu) * iwy + (p1_0 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu;
				const uint32 g0  = (((p0_0 & 0x0000FF00u) * iwy + (p1_0 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u;
				out[x + 0] = ((rb0 >> 16) << rS) | ((g0 >> 8) << gS) | ((rb0 & 0xFFu) << bS) | aMask;
				const uint32 rb1 = (((p0_1 & 0x00FF00FFu) * iwy + (p1_1 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu;
				const uint32 g1  = (((p0_1 & 0x0000FF00u) * iwy + (p1_1 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u;
				out[x + 1] = ((rb1 >> 16) << rS) | ((g1 >> 8) << gS) | ((rb1 & 0xFFu) << bS) | aMask;
				const uint32 rb2 = (((p0_2 & 0x00FF00FFu) * iwy + (p1_2 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu;
				const uint32 g2  = (((p0_2 & 0x0000FF00u) * iwy + (p1_2 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u;
				out[x + 2] = ((rb2 >> 16) << rS) | ((g2 >> 8) << gS) | ((rb2 & 0xFFu) << bS) | aMask;
				const uint32 rb3 = (((p0_3 & 0x00FF00FFu) * iwy + (p1_3 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu;
				const uint32 g3  = (((p0_3 & 0x0000FF00u) * iwy + (p1_3 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u;
				out[x + 3] = ((rb3 >> 16) << rS) | ((g3 >> 8) << gS) | ((rb3 & 0xFFu) << bS) | aMask;
			}
			for (; x < dstW; ++x) {
				const uint32 p0 = row0[x];
				const uint32 p1 = rB[x];
				const uint32 rb = (((p0 & 0x00FF00FFu) * iwy + (p1 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu;
				const uint32 g  = (((p0 & 0x0000FF00u) * iwy + (p1 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u;
				out[x] = ((rb >> 16) << rS) | ((g >> 8) << gS) | ((rb & 0xFFu) << bS) | aMask;
			}
		} else if (dstBpp == 2) {
			uint16 *out = static_cast<uint16 *>(_hqFrame.getBasePtr(0, y));
			for (int32 x = 0; x < dstW; ++x) {
				const uint32 p0 = row0[x];
				const uint32 p1 = rB[x];
				const uint32 rb = (((p0 & 0x00FF00FFu) * iwy + (p1 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu;
				const uint32 g  = (((p0 & 0x0000FF00u) * iwy + (p1 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u;
				out[x] = (uint16)dstFmt.RGBToColor((rb >> 16) & 0xFFu, (g >> 8) & 0xFFu, rb & 0xFFu);
			}
		} else {
			for (int32 x = 0; x < dstW; ++x) {
				const uint32 p0 = row0[x];
				const uint32 p1 = rB[x];
				const uint32 rb = (((p0 & 0x00FF00FFu) * iwy + (p1 & 0x00FF00FFu) * wy) >> 8) & 0x00FF00FFu;
				const uint32 g  = (((p0 & 0x0000FF00u) * iwy + (p1 & 0x0000FF00u) * wy) >> 8) & 0x0000FF00u;
				_hqFrame.setPixel(x, y, dstFmt.RGBToColor((rb >> 16) & 0xFFu, (g >> 8) & 0xFFu, rb & 0xFFu));
			}
		}
	}

	_hqFrameSerial = _frameSerial;
}

void AVIPlayer::blitHqFrameClipped(RenderSurface *surf, int32 dx, int32 dy) {
	if (_hqFrame.w <= 0 || _hqFrame.h <= 0)
		return;

	Common::Rect32 clip32 = surf->getClippingRect();
	Common::Rect32 dstRect(dx, dy, dx + _hqFrame.w, dy + _hqFrame.h);
	dstRect.clip(clip32);
	if (dstRect.isEmpty())
		return;

	Common::Rect srcRect(dstRect.left - dx, dstRect.top - dy,
	                     dstRect.right - dx, dstRect.bottom - dy);
	surf->Blit(_hqFrame, srcRect, dstRect.left, dstRect.top);
}

void AVIPlayer::paint(RenderSurface *surf, int /*lerp*/) {
	if (_decoder->endOfVideo()) {
		_playing = false;
		return;
	}
	if (_decoder->needsUpdate())
	{
		const Graphics::Surface *frame = _decoder->decodeNextFrame();
		if (!frame || _decoder->getCurFrame() < 0) {
			// Some sort of decoding error?
			_playing = false;
			return;
		}
		if (frame->format.bytesPerPixel == 1) {
			const byte *pal;
			if (_overridePal)
				pal = _overridePal;
			else
				pal = _decoder->getPalette();

			_currentFrame.setPalette(pal, 0, 256);
		}
		extractSourceRgb(frame);
		if (_srcW <= 320 && _srcH <= 240)
			applyTemporalDenoise(_decoder->getCurFrame());
		Ultima8Engine *decodeEng = Ultima8Engine::get_instance();
		const bool wantClassic = !(decodeEng && decodeEng->isHqMovies());
		if (wantClassic && _doubleSize) {
			assert(_currentFrame.w == frame->w * 2 && _currentFrame.h == frame->h * 2);
			const int bpp = frame->format.bytesPerPixel;
			if (bpp == 2) {
				for (int y = 0; y < frame->h; y++) {
					const uint16 *srcPixel = reinterpret_cast<const uint16 *>(static_cast<const uint8 *>(frame->getPixels()) + frame->pitch * y);
					uint16 *dstPixels = reinterpret_cast<uint16 *>(static_cast<uint8 *>(_currentFrame.getPixels()) + _currentFrame.pitch * y * 2);
					for (int x = 0; x < frame->w; x++) {
						const uint16 v = srcPixel[x];
						dstPixels[x * 2] = v;
						dstPixels[x * 2 + 1] = v;
					}
				}
			} else if (bpp == 1) {
				for (int y = 0; y < frame->h; y++) {
					const uint8 *srcPixel = static_cast<const uint8 *>(frame->getPixels()) + frame->pitch * y;
					uint8 *dstPixels = static_cast<uint8 *>(_currentFrame.getPixels()) + _currentFrame.pitch * y * 2;
					for (int x = 0; x < frame->w; x++) {
						const uint8 v = srcPixel[x];
						dstPixels[x * 2] = v;
						dstPixels[x * 2 + 1] = v;
					}
				}
			} else if (bpp == 4) {
				for (int y = 0; y < frame->h; y++) {
					const uint32 *srcPixel = reinterpret_cast<const uint32 *>(static_cast<const uint8 *>(frame->getPixels()) + frame->pitch * y);
					uint32 *dstPixels = reinterpret_cast<uint32 *>(static_cast<uint8 *>(_currentFrame.getPixels()) + _currentFrame.pitch * y * 2);
					for (int x = 0; x < frame->w; x++) {
						const uint32 v = srcPixel[x];
						dstPixels[x * 2] = v;
						dstPixels[x * 2 + 1] = v;
					}
				}
			} else {
				for (int y = 0; y < frame->h; y++) {
					const uint8 *srcPixel = static_cast<const uint8 *>(frame->getPixels()) + frame->pitch * y;
					uint8 *dstPixels = static_cast<uint8 *>(_currentFrame.getPixels()) + _currentFrame.pitch * y * 2;
					for (int x = 0; x < frame->w; x++) {
						for (int i = 0; i < bpp; i++) {
							dstPixels[x * 2 * bpp + i] = *srcPixel;
							dstPixels[x * 2 * bpp + i + bpp] = *srcPixel;
							srcPixel++;
						}
					}
				}
			}
		} else if (wantClassic) {
			_currentFrame.blitFrom(*frame);
		}
	}

	uint32 color = TEX32_PACK_RGB(0, 0, 0);
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (engine && engine->isHqMovies()) {
		// Compute target rect in game space (scales proportionally when usehighres=true
		// expands a 640x480 cutscene container to fill screen height, e.g. 960x720).
		int32 gx = (int32)_xoff;
		int32 gy = (int32)_yoff;
		int32 gw = _currentFrame.w;
		int32 gh = _currentFrame.h;
		if (_width > 640 && _height > 480) {
			gw = (int32)(((int64)_currentFrame.w * _width + 320) / 640);
			gh = (int32)(((int64)_currentFrame.h * _height + 240) / 480);
			gx = ((int32)_width - gw) / 2;
			gy = ((int32)_height - gh) / 2;
		}
		surf->fill32(color, gx, gy, gw, gh);
		// When the high-res composited layer is active, paintComposited() renders
		// the full window-resolution enhanced video directly onto _hdScreen.
		// Otherwise, render the enhanced (de-scanlined) frame onto _screen here.
		if (!engine->isHDText() && _hasDecodedFrame) {
			ensureHqFrame(gw, gh, surf->getRawSurface()->format);
			blitHqFrameClipped(surf, gx, gy);
		}
		return;
	}

	surf->fill32(color, _xoff, _yoff, _currentFrame.w, _currentFrame.h);
	Common::Rect srcRect(_currentFrame.w, _currentFrame.h);
	surf->Blit(_currentFrame, srcRect, _xoff, _yoff);
}

void AVIPlayer::paintComposited(RenderSurface *surf, int32 x, int32 y, int32 sx, int32 sy) {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine || !engine->isHqMovies() || !_hasDecodedFrame || !_playing)
		return;

	int32 gx = (int32)_xoff;
	int32 gy = (int32)_yoff;
	int32 gw = _currentFrame.w;
	int32 gh = _currentFrame.h;
	if (_width > 640 && _height > 480) {
		gw = (int32)(((int64)_currentFrame.w * _width + 320) / 640);
		gh = (int32)(((int64)_currentFrame.h * _height + 240) / 480);
		gx = ((int32)_width - gw) / 2;
		gy = ((int32)_height - gh) / 2;
	}

	const int32 dx0 = x + scaleCoord16(gx, sx);
	const int32 dy0 = y + scaleCoord16(gy, sy);
	const int32 dx1 = x + scaleCoord16(gx + gw, sx);
	const int32 dy1 = y + scaleCoord16(gy + gh, sy);
	const int32 dstW = dx1 - dx0;
	const int32 dstH = dy1 - dy0;
	if (dstW <= 0 || dstH <= 0)
		return;

	ensureHqFrame(dstW, dstH, surf->getRawSurface()->format);
	blitHqFrameClipped(surf, dx0, dy0);
}

void AVIPlayer::run() {
	if (_decoder->endOfVideo()) {
		_playing = false;
	}
}

int AVIPlayer::getFrameNo() const {
	return _decoder->getCurFrame();
}

void AVIPlayer::setOffset(int xoff, int yoff) {
	_xoff = xoff;
	_yoff = yoff;
}

} // End of namespace Ultima8
} // End of namespace Ultima
