#pragma once
// Syntax colouring. A small table-driven lexer: each language lists its
// comment markers, string quotes and keywords. Lines are coloured one at a
// time; the only thing carried from line to line is a state byte (inside a
// block comment, or a string that runs on), which the document caches.

#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

enum class Tok : std::uint8_t { Text, Keyword, Type, Comment, String, Number, Preproc };

struct Language;

// By file extension (or name: "Makefile"); nullptr for plain text.
const Language* languageFor(const std::filesystem::path& p);
const char32_t* languageName(const Language* lang);  // "C/C++", or "Text" for nullptr

// Colours one line: `out` gets a token per character. `state` is what the
// line above left open; the return value is what this line leaves open.
std::uint8_t highlightLine(const Language& lang, std::u32string_view line, std::uint8_t state, std::vector<Tok>& out);
