/*
**	Command & Conquer Generals(tm)
**	Copyright 2026 The Generals Ubuntu Touch port contributors
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// TheSuperHackers @feature ubuntu-touch 05/12/2026 Present transform for phones: rotation and scale.
//
// A phone shell can hand a Wayland client a portrait window while the game UI is landscape (Lomiri
// does so when the phone is held upright or the rotation lock is on), and it may rotate that window
// to landscape at any time when the phone is turned. Phone GPUs also cannot fill a 2340x1080 screen
// every frame. With a present transform the game sees a "logical" landscape window (rotated and/or
// smaller than the physical one), renders into a target of that size, and the renderer's final
// present pass draws it rotated and stretched into the physical swapchain. Input coordinates go
// through the same mapping in reverse.
//
//   GGC_ROTATE=auto      rotate by 90 degrees only while the window is portrait (follows the shell)
//   GGC_ROTATE=auto270   the same, rotating the other way
//   GGC_ROTATE=90        always: top of the picture along the window's left edge
//   GGC_ROTATE=270       always: top of the picture along the window's right edge
//   GGC_RENDER_SCALE=f   logical size = physical size * f, 0.25 <= f < 1 (e.g. 0.6667)
//
// The rotation depends on the current physical window size, so every query takes it. A portrait
// window and the same window turned to landscape give the same logical size, so the game resolution
// does not change when the shell rotates the window; only the present pass and the input mapping do.
//
// Header-only so the renderer backend, the display and the SDL3 platform layer can use it without a
// new link dependency.
//
// The platform layer has to send its input through the same transform: the SDL3 layers of both games
// do (mouse mapping, touch controls).

#pragma once

#include <cstdlib>
#include <cstring>

namespace GgcPresentRotation
{
	enum
	{
		MODE_OFF = 0,
		MODE_AUTO_90 = -1,
		MODE_AUTO_270 = -2
	};

	/// Configured mode: MODE_OFF, a fixed 90 / 270, or MODE_AUTO_90 / MODE_AUTO_270.
	inline int Mode()
	{
		static int s_mode = 1; // 1 = not read yet
		if (s_mode == 1)
		{
			const char *value = std::getenv("GGC_ROTATE");
			if (value == nullptr || value[0] == '\0')
			{
				s_mode = MODE_OFF;
			}
			else if (std::strcmp(value, "auto") == 0 || std::strcmp(value, "auto90") == 0)
			{
				s_mode = MODE_AUTO_90;
			}
			else if (std::strcmp(value, "auto270") == 0)
			{
				s_mode = MODE_AUTO_270;
			}
			else
			{
				const int requested = std::atoi(value);
				s_mode = (requested == 90 || requested == 270) ? requested : MODE_OFF;
			}
		}
		return s_mode;
	}

	/// Rotation (0, 90 or 270) for a physical window of the given size.
	inline int GetFor(int physicalW, int physicalH)
	{
		const int mode = Mode();
		if (mode == MODE_AUTO_90)
		{
			return (physicalH > physicalW) ? 90 : 0;
		}
		if (mode == MODE_AUTO_270)
		{
			return (physicalH > physicalW) ? 270 : 0;
		}
		return mode;
	}

	inline float Scale()
	{
		static float s_scale = -1.0f;
		if (s_scale < 0.0f)
		{
			const char *value = std::getenv("GGC_RENDER_SCALE");
			const float requested = value != nullptr ? static_cast<float>(std::atof(value)) : 1.0f;
			s_scale = (requested >= 0.25f && requested < 0.999f) ? requested : 1.0f;
		}
		return s_scale;
	}

	/// Any present transform (a rotation that is or may become active, or a scale) needs the
	/// intermediate present target.
	inline bool Active()
	{
		return Mode() != MODE_OFF || Scale() < 1.0f;
	}

	/// Physical window size -> the size the game renders and lays out at.
	inline void LogicalSize(int physicalW, int physicalH, int &logicalW, int &logicalH)
	{
		if (physicalW <= 0 || physicalH <= 0)
		{
			// No window (yet): keep "no size" what it is, callers test for a positive size.
			logicalW = 0;
			logicalH = 0;
			return;
		}
		const bool rotated = GetFor(physicalW, physicalH) != 0;
		const int w = rotated ? physicalH : physicalW;
		const int h = rotated ? physicalW : physicalH;
		const float s = Scale();
		logicalW = (s < 1.0f) ? static_cast<int>(static_cast<float>(w) * s + 0.5f) : w;
		logicalH = (s < 1.0f) ? static_cast<int>(static_cast<float>(h) * s + 0.5f) : h;
		if (logicalW < 1) { logicalW = 1; }
		if (logicalH < 1) { logicalH = 1; }
	}

	/// Picture shift. The on-screen keyboard of a phone covers the lower part of the screen; while the
	/// player types into a field down there, the whole picture is drawn moved up by this many logical
	/// pixels. The platform layer sets it, the present pass draws it and the input mapping below takes
	/// it into account. It needs the present pass, so it stays 0 without a present transform.
	inline float &ShiftStorage()
	{
		static float s_shift = 0.0f;
		return s_shift;
	}

	inline float Shift()
	{
		return ShiftStorage();
	}

	inline void SetShift(float logicalPixels)
	{
		ShiftStorage() = (Active() && logicalPixels > 0.0f) ? logicalPixels : 0.0f;
	}

	/// Point in the physical window -> point in the logical (game) window.
	inline void ToLogical(float px, float py, float physicalW, float physicalH, float &lx, float &ly)
	{
		const int pw = static_cast<int>(physicalW);
		const int ph = static_cast<int>(physicalH);
		float rx = px;
		float ry = py;
		float rw = physicalW;
		float rh = physicalH;
		switch (GetFor(pw, ph))
		{
		case 90:  rx = physicalH - py; ry = px; rw = physicalH; rh = physicalW; break;
		case 270: rx = py; ry = physicalW - px; rw = physicalH; rh = physicalW; break;
		default: break;
		}
		int lw = 0;
		int lh = 0;
		LogicalSize(pw, ph, lw, lh);
		lx = (rw > 0.0f) ? rx * static_cast<float>(lw) / rw : rx;
		ly = (rh > 0.0f) ? ry * static_cast<float>(lh) / rh : ry;
		ly += Shift();
	}

	/// Point in the logical (game) window -> point in the physical window.
	inline void ToPhysical(float lx, float ly, float physicalW, float physicalH, float &px, float &py)
	{
		const int pw = static_cast<int>(physicalW);
		const int ph = static_cast<int>(physicalH);
		const int rotation = GetFor(pw, ph);
		int lw = 0;
		int lh = 0;
		LogicalSize(pw, ph, lw, lh);
		const float rw = (rotation != 0) ? physicalH : physicalW;
		const float rh = (rotation != 0) ? physicalW : physicalH;
		const float shifted = ly - Shift();
		const float rx = (lw > 0) ? lx * rw / static_cast<float>(lw) : lx;
		const float ry = (lh > 0) ? shifted * rh / static_cast<float>(lh) : shifted;
		switch (rotation)
		{
		case 90:  px = ry; py = physicalH - rx; break;
		case 270: px = physicalW - ry; py = rx; break;
		default:  px = rx; py = ry; break;
		}
	}

	/// Relative motion in the physical window -> relative motion in the logical window.
	inline void DeltaToLogical(float dx, float dy, float physicalW, float physicalH, float &ldx, float &ldy)
	{
		float rx = dx;
		float ry = dy;
		switch (GetFor(static_cast<int>(physicalW), static_cast<int>(physicalH)))
		{
		case 90:  rx = -dy; ry = dx; break;
		case 270: rx = dy; ry = -dx; break;
		default: break;
		}
		ldx = rx * Scale();
		ldy = ry * Scale();
	}
}
