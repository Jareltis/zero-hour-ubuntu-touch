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

// TheSuperHackers @feature ubuntu-touch 05/12/2026 Touchscreen controls for phones and tablets.
//
// Turns finger input into the input the game already understands, so every menu and the in-game
// controls work without game changes:
//   tap                  left click (a quick second tap is a double click: select all of a type)
//   one-finger drag      left drag (selection box, drag-to-place)
//   long press           right click (deselect / cancel); a second finger can still join for a pan
//   two-finger drag      in a match: pans the map, the ground stays under the fingers;
//                        in menus and over any list: scrolls (mouse wheel)
//   pinch                camera zoom (mouse wheel)
//   two-finger tap       right click; twice in a row: camera back to the default view
//   fast two-finger swipe the map keeps gliding after the fingers lift (touch it to stop)
//   two-finger twist     turns the camera (off unless enabled, see the options below)
//
// Camera options, read from Options.ini (the Options menu writes them) with an environment override
// for testing:
//   TouchCameraInertia = yes|no     GGC_TOUCH_INERTIA=0|1      glide after a fast swipe (default yes)
//   TouchPanSpeed = <percent>       GGC_TOUCH_PAN_SPEED=<f>    map travel per finger travel; 100 keeps
//                                                              the ground under the fingers (default)
//   TouchCameraRotate = yes|no      GGC_TOUCH_ROTATE=0|1       twist to turn the camera (default no)
//
// Enabled with GGC_TOUCH_CONTROLS=1, or by default whenever the present transform (GGC_ROTATE or
// GGC_RENDER_SCALE) is on. While enabled, SDL's own touch-to-mouse emulation is switched off so
// input is not doubled. For testing without a finger on the glass, GGC_TOUCH_SCRIPT=file replays
// scripted finger events, GGC_TOUCH_LIVE=file takes events (and "shot <path>" screenshot requests)
// appended while the game runs, and GGC_TOUCH_DEBUG=1 logs what is emitted (see SDL3TouchControls.cpp).

#pragma once

#if defined(SAGE_USE_SDL3)

#include <SDL3/SDL.h>

class SDL3Mouse;

class SDL3TouchControls
{
public:
	SDL3TouchControls();

	static bool IsEnabled();
	void configure();                                             ///< call once before events are processed
	void handleFingerEvent(const SDL_TouchFingerEvent &event, SDL3Mouse *mouse);
	void update(SDL3Mouse *mouse);                                ///< per frame: scripted input, long-press timing, glide
	void reset();

private:
	enum Mode
	{
		MODE_IDLE,
		MODE_PENDING,        ///< one finger down, not yet a tap, drag or long press
		MODE_LEFT_DRAG,      ///< left button held, cursor follows the finger
		MODE_LONG_PRESSED,   ///< right click sent, waiting for the finger to lift
		MODE_TWO_FINGER,     ///< two fingers down: pan / pinch zoom / list scroll, or a two-finger tap
		MODE_WAIT_RELEASE    ///< gesture finished, waiting for the remaining finger(s)
	};

	struct Finger
	{
		SDL_FingerID id;
		float x;
		float y;
		bool active;
	};

	bool toWindowPoint(const SDL_TouchFingerEvent &event, float *x, float *y) const;
	bool toDisplayPixel(float windowX, float windowY, float *pixelX, float *pixelY) const;
	bool toWindowFromDisplayPixel(float pixelX, float pixelY, float *windowX, float *windowY) const;
	void parkCursorOffEdges(SDL3Mouse *mouse);
	bool isOverList(float windowX, float windowY) const;
	int findFinger(SDL_FingerID id) const;
	void midpoint(float *x, float *y) const;
	float fingerDistance() const;
	bool canPanCamera() const;
	void beginCameraPan(float windowX, float windowY);
	void panCamera(float fromX, float fromY, float toX, float toY);
	float fingerAngle() const;
	void recordPanSample(Uint64 ticks, float x, float y);
	bool panVelocity(Uint64 now, float *vx, float *vy) const;
	void startGlide(float velocityX, float velocityY);
	void updateGlide();
	void resetCamera();

	void emitMotion(SDL3Mouse *mouse, float x, float y);
	void emitButton(SDL3Mouse *mouse, Uint8 button, bool down, float x, float y, Uint8 clicks);
	void emitWheel(SDL3Mouse *mouse, float amount);

	Mode m_mode;
	Finger m_fingers[2];
	float m_startX;
	float m_startY;
	Uint64 m_startTicks;
	float m_lastX;
	float m_lastY;
	float m_pinchDistance;          ///< finger distance at the last zoom notch
	float m_twoStartX;              ///< two-finger midpoint when the second finger went down
	float m_twoStartY;
	float m_twoStartDistance;
	Uint64 m_twoStartTicks;
	bool m_twoMoved;                ///< the two-finger gesture panned, scrolled or zoomed
	bool m_twoOverList;             ///< the gesture started over a list or with a modal window up (options menu): it scrolls, also in a match
	float m_panPlaneZ;              ///< height of the level plane the camera pan drags along
	struct PanSample
	{
		Uint64 ticks;
		float x;
		float y;
	};
	PanSample m_panSamples[32];     ///< recent two-finger midpoints, oldest first: swipe speed at release
	int m_panSampleCount;
	bool m_glideActive;             ///< the map is gliding on after a swipe
	float m_glideVelX;              ///< glide speed, world units per millisecond
	float m_glideVelY;
	float m_glideStopSpeed;         ///< the glide ends below this speed
	Uint64 m_glideTicks;            ///< time of the last glide step
	float m_carryVelX;              ///< glide that was still running when the current touch began
	float m_carryVelY;
	bool m_swallowTap;              ///< this touch stopped a glide: lifting it is not a click
	float m_twoStartAngle;          ///< direction from the first to the second finger at the start
	bool m_rotating;                ///< the twist has taken hold of the camera angle
	float m_rotateViewAngle;        ///< camera angle when it did
	float m_rotateTwist;            ///< finger twist at that moment
	Uint64 m_lastTwoTapTicks;       ///< previous two-finger tap, for the camera reset
	float m_panLastX;               ///< midpoint the camera pan / list scroll last followed
	float m_panLastY;
	float m_scrollAccumulated;      ///< menu list scroll distance not yet sent as a wheel notch
	Uint64 m_lastTapTicks;
	float m_lastTapX;
	float m_lastTapY;
	bool m_configured;
};

extern SDL3TouchControls TheSDL3TouchControls;

#endif // SAGE_USE_SDL3
