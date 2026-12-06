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

// TheSuperHackers @feature ubuntu-touch 05/12/2026 Touchscreen controls, see SDL3TouchControls.h.

#if defined(SAGE_USE_SDL3)

#include <windows.h>

#include "SDL3Device/GameClient/SDL3TouchControls.h"
#include "SDL3Device/GameClient/SDL3Mouse.h"
#include "SDL3Device/GameClient/SDL3ScreenKeyboard.h"
#include "WW3D2/PresentRotation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "WW3D2/Renderer.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/OptionPreferences.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Shell.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"

extern SDL_Window *TheSDL3Window;

SDL3TouchControls TheSDL3TouchControls;

namespace
{
	// Thresholds in window points. Phone screens are dense, so the tap slop is generous.
	const float kTapSlop = 28.0f;            ///< movement before a press turns into a drag
	const Uint64 kLongPressMs = 550;         ///< hold time for a right click
	const Uint64 kDoubleTapMs = 400;         ///< max gap between taps of a double click
	const float kDoubleTapSlop = 60.0f;      ///< max distance between taps of a double click
	const float kPinchStep = 48.0f;          ///< finger distance change per zoom (wheel) notch
	const Uint64 kTwoFingerTapMs = 350;      ///< max duration of a two-finger tap (right click)
	const float kListScrollStep = 40.0f;     ///< two-finger travel per list scroll (wheel) notch, display pixels
	const float kEdgeParkMargin = 8.0f;      ///< where the cursor rests after a touch, display pixels from the screen edge
	// Glide after a fast two-finger swipe. Speeds are in window long sides per second.
	const float kGlideGain = 1.5f;           ///< glide speed relative to the swipe at release
	const float kGlideTimeMs = 380.0f;       ///< time constant of the exponential slow-down
	const float kGlideMinSpeed = 0.20f;      ///< slowest swipe that glides
	const float kGlideMaxSpeed = 6.0f;       ///< fastest glide
	const float kGlideStopSpeed = 0.04f;     ///< the glide ends below this speed
	const float kGlideCarry = 0.6f;          ///< share of a running glide that a new swipe the same way adds on
	const Uint64 kGlideSampleMs = 100;       ///< the swipe speed is measured over its last moments
	const Uint64 kGlideStaleMs = 70;         ///< fingers that rested this long before lifting do not glide
	// Twist to turn the camera.
	const float kRotateThreshold = 0.22f;    ///< twist (radians) before the camera starts to turn
	const float kRotateMinDistance = 110.0f; ///< fingers closer than this give no usable direction
	const float kRotateSnap = 0.17f;         ///< a camera left this close to the default angle goes back to it
	const float kPi = 3.14159265f;

	// Camera options of the touch controls, see SDL3TouchControls.h.
	struct TouchSettings
	{
		bool loaded;
		bool inertia;
		bool rotate;
		float panSpeed;
	};
	TouchSettings s_settings = { false, true, false, 1.0f };

	const TouchSettings &Settings()
	{
		if (!s_settings.loaded)
		{
			s_settings.loaded = true;
			s_settings.inertia = true;
			s_settings.rotate = false;
			s_settings.panSpeed = 1.0f;
			if (TheGlobalData != nullptr)
			{
				OptionPreferences prefs;
				s_settings.inertia = prefs.getBool("TouchCameraInertia", TRUE) != FALSE;
				s_settings.rotate = prefs.getBool("TouchCameraRotate", FALSE) != FALSE;
				s_settings.panSpeed = static_cast<float>(prefs.getInt("TouchPanSpeed", 100)) / 100.0f;
			}
			const char *value = std::getenv("GGC_TOUCH_INERTIA");
			if (value != nullptr && value[0] != 0)
			{
				s_settings.inertia = std::atoi(value) != 0;
			}
			value = std::getenv("GGC_TOUCH_ROTATE");
			if (value != nullptr && value[0] != 0)
			{
				s_settings.rotate = std::atoi(value) != 0;
			}
			value = std::getenv("GGC_TOUCH_PAN_SPEED");
			if (value != nullptr && value[0] != 0)
			{
				s_settings.panSpeed = static_cast<float>(std::atof(value));
			}
			if (!(s_settings.panSpeed >= 0.5f))
			{
				s_settings.panSpeed = 0.5f;
			}
			if (s_settings.panSpeed > 4.0f)
			{
				s_settings.panSpeed = 4.0f;
			}
			std::fprintf(stderr, "[ggc] touch camera: glide %s, pan speed %.0f%%, twist to rotate %s\n",
				s_settings.inertia ? "on" : "off", s_settings.panSpeed * 100.0f, s_settings.rotate ? "on" : "off");
		}
		return s_settings;
	}

	float WrapAngle(float angle)
	{
		while (angle > kPi)
		{
			angle -= 2.0f * kPi;
		}
		while (angle < -kPi)
		{
			angle += 2.0f * kPi;
		}
		return angle;
	}

	float WindowLongSide()
	{
		int width = 0;
		int height = 0;
		if (TheSDL3Window != nullptr)
		{
			SDL_GetWindowSize(TheSDL3Window, &width, &height);
		}
		const int longSide = (width > height) ? width : height;
		return (longSide > 0) ? static_cast<float>(longSide) : 1000.0f;
	}

	// Event time in milliseconds on the SDL_GetTicks() clock. Gestures are timed by when the finger
	// moved, not by when the frame got around to the event: after a long frame several queued touches
	// are handled in one go, and two separate taps must not turn into a double click.
	Uint64 TouchEventMs(const SDL_TouchFingerEvent &event)
	{
		const Uint64 now = SDL_GetTicks();
		if (event.timestamp == 0)
		{
			return now;
		}
		// Never ahead of the clock (the long-press timer subtracts from it), and not absurdly behind:
		// a stamp like that is on some other time base, not an old event.
		const Uint64 stamp = SDL_NS_TO_MS(event.timestamp);
		return (stamp > now || now - stamp > 5000) ? now : stamp;
	}

	float TouchDistance(float ax, float ay, float bx, float by)
	{
		const float dx = ax - bx;
		const float dy = ay - by;
		return std::sqrt(dx * dx + dy * dy);
	}

	// Scripted touch input for testing without a finger on the glass (GGC_TOUCH_SCRIPT=file).
	// Each line: <ms since the first frame> <down|move|up> <finger> <x> <y>, with x and y
	// normalized to the window (0..1, the physical window: portrait on a phone). '#' starts a comment.
	// Script-only pseudo event: resize the window (simulates the shell rotating it).
	const Uint32 kScriptResize = 0x7fff0001u;

	struct ScriptedTouch
	{
		Uint64 timeMs;
		Uint32 type;
		SDL_FingerID finger;
		float x;
		float y;
	};

	std::vector<ScriptedTouch> s_script;
	size_t s_scriptNext = 0;
	Uint64 s_scriptStart = 0;
	bool s_scriptLoaded = false;

	bool TouchDebug()
	{
		static int s_debug = -1;
		if (s_debug < 0)
		{
			const char *value = std::getenv("GGC_TOUCH_DEBUG");
			s_debug = (value != nullptr && std::atoi(value) != 0) ? 1 : 0;
		}
		return s_debug != 0;
	}

	// One script line -> queued event. Times are offset by baseMs: 0 for a script file, the moment
	// the line was read for the live feed.
	bool QueueTouchLine(const char *line, Uint64 baseMs)
	{
		unsigned long long timeMs = 0;
		char kind[16] = { 0 };
		unsigned long long finger = 0;
		float x = 0.0f;
		float y = 0.0f;
		if (line[0] == '#' || std::sscanf(line, "%llu %15s %llu %f %f", &timeMs, kind, &finger, &x, &y) != 5)
		{
			return false;
		}
		ScriptedTouch touch;
		touch.timeMs = baseMs + timeMs;
		touch.finger = static_cast<SDL_FingerID>(finger + 1);
		touch.x = x;
		touch.y = y;
		if (std::strcmp(kind, "down") == 0) touch.type = SDL_EVENT_FINGER_DOWN;
		else if (std::strcmp(kind, "resize") == 0) touch.type = kScriptResize; // x, y = new window size
		else if (std::strcmp(kind, "move") == 0) touch.type = SDL_EVENT_FINGER_MOTION;
		else if (std::strcmp(kind, "up") == 0) touch.type = SDL_EVENT_FINGER_UP;
		else return false;
		s_script.push_back(touch);
		return true;
	}

	void LoadTouchScript()
	{
		s_scriptLoaded = true;
		s_scriptStart = SDL_GetTicks();
		const char *path = std::getenv("GGC_TOUCH_SCRIPT");
		if (path == nullptr || path[0] == '\0')
		{
			return;
		}
		FILE *file = std::fopen(path, "r");
		if (file == nullptr)
		{
			std::fprintf(stderr, "[ggc] touch script '%s' cannot be opened\n", path);
			return;
		}
		char line[256];
		while (std::fgets(line, sizeof(line), file) != nullptr)
		{
			QueueTouchLine(line, 0);
		}
		std::fclose(file);
		std::fprintf(stderr, "[ggc] touch script '%s': %u events\n", path, static_cast<unsigned>(s_script.size()));
	}

	// The shell menu is on screen and reacts to input: its open animation and the button
	// transitions are over. Taps sent before that are swallowed, which made scripted runs miss
	// their first button every now and then.
	bool ShellMenuTakesInput()
	{
		if (TheShell == nullptr || !TheShell->isShellActive() || TheShell->top() == nullptr)
		{
			return false;
		}
		if (TheGameLogic != nullptr && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())
		{
			return false;
		}
		if (TheGlobalData != nullptr && TheGlobalData->m_shellMapOn && TheGameLogic != nullptr
			&& (!TheGameLogic->isInShellGame() || TheGameLogic->isLoadingMap()))
		{
			return false; // the battle behind the main menu is not up yet
		}
		return TheShell->isAnimFinished() && (TheTransitionHandler == nullptr || TheTransitionHandler->isFinished());
	}

	// Live feed for interactive testing (GGC_TOUCH_LIVE=file). Lines appended to the file while the
	// game runs are picked up a few times per second; event times are relative to the moment a line
	// is read. A "shot <path>" line requests a screenshot of the next frame into <path>; a
	// "ready <path>" line makes the game create <path> once the shell menu takes input; an "active"
	// line tells the game its window is in front (a test window opened behind the user's own windows
	// never gets the focus, and the game then refuses to open its in-game menu). The file is
	// append-only: to start over, empty it and wait for a poll before writing again (a rewrite that
	// ends up longer than what was already read is taken for an append and its start is skipped).
	void PollLiveTouchFile(Uint64 elapsed)
	{
		static const char *s_livePath = std::getenv("GGC_TOUCH_LIVE");
		static long s_liveOffset = 0;
		static unsigned s_pollCounter = 0;
		static std::string s_pending;
		static std::string s_readyPath;
		static unsigned s_readyStreak = 0;
		if (s_livePath == nullptr || s_livePath[0] == '\0' || (s_pollCounter++ % 6) != 0)
		{
			return;
		}
		// The menu must have been idle for about three seconds of rendered frames (this code runs on
		// every sixth poll): right after start-up the shell is "finished" for a moment before the map
		// behind the menu loads and the buttons animate in.
		s_readyStreak = ShellMenuTakesInput() ? s_readyStreak + 1 : 0;
		if (!s_readyPath.empty() && s_readyStreak >= 15)
		{
			FILE *ready = std::fopen(s_readyPath.c_str(), "w");
			if (ready != nullptr)
			{
				std::fputs("ready", ready);
				std::fclose(ready);
			}
			std::fprintf(stderr, "[ggc] live: menu ready -> %s\n", s_readyPath.c_str());
			s_readyPath.clear();
		}
		FILE *file = std::fopen(s_livePath, "r");
		if (file == nullptr)
		{
			return;
		}
		if (std::fseek(file, 0, SEEK_END) == 0)
		{
			const long size = std::ftell(file);
			if (size < s_liveOffset)
			{
				// The file was truncated: start over.
				s_liveOffset = 0;
				s_pending.clear();
			}
			if (size > s_liveOffset && std::fseek(file, s_liveOffset, SEEK_SET) == 0)
			{
				char buffer[4096];
				size_t count = 0;
				while ((count = std::fread(buffer, 1, sizeof(buffer), file)) > 0)
				{
					s_pending.append(buffer, count);
					s_liveOffset += static_cast<long>(count);
				}
			}
		}
		std::fclose(file);

		size_t queued = 0;
		size_t lineEnd = 0;
		while ((lineEnd = s_pending.find('\n')) != std::string::npos)
		{
			std::string line = s_pending.substr(0, lineEnd);
			s_pending.erase(0, lineEnd + 1);
			while (!line.empty() && (line[line.size() - 1] == '\r' || line[line.size() - 1] == ' '))
			{
				line.erase(line.size() - 1);
			}
			if (line.compare(0, 6, "ready ") == 0)
			{
				s_readyPath = line.substr(6);
			}
			else if (line == "active")
			{
				if (TheGameEngine != nullptr)
				{
					TheGameEngine->setIsActive(TRUE);
				}
				std::fprintf(stderr, "[ggc] live: window treated as active\n");
			}
			else if (line.compare(0, 5, "shot ") == 0)
			{
				std::fprintf(stderr, "[ggc] live: screenshot %s\n", line.c_str() + 5);
				Renderer::Request_Native_Screen_Shot(line.c_str() + 5);
			}
			else if (QueueTouchLine(line.c_str(), elapsed))
			{
				++queued;
			}
		}
		if (queued > 0)
		{
			std::stable_sort(s_script.begin() + s_scriptNext, s_script.end(),
				[](const ScriptedTouch &a, const ScriptedTouch &b) { return a.timeMs < b.timeMs; });
		}
	}
}

SDL3TouchControls::SDL3TouchControls()
	: m_mode(MODE_IDLE)
	, m_startX(0.0f)
	, m_startY(0.0f)
	, m_startTicks(0)
	, m_lastX(0.0f)
	, m_lastY(0.0f)
	, m_pinchDistance(0.0f)
	, m_twoStartX(0.0f)
	, m_twoStartY(0.0f)
	, m_twoStartDistance(0.0f)
	, m_twoStartTicks(0)
	, m_twoMoved(false)
	, m_twoOverList(false)
	, m_panPlaneZ(0.0f)
	, m_panSampleCount(0)
	, m_glideActive(false)
	, m_glideVelX(0.0f)
	, m_glideVelY(0.0f)
	, m_glideStopSpeed(0.0f)
	, m_glideTicks(0)
	, m_carryVelX(0.0f)
	, m_carryVelY(0.0f)
	, m_swallowTap(false)
	, m_twoStartAngle(0.0f)
	, m_rotating(false)
	, m_rotateViewAngle(0.0f)
	, m_rotateTwist(0.0f)
	, m_lastTwoTapTicks(0)
	, m_panLastX(0.0f)
	, m_panLastY(0.0f)
	, m_scrollAccumulated(0.0f)
	, m_lastTapTicks(0)
	, m_lastTapX(0.0f)
	, m_lastTapY(0.0f)
	, m_configured(false)
{
	std::memset(m_fingers, 0, sizeof(m_fingers));
	std::memset(m_panSamples, 0, sizeof(m_panSamples));
}

// The Options menu calls this after it saved the touch camera options.
void GgcTouchSettingsChanged()
{
	s_settings.loaded = false;
}

bool SDL3TouchControls::IsEnabled()
{
	static int s_enabled = -1;
	if (s_enabled < 0)
	{
		const char *value = std::getenv("GGC_TOUCH_CONTROLS");
		if (value != nullptr && value[0] != '\0')
		{
			s_enabled = (std::atoi(value) != 0) ? 1 : 0;
		}
		else
		{
			s_enabled = GgcPresentRotation::Active() ? 1 : 0;
		}
	}
	return s_enabled != 0;
}

void SDL3TouchControls::configure()
{
	if (m_configured)
	{
		return;
	}
	m_configured = true;
	if (IsEnabled())
	{
		// Our gestures replace SDL's touch-to-mouse emulation; keep real mice untouched.
		SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
	}
}

void SDL3TouchControls::reset()
{
	m_mode = MODE_IDLE;
	m_twoMoved = false;
	m_twoOverList = false;
	m_rotating = false;
	m_swallowTap = false;
	m_scrollAccumulated = 0.0f;
	std::memset(m_fingers, 0, sizeof(m_fingers));
}

bool SDL3TouchControls::toWindowPoint(const SDL_TouchFingerEvent &event, float *x, float *y) const
{
	if (TheSDL3Window == nullptr)
	{
		return false;
	}
	int width = 0;
	int height = 0;
	SDL_GetWindowSize(TheSDL3Window, &width, &height);
	if (width <= 0 || height <= 0)
	{
		return false;
	}
	// Finger coordinates are normalized to the window; the mouse path expects window points.
	*x = event.x * static_cast<float>(width);
	*y = event.y * static_cast<float>(height);
	return true;
}

// Window point -> game display pixel, the same mapping SDL3Mouse applies to pointer events.
bool SDL3TouchControls::toDisplayPixel(float windowX, float windowY, float *pixelX, float *pixelY) const
{
	if (TheSDL3Window == nullptr || TheDisplay == nullptr)
	{
		return false;
	}
	int width = 0;
	int height = 0;
	SDL_GetWindowSize(TheSDL3Window, &width, &height);
	if (width <= 0 || height <= 0)
	{
		return false;
	}
	float logicalX = windowX;
	float logicalY = windowY;
	int logicalW = width;
	int logicalH = height;
	if (GgcPresentRotation::Active())
	{
		GgcPresentRotation::ToLogical(windowX, windowY, static_cast<float>(width), static_cast<float>(height), logicalX, logicalY);
		GgcPresentRotation::LogicalSize(width, height, logicalW, logicalH);
	}
	const Int displayW = TheDisplay->getWidth();
	const Int displayH = TheDisplay->getHeight();
	if (displayW <= 0 || displayH <= 0 || logicalW <= 0 || logicalH <= 0)
	{
		return false;
	}
	*pixelX = logicalX * static_cast<float>(displayW) / static_cast<float>(logicalW);
	*pixelY = logicalY * static_cast<float>(displayH) / static_cast<float>(logicalH);
	return true;
}

// Game display pixel -> window point, the inverse of toDisplayPixel.
bool SDL3TouchControls::toWindowFromDisplayPixel(float pixelX, float pixelY, float *windowX, float *windowY) const
{
	if (TheSDL3Window == nullptr || TheDisplay == nullptr)
	{
		return false;
	}
	int width = 0;
	int height = 0;
	SDL_GetWindowSize(TheSDL3Window, &width, &height);
	int logicalW = width;
	int logicalH = height;
	if (GgcPresentRotation::Active())
	{
		GgcPresentRotation::LogicalSize(width, height, logicalW, logicalH);
	}
	const Int displayW = TheDisplay->getWidth();
	const Int displayH = TheDisplay->getHeight();
	if (width <= 0 || height <= 0 || displayW <= 0 || displayH <= 0 || logicalW <= 0 || logicalH <= 0)
	{
		return false;
	}
	const float logicalX = pixelX * static_cast<float>(logicalW) / static_cast<float>(displayW);
	const float logicalY = pixelY * static_cast<float>(logicalH) / static_cast<float>(displayH);
	*windowX = logicalX;
	*windowY = logicalY;
	if (GgcPresentRotation::Active())
	{
		GgcPresentRotation::ToPhysical(logicalX, logicalY, static_cast<float>(width), static_cast<float>(height), *windowX, *windowY);
	}
	return true;
}

// A mouse rests wherever the hand leaves it; a finger leaves the cursor where it lifted. The game
// scrolls the map for as long as a captured cursor sits on a screen edge, so a tap or a drag that
// ends there would keep the map sliding until the next touch. Once the last finger is up, move the
// cursor just inside the edge zone. While a finger is held at the edge the map still scrolls, the
// same as dragging a selection box to the edge with a mouse.
void SDL3TouchControls::parkCursorOffEdges(SDL3Mouse *mouse)
{
	float pixelX = 0.0f;
	float pixelY = 0.0f;
	if (TheDisplay == nullptr || !toDisplayPixel(m_lastX, m_lastY, &pixelX, &pixelY))
	{
		return;
	}
	const float maxX = static_cast<float>(TheDisplay->getWidth()) - 1.0f - kEdgeParkMargin;
	const float maxY = static_cast<float>(TheDisplay->getHeight()) - 1.0f - kEdgeParkMargin;
	if (maxX <= kEdgeParkMargin || maxY <= kEdgeParkMargin)
	{
		return;
	}
	const float parkedX = std::min(std::max(pixelX, kEdgeParkMargin), maxX);
	const float parkedY = std::min(std::max(pixelY, kEdgeParkMargin), maxY);
	if (parkedX == pixelX && parkedY == pixelY)
	{
		return;
	}
	float windowX = 0.0f;
	float windowY = 0.0f;
	if (toWindowFromDisplayPixel(parkedX, parkedY, &windowX, &windowY))
	{
		if (TouchDebug())
		{
			std::fprintf(stderr, "[ggc] touch -> cursor parked off the screen edge: %.0f,%.0f -> %.0f,%.0f\n",
				pixelX, pixelY, parkedX, parkedY);
		}
		emitMotion(mouse, windowX, windowY);
	}
}

// Is there a list (also the open list of a combo box) under this window point? Two fingers scroll it
// even in a running match, where they otherwise move the map (windows that do not pause the game).
bool SDL3TouchControls::isOverList(float windowX, float windowY) const
{
	float pixelX = 0.0f;
	float pixelY = 0.0f;
	if (TheWindowManager == nullptr || !toDisplayPixel(windowX, windowY, &pixelX, &pixelY))
	{
		return false;
	}
	// A modal window is up (the options menu, which scrolls on a touchscreen, or a message box): it
	// takes all window input, so two fingers scroll it instead of moving the camera behind it.
	if (TheWindowManager->winGetModalWindow() != nullptr)
	{
		return true;
	}
	GameWindow *window = TheWindowManager->getWindowUnderCursor(
		static_cast<Int>(std::lround(pixelX)), static_cast<Int>(std::lround(pixelY)));
	// The hit is the innermost child (a row, the slider or one of its buttons): look a few levels up.
	for (int depth = 0; window != nullptr && depth < 6; ++depth)
	{
		if ((window->winGetStyle() & GWS_SCROLL_LISTBOX) != 0)
		{
			return true;
		}
		window = window->winGetParent();
	}
	return false;
}

int SDL3TouchControls::findFinger(SDL_FingerID id) const
{
	for (int i = 0; i < 2; ++i)
	{
		if (m_fingers[i].active && m_fingers[i].id == id)
		{
			return i;
		}
	}
	return -1;
}

void SDL3TouchControls::midpoint(float *x, float *y) const
{
	*x = (m_fingers[0].x + m_fingers[1].x) * 0.5f;
	*y = (m_fingers[0].y + m_fingers[1].y) * 0.5f;
}

float SDL3TouchControls::fingerDistance() const
{
	return TouchDistance(m_fingers[0].x, m_fingers[0].y, m_fingers[1].x, m_fingers[1].y);
}

float SDL3TouchControls::fingerAngle() const
{
	return std::atan2(m_fingers[1].y - m_fingers[0].y, m_fingers[1].x - m_fingers[0].x);
}

void SDL3TouchControls::recordPanSample(Uint64 ticks, float x, float y)
{
	const int capacity = static_cast<int>(sizeof(m_panSamples) / sizeof(m_panSamples[0]));
	if (m_panSampleCount >= capacity)
	{
		std::memmove(&m_panSamples[0], &m_panSamples[1], sizeof(m_panSamples[0]) * (capacity - 1));
		m_panSampleCount = capacity - 1;
	}
	m_panSamples[m_panSampleCount].ticks = ticks;
	m_panSamples[m_panSampleCount].x = x;
	m_panSamples[m_panSampleCount].y = y;
	++m_panSampleCount;
}

// Speed of the two-finger midpoint over the last moments of the swipe, window points per millisecond.
bool SDL3TouchControls::panVelocity(Uint64 now, float *vx, float *vy) const
{
	if (m_panSampleCount < 2)
	{
		return false;
	}
	const PanSample &newest = m_panSamples[m_panSampleCount - 1];
	if (now > newest.ticks + kGlideStaleMs)
	{
		return false; // the fingers had come to rest before they lifted
	}
	int oldest = m_panSampleCount - 1;
	while (oldest > 0 && newest.ticks - m_panSamples[oldest - 1].ticks <= kGlideSampleMs)
	{
		--oldest;
	}
	const Uint64 span = newest.ticks - m_panSamples[oldest].ticks;
	if (span < 12)
	{
		return false; // too short to measure
	}
	*vx = (newest.x - m_panSamples[oldest].x) / static_cast<float>(span);
	*vy = (newest.y - m_panSamples[oldest].y) / static_cast<float>(span);
	return true;
}

// Two-finger drags pan the camera only in a running match with user camera control.
bool SDL3TouchControls::canPanCamera() const
{
	if (TheTacticalView == nullptr || TheGameLogic == nullptr || TheInGameUI == nullptr)
	{
		return false;
	}
	if (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || TheGameLogic->isLoadingMap())
	{
		return false;
	}
	return TheInGameUI->getInputEnabled() != FALSE;
}

// The pan works on a level plane at the height of the ground the fingers went down on. Following
// the terrain itself made the map jump whenever a finger crossed a cliff edge, and left the camera
// stranded once the fingers were over the void beyond the map edge (no terrain to hit there).
void SDL3TouchControls::beginCameraPan(float windowX, float windowY)
{
	float pixelX = 0.0f;
	float pixelY = 0.0f;
	if (TheTacticalView == nullptr || !toDisplayPixel(windowX, windowY, &pixelX, &pixelY))
	{
		return;
	}
	ICoord2D screen;
	screen.x = static_cast<Int>(std::lround(pixelX));
	screen.y = static_cast<Int>(std::lround(pixelY));
	Coord3D ground;
	if (TheTacticalView->screenToTerrain(&screen, &ground))
	{
		m_panPlaneZ = ground.z;
	}
	// else: keep the plane of the previous pan, close enough for a gesture that starts off the map
}

// Move the camera so the ground point under (fromX, fromY) ends up under (toX, toY): the map
// follows the fingers 1:1 at any zoom. Points are in window points.
void SDL3TouchControls::panCamera(float fromX, float fromY, float toX, float toY)
{
	float fromPixelX = 0.0f;
	float fromPixelY = 0.0f;
	float toPixelX = 0.0f;
	float toPixelY = 0.0f;
	if (!toDisplayPixel(fromX, fromY, &fromPixelX, &fromPixelY) || !toDisplayPixel(toX, toY, &toPixelX, &toPixelY))
	{
		return;
	}
	ICoord2D fromScreen;
	fromScreen.x = static_cast<Int>(std::lround(fromPixelX));
	fromScreen.y = static_cast<Int>(std::lround(fromPixelY));
	ICoord2D toScreen;
	toScreen.x = static_cast<Int>(std::lround(toPixelX));
	toScreen.y = static_cast<Int>(std::lround(toPixelY));
	if (fromScreen.x == toScreen.x && fromScreen.y == toScreen.y)
	{
		return;
	}
	Coord3D fromWorld;
	Coord3D toWorld;
	if (TheTacticalView->screenToWorldAtZ(&fromScreen, &fromWorld, m_panPlaneZ) != PlaneClass::INSIDE_SEGMENT
		|| TheTacticalView->screenToWorldAtZ(&toScreen, &toWorld, m_panPlaneZ) != PlaneClass::INSIDE_SEGMENT)
	{
		return;
	}
	Coord3D target = TheTacticalView->getPosition();
	target.x += fromWorld.x - toWorld.x;
	target.y += fromWorld.y - toWorld.y;
	// lookAt treats a point above the ground as "look at this object" and ray casts for it; we
	// want a plain ground position, so keep the height out of the way.
	target.z = -1.0e6f;
	const Coord3D before = TheTacticalView->getPosition();
	// A user camera action, like scrolling with the mouse or the keys: refused while the camera is
	// locked (replay camera), it takes over from a scripted camera move, and it marks the camera
	// as user controlled so the view keeps it inside the map and above the terrain.
	if (!TheTacticalView->userLookAt(&target))
	{
		return;
	}
	if (TouchDebug())
	{
		const Coord3D after = TheTacticalView->getPosition();
		std::fprintf(stderr, "[ggc] touch -> pan (%d,%d)->(%d,%d) world %+.1f,%+.1f cam (%.1f,%.1f)->(%.1f,%.1f)\n",
			fromScreen.x, fromScreen.y, toScreen.x, toScreen.y,
			fromWorld.x - toWorld.x, fromWorld.y - toWorld.y, before.x, before.y, after.x, after.y);
	}
}

// Let the map glide on after a fast swipe: velocity of the swipe in window points per millisecond
// (how the map was moving under the fingers). The glide runs in world units, so it is smooth at any
// frame rate and needs no ray casts per frame.
void SDL3TouchControls::startGlide(float velocityX, float velocityY)
{
	m_glideActive = false;
	const float unit = WindowLongSide() / 1000.0f; // window points per ms for one long side per second
	float speed = std::sqrt(velocityX * velocityX + velocityY * velocityY);
	if (TheTacticalView == nullptr || speed < kGlideMinSpeed * unit)
	{
		return;
	}
	velocityX *= kGlideGain;
	velocityY *= kGlideGain;
	speed *= kGlideGain;

	// World travel per window point at the spot the fingers left, on the pan plane.
	const float probe = 0.1f * WindowLongSide();
	float pixelX[3];
	float pixelY[3];
	if (!toDisplayPixel(m_panLastX, m_panLastY, &pixelX[0], &pixelY[0])
		|| !toDisplayPixel(m_panLastX + probe, m_panLastY, &pixelX[1], &pixelY[1])
		|| !toDisplayPixel(m_panLastX, m_panLastY + probe, &pixelX[2], &pixelY[2]))
	{
		return;
	}
	Coord3D world[3];
	for (int i = 0; i < 3; ++i)
	{
		ICoord2D screen;
		screen.x = static_cast<Int>(std::lround(pixelX[i]));
		screen.y = static_cast<Int>(std::lround(pixelY[i]));
		if (TheTacticalView->screenToWorldAtZ(&screen, &world[i], m_panPlaneZ) != PlaneClass::INSIDE_SEGMENT)
		{
			return;
		}
	}
	// The map moves with the fingers, so the camera moves the other way.
	const float perX[2] = { (world[0].x - world[1].x) / probe, (world[0].y - world[1].y) / probe };
	const float perY[2] = { (world[0].x - world[2].x) / probe, (world[0].y - world[2].y) / probe };
	float worldVelX = perX[0] * velocityX + perY[0] * velocityY;
	float worldVelY = perX[1] * velocityX + perY[1] * velocityY;

	// A glide that was still running when this swipe began adds on if it went the same way:
	// a few quick swipes in a row cross the whole map.
	if (m_carryVelX * worldVelX + m_carryVelY * worldVelY > 0.0f)
	{
		worldVelX += m_carryVelX * kGlideCarry;
		worldVelY += m_carryVelY * kGlideCarry;
	}
	m_carryVelX = 0.0f;
	m_carryVelY = 0.0f;

	// Limits, in world units through the window-point scale of this view.
	const float worldPerPoint = std::sqrt(perX[0] * perX[0] + perX[1] * perX[1]);
	const float worldSpeed = std::sqrt(worldVelX * worldVelX + worldVelY * worldVelY);
	const float maxSpeed = kGlideMaxSpeed * unit * worldPerPoint;
	if (worldSpeed > maxSpeed && worldSpeed > 0.0f)
	{
		worldVelX *= maxSpeed / worldSpeed;
		worldVelY *= maxSpeed / worldSpeed;
	}
	m_glideVelX = worldVelX;
	m_glideVelY = worldVelY;
	m_glideStopSpeed = kGlideStopSpeed * unit * worldPerPoint;
	m_glideTicks = SDL_GetTicks();
	m_glideActive = true;
	if (TouchDebug())
	{
		std::fprintf(stderr, "[ggc] touch -> glide start: swipe %.2f long sides/s, world velocity %+.3f,%+.3f per ms\n",
			speed / unit / kGlideGain, m_glideVelX, m_glideVelY);
	}
}

void SDL3TouchControls::updateGlide()
{
	if (!m_glideActive)
	{
		return;
	}
	const Uint64 ticks = SDL_GetTicks();
	float elapsed = static_cast<float>(ticks - m_glideTicks);
	m_glideTicks = ticks;
	if (!canPanCamera())
	{
		m_glideActive = false;
		return;
	}
	if (elapsed <= 0.0f)
	{
		return;
	}
	if (elapsed > 80.0f)
	{
		elapsed = 80.0f; // a long frame must not turn into a jump
	}
	Coord3D target = TheTacticalView->getPosition();
	target.x += m_glideVelX * elapsed;
	target.y += m_glideVelY * elapsed;
	target.z = -1.0e6f; // a plain ground position, see panCamera
	if (!TheTacticalView->userLookAt(&target))
	{
		m_glideActive = false;
		return;
	}
	const float decay = std::exp(-elapsed / kGlideTimeMs);
	m_glideVelX *= decay;
	m_glideVelY *= decay;
	if (std::sqrt(m_glideVelX * m_glideVelX + m_glideVelY * m_glideVelY) < m_glideStopSpeed)
	{
		m_glideActive = false;
		if (TouchDebug())
		{
			const Coord3D end = TheTacticalView->getPosition();
			std::fprintf(stderr, "[ggc] touch -> glide end at cam (%.1f,%.1f)\n", end.x, end.y);
		}
	}
}

// Back to the view the game starts with: default angle, pitch and height.
void SDL3TouchControls::resetCamera()
{
	if (TheTacticalView == nullptr)
	{
		return;
	}
	m_glideActive = false;
	TheTacticalView->userSetAngleToDefault();
	TheTacticalView->userSetPitchToDefault();
	TheTacticalView->userSetZoomToDefault();
	if (TouchDebug())
	{
		std::fprintf(stderr, "[ggc] touch -> camera reset\n");
	}
}

void SDL3TouchControls::emitMotion(SDL3Mouse *mouse, float x, float y)
{
	SDL_MouseMotionEvent event;
	std::memset(&event, 0, sizeof(event));
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.windowID = SDL_GetWindowID(TheSDL3Window);
	event.which = 0;
	event.x = x;
	event.y = y;
	event.xrel = x - m_lastX;
	event.yrel = y - m_lastY;
	m_lastX = x;
	m_lastY = y;
	mouse->addSDL3MotionEvent(event);
}

void SDL3TouchControls::emitButton(SDL3Mouse *mouse, Uint8 button, bool down, float x, float y, Uint8 clicks)
{
	SDL_MouseButtonEvent event;
	std::memset(&event, 0, sizeof(event));
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.windowID = SDL_GetWindowID(TheSDL3Window);
	event.which = 0;
	event.button = button;
	event.down = down;
	event.clicks = clicks;
	event.x = x;
	event.y = y;
	if (TouchDebug())
	{
		std::fprintf(stderr, "[ggc] touch -> %s button %u %s x%u at %.0f,%.0f\n",
			button == SDL_BUTTON_LEFT ? "left" : "right", static_cast<unsigned>(button),
			down ? "down" : "up", static_cast<unsigned>(clicks), x, y);
	}
	mouse->addSDL3ButtonEvent(event);
}

void SDL3TouchControls::emitWheel(SDL3Mouse *mouse, float amount)
{
	SDL_MouseWheelEvent event;
	std::memset(&event, 0, sizeof(event));
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.windowID = SDL_GetWindowID(TheSDL3Window);
	event.which = 0;
	event.y = amount;
	event.mouse_x = m_lastX;
	event.mouse_y = m_lastY;
	if (TouchDebug())
	{
		std::fprintf(stderr, "[ggc] touch -> wheel %+.0f at %.0f,%.0f\n", amount, m_lastX, m_lastY);
	}
	mouse->addSDL3WheelEvent(event);
}

void SDL3TouchControls::handleFingerEvent(const SDL_TouchFingerEvent &event, SDL3Mouse *mouse)
{
	if (mouse == nullptr || !IsEnabled())
	{
		return;
	}
	float x = 0.0f;
	float y = 0.0f;
	if (!toWindowPoint(event, &x, &y))
	{
		return;
	}
	const Uint64 now = TouchEventMs(event);

	if (event.type == SDL_EVENT_FINGER_DOWN)
	{
		if (m_mode == MODE_IDLE)
		{
			// A touch stops a gliding map, the way it stops a scrolling list on a phone, and is not
			// a click by itself. The glide is remembered: a new swipe the same way builds on it.
			m_carryVelX = 0.0f;
			m_carryVelY = 0.0f;
			m_swallowTap = false;
			if (m_glideActive)
			{
				m_carryVelX = m_glideVelX;
				m_carryVelY = m_glideVelY;
				m_glideActive = false;
				m_swallowTap = true;
			}
			m_fingers[0].id = event.fingerID;
			m_fingers[0].x = x;
			m_fingers[0].y = y;
			m_fingers[0].active = true;
			m_fingers[1].active = false;
			m_startX = x;
			m_startY = y;
			m_startTicks = now;
			m_mode = MODE_PENDING;
			emitMotion(mouse, x, y);
		}
		else if ((m_mode == MODE_PENDING || m_mode == MODE_LONG_PRESSED) && m_fingers[0].active && !m_fingers[1].active)
		{
			// Second finger before the first one did anything (or while it only rests on the glass
			// after a long press): two-finger gesture. What it is (pan, zoom, list scroll or a
			// right-click tap) is decided by how the fingers move.
			m_fingers[1].id = event.fingerID;
			m_fingers[1].x = x;
			m_fingers[1].y = y;
			m_fingers[1].active = true;
			midpoint(&m_twoStartX, &m_twoStartY);
			m_panLastX = m_twoStartX;
			m_panLastY = m_twoStartY;
			m_twoStartDistance = fingerDistance();
			m_pinchDistance = m_twoStartDistance;
			m_twoStartTicks = now;
			m_twoMoved = false;
			m_twoOverList = isOverList(m_twoStartX, m_twoStartY);
			beginCameraPan(m_twoStartX, m_twoStartY);
			m_panSampleCount = 0;
			recordPanSample(now, m_twoStartX, m_twoStartY);
			m_twoStartAngle = fingerAngle();
			m_rotating = false;
			m_scrollAccumulated = 0.0f;
			emitMotion(mouse, m_twoStartX, m_twoStartY);
			m_mode = MODE_TWO_FINGER;
		}
		return;
	}

	const int index = findFinger(event.fingerID);
	if (index < 0)
	{
		return;
	}

	if (event.type == SDL_EVENT_FINGER_MOTION)
	{
		m_fingers[index].x = x;
		m_fingers[index].y = y;
		switch (m_mode)
		{
		case MODE_PENDING:
			if (TouchDistance(x, y, m_startX, m_startY) > kTapSlop)
			{
				emitButton(mouse, SDL_BUTTON_LEFT, true, m_startX, m_startY, 1);
				emitMotion(mouse, x, y);
				m_mode = MODE_LEFT_DRAG;
			}
			break;
		case MODE_LEFT_DRAG:
			emitMotion(mouse, x, y);
			break;
		case MODE_TWO_FINGER:
			if (m_fingers[0].active && m_fingers[1].active)
			{
				float mx = 0.0f;
				float my = 0.0f;
				midpoint(&mx, &my);
				const float distance = fingerDistance();
				const float twist = WrapAngle(fingerAngle() - m_twoStartAngle);
				const bool twisted = Settings().rotate
					&& std::fabs(twist) > kRotateThreshold && distance >= kRotateMinDistance;
				if (!m_twoMoved
					&& (TouchDistance(mx, my, m_twoStartX, m_twoStartY) > kTapSlop
						|| std::fabs(distance - m_twoStartDistance) > kPinchStep * 0.5f
						|| twisted))
				{
					m_twoMoved = true;
				}
				if (!m_twoMoved)
				{
					break;
				}

				// Pinch: one zoom notch per kPinchStep of finger distance change. Only over the map: in a
				// menu or over a list the wheel scrolls, and fingers that drift apart while scrolling would
				// add notches of their own.
				const bool overMap = !m_twoOverList && canPanCamera();
				while (std::fabs(distance - m_pinchDistance) >= kPinchStep)
				{
					const float notch = (distance > m_pinchDistance) ? 1.0f : -1.0f;
					if (overMap)
					{
						emitWheel(mouse, notch);
					}
					m_pinchDistance += notch * kPinchStep;
				}

				if (overMap)
				{
					const TouchSettings &settings = Settings();
					if (settings.rotate)
					{
						// Twist: the camera turns once the fingers have clearly rotated, and from
						// there it follows them. Small wobbles of a pan or a pinch stay below the
						// threshold.
						if (!m_rotating && twisted)
						{
							m_rotating = true;
							m_rotateViewAngle = TheTacticalView->getAngle();
							m_rotateTwist = twist;
						}
						if (m_rotating)
						{
							// the map turns with the fingers
							TheTacticalView->userSetAngle(m_rotateViewAngle + (twist - m_rotateTwist));
						}
					}
					panCamera(m_panLastX, m_panLastY,
						m_panLastX + (mx - m_panLastX) * settings.panSpeed,
						m_panLastY + (my - m_panLastY) * settings.panSpeed);
					recordPanSample(now, mx, my);
				}
				else
				{
					// Menus and lists: vertical two-finger travel scrolls like a mouse wheel. The cursor stays
					// where the gesture began, so every notch goes to the list or page the fingers started
					// on, also once they have moved off it (a touch scroll sticks to what it started on).
					float lastPixelX = 0.0f;
					float lastPixelY = 0.0f;
					float pixelX = 0.0f;
					float pixelY = 0.0f;
					if (toDisplayPixel(m_panLastX, m_panLastY, &lastPixelX, &lastPixelY)
						&& toDisplayPixel(mx, my, &pixelX, &pixelY))
					{
						m_scrollAccumulated += pixelY - lastPixelY;
						while (std::fabs(m_scrollAccumulated) >= kListScrollStep)
						{
							const float notch = (m_scrollAccumulated > 0.0f) ? 1.0f : -1.0f;
							emitWheel(mouse, notch);
							m_scrollAccumulated -= notch * kListScrollStep;
						}
					}
				}
				m_panLastX = mx;
				m_panLastY = my;
			}
			break;
		default:
			break;
		}
		return;
	}

	if (event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED)
	{
		const bool canceled = (event.type == SDL_EVENT_FINGER_CANCELED);
		switch (m_mode)
		{
		case MODE_PENDING:
			if (canceled)
			{
				// nothing was sent for this touch yet
			}
			else if (now >= m_startTicks && now - m_startTicks >= kLongPressMs)
			{
				// Held long enough for a long press, but the frame that fires it (see update) did not
				// run in between: the game was busy and handles the whole touch at once. By the
				// finger's own timing it is still a right click, not a tap.
				emitButton(mouse, SDL_BUTTON_RIGHT, true, m_startX, m_startY, 1);
				emitButton(mouse, SDL_BUTTON_RIGHT, false, m_startX, m_startY, 1);
			}
			else if (m_swallowTap)
			{
				// this touch only stopped the gliding map
			}
			else
			{
				Uint8 clicks = 1;
				if (now >= m_lastTapTicks && now - m_lastTapTicks <= kDoubleTapMs
					&& TouchDistance(m_startX, m_startY, m_lastTapX, m_lastTapY) <= kDoubleTapSlop)
				{
					clicks = 2;
				}
				// a tap on a text entry field brings the on-screen keyboard up, a tap elsewhere sends it away
				float gameX = 0.0f;
				float gameY = 0.0f;
				if (toDisplayPixel(m_startX, m_startY, &gameX, &gameY))
				{
					GgcScreenKeyboard::OnTap(static_cast<int>(gameX), static_cast<int>(gameY));
				}
				emitButton(mouse, SDL_BUTTON_LEFT, true, m_startX, m_startY, clicks);
				emitButton(mouse, SDL_BUTTON_LEFT, false, m_startX, m_startY, clicks);
				m_lastTapTicks = (clicks == 2) ? 0 : now;
				m_lastTapX = m_startX;
				m_lastTapY = m_startY;
			}
			reset();
			break;
		case MODE_LEFT_DRAG:
			emitButton(mouse, SDL_BUTTON_LEFT, false, x, y, 1);
			if (!canPanCamera() || (TheWindowManager != nullptr && TheWindowManager->winGetModalWindow() != nullptr))
			{
				// a drag in a menu (a page, a slider): no tooltip for where the finger happened to stop
				mouse->holdTooltipUntilPress();
			}
			reset();
			break;
		case MODE_LONG_PRESSED:
			reset();
			break;
		case MODE_TWO_FINGER:
		{
			// A short two-finger touch that did not move is a right click (deselect / cancel).
			if (!canceled && !m_twoMoved && now - m_twoStartTicks <= kTwoFingerTapMs)
			{
				emitMotion(mouse, m_twoStartX, m_twoStartY);
				emitButton(mouse, SDL_BUTTON_RIGHT, true, m_twoStartX, m_twoStartY, 1);
				emitButton(mouse, SDL_BUTTON_RIGHT, false, m_twoStartX, m_twoStartY, 1);
				// Twice in a row: back to the default camera (after a twist or a deep zoom).
				if (canPanCamera() && m_lastTwoTapTicks != 0 && now >= m_lastTwoTapTicks
					&& now - m_lastTwoTapTicks <= kDoubleTapMs + kTwoFingerTapMs)
				{
					resetCamera();
					m_lastTwoTapTicks = 0;
				}
				else
				{
					m_lastTwoTapTicks = now;
				}
			}
			else if (!canceled && m_twoMoved && !m_twoOverList && m_fingers[0].active && m_fingers[1].active
				&& canPanCamera())
			{
				const TouchSettings &settings = Settings();
				if (m_rotating)
				{
					// Left close to the default angle: take it all the way back.
					const float off = WrapAngle(TheTacticalView->getAngle() - TheTacticalView->getDefaultAngle());
					if (std::fabs(off) < kRotateSnap)
					{
						TheTacticalView->userSetAngleToDefault();
					}
				}
				float velocityX = 0.0f;
				float velocityY = 0.0f;
				if (settings.inertia && panVelocity(now, &velocityX, &velocityY))
				{
					startGlide(velocityX * settings.panSpeed, velocityY * settings.panSpeed);
				}
			}
			else if (m_twoMoved)
			{
				// it scrolled a menu or a list: no tooltip for where the fingers happened to stop
				mouse->holdTooltipUntilPress();
			}
			m_fingers[index].active = false;
			if (m_fingers[0].active || m_fingers[1].active)
			{
				m_mode = MODE_WAIT_RELEASE;
			}
			else
			{
				reset();
			}
			break;
		}
		case MODE_WAIT_RELEASE:
			m_fingers[index].active = false;
			if (!m_fingers[0].active && !m_fingers[1].active)
			{
				reset();
			}
			break;
		default:
			reset();
			break;
		}
		if (m_mode == MODE_IDLE)
		{
			parkCursorOffEdges(mouse);
		}
	}
}

void SDL3TouchControls::update(SDL3Mouse *mouse)
{
	if (mouse == nullptr)
	{
		return;
	}
	if (!s_scriptLoaded)
	{
		LoadTouchScript();
	}
	const Uint64 elapsed = SDL_GetTicks() - s_scriptStart;
	PollLiveTouchFile(elapsed);
	while (s_scriptNext < s_script.size() && s_script[s_scriptNext].timeMs <= elapsed)
	{
		const ScriptedTouch &touch = s_script[s_scriptNext++];
		if (touch.type == kScriptResize)
		{
			if (TheSDL3Window != nullptr)
			{
				std::fprintf(stderr, "[ggc] touch script t=%llu resize window to %dx%d\n",
					static_cast<unsigned long long>(elapsed), static_cast<int>(touch.x), static_cast<int>(touch.y));
				SDL_SetWindowSize(TheSDL3Window, static_cast<int>(touch.x), static_cast<int>(touch.y));
			}
			continue;
		}
		SDL_TouchFingerEvent event;
		std::memset(&event, 0, sizeof(event));
		event.type = static_cast<SDL_EventType>(touch.type);
		event.timestamp = SDL_MS_TO_NS(s_scriptStart + touch.timeMs); // scheduled time, see TouchEventMs
		event.touchID = 1;
		event.fingerID = touch.finger;
		event.x = touch.x;
		event.y = touch.y;
		event.pressure = 1.0f;
		event.windowID = (TheSDL3Window != nullptr) ? SDL_GetWindowID(TheSDL3Window) : 0;
		if (TouchDebug())
		{
			std::fprintf(stderr, "[ggc] touch script t=%llu type=0x%x finger=%llu %.3f,%.3f\n",
				static_cast<unsigned long long>(elapsed), static_cast<unsigned>(touch.type),
				static_cast<unsigned long long>(touch.finger), touch.x, touch.y);
		}
		handleFingerEvent(event, mouse);
	}
	updateGlide();
	if (m_mode != MODE_PENDING)
	{
		return;
	}
	const Uint64 ticks = SDL_GetTicks();
	if (ticks >= m_startTicks && ticks - m_startTicks >= kLongPressMs)
	{
		emitButton(mouse, SDL_BUTTON_RIGHT, true, m_startX, m_startY, 1);
		emitButton(mouse, SDL_BUTTON_RIGHT, false, m_startX, m_startY, 1);
		m_mode = MODE_LONG_PRESSED;
	}
}

#endif // SAGE_USE_SDL3
