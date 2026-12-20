// test/test_workspaces.cpp - external workspace records and read-only scanning.
// All fixtures and JSON round-trip data live in memory or under .temp.

#include "core/Json.h"
#include "core/Workspaces.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace
{

using ahkdeck::Json;
using ahkdeck::Workspace;
using ahkdeck::WorkspaceScan;
using ahkdeck::WorkspaceScript;
using ahkdeck::Workspaces;

int gChecks = 0;
int gFailures = 0;

void Check(bool aCondition, const char *aWhat)
{
	++gChecks;
	if (aCondition)
		std::printf("ok   %s\n", aWhat);
	else
	{
		std::printf("FAIL %s\n", aWhat);
		++gFailures;
	}
}

std::wstring Join(const std::wstring &aBase, const std::wstring &aChild)
{
	if (aBase.empty())
		return aChild;
	if (aBase.back() == L'\\')
		return aBase + aChild;
	return aBase + L"\\" + aChild;
}

std::wstring ParentOf(const std::wstring &aPath)
{
	const size_t slash = aPath.find_last_of(L"\\/");
	if (slash == std::wstring::npos)
		return std::wstring();
	if (slash == 2 && aPath.size() > 3 && aPath[1] == L':')
		return aPath.substr(0, 3);
	if (slash == 0)
		return aPath.substr(0, 1);
	return aPath.substr(0, slash);
}

std::wstring BaseName(const std::wstring &aPath)
{
	const size_t slash = aPath.find_last_of(L"\\/");
	return slash == std::wstring::npos ? aPath : aPath.substr(slash + 1);
}

bool SamePath(const std::wstring &aLeft, const std::wstring &aRight)
{
	return _wcsicmp(aLeft.c_str(), aRight.c_str()) == 0;
}

std::string ToUtf8(const std::wstring &aText)
{
	if (aText.empty())
		return std::string();
	const int bytes = WideCharToMultiByte(CP_UTF8, 0, aText.data(),
		(int)aText.size(), nullptr, 0, nullptr, nullptr);
	if (bytes <= 0)
		return std::string();
	std::string out((size_t)bytes, '\0');
	WideCharToMultiByte(CP_UTF8, 0, aText.data(), (int)aText.size(),
		out.data(), bytes, nullptr, nullptr);
	return out;
}

bool EnsureDir(const std::wstring &aPath)
{
	const DWORD attrs = GetFileAttributesW(aPath.c_str());
	if (attrs != INVALID_FILE_ATTRIBUTES)
		return (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
	const std::wstring parent = ParentOf(aPath);
	if (!parent.empty() && parent != aPath && !EnsureDir(parent))
		return false;
	if (CreateDirectoryW(aPath.c_str(), nullptr))
		return true;
	return GetLastError() == ERROR_ALREADY_EXISTS;
}

bool WriteBytes(const std::wstring &aPath, const std::string &aBytes)
{
	HANDLE file = CreateFileW(aPath.c_str(), GENERIC_WRITE, 0, nullptr,
		CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	DWORD written = 0;
	const BOOL ok = WriteFile(file, aBytes.data(), (DWORD)aBytes.size(), &written, nullptr);
	CloseHandle(file);
	return ok != FALSE && (size_t)written == aBytes.size();
}

bool ReadAllBytes(const std::wstring &aPath, std::string &aOut)
{
	aOut.clear();
	HANDLE file = CreateFileW(aPath.c_str(), GENERIC_READ,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	LARGE_INTEGER size = {};
	if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 1024 * 1024)
	{
		CloseHandle(file);
		return false;
	}
	aOut.resize((size_t)size.QuadPart);
	DWORD read = 0;
	BOOL ok = TRUE;
	if (!aOut.empty())
		ok = ReadFile(file, aOut.data(), (DWORD)aOut.size(), &read, nullptr);
	CloseHandle(file);
	return ok != FALSE && (size_t)read == aOut.size();
}

// Removes only the tree the caller built under .temp. Reparse points are
// removed as links, never traversed.
void DeleteTree(const std::wstring &aPath)
{
	const DWORD attrs = GetFileAttributesW(aPath.c_str());
	if (attrs == INVALID_FILE_ATTRIBUTES)
		return;
	if (attrs & FILE_ATTRIBUTE_DIRECTORY)
	{
		if (!(attrs & FILE_ATTRIBUTE_REPARSE_POINT))
		{
			WIN32_FIND_DATAW fd = {};
			HANDLE find = FindFirstFileW(Join(aPath, L"*").c_str(), &fd);
			if (find != INVALID_HANDLE_VALUE)
			{
				do
				{
					const std::wstring name = fd.cFileName;
					if (name == L"." || name == L"..")
						continue;
					DeleteTree(Join(aPath, name));
				} while (FindNextFileW(find, &fd));
				FindClose(find);
			}
		}
		SetFileAttributesW(aPath.c_str(), FILE_ATTRIBUTE_NORMAL);
		RemoveDirectoryW(aPath.c_str());
	}
	else
	{
		SetFileAttributesW(aPath.c_str(), FILE_ATTRIBUTE_NORMAL);
		DeleteFileW(aPath.c_str());
	}
}

bool MakeSandboxPath(std::wstring &aOut)
{
	std::vector<wchar_t> buffer(512);
	DWORD length = 0;
	for (;;)
	{
		length = GetModuleFileNameW(nullptr, buffer.data(), (DWORD)buffer.size());
		if (length == 0)
			return false;
		if ((size_t)length < buffer.size())
			break;
		buffer.resize((size_t)length + 1);
	}
	const std::wstring exe(buffer.data(), (size_t)length);
	const std::wstring temp = ParentOf(ParentOf(exe));
	if (_wcsicmp(BaseName(temp).c_str(), L".temp") != 0)
		return false;
	aOut = Join(temp, L"workspaces_test_"
		+ std::to_wstring((unsigned long)GetCurrentProcessId()));
	return true;
}

struct SandboxGuard
{
	std::wstring path;
	~SandboxGuard()
	{
		if (!path.empty())
			DeleteTree(path);
	}
};

// Builds a real NTFS junction without shelling out. Returns false when the
// volume or account cannot create one; tests that use it are conditional.
bool CreateJunction(const std::wstring &aLink, const std::wstring &aTarget)
{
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
	data.dataLength = (WORD)(sizeof(WORD) * 4 + substituteBytes + sizeof(wchar_t) * 2);

	const DWORD size = sizeof(DWORD) + sizeof(WORD) + sizeof(WORD) + data.dataLength;
	const BOOL set = DeviceIoControl(handle, FSCTL_SET_REPARSE_POINT, &data, size,
		nullptr, 0, nullptr, nullptr);
	CloseHandle(handle);
	return set != FALSE;
}

struct SnapshotEntry
{
	std::wstring relative;
	DWORD attributes = 0;
	unsigned long long size = 0;
	unsigned long long writeTime = 0;
	std::string bytes;
};

bool SnapshotDir(const std::wstring &aDir, const std::wstring &aPrefix,
	std::vector<SnapshotEntry> &aOut)
{
	WIN32_FIND_DATAW fd = {};
	HANDLE find = FindFirstFileW(Join(aDir, L"*").c_str(), &fd);
	if (find == INVALID_HANDLE_VALUE)
		return false;
	bool ok = true;
	do
	{
		const std::wstring name = fd.cFileName;
		if (name == L"." || name == L"..")
			continue;
		const std::wstring relative = aPrefix.empty() ? name : aPrefix + L"\\" + name;
		const std::wstring full = Join(aDir, name);
		SnapshotEntry entry;
		entry.relative = relative;
		entry.attributes = fd.dwFileAttributes;
		entry.size = ((unsigned long long)fd.nFileSizeHigh << 32)
			| (unsigned long long)fd.nFileSizeLow;
		entry.writeTime = ((unsigned long long)fd.ftLastWriteTime.dwHighDateTime << 32)
			| (unsigned long long)fd.ftLastWriteTime.dwLowDateTime;
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
		{
			if (!ReadAllBytes(full, entry.bytes))
				ok = false;
		}
		aOut.push_back(std::move(entry));
		if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			&& !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
		{
			if (!SnapshotDir(full, relative, aOut))
				ok = false;
		}
	} while (FindNextFileW(find, &fd));
	if (GetLastError() != ERROR_NO_MORE_FILES)
		ok = false;
	FindClose(find);
	return ok;
}

bool TakeSnapshot(const std::wstring &aRoot, std::vector<SnapshotEntry> &aOut)
{
	aOut.clear();
	if (!SnapshotDir(aRoot, L"", aOut))
		return false;
	std::sort(aOut.begin(), aOut.end(),
		[](const SnapshotEntry &a, const SnapshotEntry &b) { return a.relative < b.relative; });
	return true;
}

bool SameSnapshot(const std::vector<SnapshotEntry> &aLeft,
	const std::vector<SnapshotEntry> &aRight)
{
	if (aLeft.size() != aRight.size())
		return false;
	for (size_t i = 0; i < aLeft.size(); ++i)
	{
		const SnapshotEntry &a = aLeft[i];
		const SnapshotEntry &b = aRight[i];
		if (a.relative != b.relative || a.attributes != b.attributes || a.size != b.size
			|| a.writeTime != b.writeTime || a.bytes != b.bytes)
			return false;
	}
	return true;
}

bool SameScan(const WorkspaceScan &aLeft, const WorkspaceScan &aRight)
{
	if (aLeft.available != aRight.available || aLeft.error != aRight.error
		|| aLeft.groups != aRight.groups || aLeft.scripts.size() != aRight.scripts.size())
		return false;
	for (size_t i = 0; i < aLeft.scripts.size(); ++i)
	{
		const WorkspaceScript &a = aLeft.scripts[i];
		const WorkspaceScript &b = aRight.scripts[i];
		if (a.workspaceId != b.workspaceId || a.group != b.group
			|| a.relativeKey != b.relativeKey || a.path != b.path || a.name != b.name)
			return false;
	}
	return true;
}

} // namespace

int main()
{
	std::wstring base;
	if (!MakeSandboxPath(base))
	{
		std::printf("FAIL cannot locate .temp next to the test executable\n");
		return 1;
	}
	SandboxGuard guard;
	guard.path = base;
	DeleteTree(base);
	if (!EnsureDir(base))
	{
		std::printf("FAIL cannot create sandbox under .temp\n");
		return 1;
	}

	const std::wstring wsA = Join(base, L"wsA");
	const std::wstring wsB = Join(base, L"wsB");
	const std::wstring wsC = Join(base, L"wsC");
	const std::wstring wsMoved = Join(base, L"wsMoved");
	const std::wstring wsUnicode = Join(base, L"工作区 甲");
	const std::wstring managed = Join(base, L"managed");
	const std::wstring scriptsRoot = Join(managed, L"Scripts");
	const std::wstring tempRoot = Join(managed, L"Temp");
	const std::wstring scriptsChild = Join(scriptsRoot, L"child");
	const std::wstring tempChild = Join(tempRoot, L"child");
	const std::wstring scriptsSibling = Join(managed, L"ScriptsSibling");
	const std::wstring tempSibling = Join(managed, L"TempSibling");
	const std::wstring plainFile = Join(base, L"plain.txt");

	const std::wstring scanRoot = Join(base, L"扫描根 目录");
	const std::wstring scanAlpha = Join(scanRoot, L"alpha");
	const std::wstring scanBeta = Join(scanRoot, L"Beta");
	const std::wstring scanEmpty = Join(scanRoot, L"EmptyGroup");
	const std::wstring scanNested = Join(scanRoot, L"NestedOnly");
	const std::wstring scanUnicode = Join(scanRoot, L"中文组");
	const std::wstring scanTool = Join(scanRoot, L"tool");
	const std::wstring scanManual = Join(scanRoot, L"manual");
	const std::wstring scanHidden = Join(scanRoot, L"HiddenGroup");
	const std::wstring scanSystem = Join(scanRoot, L"SystemGroup");
	const std::wstring scanLink = Join(scanRoot, L"LinkGroup");
	const std::wstring scanLinkRoot = Join(base, L"LinkRoot");
	const std::wstring linkTarget = Join(base, L"link_target");

	bool dirsOk = true;
	auto mk = [&dirsOk](const std::wstring &p) { dirsOk = EnsureDir(p) && dirsOk; };
	mk(base);
	mk(wsA);
	mk(wsB);
	mk(wsC);
	mk(wsMoved);
	mk(wsUnicode);
	mk(scriptsRoot);
	mk(tempRoot);
	mk(scriptsChild);
	mk(tempChild);
	mk(scriptsSibling);
	mk(tempSibling);
	mk(scanRoot);
	mk(scanAlpha);
	mk(Join(scanAlpha, L"deep"));
	mk(scanBeta);
	mk(scanEmpty);
	mk(scanNested);
	mk(Join(scanNested, L"inner"));
	mk(scanUnicode);
	mk(scanTool);
	mk(Join(scanTool, L"attachments"));
	mk(scanManual);
	mk(scanHidden);
	mk(scanSystem);
	mk(linkTarget);

	bool filesOk = true;
	auto put = [&filesOk](const std::wstring &p, const char *body) {
		filesOk = WriteBytes(p, std::string(body)) && filesOk;
	};
	put(plainFile, "not a directory\n");
	put(Join(scanRoot, L"zeta.ahk"), "; zeta\n");
	put(Join(scanRoot, L"Gamma.AHK"), "; gamma\n");
	put(Join(scanRoot, L"Manual.AHK"), "; manual\n");
	put(Join(scanRoot, L"Tool.ahk"), "; tool\n");
	put(Join(scanRoot, L"AHKDeck-preview-123.ahk"), "; generated preview\n");
	put(Join(scanRoot, L"ahkdeck-preview-lower.AHK"), "; generated preview\n");
	put(Join(scanRoot, L"note.txt"), "ignored\n");
	put(Join(scanAlpha, L"b.ahk"), "; alpha b\n");
	put(Join(scanAlpha, L"z.ahk"), "; alpha z\n");
	put(Join(scanAlpha, L"skip.txt"), "ignored\n");
	put(Join(scanAlpha, L"AHKDeck-preview-alpha.ahk"), "; generated preview\n");
	put(Join(Join(scanAlpha, L"deep"), L"hidden.ahk"), "; deeper than a group\n");
	put(Join(scanBeta, L"A.AHK"), "; group a\n");
	put(Join(scanBeta, L"b.ahk"), "; group b\n");
	put(Join(scanUnicode, L"脚本.ahk"), "; unicode\n");
	put(Join(Join(scanNested, L"inner"), L"deep.ahk"), "; nested\n");
	put(Join(scanTool, L"attached.ahk"), "; attachment, never a script\n");
	put(Join(Join(scanTool, L"attachments"), L"inner.ahk"), "; attachment\n");
	put(Join(scanManual, L"ignored.ahk"), "; attachment, never a script\n");
	put(Join(scanHidden, L"hidden.ahk"), "; hidden directory, never a group\n");
	put(Join(scanSystem, L"system.ahk"), "; system directory, never a group\n");
	put(Join(linkTarget, L"outside.ahk"), "; reached only through a reparse point\n");
	Check(dirsOk && filesOk, "fixture directories and files created under .temp");
	if (!dirsOk || !filesOk)
		return 1;

	const bool hiddenMarked = SetFileAttributesW(scanHidden.c_str(),
		FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN) != FALSE;
	const bool systemMarked = SetFileAttributesW(scanSystem.c_str(),
		FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_SYSTEM) != FALSE;
	Check(hiddenMarked && systemMarked, "fixture directories marked hidden and system");
	// Reparse-point fixtures are optional: only assert them when this volume
	// and account can create a real junction.
	const bool linkMade = CreateJunction(scanLink, linkTarget);
	const bool linkRootMade = CreateJunction(scanLinkRoot, scanAlpha);

	// An unpaired surrogate in a file name cannot be encoded losslessly as
	// UTF-8; create it when NTFS accepts it and expect the scan to skip it.
	const std::wstring badUtf8Leaf = std::wstring(L"bad-") + (wchar_t)0xD800 + L".ahk";
	const bool badUtf8Created = WriteBytes(Join(scanAlpha, badUtf8Leaf), "; invalid utf-16 name\n");

	// --- identity and add-local validation ---------------------------------
	Workspaces ws;
	ws.Load(Json::MakeObject());
	Check(std::string(Workspaces::BuiltinId()) == "builtin", "BuiltinId is fixed builtin");
	Check(ws.Items().empty() && ws.Find(Workspaces::BuiltinId()) < 0,
		"external Items never contain the builtin workspace");

	// --- shared group-folder name rule -------------------------------------
	{
		std::string normalized = "stale";
		Check(Workspaces::ValidateGroupName("  Group 甲 \t", &normalized)
			&& normalized == "Group 甲", "ValidateGroupName trims surrounding ASCII whitespace");
		normalized = "stale";
		Check(Workspaces::ValidateGroupName("plain", &normalized) && normalized == "plain",
			"ValidateGroupName accepts a plain name and returns it unchanged");
		Check(Workspaces::ValidateGroupName("plain"),
			"ValidateGroupName works without an output parameter");
		// Surrounding ASCII whitespace is trimmed before the tail checks, so a
		// raw trailing space is normalised away rather than rejected.
		normalized = "stale";
		Check(Workspaces::ValidateGroupName("trailing-space ", &normalized)
			&& normalized == "trailing-space",
			"ValidateGroupName strips a trailing ASCII space and outputs the trimmed name");
		const char *invalidNames[] = {
			"", " \t ", ".", "..", "..\\x", "a/b", "a:b", "a?b", "tail.", "tail .",
			"a*b", "a\"b", "a<b", "a>b", "a|b", "a\\b", "a=b", "bad\x01name", "bad\x7Fname"
		};
		bool invalidOk = true;
		for (const char *name : invalidNames)
		{
			std::string out = "sentinel";
			if (Workspaces::ValidateGroupName(name, &out) || !out.empty())
				invalidOk = false;
		}
		Check(invalidOk,
			"ValidateGroupName refuses empty, dot, separator, illegal-character and trailing-dot names");
		std::string malformed = "ok";
		malformed.push_back('\xFF');
		std::string malformedOut = "sentinel";
		Check(!Workspaces::ValidateGroupName(malformed, &malformedOut) && malformedOut.empty(),
			"ValidateGroupName refuses malformed UTF-8 and clears the output");
		std::string cleared = "sentinel";
		Check(!Workspaces::ValidateGroupName("bad/name") && !Workspaces::ValidateGroupName("bad/name", &cleared)
			&& cleared.empty(), "ValidateGroupName failure clears the output and tolerates a null output");
	}

	Workspace added;
	std::string error = "stale";
	const bool addOk = ws.AddLocal(wsA + L"\\", scriptsRoot, tempRoot, &added, &error);
	Check(addOk && error.empty(), "AddLocal accepts an existing empty local directory");
	Check(added.id.size() == 19 && added.id.compare(0, 3, "ws-") == 0,
		"generated id has the ws- prefix and sixteen hex digits");
	bool hex = added.id.size() == 19;
	for (size_t i = 3; i < added.id.size() && hex; ++i)
	{
		const char c = added.id[i];
		hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
	}
	Check(hex, "generated id uses lowercase hexadecimal digits");
	Check(!added.id.empty() && SamePath(added.path, wsA) && added.path.back() != L'\\',
		"AddLocal canonicalises the path and strips the trailing separator");
	Check(added.alias == "wsA", "default alias is the directory leaf");
	Check(added.enabled && !added.collapsed, "new workspace is enabled and expanded");
	Check(ws.Items().size() == 1 && ws.Find(added.id) == 0
		&& ws.Items()[0].id == added.id, "added workspace is stored and findable");
	const std::string idA = added.id;

	Workspace unicode;
	error = "stale";
	const bool unicodeOk = ws.AddLocal(wsUnicode, scriptsRoot, tempRoot, &unicode, &error);
	Check(unicodeOk && error.empty() && unicode.alias == "工作区 甲"
		&& SamePath(unicode.path, wsUnicode), "Unicode directory gets its leaf as UTF-8 alias");
	const std::string idUnicode = unicode.id;

	Workspace dup;
	dup.id = "sentinel";
	error.clear();
	Check(!ws.AddLocal(wsA + L"\\sub\\..\\", scriptsRoot, tempRoot, &dup, &error)
		&& !error.empty(), "duplicate directory after normalisation is refused");
	Check(dup.id == "sentinel" && ws.Items().size() == 2,
		"refused duplicate stores nothing and leaves the output untouched");

	auto rejects = [&ws, &scriptsRoot, &tempRoot](const std::wstring &aPath, const char *aWhat) {
		Workspace out;
		std::string why;
		const bool refused = !ws.AddLocal(aPath, scriptsRoot, tempRoot, &out, &why)
			&& !why.empty() && out.id.empty();
		Check(refused, aWhat);
	};
	rejects(Join(base, L"missing-workspace"), "missing directory is refused");
	rejects(plainFile, "a regular file is refused");
	rejects(L"\\\\server\\share\\ws", "UNC path is refused");
	rejects(L"\\\\?\\" + wsB, "extended device path is refused");
	rejects(L"\\\\.\\PhysicalDrive0", "Win32 device namespace path is refused");
	rejects(L"relative\\workspace", "relative path is refused");

	rejects(scriptsRoot, "managed scripts root itself is refused");
	rejects(scriptsChild, "a directory inside managed scripts root is refused");
	rejects(tempRoot, "managed temp root itself is refused");
	rejects(tempChild, "a directory inside managed temp root is refused");
	rejects(managed, "a parent containing a managed root is refused");
	rejects(managed + L"\\ScriptsSibling\\..", "normalised parent of a managed root is refused");
	Check(ws.Items().size() == 2, "all refused additions leave Items unchanged");

	Workspace sibling;
	error = "stale";
	Check(ws.AddLocal(scriptsSibling, scriptsRoot, tempRoot, &sibling, &error) && error.empty(),
		"managed-root name prefix without a path boundary is not an overlap");
	Check(ws.Remove(sibling.id), "scripts sibling fixture removed");
	error = "stale";
	Check(ws.AddLocal(tempSibling, scriptsRoot, tempRoot, &sibling, &error) && error.empty(),
		"temp-root name prefix without a path boundary is not an overlap");
	Check(ws.Remove(sibling.id) && ws.Items().size() == 2, "temp sibling fixture removed");

	// --- flags and alias edits ---------------------------------------------
	const int unicodeIndex = ws.Find(idUnicode);
	Check(ws.SetEnabled(idUnicode, false) && !ws.Items()[(size_t)unicodeIndex].enabled,
		"SetEnabled persists false");
	Check(!ws.SetEnabled("missing-workspace", true), "SetEnabled refuses an unknown id");
	Check(ws.SetCollapsed(idUnicode, true) && ws.Items()[(size_t)unicodeIndex].collapsed,
		"SetCollapsed persists true");
	Check(!ws.SetCollapsed("missing-workspace", true), "SetCollapsed refuses an unknown id");
	error = "stale";
	Check(ws.SetAlias(idUnicode, "  自定义 别名  ", &error) && error.empty()
		&& ws.Items()[(size_t)unicodeIndex].alias == "自定义 别名",
		"SetAlias trims ASCII whitespace and stores UTF-8");
	error.clear();
	Check(!ws.SetAlias(idUnicode, " \t ", &error) && !error.empty()
		&& ws.Items()[(size_t)unicodeIndex].alias == "自定义 别名",
		"blank alias is refused and keeps the previous alias");
	error.clear();
	Check(!ws.SetAlias("missing-workspace", "x", &error) && !error.empty(),
		"SetAlias refuses an unknown id");

	// --- save / load round trip and unknown fields -------------------------
	Json root = Json::MakeObject();
	root.Set("theme", Json("dark"));
	root.Set("cursor", Json((double)17));
	Json other = Json::MakeObject();
	other.Set("keep", Json("yes"));
	root.Set("other", other);
	Json oldNode = Json::MakeObject();
	oldNode.Set("future", Json("kept"));
	oldNode.Set("version", Json((double)9));
	root.Set("workspaces", oldNode);
	ws.Save(root);

	const Json &savedNode = root["workspaces"];
	Check(savedNode["version"].AsInt() == 1, "Save writes schema version 1");
	Check(root["theme"].AsString() == "dark" && root["cursor"].AsInt() == 17
		&& root["other"]["keep"].AsString() == "yes",
		"Save preserves unrelated root members");
	Check(savedNode["future"].AsString() == "kept",
		"Save preserves unknown members of the workspaces node");
	const Json &savedItems = savedNode["items"];
	Check(savedItems.IsArray() && savedItems.Size() == 2,
		"Save writes one record per external workspace");
	const std::string savedText = root.Dump();
	const std::string savedWorkingPath = ToUtf8(ws.Items()[(size_t)unicodeIndex].path);
	if (savedItems.IsArray() && savedItems.Size() == 2)
	{
		const Json &first = savedItems[0];
		const Json &second = savedItems[1];
		Check(first["id"].AsString() == idA && first["path"].AsString() == ToUtf8(added.path)
			&& first["alias"].AsString() == "wsA" && first["enabled"].AsBool(false)
			&& !first["collapsed"].AsBool(true), "first saved record matches the workspace");
		Check(second["id"].AsString() == idUnicode
			&& second["path"].AsString() == savedWorkingPath
			&& second["alias"].AsString() == "自定义 别名"
			&& !second["enabled"].AsBool(true) && second["collapsed"].AsBool(false),
			"second saved record keeps UTF-8 path, alias and flags");
	}
	Check(savedText.find("工作区 甲") != std::string::npos
		&& savedText.find("自定义 别名") != std::string::npos,
		"non-ASCII path and alias appear as raw UTF-8 in serialized JSON");

	Json reparsed;
	std::string parseError;
	Check(Json::Parse(savedText, reparsed, parseError) && parseError.empty(),
		"saved JSON reparses");
	Workspaces reloaded;
	reloaded.Load(reparsed);
	bool sameItems = reloaded.Items().size() == ws.Items().size();
	for (size_t i = 0; sameItems && i < ws.Items().size(); ++i)
	{
		const Workspace &a = ws.Items()[i];
		const Workspace &b = reloaded.Items()[i];
		sameItems = a.id == b.id && a.path == b.path && a.alias == b.alias
			&& a.enabled == b.enabled && a.collapsed == b.collapsed;
	}
	Check(sameItems, "Load restores ids, wide paths, aliases and flags after JSON round trip");
	Json savedAgain = Json::MakeObject();
	reloaded.Save(savedAgain);
	Check(savedAgain["workspaces"]["items"].Dump() == savedItems.Dump(),
		"Save -> Load -> Save is stable");

	// --- bad stored records are skipped ------------------------------------
	Json badRoot = Json::MakeObject();
	badRoot.Set("keep", Json(true));
	Json badNode = Json::MakeObject();
	badNode.Set("version", Json(1.0));
	Json badItems = Json::MakeArray();
	auto addStored = [&badItems](const Json &aItem) { badItems.Push(aItem); };
	{
		Json item = Json::MakeObject();
		item.Set("id", Json("w-one"));
		item.Set("path", Json(ToUtf8(wsA) + "\\"));
		item.Set("alias", Json("  第一个  "));
		item.Set("enabled", Json(false));
		item.Set("collapsed", Json(true));
		addStored(item);
	}
	{
		Json item = Json::MakeObject();
		item.Set("id", Json("w-two"));
		item.Set("path", Json("Z:\\missing-ws"));
		addStored(item);
	}
	{
		Json item = Json::MakeObject();
		item.Set("id", Json("w-root"));
		item.Set("path", Json("Z:\\"));
		addStored(item);
	}
	std::string duplicatePath = ToUtf8(wsA);
	for (char &c : duplicatePath)
	{
		if (c == '\\')
			c = '/';
	}
	duplicatePath += "/";
	auto badObject = [&badItems](const char *aId, const Json &aPath, const char *aField,
		const Json &aValue) {
		Json item = Json::MakeObject();
		if (aId)
			item.Set("id", Json(aId));
		item.Set("path", aPath);
		if (aField)
			item.Set(aField, aValue);
		badItems.Push(item);
	};
	badObject("w-one", Json("Z:\\duplicate-id"), nullptr, Json());
	badObject("w-dup-path", Json(duplicatePath), nullptr, Json());
	badObject("builtin", Json("Z:\\builtin-exact"), nullptr, Json());
	badObject("BUILTIN", Json("Z:\\builtin-upper"), nullptr, Json());
	badObject("", Json("Z:\\empty-id"), nullptr, Json());
	badObject(nullptr, Json("Z:\\missing-id"), nullptr, Json());
	{
		Json item = Json::MakeObject();
		item.Set("id", Json((double)7));
		item.Set("path", Json("Z:\\numeric-id"));
		addStored(item);
	}
	badObject("w-no-path", Json(), nullptr, Json());
	badObject("w-num-path", Json((double)3), nullptr, Json());
	badObject("w-empty-path", Json(""), nullptr, Json());
	badObject("w-rel-path", Json("relative\\ws"), nullptr, Json());
	badObject("w-unc-path", Json("\\\\server\\share\\ws"), nullptr, Json());
	badObject("w-device-path", Json("\\\\?\\Z:\\ws"), nullptr, Json());
	badObject("w-bad-alias", Json("Z:\\bad-alias"), "alias", Json((double)5));
	badObject("w-bad-enabled", Json("Z:\\bad-enabled"), "enabled", Json("yes"));
	badObject("w-bad-collapsed", Json("Z:\\bad-collapsed"), "collapsed", Json((double)1));
	{
		std::string invalidPath = "Z:\\";
		invalidPath.push_back('\xFF');
		badObject("w-invalid-path", Json(invalidPath), nullptr, Json());
		std::string invalidAlias = "ok";
		invalidAlias.push_back('\xFF');
		badObject("w-invalid-alias", Json("Z:\\bad-alias-bytes"), "alias", Json(invalidAlias));
	}
	addStored(Json("not-an-object"));
	addStored(Json());
	badNode.Set("items", badItems);
	badRoot.Set("workspaces", badNode);

	Workspaces tolerant = ws;
	tolerant.Load(badRoot);
	Check(tolerant.Items().size() == 3,
		"Load keeps only the three valid distinct records and skips every bad item");
	if (tolerant.Items().size() == 3)
	{
		const Workspace &one = tolerant.Items()[0];
		const Workspace &two = tolerant.Items()[1];
		const Workspace &drive = tolerant.Items()[2];
		Check(one.id == "w-one" && one.path == wsA && one.alias == "第一个"
			&& !one.enabled && one.collapsed, "first stored record keeps trimmed alias and flags");
		Check(two.id == "w-two" && SamePath(two.path, L"Z:\\missing-ws")
			&& two.alias == "missing-ws" && two.enabled && !two.collapsed,
			"missing booleans default true/false and a missing alias uses the leaf");
		Check(drive.id == "w-root" && drive.path == L"Z:\\" && drive.alias == "Z:\\",
			"drive root defaults to its full path as alias");
	}
	Json noItemsRoot = Json::MakeObject();
	Json brokenNode = Json::MakeObject();
	brokenNode.Set("items", Json("not-an-array"));
	noItemsRoot.Set("workspaces", brokenNode);
	tolerant.Load(noItemsRoot);
	Check(tolerant.Items().empty(), "Load clears prior items when the items field is invalid");

	// --- duplicate ids are ASCII case-insensitive on Load -------------------
	Json dupIdRoot = Json::MakeObject();
	Json dupIdNode = Json::MakeObject();
	Json dupIdItems = Json::MakeArray();
	auto addIdItem = [&dupIdItems](const char *aId, const std::wstring &aPath, const char *aAlias) {
		Json item = Json::MakeObject();
		item.Set("id", Json(aId));
		item.Set("path", Json(ToUtf8(aPath)));
		item.Set("alias", Json(aAlias));
		dupIdItems.Push(item);
	};
	addIdItem("w-x", wsA, "first-x");
	addIdItem("W-X", wsB, "upper-x");
	addIdItem("w-x", wsC, "repeat-x");
	addIdItem("w-y", wsC, "first-y");
	addIdItem("w-Y", wsMoved, "mixed-y");
	addIdItem("w-z", wsMoved, "only-z");
	dupIdNode.Set("version", Json(1.0));
	dupIdNode.Set("items", dupIdItems);
	dupIdRoot.Set("workspaces", dupIdNode);
	Workspaces idTolerant;
	idTolerant.Load(dupIdRoot);
	bool dupIdOk = idTolerant.Items().size() == 3;
	if (dupIdOk)
	{
		dupIdOk = idTolerant.Items()[0].id == "w-x" && idTolerant.Items()[0].alias == "first-x"
			&& SamePath(idTolerant.Items()[0].path, wsA)
			&& idTolerant.Items()[1].id == "w-y" && idTolerant.Items()[1].alias == "first-y"
			&& SamePath(idTolerant.Items()[1].path, wsC)
			&& idTolerant.Items()[2].id == "w-z" && idTolerant.Items()[2].alias == "only-z"
			&& SamePath(idTolerant.Items()[2].path, wsMoved);
	}
	Check(dupIdOk, "Load skips records whose ids differ only in ASCII case and keeps the first");
	Check(idTolerant.Find("w-x") == 0 && idTolerant.Find("W-X") < 0 && idTolerant.Find("w-y") == 1
		&& idTolerant.Find("w-z") == 2, "case-insensitive duplicate ids never both load");

	// --- relocate: validates like AddLocal but preserves identity -----------
	Workspace addedC;
	error = "stale";
	Check(ws.AddLocal(wsC, scriptsRoot, tempRoot, &addedC, &error) && error.empty(),
		"third workspace added for relocation collision checks");
	const std::string idC = addedC.id;

	error = "stale";
	Check(ws.Relocate(idA, wsB + L"\\", scriptsRoot, tempRoot, &error) && error.empty(),
		"Relocate to a free directory succeeds");
	const int relocA = ws.Find(idA);
	const bool aMovedOk = relocA >= 0 && ws.Items()[(size_t)relocA].id == idA
		&& SamePath(ws.Items()[(size_t)relocA].path, wsB)
		&& ws.Items()[(size_t)relocA].alias == "wsA"
		&& ws.Items()[(size_t)relocA].enabled && !ws.Items()[(size_t)relocA].collapsed;
	Check(aMovedOk, "Relocate keeps id, alias and flags and changes only path");
	Check(!ws.AddLocal(wsB, scriptsRoot, tempRoot, nullptr, &error) && !error.empty(),
		"new relocated path is now a duplicate");
	auto aUnchanged = [&ws, &idA, &wsB]() {
		const int index = ws.Find(idA);
		return index >= 0 && ws.Items()[(size_t)index].id == idA
			&& SamePath(ws.Items()[(size_t)index].path, wsB)
			&& ws.Items()[(size_t)index].alias == "wsA"
			&& ws.Items()[(size_t)index].enabled && !ws.Items()[(size_t)index].collapsed;
	};
	error.clear();
	Check(!ws.Relocate(idA, wsC, scriptsRoot, tempRoot, &error) && !error.empty() && aUnchanged(),
		"Relocate refuses a path used by another workspace and keeps the old path");
	error.clear();
	Check(!ws.Relocate(idA, scriptsChild, scriptsRoot, tempRoot, &error) && !error.empty()
		&& aUnchanged(), "Relocate refuses a directory inside managed scripts root");
	error.clear();
	Check(!ws.Relocate(idA, tempRoot, scriptsRoot, tempRoot, &error) && !error.empty()
		&& aUnchanged(), "Relocate refuses managed temp root");
	error.clear();
	Check(!ws.Relocate(idA, managed, scriptsRoot, tempRoot, &error) && !error.empty()
		&& aUnchanged(), "Relocate refuses a parent of managed roots");
	error.clear();
	Check(!ws.Relocate(idA, plainFile, scriptsRoot, tempRoot, &error) && !error.empty()
		&& aUnchanged(), "Relocate refuses a regular file");
	error.clear();
	Check(!ws.Relocate(idA, Join(base, L"missing-relocate"), scriptsRoot, tempRoot, &error)
		&& !error.empty() && aUnchanged(), "Relocate refuses a missing directory");
	error.clear();
	Check(!ws.Relocate(idA, L"\\\\server\\share\\move", scriptsRoot, tempRoot, &error)
		&& !error.empty() && aUnchanged(), "Relocate refuses a UNC path");
	error = "stale";
	Check(ws.Relocate(idA, wsB + L"\\", scriptsRoot, tempRoot, &error) && error.empty()
		&& aUnchanged(), "Relocate to the workspace's own path is a successful no-op");
	Check(!ws.Relocate("missing-workspace", wsMoved, scriptsRoot, tempRoot, &error)
		&& !error.empty(), "Relocate refuses an unknown id");

	error = "stale";
	Check(ws.Relocate(idUnicode, wsMoved, scriptsRoot, tempRoot, &error) && error.empty(),
		"second workspace relocates");
	const int relocU = ws.Find(idUnicode);
	const bool uMovedOk = relocU >= 0 && ws.Items()[(size_t)relocU].id == idUnicode
		&& SamePath(ws.Items()[(size_t)relocU].path, wsMoved)
		&& ws.Items()[(size_t)relocU].alias == "自定义 别名"
		&& !ws.Items()[(size_t)relocU].enabled && ws.Items()[(size_t)relocU].collapsed;
	Check(uMovedOk, "Relocate keeps the custom UTF-8 alias and both stored flags");
	const int stillC = ws.Find(idC);
	Check(stillC >= 0 && SamePath(ws.Items()[(size_t)stillC].path, wsC)
		&& ws.Items()[(size_t)stillC].alias == "wsC", "other workspaces are untouched");

	// The relocated workspace kept idA (derived from the old path). Adding the
	// vacated original path must get a suffixed id instead of being refused as
	// an "id conflict" with that relocated record.
	Workspace oldPathAgain;
	error = "stale";
	Check(ws.AddLocal(wsA, scriptsRoot, tempRoot, &oldPathAgain, &error) && error.empty()
		&& oldPathAgain.id == idA + "-2" && SamePath(oldPathAgain.path, wsA),
		"re-adding the old path after Relocate gets a suffixed id, not an id conflict");
	Check(ws.Find(idA + "-2") >= 0 && ws.Find(idA) >= 0
		&& SamePath(ws.Items()[(size_t)ws.Find(idA)].path, wsB),
		"relocated workspace and re-added old path are both stored under distinct ids");

	// --- remove, stable ids, defaults on re-add ----------------------------
	const size_t beforeRemove = ws.Items().size();
	Check(ws.Remove(idC) && ws.Find(idC) < 0 && ws.Items().size() == beforeRemove - 1,
		"Remove deletes the external workspace record");
	Check(!ws.Remove(idC), "removing a missing id returns false");
	Check(!ws.Remove(Workspaces::BuiltinId()), "removing builtin never touches Items");
	Workspace readded;
	error = "stale";
	Check(ws.AddLocal(wsC, scriptsRoot, tempRoot, &readded, &error) && error.empty()
		&& readded.id == idC, "re-adding a removed directory regenerates the same stable id");
	Check(readded.enabled && !readded.collapsed && readded.alias == "wsC",
		"re-added workspace starts enabled, expanded and with the default alias");

	// --- group registration, rename and JSON round trip --------------------
	{
		Workspaces registry;
		registry.Load(Json::MakeObject());
		Workspace regA;
		Workspace regB;
		std::string regError = "stale";
		const bool regAOk = registry.AddLocal(wsA, scriptsRoot, tempRoot, &regA, &regError)
			&& regError.empty();
		regError = "stale";
		const bool regBOk = registry.AddLocal(wsB, scriptsRoot, tempRoot, &regB, &regError)
			&& regError.empty();
		Check(regAOk && regBOk, "group registry fixture workspaces added");
		const std::string regIdA = regA.id;
		const std::string regIdB = regB.id;
		const std::string builtin = Workspaces::BuiltinId();
		const std::vector<std::string> regAFinal = { "FOO", "外部甲组" };
		const std::vector<std::string> regBFinal = { "Beta", "外部乙组" };

		Check(registry.RegisteredGroups(builtin).empty(),
			"builtin workspace starts with no registered groups");
		Check(registry.RegisteredGroups("missing-workspace").empty(),
			"unknown workspace reports no registered groups");
		Check(registry.RegisteredGroups(regIdA).empty() && registry.RegisteredGroups(regIdB).empty(),
			"external workspaces start with no registered groups");

		regError = "stale";
		Check(registry.RegisterGroup(builtin, "  Foo\t", &regError) && regError.empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "Foo" },
			"RegisterGroup trims and stores a builtin group");
		regError = "stale";
		Check(registry.RegisterGroup(builtin, "foo", &regError) && regError.empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "Foo" },
			"RegisterGroup ignores a builtin duplicate differing only in ASCII case");
		Check(registry.RegisteredGroups("BUILTIN") == std::vector<std::string>{ "Foo" },
			"RegisteredGroups finds the builtin workspace ASCII case-insensitively");
		regError.clear();
		Check(!registry.RegisterGroup(builtin, "bad/name", &regError) && !regError.empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "Foo" },
			"RegisterGroup refuses an invalid builtin name without changing state");
		regError.clear();
		Check(!registry.RegisterGroup("missing-workspace", "Valid", &regError) && !regError.empty(),
			"RegisterGroup refuses an unknown workspace");
		Check(registry.RegisteredGroups(builtin) == std::vector<std::string>{ "Foo" }
			&& registry.RegisteredGroups(regIdA).empty(),
			"refused registrations leave every workspace unchanged");

		regError = "stale";
		Check(registry.RegisterGroup(regIdA, "  外部组  ", &regError) && regError.empty()
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "外部组" }
			&& registry.RegisteredGroups(regIdB).empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "Foo" },
			"RegisterGroup stores a trimmed external group on that workspace only");
		regError = "stale";
		Check(registry.RegisterGroup(regIdA, "Tools", &regError) && regError.empty()
			&& registry.RegisterGroup(regIdA, "tools", &regError) && regError.empty()
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "外部组", "Tools" },
			"RegisterGroup de-duplicates external groups ASCII case-insensitively");
		regError = "stale";
		Check(registry.RegisterGroup(regIdB, "Beta", &regError) && regError.empty()
			&& registry.RegisteredGroups(regIdB) == std::vector<std::string>{ "Beta" },
			"a second external workspace keeps its own registered groups");

		// Registered as "Foo"; the caller passes "foo" as the old name.
		regError = "stale";
		Check(registry.RenameRegisteredGroup(builtin, "foo", "Bar", &regError) && regError.empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "Bar" },
			"RenameRegisteredGroup renames Foo to Bar when the old name differs only in case");
		regError = "stale";
		Check(registry.RenameRegisteredGroup(builtin, "bar", "BAR", &regError) && regError.empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "BAR" },
			"RenameRegisteredGroup allows a case-only rename of the same group");
		regError = "stale";
		Check(registry.RegisterGroup(builtin, "Gamma", &regError) && regError.empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "BAR", "Gamma" },
			"second builtin group registered for collision checks");
		regError.clear();
		Check(!registry.RenameRegisteredGroup(builtin, "gamma", "bar", &regError) && !regError.empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "BAR", "Gamma" },
			"RenameRegisteredGroup refuses a new name colliding ASCII case-insensitively with another group");
		Check(regError.find("已经登记") != std::string::npos,
			"colliding builtin rename reports the duplicate registration");
		regError = "stale";
		Check(!registry.RenameRegisteredGroup(builtin, "missing", "Fresh", &regError) && !regError.empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "BAR", "Gamma" },
			"RenameRegisteredGroup refuses an old name that is not registered");
		regError.clear();
		Check(!registry.RenameRegisteredGroup(builtin, "bar", "bad/name", &regError) && !regError.empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "BAR", "Gamma" },
			"RenameRegisteredGroup validates the new name and leaves state unchanged");
		regError.clear();
		Check(!registry.RenameRegisteredGroup("missing-workspace", "bar", "X", &regError) && !regError.empty()
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "BAR", "Gamma" },
			"RenameRegisteredGroup refuses an unknown workspace");

		regError = "stale";
		Check(registry.RenameRegisteredGroup(regIdA, "tools", "Foo", &regError) && regError.empty()
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "外部组", "Foo" }
			&& registry.RegisteredGroups(regIdB) == std::vector<std::string>{ "Beta" }
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "BAR", "Gamma" },
			"external rename matches the old name case-insensitively and touches only its own workspace");
		regError = "stale";
		Check(registry.RenameRegisteredGroup(regIdA, "foo", "FOO", &regError) && regError.empty()
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "外部组", "FOO" },
			"external workspace allows a case-only self rename");
		regError = "stale";
		Check(registry.RegisterGroup(regIdA, "Bar", &regError) && regError.empty()
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "外部组", "FOO", "Bar" },
			"external collision fixture registered");
		regError.clear();
		Check(!registry.RenameRegisteredGroup(regIdA, "bar", "foo", &regError) && !regError.empty()
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "外部组", "FOO", "Bar" },
			"external rename refuses a new name colliding case-insensitively with another group");
		regError = "stale";
		Check(!registry.RenameRegisteredGroup(regIdA, "nope", "Fresh", &regError) && !regError.empty()
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "外部组", "FOO", "Bar" },
			"external rename refuses a missing old name");
		regError.clear();
		Check(!registry.RenameRegisteredGroup(regIdA, "foo", "bad:name", &regError) && !regError.empty()
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "外部组", "FOO", "Bar" },
			"external rename refuses an invalid new name");

		Check(!registry.UnregisterGroup(builtin, "Nope")
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "BAR", "Gamma" },
			"UnregisterGroup returns false for an unregistered name and leaves state unchanged");
		Check(!registry.UnregisterGroup("missing-workspace", "BAR"),
			"UnregisterGroup refuses an unknown workspace");
		Check(registry.UnregisterGroup(builtin, "bar")
			&& registry.RegisteredGroups(builtin) == std::vector<std::string>{ "Gamma" },
			"UnregisterGroup removes a builtin group ASCII case-insensitively");
		Check(registry.UnregisterGroup(builtin, "GAMMA") && registry.RegisteredGroups(builtin).empty(),
			"UnregisterGroup removes the last builtin group");
		Check(!registry.UnregisterGroup(builtin, "GAMMA") && registry.RegisteredGroups(builtin).empty(),
			"UnregisterGroup returns false once the group is gone");
		Check(registry.UnregisterGroup(regIdA, "外部组")
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "FOO", "Bar" },
			"UnregisterGroup removes an external group");
		Check(registry.UnregisterGroup(regIdA, "bar")
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "FOO" },
			"UnregisterGroup matches an external group ASCII case-insensitively");
		Check(!registry.UnregisterGroup(regIdA, "missing")
			&& registry.RegisteredGroups(regIdA) == std::vector<std::string>{ "FOO" }
			&& registry.RegisteredGroups(regIdB) == std::vector<std::string>{ "Beta" },
			"unregistering a missing external group leaves every workspace unchanged");

		regError = "stale";
		Check(registry.RegisterGroup(builtin, "内置空组", &regError) && regError.empty()
			&& registry.RegisterGroup(builtin, "内置二组", &regError) && regError.empty()
			&& registry.RegisterGroup(regIdA, "外部甲组", &regError) && regError.empty()
			&& registry.RegisterGroup(regIdB, "外部乙组", &regError) && regError.empty(),
			"final registered groups prepared for the JSON round trip");

		Json regRoot = Json::MakeObject();
		regRoot.Set("unrelated", Json("keep-root"));
		Json futureNode = Json::MakeObject();
		futureNode.Set("futureWorkspacesMember", Json((double)42));
		regRoot.Set("workspaces", futureNode);
		registry.Save(regRoot);
		const Json &regNode = regRoot["workspaces"];
		Check(regRoot["unrelated"].AsString() == "keep-root"
			&& regNode["futureWorkspacesMember"].AsInt() == 42,
			"group Save preserves unrelated root members and unknown workspaces members");
		auto sameNames = [](const Json &aArray, const std::vector<std::string> &aExpected) {
			if (!aArray.IsArray() || aArray.Size() != aExpected.size())
				return false;
			for (size_t i = 0; i < aExpected.size(); ++i)
				if (!aArray[i].IsString() || aArray[i].AsString() != aExpected[i])
					return false;
			return true;
		};
		const std::vector<std::string> builtinFinal = { "内置空组", "内置二组" };
		Check(sameNames(regNode["builtinGroups"], builtinFinal),
			"Save writes builtinGroups in registration order");
		const Json &regItems = regNode["items"];
		bool regItemsOk = regItems.IsArray() && regItems.Size() == 2;
		if (regItemsOk)
		{
			regItemsOk = regItems[0]["id"].AsString() == regIdA
				&& sameNames(regItems[0]["registeredGroups"], regAFinal)
				&& regItems[1]["id"].AsString() == regIdB
				&& sameNames(regItems[1]["registeredGroups"], regBFinal);
		}
		Check(regItemsOk, "Save writes registeredGroups for every external record");

		Json regReparsed;
		std::string regParseError;
		Check(Json::Parse(regRoot.Dump(), regReparsed, regParseError) && regParseError.empty(),
			"saved group registry reparses");
		Workspaces regRestored;
		regRestored.Load(regReparsed);
		Check(regRestored.RegisteredGroups(builtin) == builtinFinal
			&& regRestored.RegisteredGroups(regIdA) == regAFinal
			&& regRestored.RegisteredGroups(regIdB) == regBFinal,
			"Load restores builtinGroups and every external registeredGroups");
		regRestored.Save(regReparsed);
		Check(regReparsed["unrelated"].AsString() == "keep-root"
			&& regReparsed["workspaces"]["futureWorkspacesMember"].AsInt() == 42
			&& sameNames(regReparsed["workspaces"]["builtinGroups"], builtinFinal)
			&& regReparsed["workspaces"]["items"].Dump() == regItems.Dump(),
			"Save after Load preserves unknown members and keeps registered groups stable");

		Json storedRoot = Json::MakeObject();
		Json storedNode = Json::MakeObject();
		Json storedBuiltin = Json::MakeArray();
		storedBuiltin.Push(Json("  Keep  "));
		storedBuiltin.Push(Json("keep"));
		storedBuiltin.Push(Json("bad/name"));
		storedBuiltin.Push(Json(".."));
		storedBuiltin.Push(Json("bad:name"));
		storedBuiltin.Push(Json("tail."));
		storedBuiltin.Push(Json((double)7));
		storedBuiltin.Push(Json("Next"));
		storedNode.Set("builtinGroups", storedBuiltin);
		Json storedItems = Json::MakeArray();
		Json storedItem = Json::MakeObject();
		storedItem.Set("id", Json("w-groups"));
		storedItem.Set("path", Json(ToUtf8(wsA)));
		Json storedRegistered = Json::MakeArray();
		storedRegistered.Push(Json(" Empty "));
		storedRegistered.Push(Json("empty"));
		storedRegistered.Push(Json("bad?name"));
		storedRegistered.Push(Json("Only"));
		storedItem.Set("registeredGroups", storedRegistered);
		storedItems.Push(storedItem);
		storedNode.Set("items", storedItems);
		storedRoot.Set("workspaces", storedNode);
		Workspaces loadedGroups;
		loadedGroups.Load(storedRoot);
		Check(loadedGroups.RegisteredGroups(builtin) == std::vector<std::string>{ "Keep", "Next" }
			&& loadedGroups.RegisteredGroups("w-groups") == std::vector<std::string>{ "Empty", "Only" },
			"Load trims stored group names, drops invalid ones and de-duplicates ASCII case-insensitively");
	}

	// --- scan: root scripts, groups, attachments and ignored depths --------
	// NTFS may publish directory write times lazily just after fixture setup.
	// Let them settle before taking the baseline, then prove the baseline is
	// stable; only after that does the first scan run.
	std::vector<SnapshotEntry> beforeScan;
	bool snapshotBeforeOk = false;
	for (int attempt = 0; attempt < 20 && !snapshotBeforeOk; ++attempt)
	{
		Sleep(25);
		std::vector<SnapshotEntry> probe;
		if (!TakeSnapshot(scanRoot, beforeScan) || !TakeSnapshot(scanRoot, probe))
			break;
		snapshotBeforeOk = SameSnapshot(beforeScan, probe);
	}
	const std::vector<std::string> registered = { "EmptyGroup" };
	const WorkspaceScan scan = Workspaces::ScanDirectory(scanRoot, registered);
	Check(scan.available && scan.error.empty(), "existing workspace directory scans available");
	const std::string expectedGroups[] = { "alpha", "Beta", "EmptyGroup", "中文组" };
	bool groupsOk = scan.groups.size() == 4;
	for (size_t i = 0; groupsOk && i < scan.groups.size(); ++i)
		groupsOk = scan.groups[i] == expectedGroups[i];
	Check(groupsOk, "automatic groups have direct ahk; registered empty stays; data-only dirs and attachments excluded");
	const bool hiddenAndSystemIgnored =
		scan.groups.end() == std::find(scan.groups.begin(), scan.groups.end(), "HiddenGroup")
		&& scan.groups.end() == std::find(scan.groups.begin(), scan.groups.end(), "SystemGroup");
	Check(hiddenAndSystemIgnored, "hidden and system directories with direct scripts are never groups");
	bool noHiddenScripts = true;
	for (const WorkspaceScript &script : scan.scripts)
	{
		if (script.relativeKey.rfind("HiddenGroup", 0) == 0
			|| script.relativeKey.rfind("SystemGroup", 0) == 0
			|| script.relativeKey.rfind("LinkGroup", 0) == 0
			|| script.name == "hidden.ahk" || script.name == "system.ahk"
			|| script.name == "outside.ahk")
			noHiddenScripts = false;
	}
	Check(noHiddenScripts, "scripts inside hidden, system and reparse-point directories are absent");

	struct ExpectedScript
	{
		const char *group;
		const char *relativeKey;
		const char *name;
	};
	const ExpectedScript expected[] = {
		{ "Beta", "Beta\\A.AHK", "A.AHK" },
		{ "alpha", "alpha\\b.ahk", "b.ahk" },
		{ "Beta", "Beta\\b.ahk", "b.ahk" },
		{ "", "Gamma.AHK", "Gamma.AHK" },
		{ "", "Manual.AHK", "Manual.AHK" },
		{ "", "Tool.ahk", "Tool.ahk" },
		{ "alpha", "alpha\\z.ahk", "z.ahk" },
		{ "", "zeta.ahk", "zeta.ahk" },
		{ "中文组", "中文组\\脚本.ahk", "脚本.ahk" }
	};
	const size_t expectedScriptCount = sizeof(expected) / sizeof(expected[0]);
	const std::string scanRootUtf8 = ToUtf8(scanRoot);
	bool scriptsOk = scan.scripts.size() == expectedScriptCount;
	for (size_t i = 0; scriptsOk && i < expectedScriptCount; ++i)
	{
		const WorkspaceScript &script = scan.scripts[i];
		scriptsOk = script.workspaceId.empty() && script.group == expected[i].group
			&& script.relativeKey == expected[i].relativeKey
			&& script.name == expected[i].name
			&& script.path == scanRootUtf8 + "\\" + expected[i].relativeKey;
	}
	Check(scriptsOk, "scripts are exactly direct .ahk files, sorted by name then relativeKey");
	if (badUtf8Created)
	{
		bool noReplacement = true;
		for (const WorkspaceScript &script : scan.scripts)
			if (script.name.find("\xEF\xBF\xBD") != std::string::npos
				|| script.path.find("\xEF\xBF\xBD") != std::string::npos
				|| script.relativeKey.find("\xEF\xBF\xBD") != std::string::npos)
				noReplacement = false;
		Check(scriptsOk && noReplacement,
			"a file name that cannot be encoded losslessly as UTF-8 is skipped, not returned with replacement characters");
	}
	else
		std::printf("AHKDECK_SKIP: invalid UTF-16 file-name fixture (filesystem refused the name)\n");
	if (linkMade)
	{
		Check(scan.groups.end() == std::find(scan.groups.begin(), scan.groups.end(), "LinkGroup"),
			"a reparse-point directory under the root is not a group");
	}
	else
		std::printf("AHKDECK_SKIP: reparse-point subdirectory check (junction not supported here)\n");
	if (linkRootMade)
	{
		const WorkspaceScan linkRootScan = Workspaces::ScanDirectory(scanLinkRoot);
		Check(!linkRootScan.available && !linkRootScan.error.empty()
			&& linkRootScan.error.find("reparse") != std::string::npos
			&& linkRootScan.groups.empty() && linkRootScan.scripts.empty(),
			"a reparse-point root is refused with an error and yields no rows");
	}
	else
		std::printf("AHKDECK_SKIP: reparse-point root check (junction not supported here)\n");
	Check(scan.groups.end() == std::find(scan.groups.begin(), scan.groups.end(), "tool")
		&& scan.groups.end() == std::find(scan.groups.begin(), scan.groups.end(), "manual"),
		"folders matching root script stems are attachments, not groups");
	Check(scan.scripts.size() > 7 && scan.scripts[3].path == scanRootUtf8 + "\\Gamma.AHK"
		&& scan.scripts[7].path == scanRootUtf8 + "\\zeta.ahk",
		"root scripts use backslash-joined full UTF-8 paths and empty group");
	Check(scan.scripts.size() > 8 && scan.scripts[8].path == scanRootUtf8 + "\\中文组\\脚本.ahk",
		"Unicode group and script leaves survive the scan");
	bool noIgnored = true;
	for (const WorkspaceScript &script : scan.scripts)
	{
		if (script.name.find("preview") != std::string::npos
			|| script.relativeKey.find("preview") != std::string::npos
			|| script.relativeKey.find("hidden.ahk") != std::string::npos
			|| script.relativeKey.find("deep.ahk") != std::string::npos
			|| script.relativeKey.find("attached.ahk") != std::string::npos
			|| script.relativeKey.find("inner.ahk") != std::string::npos
			|| script.relativeKey.find("ignored.ahk") != std::string::npos
			|| script.name.find(".txt") != std::string::npos)
			noIgnored = false;
	}
	Check(noIgnored, "preview files, non-ahk files, attachments and deeper scripts are absent");

	const WorkspaceScan trailingBackslash = Workspaces::ScanDirectory(scanRoot + L"\\", registered);
	Check(SameScan(scan, trailingBackslash), "root trailing backslash does not duplicate separators");
	const WorkspaceScan trailingSlash = Workspaces::ScanDirectory(scanRoot + L"/", registered);
	Check(SameScan(scan, trailingSlash), "root trailing forward slash is handled");

	Workspace owner;
	owner.id = "ws-scan-check";
	owner.path = scanRoot + L"\\";
	owner.alias = "scan";
	owner.registeredGroups = registered;
	WorkspaceScan tagged;
	Workspaces::Scan(owner, tagged);
	bool tagsOk = tagged.available && tagged.groups == scan.groups
		&& tagged.scripts.size() == scan.scripts.size();
	for (size_t i = 0; tagsOk && i < tagged.scripts.size(); ++i)
	{
		const WorkspaceScript &a = tagged.scripts[i];
		const WorkspaceScript &b = scan.scripts[i];
		tagsOk = a.workspaceId == owner.id && a.group == b.group
			&& a.relativeKey == b.relativeKey && a.path == b.path && a.name == b.name;
	}
	Check(tagsOk, "Workspaces::Scan tags every script with the workspace id");

	const WorkspaceScan emptyDirScan = Workspaces::ScanDirectory(wsB);
	Check(emptyDirScan.available && emptyDirScan.error.empty() && emptyDirScan.groups.empty()
		&& emptyDirScan.scripts.empty(), "an empty existing directory is available with no rows");

	const std::wstring missingRoot = Join(base, L"does-not-exist");
	const WorkspaceScan missingScan = Workspaces::ScanDirectory(missingRoot);
	Check(!missingScan.available && !missingScan.error.empty() && missingScan.groups.empty()
		&& missingScan.scripts.empty(), "missing root returns available=false with an error");
	Check(GetFileAttributesW(missingRoot.c_str()) == INVALID_FILE_ATTRIBUTES,
		"scanning a missing root does not create it");
	const WorkspaceScan fileRootScan = Workspaces::ScanDirectory(Join(scanRoot, L"note.txt"));
	Check(!fileRootScan.available && !fileRootScan.error.empty() && fileRootScan.groups.empty()
		&& fileRootScan.scripts.empty(), "a file passed as root returns available=false with an error");

	std::vector<SnapshotEntry> afterScan;
	const bool snapshotAfterOk = TakeSnapshot(scanRoot, afterScan);
	Check(snapshotBeforeOk && snapshotAfterOk && !beforeScan.empty(),
		"fixture snapshot succeeded before and after every scan");
	Check(SameSnapshot(beforeScan, afterScan),
		"scans left every fixture entry, byte, attribute and last-write time unchanged");

	std::printf("workspaces: %d checks, %d failures\n", gChecks, gFailures);
	return gFailures == 0 ? 0 : 1;
}
