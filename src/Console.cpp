#include "Console.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <iterator>
#include <print>
#include <string_view>

namespace tg::console {

namespace {

std::string toUtf8(std::wstring_view text) {
	if (text.empty()) {
		return {};
	}
	const int length = static_cast<int>(text.size());
	const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
	std::string result(static_cast<std::size_t>(size), '\0');
	WideCharToMultiByte(CP_UTF8, 0, text.data(), length, result.data(), size, nullptr, nullptr);
	return result;
}

// On Windows 10 std::getline with SetConsoleCP(CP_UTF8) returns zeros instead of non-ASCII
// characters, so the console is read as UTF-16 and converted here.
std::optional<std::string> readConsoleLine(HANDLE input) {
	std::wstring line;
	wchar_t buffer[256];

	while (!line.ends_with(L'\n')) {
		DWORD count = 0;
		if (!ReadConsoleW(input, buffer, static_cast<DWORD>(std::size(buffer)), &count, nullptr) || count == 0) {
			return std::nullopt;
		}
		line.append(buffer, count);
	}

	// Ctrl+Z at the start of a line means end of input, the same as for std::cin
	if (line.starts_with(L'\x1a')) {
		return std::nullopt;
	}
	while (line.ends_with(L'\n') || line.ends_with(L'\r')) {
		line.pop_back();
	}
	return toUtf8(line);
}

bool isConsole(DWORD which) {
	DWORD mode = 0;
	return GetConsoleMode(GetStdHandle(which), &mode) != 0;
}

// the screen can be changed only when both sides are a console:
// a redirected input has no echo, a redirected output has no screen
bool interactive() { return isConsole(STD_INPUT_HANDLE) && isConsole(STD_OUTPUT_HANDLE); }

}

void setup() {
	SetConsoleOutputCP(CP_UTF8);
	// escape sequences (clear screen, cursor moves) are off by default in the Windows 10 console
	HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
	DWORD mode = 0;
	if (GetConsoleMode(output, &mode)) {
		SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
	}
}

void clearScreen() {
	if (interactive()) {
		// the visible screen, the scrollback, then the cursor to the top
		std::print("\x1b[2J\x1b[3J\x1b[H");
		std::fflush(stdout);
	}
}

void eraseInput(std::string_view line) {
	if (!interactive()) {
		return;
	}
	// a long line wraps, so it takes several rows of the console buffer;
	CONSOLE_SCREEN_BUFFER_INFO info{};
	GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info);
	const auto width = static_cast<std::size_t>(std::max<SHORT>(info.dwSize.X, 1));
	const auto characters = static_cast<std::size_t>(
		std::ranges::count_if(line, [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }));
	const std::size_t rows = std::max<std::size_t>(1, (characters + width - 1) / width);

	for (std::size_t i = 0; i < rows; ++i) {
		std::print("\x1b[1A\x1b[2K");
	}
	std::fflush(stdout);
}

std::optional<std::variant<std::string, Arrow>> readLineOrArrow() {
	HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
	DWORD mode = 0;
	if (input == INVALID_HANDLE_VALUE || !GetConsoleMode(input, &mode)) {
		return readLine();
	}

	// Look at the keys before the console starts its line editing: an arrow is taken here,
	// the first key of a line is left in the buffer for ReadConsoleW, which then reads the line as usual.
	while (true) {
		INPUT_RECORD record{};
		DWORD count = 0;
		if (WaitForSingleObject(input, INFINITE) != WAIT_OBJECT_0 || !PeekConsoleInputW(input, &record, 1, &count)) {
			return std::nullopt;
		}
		if (count == 0) {
			continue;
		}
		const bool key_down = record.EventType == KEY_EVENT && record.Event.KeyEvent.bKeyDown;
		const WORD key = record.Event.KeyEvent.wVirtualKeyCode;
		if (key_down && (key == VK_UP || key == VK_DOWN || key == VK_LEFT || key == VK_RIGHT)) {
			ReadConsoleInputW(input, &record, 1, &count);
			switch (key) {
				case VK_UP:
					return Arrow::Up;
				case VK_DOWN:
					return Arrow::Down;
				case VK_LEFT:
					return Arrow::Left;
				default:
					return Arrow::Right;
			}
		}
		if (key_down && record.Event.KeyEvent.uChar.UnicodeChar != 0) {
			break;
		}
		// released keys, Shift alone, mouse and focus events are not a part of a line
		ReadConsoleInputW(input, &record, 1, &count);
	}
	return readConsoleLine(input);
}

std::optional<std::string> readLine() {
	HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
	DWORD mode = 0;
	if (input != INVALID_HANDLE_VALUE && GetConsoleMode(input, &mode)) {
		return readConsoleLine(input);
	}

	// redirected input (pipe, file) is passed byte by byte, so UTF-8 stays intact
	std::string line;
	if (!std::getline(std::cin, line)) {
		return std::nullopt;
	}
	if (line.ends_with('\r')) {
		line.pop_back();
	}
	return line;
}

}
