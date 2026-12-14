#pragma once

#include <cstddef>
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

// the columns of the console buffer, 0 when the output is redirected (nothing wraps then)
std::size_t width();

// false when the output is redirected (a pipe, a file, an IDE console without terminal emulation)
bool isConsoleOutput();

// false when the input or the output is redirected: then there is no prompt to draw
bool isInteractive();

// The command prompt: a line with a note (may be empty), an empty line, then "> " where the user types.
// This and the functions below do nothing when the input or the output is redirected.
void showPrompt(std::string_view note);

// removes the prompt shown with this note, the cursor goes where the note was
void hidePrompt(std::string_view note);

// removes a line typed at the prompt (its echo, then the line break of Enter) together with the prompt,
// so only the program output stays
void eraseInput(std::string_view line, std::string_view note);

}
