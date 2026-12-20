// m018: the AI's file boundary. These are the cases that must never pass.

#include "core/AiPolicy.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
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

// m160: build a real junction without shelling out to mklink, so the gate
// exercises the same reparse-point shape an attacker would plant.
bool CreateJunction(const std::wstring &aLink, const std::wstring &aTarget)
{
	// Clear a stray fixture from an earlier failed run before recreating; the
	// walk-then-refuse behavior must be tested against a FRESH junction.
	RemoveDirectoryW(aLink.c_str());
	if (!CreateDirectoryW(aLink.c_str(), nullptr))
		return false;
	HANDLE handle = CreateFileW(aLink.c_str(), GENERIC_WRITE, 0, nullptr,
		OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
		nullptr);
	if (handle == INVALID_HANDLE_VALUE)
		return false;

	const std::wstring substitute = L"\\??\\" + aTarget;
	const WORD substituteBytes = (WORD)(substitute.size() * sizeof(wchar_t));
	struct Buffer
	{
		DWORD tag;
		WORD dataLength;
		WORD reserved;
		WORD substituteOffset;
		WORD substituteLength;
		WORD printOffset;
		WORD printLength;
		wchar_t path[MAX_PATH + 4];
	} data = {};
	data.tag = 0xA0000003; // IO_REPARSE_TAG_MOUNT_POINT
	data.substituteOffset = 0;
	data.substituteLength = substituteBytes;
	data.printOffset = substituteBytes + sizeof(wchar_t);
	data.printLength = 0;
	std::memcpy(data.path, substitute.c_str(), substitute.size() * sizeof(wchar_t));
	data.path[substitute.size()] = L'\0';
	// ReparseDataLength covers the four USHORTs plus the path region, which is
	// substitute + NUL, print (empty) + NUL - two WCHAR terminators.
	data.dataLength = (WORD)(sizeof(WORD) * 4 + substituteBytes + sizeof(wchar_t) * 2);

	const DWORD size = sizeof(DWORD) + sizeof(WORD) + sizeof(WORD) + data.dataLength;
	const BOOL set = DeviceIoControl(handle, FSCTL_SET_REPARSE_POINT, &data, size,
		nullptr, 0, nullptr, nullptr);
	CloseHandle(handle);
	return set != FALSE;
}

} // namespace

int main()
{
	const std::wstring dir = L"policy_gate";
	const std::wstring root = L"policy_gate\\Scripts";
	CreateDirectoryW(dir.c_str(), nullptr);
	CreateDirectoryW(root.c_str(), nullptr);

	wchar_t fullRoot[MAX_PATH] = {0};
	GetFullPathNameW(root.c_str(), MAX_PATH, fullRoot, nullptr);
	const std::wstring rootFull(fullRoot);

	const std::wstring libraryFile = L"policy_gate\\kept.ahk";
	HANDLE created = CreateFileW(libraryFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
		FILE_ATTRIBUTE_NORMAL, nullptr);
	if (created != INVALID_HANDLE_VALUE)
		CloseHandle(created);

	ahkdeck::AiScriptPolicy policy;
	policy.roots.push_back(root);
	policy.files.push_back(libraryFile);

	std::wstring canonical;
	std::string error;

	Check(ahkdeck::ResolveAiScriptPath(policy, L"a.ahk", true, canonical, error), "relative name allowed");
	Check(canonical == rootFull + L"\\a.ahk", "relative name resolves under the root");

	Check(ahkdeck::ResolveAiScriptPath(policy, L"sub\\b.AHK", true, canonical, error), "subdir + uppercase extension");
	Check(ahkdeck::ResolveAiScriptPath(policy, rootFull + L"\\c.ahk", true, canonical, error), "absolute inside allowed");
	Check(ahkdeck::ResolveAiScriptPath(policy, libraryFile, true, canonical, error), "library file explicitly allowed");

	error.clear();
	Check(!ahkdeck::ResolveAiScriptPath(policy, L"..\\evil.ahk", true, canonical, error), "parent escape denied");
	Check(!error.empty(), "parent escape has a reason");

	Check(!ahkdeck::ResolveAiScriptPath(policy, L"C:\\Windows\\evil.ahk", true, canonical, error),
		"absolute outside denied");
	Check(!ahkdeck::ResolveAiScriptPath(policy, L"..\\..\\kept.ahk", true, canonical, error),
		"escape to a library file denied");

	Check(!ahkdeck::ResolveAiScriptPath(policy, L"notes.txt", true, canonical, error), "non-.ahk denied");
	Check(!ahkdeck::ResolveAiScriptPath(policy, L"evil.ahk.txt", true, canonical, error), "double extension denied");
	Check(!ahkdeck::ResolveAiScriptPath(policy, L"CON.ahk", true, canonical, error), "reserved device name denied");
	Check(!ahkdeck::ResolveAiScriptPath(policy, L"CON.foo.ahk", true, canonical, error),
		"reserved device name with an extra extension segment is still denied");
	// Windows' GetFullPathNameW strips a trailing dot, so this either resolves to
	// "trailing.ahk" or is rejected - both are safe; it must never keep a trailing dot.
	{
		error.clear();
		const bool resolved = ahkdeck::ResolveAiScriptPath(policy, L"trailing.ahk.", true, canonical, error);
		const std::wstring suffix = L"trailing.ahk";
		const bool normalized = resolved && canonical.size() >= suffix.size()
			&& canonical.compare(canonical.size() - suffix.size(), suffix.size(), suffix) == 0;
		Check(!resolved || normalized, "trailing dot is normalized or denied");
	}
	Check(!ahkdeck::ResolveAiScriptPath(policy, L"stream.ahk:bad", true, canonical, error), "alternate stream denied");
	Check(!ahkdeck::ResolveAiScriptPath(policy, L"", true, canonical, error), "empty path denied");

	// Read shares the write rules.
	Check(ahkdeck::ResolveAiScriptPath(policy, L"a.ahk", false, canonical, error), "read inside allowed");
	Check(!ahkdeck::ResolveAiScriptPath(policy, L"..\\evil.ahk", false, canonical, error), "read escape denied");

	// No roots means no relative resolution at all.
	{
		ahkdeck::AiScriptPolicy empty;
		Check(!ahkdeck::ResolveAiScriptPath(empty, L"a.ahk", true, canonical, error), "no root -> relative denied");
	}

	// m160: a junction inside the root must not smuggle a request outside.
	{
		const std::wstring outside = dir + L"\\outside";
		CreateDirectoryW(outside.c_str(), nullptr);
		HANDLE out = CreateFileW((outside + L"\\out.ahk").c_str(), GENERIC_WRITE, 0,
			nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (out != INVALID_HANDLE_VALUE)
			CloseHandle(out);
		const bool made = CreateJunction(root + L"\\jump", outside);
		Check(made, "junction fixture created");
		if (made)
		{
			error.clear();
			Check(!ahkdeck::ResolveAiScriptPath(policy, L"jump\\out.ahk", true, canonical, error),
				"junction escape denied");
			Check(error.find("reparse") != std::string::npos, "junction denial names the reparse point");
			RemoveDirectoryW((root + L"\\jump").c_str());
		}
		DeleteFileW((outside + L"\\out.ahk").c_str());
		RemoveDirectoryW(outside.c_str());
	}

	// m254-9: policy.files is a scan snapshot. A write may only reach a listed
	// file that still exists as a plain file outside the roots; new files are
	// allowed only under a root.
	{
		const std::wstring explicitDir = dir + L"\\explicit_only";
		CreateDirectoryW(explicitDir.c_str(), nullptr);
		const std::wstring explicitFile = explicitDir + L"\\listed.ahk";
		HANDLE listed = CreateFileW(explicitFile.c_str(), GENERIC_WRITE, 0, nullptr,
			CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		Check(listed != INVALID_HANDLE_VALUE, "explicit file fixture created");
		if (listed != INVALID_HANDLE_VALUE)
			CloseHandle(listed);

		wchar_t fullExplicit[MAX_PATH] = {0};
		GetFullPathNameW(explicitFile.c_str(), MAX_PATH, fullExplicit, nullptr);
		const std::wstring explicitFull(fullExplicit);

		ahkdeck::AiScriptPolicy explicitPolicy;
		explicitPolicy.roots.push_back(rootFull);
		explicitPolicy.files.push_back(explicitFull);

		error.clear();
		Check(ahkdeck::ResolveAiScriptPath(explicitPolicy, explicitFull, true, canonical, error)
			&& canonical == explicitFull, "existing explicit file outside roots allows write");
		error.clear();
		Check(ahkdeck::ResolveAiScriptPath(explicitPolicy, explicitFull, false, canonical, error)
			&& canonical == explicitFull, "existing explicit file outside roots still resolves for read");

		// A directory named like an .ahk file is not a regular script file.
		const std::wstring fakeDir = explicitDir + L"\\folder.ahk";
		if (CreateDirectoryW(fakeDir.c_str(), nullptr))
		{
			wchar_t fullFake[MAX_PATH] = {0};
			GetFullPathNameW(fakeDir.c_str(), MAX_PATH, fullFake, nullptr);
			const std::wstring fakeFull(fullFake);
			ahkdeck::AiScriptPolicy dirPolicy;
			dirPolicy.roots.push_back(rootFull);
			dirPolicy.files.push_back(fakeFull);
			error.clear();
			const bool dirDenied = !ahkdeck::ResolveAiScriptPath(dirPolicy, fakeFull, true, canonical, error);
			Check(dirDenied && canonical.empty() && !error.empty(),
				"explicit .ahk directory outside roots is refused for write");
			Check(error.find("regular file") != std::string::npos,
				"directory denial explains it is not a regular file");
		}
		RemoveDirectoryW(fakeDir.c_str());

		Check(DeleteFileW(explicitFull.c_str()) != FALSE
			&& GetFileAttributesW(explicitFull.c_str()) == INVALID_FILE_ATTRIBUTES,
			"explicit file fixture removed");
		error.clear();
		const bool deletedDenied = !ahkdeck::ResolveAiScriptPath(explicitPolicy, explicitFull, true, canonical, error);
		Check(deletedDenied && canonical.empty(), "deleted explicit file outside roots refuses write");
		Check(error.find("does not exist") != std::string::npos
			&& error.find("refusing to create") != std::string::npos,
			"deleted explicit file denial explains it will not be recreated");
		Check(GetFileAttributesW(explicitFull.c_str()) == INVALID_FILE_ATTRIBUTES,
			"refused write does not create the deleted explicit file");
		error.clear();
		Check(ahkdeck::ResolveAiScriptPath(explicitPolicy, explicitFull, false, canonical, error)
			&& canonical == explicitFull,
			"deleted explicit file still resolves for read (aForWrite=false unchanged)");

		const std::wstring newUnderRoot = rootFull + L"\\fresh-created-by-write.ahk";
		Check(GetFileAttributesW(newUnderRoot.c_str()) == INVALID_FILE_ATTRIBUTES,
			"root fixture for a new file does not exist yet");
		error.clear();
		Check(ahkdeck::ResolveAiScriptPath(policy, newUnderRoot, true, canonical, error)
			&& canonical == newUnderRoot,
			"new absolute file under a root is allowed for write");
		RemoveDirectoryW(explicitDir.c_str());
	}

	// UNC and \\?\ device paths are out of scope for the AI tools (m160).
	error.clear();
	Check(!ahkdeck::ResolveAiScriptPath(policy, L"\\\\localhost\\c$\\evil.ahk", true, canonical, error),
		"UNC path denied");
	Check(error.find("UNC") != std::string::npos, "UNC denial names the reason");
	Check(!ahkdeck::ResolveAiScriptPath(policy, L"\\\\?\\C:\\Windows\\evil.ahk", true, canonical, error),
		"device path denied");

	// m243/A1: the #Include resolver shares canonicalize/reparse/allowlist, but
	// resolves relative names against the SCRIPT's directory, not roots[0].
	HANDLE helper = CreateFileW((rootFull + L"\\helper.ahk").c_str(), GENERIC_WRITE, 0, nullptr,
		CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (helper != INVALID_HANDLE_VALUE)
		CloseHandle(helper);
	error.clear();
	Check(ahkdeck::ResolveIncludeTarget(policy, rootFull, L"helper.ahk", canonical, error),
		"include relative to script dir allowed");
	Check(canonical == rootFull + L"\\helper.ahk", "include resolves against script dir");
	Check(!ahkdeck::ResolveIncludeTarget(policy, rootFull, L"C:\\Windows\\evil.ahk", canonical, error),
		"include absolute outside denied");
	Check(!ahkdeck::ResolveIncludeTarget(policy, L"", L"helper.ahk", canonical, error),
		"include relative without a base dir denied");
	{
		const std::wstring outside = dir + L"\\outside";
		CreateDirectoryW(outside.c_str(), nullptr);
		const bool made = CreateJunction(root + L"\\jump_inc", outside);
		Check(made, "include junction fixture created");
		if (made)
		{
			error.clear();
			Check(!ahkdeck::ResolveIncludeTarget(policy, root, L"jump_inc\\out.ahk", canonical, error),
				"include junction escape denied");
			RemoveDirectoryW((root + L"\\jump_inc").c_str());
		}
		RemoveDirectoryW(outside.c_str());
	}
	DeleteFileW((rootFull + L"\\helper.ahk").c_str());

	DeleteFileW(libraryFile.c_str());
	RemoveDirectoryW(root.c_str());
	RemoveDirectoryW(dir.c_str());

	if (gFailures)
	{
		std::printf("aipolicy: %d failure(s)\n", gFailures);
		return 1;
	}
	std::printf("aipolicy: all checks passed\n");
	return 0;
}
