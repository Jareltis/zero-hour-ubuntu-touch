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

// TheSuperHackers @feature ubuntu-touch 05/12/2026 The phone's own on-screen keyboard for the game's
// text entry fields.
//
// Lomiri offers an ordinary Wayland client no text input protocol (its compositor announces neither
// zwp_text_input_manager nor an input method interface to applications), so SDL_StartTextInput()
// cannot bring a keyboard up there. Qt applications get theirs from the Maliit input method server
// over a private D-Bus connection; this is a small client of that server:
//
//   - the keyboard comes up when the player taps a text entry field, and only then: a menu that
//     merely puts the keyboard focus into a field when it opens does not raise it;
//   - it goes away on a tap anywhere else, when the field loses the focus or is hidden, when Enter
//     leaves text in the field (a name; a chat line is taken out of the field by the game and the
//     keyboard stays for the next one), when the player closes it, and when the game goes to the
//     background;
//   - while it covers the field that is being typed into, the picture is moved up far enough to
//     show the field above it (GgcPresentRotation::SetShift).
//
// Without a Maliit server (desktop Linux) all of this stays inactive and costs nothing.
//
//   MALIIT_SERVER_ADDRESS   D-Bus address of the server (default: unix:path=$XDG_RUNTIME_DIR/maliit-server)
//   GGC_SCREEN_KEYBOARD=0   never use it
//   GGC_SCREEN_KEYBOARD_DEBUG=1   log the conversation with the server

#pragma once

namespace GgcScreenKeyboard
{
	/// Once per frame: talk to the server, type what arrived into the field, drop the keyboard when
	/// its field is gone, keep the picture shift up to date.
	void Update();

	/// A tap at this point of the game window (game coordinates). On a text entry field it asks for
	/// the keyboard, anywhere else it sends the keyboard away.
	void OnTap(int x, int y);

	/// The keyboard is up (asked for and not sent away since).
	bool IsShown();

	/// Close the connection (shutdown).
	void Shutdown();
}
