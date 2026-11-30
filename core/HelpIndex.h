// core/HelpIndex - official function signatures for the editor's hover hint.
//
// The deck ships help-index.json (356 pages, generated from the official
// AutoHotkey 2.0.31 help). The MCP tool lookup_help already reads it. This
// module gives the EDITOR a second consumer of the SAME file: an exact,
// case-insensitive name -> syntax lookup for the signature hover. It is pure
// logic (Json + std), no FLTK and no engine, so it is unit-testable.
//
// Direction: core depends only on core. Minimal scope on purpose: official
// functions only - no user-defined functions, no completion, no colouring.

#pragma once

#include <map>
#include <string>

namespace ahkdeck
{

// name (lowercased) -> syntax text. Values are stable std::string objects, so
// their c_str() stays valid for the lifetime of the map (Fl_Tooltip stores the
// pointer). One entry per official name; duplicates keep the first.
using SignatureIndex = std::map<std::string, std::string>;

// Build an index from the help-index.json TEXT (root has an "entries" array;
// each entry has "name" and "syntax"). Returns false only if the text is not
// valid JSON with an entries array; an empty index is still a valid result.
bool BuildSignatureIndex(const std::string &aJsonText, SignatureIndex &aOut,
	std::string &aError);

// Convenience for production: read a UTF-8 text file then build.
bool LoadSignatureIndex(const std::wstring &aPath, SignatureIndex &aOut,
	std::string &aError);

// Exact, case-insensitive lookup. Returns nullptr when not found; the returned
// pointer is owned by aIndex and stays valid until the index is rebuilt.
const std::string *LookupSignature(const SignatureIndex &aIndex,
	const std::string &aName);

// m243/obj02-F1: the word under a caret byte position, using AHK identifier
// chars (letters, digits, '_'). aText is UTF-8/LF; aCaret is a byte offset.
// Returns [start,end) of the word, or end==start when the caret is not inside
// / adjacent to a word. At a word boundary the word just before the caret is
// returned (so resting at the end of "MsgBox" still yields it).
struct WordSpan { int start = 0; int end = 0; };
WordSpan WordAtCaret(const std::string &aText, int aCaret);

// Convenience: word under caret -> its official signature (nullptr if none).
// aOutSyntax copies the (stable) signature text for callers that need storage.
const std::string *SignatureForCaret(const SignatureIndex &aIndex,
	const std::string &aText, int aCaret);

} // namespace ahkdeck
