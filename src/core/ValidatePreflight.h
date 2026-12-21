// m243/A1: preflight gate for the kernel's --validate loader.
//
// `--validate` is NOT inert. During script loading the kernel executes
// directives: `#DllLoad` calls LoadLibrary (running a DLL's DllMain on the host)
// and `#Include` opens files whose contents can leak back via the reported
// `source` line. Our validate_editor hands the model's editor text straight to
// that loader, so a model could smuggle a DllLoad or an out-of-policy #Include.
//
// This module scans the raw UTF-8/LF editor text BEFORE it is written to the
// temp script. It is pure string logic (no Win32, no filesystem): line parse,
// comment stripping, directive match, inline variable expansion for the small
// set of AHK built-ins we can evaluate. Any `#Include` path is handed to
// core/AiPolicy::ResolveIncludeTarget for canonicalization + allowlist + reparse
// checks. Direction: core depends only on core (AiPolicy), no UI or engine.

#pragma once

#include "core/AiPolicy.h"

#include <string>
#include <vector>

namespace ahkdeck
{

enum class PreflightCode
{
	Ok = 0,
	DllLoad,          // non-empty #DllLoad -> would load a DLL
	IncludeUnresolved,// %Var% that cannot be evaluated (refuse, don't guess)
	IncludeOutside,   // #Include target outside the allowlist / bad form
};

struct PreflightFinding
{
	int line = 0;            // 1-based line number in the source
	PreflightCode code = PreflightCode::Ok;
	std::string directive;   // "#DllLoad" / "#Include" / "#IncludeAgain"
	std::string detail;      // short reason, relative-safe (no machine paths)
};

struct PreflightResult
{
	bool allowed = true;
	std::vector<PreflightFinding> findings;
};

// aText: UTF-8/LF editor text (as written to the temp script).
// aScriptDir: canonical directory of the script for relative #Include; empty
//             means relative includes are refused (no trusted base).
// aPolicy: allowlist used for every #Include target.
// Returns allowed=true with empty findings when nothing unsafe was found.
PreflightResult ScanValidatePreflight(const std::string &aText,
	const std::wstring &aScriptDir, const AiScriptPolicy &aPolicy);

} // namespace ahkdeck
