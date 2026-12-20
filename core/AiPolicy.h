// Which paths the AI may touch (m018).
//
// This is the entire security boundary for AI file access: the agent exposes no
// generic file API, and every script tool funnels its path through here. Roots
// are directories (the deck's Scripts folder); files are the explicit entries
// of the user's library. Canonicalisation uses GetFullPathNameW, so ".." and
// 8.3 names cannot escape a root.

#pragma once

#include <string>
#include <vector>

namespace ahkdeck
{

struct AiScriptPolicy
{
	std::vector<std::wstring> roots; // directories the AI may create/edit scripts in
	std::vector<std::wstring> files; // exact existing script files the AI may address
	std::vector<std::string> fileLabels; // optional parallel display labels for files
};

// aRequested may be relative (resolved against roots[0]) or absolute. When
// aForWrite is true the path must be a legal .ahk file name; when false it only
// has to resolve inside the allowlist. Returns the canonical full path in
// aCanonical on success; aError is a short reason (never a machine path unless
// it is the requested one).
bool ResolveAiScriptPath(const AiScriptPolicy &aPolicy, const std::wstring &aRequested,
	bool aForWrite, std::wstring &aCanonical, std::string &aError);

// True when aPath (canonical) is one of the policy's exact files or inside a root.
bool IsInsideAiPolicy(const AiScriptPolicy &aPolicy, const std::wstring &aCanonical);

// m243/A1: resolve a script's `#Include` target for the validate preflight.
// Unlike ResolveAiScriptPath (which resolves relative names against roots[0]),
// this resolves relative names against the SCRIPT's own directory aBaseDir,
// then reuses the same canonicalize / reparse / allowlist / .ahk rules. Returns
// true only when the target is a canonical .ahk inside the allowlist.
bool ResolveIncludeTarget(const AiScriptPolicy &aPolicy,
	const std::wstring &aBaseDir, const std::wstring &aRequested,
	std::wstring &aCanonical, std::string &aError);

// m240/B5: the reserved Win32 device names (CON, PRN, AUX, NUL, COM1-9,
// LPT1-9). ONE table for every leaf-name validator in the deck, so the script
// tools and the catalog installer cannot disagree about what may land on disk.
// aStem is UTF-8/ASCII; the names are pure ASCII, and a stem carrying
// non-ASCII bytes never matches.
bool IsReservedDeviceName(const std::string &aStem);

} // namespace ahkdeck
