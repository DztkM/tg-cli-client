#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace tg::console {

// switches console output to UTF-8 (TDLib text is UTF-8)
void setup();

// Reads one line as UTF-8, without the line break.
// std::nullopt means end of input: Ctrl+Z in the console or the end of a redirected stream.
std::optional<std::string> readLine();

enum class Arrow { Up, Down, Left, Right };

// The same as readLine, but an arrow key pressed on an empty line comes at once as Arrow.
// Inside a typed line the arrows keep their usual meaning (the console history).
std::optional<std::variant<std::string, Arrow>> readLineOrArrow();

void clearScreen();

// removes the echo of a line that was just typed, so only the program output stays;
// both do nothing when the input or the output is redirected
void eraseInput(std::string_view line);

}
