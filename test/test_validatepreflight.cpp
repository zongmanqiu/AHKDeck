// m243/A1: the --validate preflight gate. Pure string logic + AiPolicy, so it
// runs without FLTK or the kernel. cwd = .temp/preflight_gate (ctest).

#include "core/ValidatePreflight.h"

#include <windows.h>

#include <cstdio>
#include <string>

namespace
{

int gFailures = 0;

void Check(bool aCondition, const char *aWhat)
{
	if (aCondition)
		std::printf("ok   %s\n", aWhat);
	else
	{
		std::printf("FAIL %s\n", aWhat);
		++gFailures;
	}
}

bool HasCode(const ahkdeck::PreflightResult &aResult, ahkdeck::PreflightCode aCode)
{
	for (const auto &f : aResult.findings)
		if (f.code == aCode)
			return true;
	return false;
}

} // namespace

int main()
{
	const std::wstring dir = L"preflight_gate";
	const std::wstring root = L"preflight_gate\\Scripts";
	CreateDirectoryW(dir.c_str(), nullptr);
	CreateDirectoryW(root.c_str(), nullptr);

	wchar_t fullRoot[MAX_PATH] = {0};
	GetFullPathNameW(root.c_str(), MAX_PATH, fullRoot, nullptr);
	const std::wstring rootFull(fullRoot);

	ahkdeck::AiScriptPolicy policy;
	policy.roots.push_back(root);

	// Ordinary scripts pass.
	{
		const std::string text = "#Requires v2.0\ns := A_ScriptDir\nMsgBox(s)\n";
		const auto r = ahkdeck::ScanValidatePreflight(text, rootFull, policy);
		Check(r.allowed && r.findings.empty(), "ordinary script allowed");
	}

	// Empty #DllLoad only resets the search directory - harmless.
	{
		const auto r = ahkdeck::ScanValidatePreflight("#DllLoad\n", rootFull, policy);
		Check(r.allowed, "empty #DllLoad allowed");
	}

	// Non-empty #DllLoad would run a DLL's DllMain - must be refused.
	{
		const auto r = ahkdeck::ScanValidatePreflight("#DllLoad C:\\evil.dll\n", rootFull, policy);
		Check(!r.allowed && HasCode(r, ahkdeck::PreflightCode::DllLoad), "non-empty #DllLoad refused");
		Check(r.findings.size() == 1 && r.findings[0].line == 1, "DllLoad finding points at line 1");
	}

	// Case-insensitive directive, with *i ignore-failure prefix.
	{
		const auto r = ahkdeck::ScanValidatePreflight("#dllload *i evil.dll\n", rootFull, policy);
		Check(!r.allowed && HasCode(r, ahkdeck::PreflightCode::DllLoad), "lowercase #dllload with *i refused");
	}

	// A comment mentioning a directive is not a directive (line starts with ;).
	{
		const std::string text = "; #DllLoad C:\\evil.dll\n; #Include evil.ahk\nMsgBox(\"ok\")\n";
		const auto r = ahkdeck::ScanValidatePreflight(text, rootFull, policy);
		Check(r.allowed, "commented-out directives do not trigger");
	}

	// Trailing comment after a directive is stripped.
	{
		const auto r = ahkdeck::ScanValidatePreflight("#DllLoad   ; nothing actually loaded\n", rootFull, policy);
		Check(r.allowed, "trailing comment after empty #DllLoad stripped");
	}

	// #Include inside the allowlist is fine; relative resolves against script dir.
	{
		const std::string text = "#Include helper.ahk\n";
		const auto r = ahkdeck::ScanValidatePreflight(text, rootFull, policy);
		Check(r.allowed, "in-policy relative #Include allowed");
	}

	// Same include with no trusted base is refused (module cannot guess a dir).
	{
		const auto r = ahkdeck::ScanValidatePreflight("#Include helper.ahk\n", L"", policy);
		Check(!r.allowed, "relative #Include refused without a base dir");
	}

	// Absolute path outside the allowlist is refused.
	{
		const auto r = ahkdeck::ScanValidatePreflight("#Include C:\\Windows\\evil.ahk\n", rootFull, policy);
		Check(!r.allowed && HasCode(r, ahkdeck::PreflightCode::IncludeOutside), "out-of-policy #Include refused");
	}

	// A `%Var%` we cannot evaluate is refused (refuse, don't guess).
	{
		const auto r = ahkdeck::ScanValidatePreflight("#Include %MYDIR%\\x.ahk\n", rootFull, policy);
		Check(!r.allowed && HasCode(r, ahkdeck::PreflightCode::IncludeUnresolved),
			"unresolvable %Var% include refused");
	}

	// The one built-in we can evaluate expands and still lands in-policy.
	{
		const auto r = ahkdeck::ScanValidatePreflight("#Include %A_ScriptDir%\\helper.ahk\n", rootFull, policy);
		Check(r.allowed, "A_ScriptDir expands to an in-policy path");
	}

	// <Lib> library form searches outside Lib dirs - refused wholesale.
	{
		const auto r = ahkdeck::ScanValidatePreflight("#Include <SomeLib>\n", rootFull, policy);
		Check(!r.allowed && HasCode(r, ahkdeck::PreflightCode::IncludeOutside), "<Lib> include refused");
	}

	// #IncludeAgain is treated the same as #Include.
	{
		const auto r = ahkdeck::ScanValidatePreflight("#IncludeAgain C:\\Windows\\evil.ahk\n", rootFull, policy);
		Check(!r.allowed && HasCode(r, ahkdeck::PreflightCode::IncludeOutside), "#IncludeAgain refused when out of policy");
	}

	// Backtick-escaped semicolon stays part of the path (not a comment), so a
	// filename carrying `; is still checked and refused as out-of-policy.
	{
		const auto r = ahkdeck::ScanValidatePreflight("#Include C:\\evil`;name.ahk\n", rootFull, policy);
		Check(!r.allowed, "escaped-semicolon path still vetted");
	}

	RemoveDirectoryW(root.c_str());
	RemoveDirectoryW(dir.c_str());

	if (gFailures)
	{
		std::printf("validatepreflight: %d failure(s)\n", gFailures);
		return 1;
	}
	std::printf("validatepreflight: all checks passed\n");
	return 0;
}
