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

// TheSuperHackers @feature ubuntu-touch 05/12/2026 On-screen keyboard through the Maliit input method
// server, see SDL3ScreenKeyboard.h.

#include <windows.h>
#include <SDL3/SDL.h>

#include "SDL3Device/GameClient/SDL3ScreenKeyboard.h"
#include "SDL3Device/GameClient/SDL3TouchControls.h"
#include "WW3D2/PresentRotation.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "Common/GameEngine.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/KeyDefs.h"

extern SDL_Window *TheSDL3Window;

#if defined(__linux__)

#include <dlfcn.h>
#include <sys/stat.h>

namespace
{
	// ------------------------------------------------------------------------------------------------
	// libdbus, loaded at run time: the library is on every system that has a Maliit server, and the
	// game must start without it.
	// ------------------------------------------------------------------------------------------------
	struct DBusConnection;
	struct DBusMessage;
	struct DBusErrorStorage { const char *name; const char *message; unsigned int flags; void *padding; };
	struct DBusIter { void *storage[16]; };	// DBusMessageIter (72 bytes on a 64-bit system), opaque here

	const int kMessageMethodCall = 1;

	struct DBusApi
	{
		void (*error_init)(DBusErrorStorage *);
		void (*error_free)(DBusErrorStorage *);
		DBusConnection *(*connection_open_private)(const char *, DBusErrorStorage *);
		void (*connection_set_exit_on_disconnect)(DBusConnection *, unsigned int);
		unsigned int (*connection_read_write)(DBusConnection *, int);
		DBusMessage *(*connection_pop_message)(DBusConnection *);
		unsigned int (*connection_send)(DBusConnection *, DBusMessage *, unsigned int *);
		void (*connection_flush)(DBusConnection *);
		unsigned int (*connection_get_is_connected)(DBusConnection *);
		void (*connection_close)(DBusConnection *);
		void (*connection_unref)(DBusConnection *);
		DBusMessage *(*message_new_method_call)(const char *, const char *, const char *, const char *);
		DBusMessage *(*message_new_method_return)(DBusMessage *);
		void (*message_unref)(DBusMessage *);
		int (*message_get_type)(DBusMessage *);
		const char *(*message_get_member)(DBusMessage *);
		unsigned int (*message_get_no_reply)(DBusMessage *);
		void (*message_set_no_reply)(DBusMessage *, unsigned int);
		unsigned int (*message_iter_init)(DBusMessage *, DBusIter *);
		int (*message_iter_get_arg_type)(DBusIter *);
		void (*message_iter_get_basic)(DBusIter *, void *);
		unsigned int (*message_iter_next)(DBusIter *);
		void (*message_iter_init_append)(DBusMessage *, DBusIter *);
		unsigned int (*message_iter_append_basic)(DBusIter *, int, const void *);
		unsigned int (*message_iter_open_container)(DBusIter *, int, const char *, DBusIter *);
		unsigned int (*message_iter_close_container)(DBusIter *, DBusIter *);
	};

	DBusApi s_dbus;

	bool LoadDBus()
	{
		void *lib = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
		if (lib == nullptr)
		{
			return false;
		}
		struct Symbol { void **slot; const char *name; };
		const Symbol symbols[] =
		{
			{ reinterpret_cast<void **>(&s_dbus.error_init), "dbus_error_init" },
			{ reinterpret_cast<void **>(&s_dbus.error_free), "dbus_error_free" },
			{ reinterpret_cast<void **>(&s_dbus.connection_open_private), "dbus_connection_open_private" },
			{ reinterpret_cast<void **>(&s_dbus.connection_set_exit_on_disconnect), "dbus_connection_set_exit_on_disconnect" },
			{ reinterpret_cast<void **>(&s_dbus.connection_read_write), "dbus_connection_read_write" },
			{ reinterpret_cast<void **>(&s_dbus.connection_pop_message), "dbus_connection_pop_message" },
			{ reinterpret_cast<void **>(&s_dbus.connection_send), "dbus_connection_send" },
			{ reinterpret_cast<void **>(&s_dbus.connection_flush), "dbus_connection_flush" },
			{ reinterpret_cast<void **>(&s_dbus.connection_get_is_connected), "dbus_connection_get_is_connected" },
			{ reinterpret_cast<void **>(&s_dbus.connection_close), "dbus_connection_close" },
			{ reinterpret_cast<void **>(&s_dbus.connection_unref), "dbus_connection_unref" },
			{ reinterpret_cast<void **>(&s_dbus.message_new_method_call), "dbus_message_new_method_call" },
			{ reinterpret_cast<void **>(&s_dbus.message_new_method_return), "dbus_message_new_method_return" },
			{ reinterpret_cast<void **>(&s_dbus.message_unref), "dbus_message_unref" },
			{ reinterpret_cast<void **>(&s_dbus.message_get_type), "dbus_message_get_type" },
			{ reinterpret_cast<void **>(&s_dbus.message_get_member), "dbus_message_get_member" },
			{ reinterpret_cast<void **>(&s_dbus.message_get_no_reply), "dbus_message_get_no_reply" },
			{ reinterpret_cast<void **>(&s_dbus.message_set_no_reply), "dbus_message_set_no_reply" },
			{ reinterpret_cast<void **>(&s_dbus.message_iter_init), "dbus_message_iter_init" },
			{ reinterpret_cast<void **>(&s_dbus.message_iter_get_arg_type), "dbus_message_iter_get_arg_type" },
			{ reinterpret_cast<void **>(&s_dbus.message_iter_get_basic), "dbus_message_iter_get_basic" },
			{ reinterpret_cast<void **>(&s_dbus.message_iter_next), "dbus_message_iter_next" },
			{ reinterpret_cast<void **>(&s_dbus.message_iter_init_append), "dbus_message_iter_init_append" },
			{ reinterpret_cast<void **>(&s_dbus.message_iter_append_basic), "dbus_message_iter_append_basic" },
			{ reinterpret_cast<void **>(&s_dbus.message_iter_open_container), "dbus_message_iter_open_container" },
			{ reinterpret_cast<void **>(&s_dbus.message_iter_close_container), "dbus_message_iter_close_container" },
		};
		for (const Symbol &symbol : symbols)
		{
			*symbol.slot = dlsym(lib, symbol.name);
			if (*symbol.slot == nullptr)
			{
				return false;
			}
		}
		return true;
	}

	// ------------------------------------------------------------------------------------------------
	// The Maliit protocol: the server object lives on the server's side of the private connection,
	// the input context object is ours and the server calls it.
	// ------------------------------------------------------------------------------------------------
	const char *const kServerPath = "/com/meego/inputmethod/uiserver1";
	const char *const kServerInterface = "com.meego.inputmethod.uiserver1";

	// Qt values the server uses in its key events.
	const int kQtKeyPress = 6;
	const int kQtKeyBackspace = 0x01000003;
	const int kQtKeyReturn = 0x01000004;
	const int kQtKeyEnter = 0x01000005;

	const Uint64 kRetryConnectMs = 5000;	// after a failed or lost connection
	const int kWantedFrames = 45;			// how long a tap on a field waits for the field to take the focus
	const Uint64 kAreaStaleMs = 1500;		// the server did not report the keyboard gone after we sent it away

	struct State
	{
		bool decided = false;			// availability was checked
		bool available = false;			// touch build, not switched off, libdbus and a server socket are there
		bool debug = false;
		std::string address;

		DBusConnection *connection = nullptr;
		Uint64 retryAt = 0;
		bool active = false;			// the server has our input context as the active one

		bool shown = false;				// we asked for the keyboard and nothing took it away since
		GameWindow *entry = nullptr;	// the field it types into; only ever compared with the focus window
		int preeditChars = 0;			// characters at the end of the field that are the server's pre-edit text

		GameWindow *wanted = nullptr;	// a field that was tapped and has yet to take the focus
		int wantedFrames = 0;

		int coveredPixels = 0;			// height the keyboard covers at the bottom of the window (window pixels)
		Uint64 hiddenAt = 0;			// when we sent the keyboard away (0 while shown)
		int fieldBottom = 0;			// bottom edge of the field in game coordinates, for the picture shift
	};

	State s_state;

	void Trace(const char *format, ...)
	{
		if (!s_state.debug)
		{
			return;
		}
		va_list args;
		va_start(args, format);
		std::fprintf(stderr, "[ggc] keyboard: ");
		std::vfprintf(stderr, format, args);
		std::fprintf(stderr, "\n");
		va_end(args);
	}

	bool Decide()
	{
		State &state = s_state;
		if (state.decided)
		{
			return state.available;
		}
		state.decided = true;
		const char *debug = std::getenv("GGC_SCREEN_KEYBOARD_DEBUG");
		state.debug = (debug != nullptr && debug[0] != '\0' && debug[0] != '0');
		const char *enabled = std::getenv("GGC_SCREEN_KEYBOARD");
		if (enabled != nullptr && enabled[0] == '0')
		{
			return false;
		}
		if (!SDL3TouchControls::IsEnabled())
		{
			return false;	// with a mouse there is a real keyboard
		}

		const char *address = std::getenv("MALIIT_SERVER_ADDRESS");
		if (address != nullptr && address[0] != '\0')
		{
			state.address = address;
		}
		else
		{
			const char *runtimeDir = std::getenv("XDG_RUNTIME_DIR");
			if (runtimeDir == nullptr || runtimeDir[0] == '\0')
			{
				return false;
			}
			const std::string socketPath = std::string(runtimeDir) + "/maliit-server";
			struct stat info;
			if (stat(socketPath.c_str(), &info) != 0 || !S_ISSOCK(info.st_mode))
			{
				return false;	// no Maliit here
			}
			state.address = "unix:path=" + socketPath;
		}
		if (!LoadDBus())
		{
			std::fprintf(stderr, "[ggc] keyboard: libdbus-1.so.3 is not usable, no on-screen keyboard\n");
			return false;
		}
		state.available = true;
		std::fprintf(stderr, "[ggc] keyboard: on-screen keyboard through the input method server at %s\n", state.address.c_str());
		return true;
	}

	void Disconnect(const char *why)
	{
		State &state = s_state;
		if (state.connection != nullptr)
		{
			s_dbus.connection_close(state.connection);
			s_dbus.connection_unref(state.connection);
			state.connection = nullptr;
			std::fprintf(stderr, "[ggc] keyboard: connection to the input method server closed (%s)\n", why);
		}
		state.active = false;
		state.shown = false;
		state.entry = nullptr;
		state.preeditChars = 0;
		state.coveredPixels = 0;
		state.retryAt = SDL_GetTicks() + kRetryConnectMs;
	}

	bool Connect()
	{
		State &state = s_state;
		if (state.connection != nullptr)
		{
			return true;
		}
		if (SDL_GetTicks() < state.retryAt)
		{
			return false;
		}
		DBusErrorStorage error;
		s_dbus.error_init(&error);
		state.connection = s_dbus.connection_open_private(state.address.c_str(), &error);
		if (state.connection == nullptr)
		{
			std::fprintf(stderr, "[ggc] keyboard: cannot reach the input method server: %s\n",
				error.message != nullptr ? error.message : "unknown error");
			s_dbus.error_free(&error);
			state.retryAt = SDL_GetTicks() + kRetryConnectMs;
			return false;
		}
		s_dbus.error_free(&error);
		s_dbus.connection_set_exit_on_disconnect(state.connection, 0);
		state.active = false;
		Trace("connected");
		return true;
	}

	// ---- calls to the server ---------------------------------------------------------------------

	void Send(DBusMessage *message)
	{
		if (message == nullptr || s_state.connection == nullptr)
		{
			return;
		}
		s_dbus.message_set_no_reply(message, 1);
		s_dbus.connection_send(s_state.connection, message, nullptr);
		s_dbus.message_unref(message);
	}

	void Call(const char *method)
	{
		if (s_state.connection == nullptr)
		{
			return;
		}
		Trace("-> %s", method);
		Send(s_dbus.message_new_method_call(nullptr, kServerPath, kServerInterface, method));
	}

	void AppendEntry(DBusIter *dict, const char *key, int type, const char *signature, const void *value)
	{
		DBusIter entry;
		DBusIter variant;
		s_dbus.message_iter_open_container(dict, 'e', nullptr, &entry);
		s_dbus.message_iter_append_basic(&entry, 's', &key);
		s_dbus.message_iter_open_container(&entry, 'v', signature, &variant);
		s_dbus.message_iter_append_basic(&variant, type, value);
		s_dbus.message_iter_close_container(&entry, &variant);
		s_dbus.message_iter_close_container(dict, &entry);
	}

	void AppendBool(DBusIter *dict, const char *key, bool value)
	{
		const unsigned int raw = value ? 1u : 0u;
		AppendEntry(dict, key, 'b', "b", &raw);
	}

	void AppendInt(DBusIter *dict, const char *key, int value)
	{
		AppendEntry(dict, key, 'i', "i", &value);
	}

	void AppendString(DBusIter *dict, const char *key, const std::string &value)
	{
		const char *raw = value.c_str();
		AppendEntry(dict, key, 's', "s", &raw);
	}

	void AppendUtf8(std::string &out, unsigned int codepoint)
	{
		if (codepoint < 0x80)
		{
			out += static_cast<char>(codepoint);
		}
		else if (codepoint < 0x800)
		{
			out += static_cast<char>(0xC0 | (codepoint >> 6));
			out += static_cast<char>(0x80 | (codepoint & 0x3F));
		}
		else if (codepoint < 0x10000)
		{
			out += static_cast<char>(0xE0 | (codepoint >> 12));
			out += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
			out += static_cast<char>(0x80 | (codepoint & 0x3F));
		}
		else
		{
			out += static_cast<char>(0xF0 | (codepoint >> 18));
			out += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
			out += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
			out += static_cast<char>(0x80 | (codepoint & 0x3F));
		}
	}

	// What the keyboard needs to know about the field: whether it has the focus, what kind of text it
	// takes, and the text around the cursor (which in these fields is always at the end).
	void SendWidgetInformation(GameWindow *entry, bool focused, bool focusChanged)
	{
		State &state = s_state;
		if (state.connection == nullptr)
		{
			return;
		}
		DBusMessage *message = s_dbus.message_new_method_call(nullptr, kServerPath, kServerInterface, "updateWidgetInformation");
		if (message == nullptr)
		{
			return;
		}
		DBusIter args;
		DBusIter dict;
		s_dbus.message_iter_init_append(message, &args);
		s_dbus.message_iter_open_container(&args, 'a', "{sv}", &dict);
		AppendBool(&dict, "focusState", focused);
		if (focused && entry != nullptr)
		{
			const EntryData *data = static_cast<const EntryData *>(entry->winGetUserData());
			std::string text;
			int length = 0;
			const UnicodeString current = GadgetTextEntryGetText(entry);
			for (const WideChar *c = current.str(); c != nullptr && *c != 0; ++c)
			{
				AppendUtf8(text, static_cast<unsigned int>(*c));
				++length;
			}
			const bool secret = (data != nullptr && data->secretText);
			AppendInt(&dict, "contentType", (data != nullptr && data->numericalOnly) ? 1 : 0);	// free text / number
			AppendBool(&dict, "hiddenText", secret);
			AppendBool(&dict, "correctionEnabled", false);
			AppendBool(&dict, "predictionEnabled", false);
			AppendBool(&dict, "autocapitalizationEnabled", false);
			AppendString(&dict, "surroundingText", secret ? std::string() : text);
			AppendInt(&dict, "cursorPosition", secret ? 0 : length);
			AppendInt(&dict, "anchorPosition", secret ? 0 : length);
			AppendBool(&dict, "hasSelection", false);
		}
		s_dbus.message_iter_close_container(&args, &dict);
		const unsigned int changed = focusChanged ? 1u : 0u;
		s_dbus.message_iter_append_basic(&args, 'b', &changed);
		Trace("-> updateWidgetInformation focus=%d changed=%d", focused ? 1 : 0, focusChanged ? 1 : 0);
		Send(message);
	}

	// ---- the field ---------------------------------------------------------------------------------

	bool IsOnScreen(GameWindow *window)
	{
		for (GameWindow *w = window; w != nullptr; w = w->winGetParent())
		{
			if (w->winIsHidden())
			{
				return false;
			}
		}
		return window != nullptr;
	}

	// A text entry gadget that takes typed text. The text box of a drop-down list is one too, but
	// only an editable combo box lets the player type into it.
	GameWindow *EditableEntry(GameWindow *window)
	{
		if (window == nullptr || !BitIsSet(window->winGetStyle(), GWS_ENTRY_FIELD) || !window->winGetEnabled())
		{
			return nullptr;
		}
		GameWindow *parent = window->winGetParent();
		if (parent != nullptr && BitIsSet(parent->winGetStyle(), GWS_COMBO_BOX))
		{
			const ComboBoxData *combo = static_cast<const ComboBoxData *>(parent->winGetUserData());
			if (combo == nullptr || !combo->isEditable)
			{
				return nullptr;
			}
		}
		return window;
	}

	int EntryLength(GameWindow *entry)
	{
		return GadgetTextEntryGetText(entry).getLength();
	}

	void Hide(const char *why)
	{
		State &state = s_state;
		if (!state.shown)
		{
			return;
		}
		std::fprintf(stderr, "[ggc] keyboard: hide (%s)\n", why);
		Call("hideInputMethod");
		SendWidgetInformation(nullptr, false, true);
		if (state.connection != nullptr)
		{
			s_dbus.connection_flush(state.connection);
		}
		state.shown = false;
		state.entry = nullptr;
		state.preeditChars = 0;
		state.hiddenAt = SDL_GetTicks();
	}

	void Show(GameWindow *entry)
	{
		State &state = s_state;
		if (!Connect())
		{
			return;
		}
		if (!state.active)
		{
			Call("activateContext");
			state.active = true;
		}
		state.shown = true;
		state.entry = entry;
		state.preeditChars = 0;
		state.hiddenAt = 0;
		SendWidgetInformation(entry, true, true);
		Call("showInputMethod");
		s_dbus.connection_flush(state.connection);
		std::fprintf(stderr, "[ggc] keyboard: show\n");
	}

	// The field that types, if it is still the one with the focus (then it is alive: a window that
	// is destroyed loses the focus first).
	GameWindow *LiveEntry()
	{
		State &state = s_state;
		if (!state.shown || state.entry == nullptr || TheWindowManager == nullptr)
		{
			return nullptr;
		}
		return (TheWindowManager->winGetFocus() == state.entry) ? state.entry : nullptr;
	}

	void Backspace(GameWindow *entry, int count)
	{
		for (int i = 0; i < count; ++i)
		{
			TheWindowManager->winSendInputMsg(entry, GWM_CHAR, KEY_BACKSPACE, KEY_STATE_DOWN);
		}
	}

	// Enter ends the edit. A chat line is taken out of the field by the screen that owns it, and the
	// keyboard stays for the next line; a field that keeps its text (a name) is done with.
	void Enter()
	{
		GameWindow *entry = LiveEntry();
		if (entry == nullptr)
		{
			return;
		}
		s_state.preeditChars = 0;
		TheWindowManager->winSendInputMsg(entry, GWM_IME_CHAR, VK_RETURN, 0);
		entry = LiveEntry();	// the screen may have closed or moved the focus
		if (entry == nullptr)
		{
			Hide("the field is gone after Enter");
		}
		else if (EntryLength(entry) > 0)
		{
			Hide("Enter");
		}
	}

	// Type UTF-8 text into the field; returns how many characters the field took.
	int TypeText(const std::string &text)
	{
		GameWindow *entry = LiveEntry();
		if (entry == nullptr)
		{
			return 0;
		}
		const int before = EntryLength(entry);
		const char *cursor = text.c_str();
		size_t remaining = text.size();
		while (remaining > 0)
		{
			const Uint32 codepoint = SDL_StepUTF8(&cursor, &remaining);
			if (codepoint == SDL_INVALID_UNICODE_CODEPOINT)
			{
				continue;
			}
			if (codepoint == '\n' || codepoint == '\r')
			{
				Enter();
				entry = LiveEntry();
				if (entry == nullptr)
				{
					return 0;
				}
				continue;
			}
			if (codepoint >= 32)
			{
				TheWindowManager->winSendInputMsg(entry, GWM_IME_CHAR, static_cast<WindowMsgData>(codepoint), 0);
			}
		}
		return EntryLength(entry) - before;
	}

	// Take the pre-edit text (the word the keyboard is still composing) out of the field again, and
	// what a commit asks to replace: text that ends at the cursor, the only place these fields edit.
	void RemovePreedit(int replaceStart, int replaceLength)
	{
		GameWindow *entry = LiveEntry();
		if (entry == nullptr)
		{
			return;
		}
		Backspace(entry, s_state.preeditChars);
		s_state.preeditChars = 0;
		if (replaceLength > 0 && replaceStart == -replaceLength)
		{
			Backspace(entry, replaceLength);
		}
	}

	// ---- calls from the server ---------------------------------------------------------------------

	bool ReadString(DBusIter *it, std::string &out)
	{
		if (s_dbus.message_iter_get_arg_type(it) != 's')
		{
			return false;
		}
		const char *raw = nullptr;
		s_dbus.message_iter_get_basic(it, &raw);
		out = (raw != nullptr) ? raw : "";
		s_dbus.message_iter_next(it);
		return true;
	}

	bool ReadInt(DBusIter *it, int &out)
	{
		if (s_dbus.message_iter_get_arg_type(it) != 'i')
		{
			return false;
		}
		s_dbus.message_iter_get_basic(it, &out);
		s_dbus.message_iter_next(it);
		return true;
	}

	void HandleCall(DBusMessage *message)
	{
		State &state = s_state;
		const char *member = s_dbus.message_get_member(message);
		if (member == nullptr)
		{
			return;
		}
		DBusIter it;
		const bool hasArgs = s_dbus.message_iter_init(message, &it) != 0;
		bool textChanged = false;

		if (std::strcmp(member, "updateInputMethodArea") == 0)
		{
			int x = 0, y = 0, width = 0, height = 0;
			if (hasArgs && ReadInt(&it, x) && ReadInt(&it, y) && ReadInt(&it, width) && ReadInt(&it, height))
			{
				state.coveredPixels = (height > 0) ? height : 0;
				Trace("<- area %d,%d %dx%d", x, y, width, height);
			}
		}
		else if (std::strcmp(member, "commitString") == 0)
		{
			std::string text;
			int replaceStart = 0, replaceLength = 0, cursorPos = 0;
			if (hasArgs && ReadString(&it, text))
			{
				if (!(ReadInt(&it, replaceStart) && ReadInt(&it, replaceLength) && ReadInt(&it, cursorPos)))
				{
					replaceStart = replaceLength = 0;
				}
				Trace("<- commit '%s' replace %d,%d", text.c_str(), replaceStart, replaceLength);
				RemovePreedit(replaceStart, replaceLength);
				TypeText(text);
				textChanged = true;
			}
		}
		else if (std::strcmp(member, "updatePreedit") == 0)
		{
			std::string text;
			if (hasArgs && ReadString(&it, text))
			{
				int replaceStart = 0, replaceLength = 0, cursorPos = 0;
				s_dbus.message_iter_next(&it);	// the format list
				if (!(ReadInt(&it, replaceStart) && ReadInt(&it, replaceLength) && ReadInt(&it, cursorPos)))
				{
					replaceStart = replaceLength = 0;
				}
				Trace("<- preedit '%s' replace %d,%d", text.c_str(), replaceStart, replaceLength);
				RemovePreedit(replaceStart, replaceLength);
				state.preeditChars = TypeText(text);
				// no surrounding-text update: the pre-edit is the keyboard's own text
			}
		}
		else if (std::strcmp(member, "keyEvent") == 0)
		{
			int type = 0, key = 0, modifiers = 0;
			std::string text;
			if (hasArgs && ReadInt(&it, type) && ReadInt(&it, key) && ReadInt(&it, modifiers))
			{
				ReadString(&it, text);
				Trace("<- key type %d key 0x%x text '%s'", type, key, text.c_str());
				if (type == kQtKeyPress)
				{
					GameWindow *entry = LiveEntry();
					if (key == kQtKeyBackspace)
					{
						if (entry != nullptr)
						{
							Backspace(entry, 1);
							if (state.preeditChars > 0)
							{
								--state.preeditChars;
							}
						}
					}
					else if (key == kQtKeyReturn || key == kQtKeyEnter)
					{
						Enter();
					}
					else if (!text.empty())
					{
						state.preeditChars = 0;
						TypeText(text);
					}
					textChanged = true;
				}
			}
		}
		else if (std::strcmp(member, "imInitiatedHide") == 0)
		{
			// the player closed the keyboard: it comes back with the next tap on a field
			if (state.shown)
			{
				std::fprintf(stderr, "[ggc] keyboard: closed by the player\n");
			}
			state.shown = false;
			state.entry = nullptr;
			state.preeditChars = 0;
			state.hiddenAt = SDL_GetTicks();
		}
		else if (std::strcmp(member, "activationLostEvent") == 0)
		{
			Trace("<- activation lost");
			state.active = false;
			state.shown = false;
			state.entry = nullptr;
			state.preeditChars = 0;
			state.hiddenAt = SDL_GetTicks();
		}
		else
		{
			Trace("<- %s (ignored)", member);
		}

		if (!s_dbus.message_get_no_reply(message))
		{
			DBusMessage *reply = s_dbus.message_new_method_return(message);
			if (reply != nullptr)
			{
				// the two questions the server may ask: no pre-edit rectangle, no selection
				if (std::strcmp(member, "preeditRectangle") == 0)
				{
					DBusIter args;
					const unsigned int valid = 0;
					const int zero = 0;
					s_dbus.message_iter_init_append(reply, &args);
					s_dbus.message_iter_append_basic(&args, 'b', &valid);
					for (int i = 0; i < 4; ++i)
					{
						s_dbus.message_iter_append_basic(&args, 'i', &zero);
					}
				}
				else if (std::strcmp(member, "selection") == 0)
				{
					DBusIter args;
					const unsigned int valid = 0;
					const char *empty = "";
					s_dbus.message_iter_init_append(reply, &args);
					s_dbus.message_iter_append_basic(&args, 'b', &valid);
					s_dbus.message_iter_append_basic(&args, 's', &empty);
				}
				s_dbus.connection_send(state.connection, reply, nullptr);
				s_dbus.message_unref(reply);
			}
		}

		if (textChanged)
		{
			GameWindow *entry = LiveEntry();
			if (entry != nullptr)
			{
				SendWidgetInformation(entry, true, false);
			}
		}
	}

	void Pump()
	{
		State &state = s_state;
		if (state.connection == nullptr)
		{
			return;
		}
		s_dbus.connection_read_write(state.connection, 0);
		for (;;)
		{
			DBusMessage *message = s_dbus.connection_pop_message(state.connection);
			if (message == nullptr)
			{
				break;
			}
			if (s_dbus.message_get_type(message) == kMessageMethodCall)
			{
				HandleCall(message);
			}
			s_dbus.message_unref(message);
			if (state.connection == nullptr)
			{
				return;
			}
		}
		if (!s_dbus.connection_get_is_connected(state.connection))
		{
			Disconnect("the server went away");
		}
	}

	// Move the picture up while the keyboard covers the field that is typed into.
	void UpdatePictureShift()
	{
		State &state = s_state;
		float shift = 0.0f;
		if (state.coveredPixels > 0 && TheSDL3Window != nullptr && TheDisplay != nullptr)
		{
			int windowW = 0;
			int windowH = 0;
			SDL_GetWindowSize(TheSDL3Window, &windowW, &windowH);
			const int logicalH = static_cast<int>(TheDisplay->getHeight());
			GameWindow *entry = LiveEntry();
			if (entry != nullptr)
			{
				Int x = 0, y = 0, width = 0, height = 0;
				entry->winGetScreenPosition(&x, &y);
				entry->winGetSize(&width, &height);
				state.fieldBottom = y + height;
			}
			// only with the picture upright in the window: a keyboard along the side of a rotated
			// picture cannot be made room for this way
			if (windowH > 0 && logicalH > 0 && GgcPresentRotation::GetFor(windowW, windowH) == 0 && state.fieldBottom > 0)
			{
				const float covered = static_cast<float>(state.coveredPixels) * static_cast<float>(logicalH) / static_cast<float>(windowH);
				const float margin = static_cast<float>(logicalH) * 0.02f;
				shift = static_cast<float>(state.fieldBottom) + margin - (static_cast<float>(logicalH) - covered);
				if (shift > covered)
				{
					shift = covered;
				}
				if (shift < 0.0f)
				{
					shift = 0.0f;
				}
			}
		}
		GgcPresentRotation::SetShift(shift);
	}
}

void GgcScreenKeyboard::Update()
{
	State &state = s_state;
	if (!Decide())
	{
		return;
	}
	Pump();

	GameWindow *focus = (TheWindowManager != nullptr) ? TheWindowManager->winGetFocus() : nullptr;

	// a field that was tapped has taken the focus: bring the keyboard up, or hand it over when it is
	// already up for another field
	if (state.wanted != nullptr)
	{
		if (focus == state.wanted)
		{
			state.wanted = nullptr;
			if (EditableEntry(focus) != nullptr && IsOnScreen(focus))
			{
				if (!state.shown)
				{
					Show(focus);
				}
				else if (focus != state.entry)
				{
					state.entry = focus;
					state.preeditChars = 0;
					Call("reset");
					SendWidgetInformation(focus, true, true);
				}
			}
		}
		else if (++state.wantedFrames > kWantedFrames)
		{
			state.wanted = nullptr;
		}
	}

	if (state.shown)
	{
		if (focus != state.entry)
		{
			Hide("the field lost the focus");
		}
		else if (!IsOnScreen(focus))
		{
			Hide("the field is hidden");
		}
		else if (TheGameEngine != nullptr && !TheGameEngine->isActive())
		{
			Hide("the game is in the background");
		}
	}

	// the server reports the keyboard's area while it slides away; do not wait for that forever
	if (!state.shown && state.coveredPixels > 0 && state.hiddenAt != 0 && SDL_GetTicks() - state.hiddenAt > kAreaStaleMs)
	{
		state.coveredPixels = 0;
	}
	if (state.coveredPixels == 0 && !state.shown)
	{
		state.fieldBottom = 0;
	}
	UpdatePictureShift();
}

void GgcScreenKeyboard::OnTap(int x, int y)
{
	State &state = s_state;
	if (!Decide() || TheWindowManager == nullptr)
	{
		return;
	}
	GameWindow *entry = EditableEntry(TheWindowManager->getWindowUnderCursor(x, y, FALSE));
	if (entry != nullptr)
	{
		if (state.shown && entry == state.entry)
		{
			return;	// already typing into this one
		}
		state.wanted = entry;
		state.wantedFrames = 0;
	}
	else
	{
		state.wanted = nullptr;
		Hide("tap outside the field");
	}
}

bool GgcScreenKeyboard::IsShown()
{
	return s_state.shown;
}

void GgcScreenKeyboard::Shutdown()
{
	State &state = s_state;
	if (state.connection != nullptr)
	{
		Hide("shutdown");
		Disconnect("shutdown");
	}
	GgcPresentRotation::SetShift(0.0f);
}

#else // !__linux__

void GgcScreenKeyboard::Update() {}
void GgcScreenKeyboard::OnTap(int, int) {}
bool GgcScreenKeyboard::IsShown() { return false; }
void GgcScreenKeyboard::Shutdown() {}

#endif
