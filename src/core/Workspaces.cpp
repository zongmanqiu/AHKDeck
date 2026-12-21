// core/Workspaces.cpp - see core/Workspaces.h.
#include "core/Workspaces.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>

namespace ahkdeck
{
namespace
{

const char *const kBuiltinId = "builtin";
const wchar_t *const kPreviewPrefix = L"AHKDeck-preview";

void SetError(std::string *aError, const std::string &aText)
{
	if (aError)
		*aError = aText;
}

void ClearError(std::string *aError)
{
	if (aError)
		aError->clear();
}

std::string Win32ErrorText(const char *aPrefix, DWORD aCode)
{
	char tail[64];
	std::snprintf(tail, sizeof(tail), "（错误码 %lu）", (unsigned long)aCode);
	return std::string(aPrefix) + tail;
}

bool WideToUtf8(const std::wstring &aText, std::string &aOut)
{
	aOut.clear();
	if (aText.empty())
		return true;
	const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
		aText.data(), (int)aText.size(), nullptr, 0, nullptr, nullptr);
	if (bytes <= 0)
		return false;
	aOut.resize((size_t)bytes);
	return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, aText.data(),
		(int)aText.size(), aOut.data(), bytes, nullptr, nullptr) == bytes;
}

bool Utf8ToWide(const std::string &aText, std::wstring &aOut)
{
	aOut.clear();
	if (aText.empty())
		return true;
	const int chars = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
		aText.data(), (int)aText.size(), nullptr, 0);
	if (chars <= 0)
		return false;
	aOut.resize((size_t)chars);
	return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, aText.data(),
		(int)aText.size(), aOut.data(), chars) == chars;
}

wchar_t FoldAscii(wchar_t aChar)
{
	return (aChar >= L'A' && aChar <= L'Z') ? (wchar_t)(aChar - L'A' + L'a') : aChar;
}

bool EqualsAsciiNoCase(const std::string &aText, const char *aLiteral)
{
	size_t i = 0;
	for (; aLiteral[i] != '\0'; ++i)
	{
		if (i >= aText.size())
			return false;
		unsigned char c = (unsigned char)aText[i];
		if (c >= 'A' && c <= 'Z')
			c = (unsigned char)(c - 'A' + 'a');
		if (c != (unsigned char)aLiteral[i])
			return false;
	}
	return i == aText.size();
}

bool IsBuiltinId(const std::string &aId)
{
	return EqualsAsciiNoCase(aId, kBuiltinId);
}

bool HasAhkExtension(const std::wstring &aName)
{
	if (aName.size() < 4)
		return false;
	const size_t p = aName.size() - 4;
	return FoldAscii(aName[p]) == L'.' && FoldAscii(aName[p + 1]) == L'a'
		&& FoldAscii(aName[p + 2]) == L'h' && FoldAscii(aName[p + 3]) == L'k';
}

bool HasPreviewPrefix(const std::wstring &aName)
{
	size_t n = 0;
	for (; kPreviewPrefix[n] != L'\0'; ++n)
	{
		if (n >= aName.size() || FoldAscii(aName[n]) != FoldAscii(kPreviewPrefix[n]))
			return false;
	}
	return true;
}

// -1, 0, 1. Case-insensitive comparison is ordinal (locale-independent), so
// the scan order is stable regardless of the machine's UI language.
int OrdinalCompare(const std::wstring &aLeft, const std::wstring &aRight, bool aIgnoreCase)
{
	const int rc = CompareStringOrdinal(aLeft.data(), (int)aLeft.size(),
		aRight.data(), (int)aRight.size(), aIgnoreCase ? TRUE : FALSE);
	if (rc == CSTR_LESS_THAN)
		return -1;
	if (rc == CSTR_GREATER_THAN)
		return 1;
	return 0;
}

bool EqualNoCase(const std::wstring &aLeft, const std::wstring &aRight)
{
	return aLeft.size() == aRight.size() && OrdinalCompare(aLeft, aRight, true) == 0;
}

bool StartsWithNoCase(const std::wstring &aText, const std::wstring &aPrefix)
{
	if (aPrefix.size() > aText.size())
		return false;
	if (aPrefix.empty())
		return true;
	return CompareStringOrdinal(aText.data(), (int)aPrefix.size(), aPrefix.data(),
		(int)aPrefix.size(), TRUE) == CSTR_EQUAL;
}

std::wstring NormalizeSeparators(std::wstring aPath)
{
	for (wchar_t &c : aPath)
	{
		if (c == L'/')
			c = L'\\';
	}
	return aPath;
}

bool IsDriveRoot(const std::wstring &aPath)
{
	return aPath.size() == 3 && aPath[1] == L':' && aPath[2] == L'\\';
}

// Leaves "X:\" intact; every other path loses all trailing separators.
std::wstring TrimTrailingSeparators(std::wstring aPath)
{
	while (aPath.size() > 1 && aPath.back() == L'\\')
	{
		if (aPath.size() == 3 && aPath[1] == L':')
			break;
		aPath.pop_back();
	}
	return aPath;
}

std::wstring JoinPath(const std::wstring &aBase, const std::wstring &aChild)
{
	if (aBase.empty())
		return aChild;
	if (aBase.back() == L'\\')
		return aBase + aChild;
	return aBase + L"\\" + aChild;
}

bool GetFullPath(const std::wstring &aPath, std::wstring &aOut)
{
	aOut.clear();
	std::vector<wchar_t> buffer(512);
	for (;;)
	{
		const DWORD written = GetFullPathNameW(aPath.c_str(), (DWORD)buffer.size(),
			buffer.data(), nullptr);
		if (written == 0)
			return false;
		if ((size_t)written < buffer.size())
		{
			aOut.assign(buffer.data(), (size_t)written);
			return !aOut.empty();
		}
		buffer.resize((size_t)written + 1);
	}
}

bool TryGetLongPath(const std::wstring &aPath, std::wstring &aOut)
{
	aOut.clear();
	std::vector<wchar_t> buffer(512);
	for (;;)
	{
		const DWORD written = GetLongPathNameW(aPath.c_str(), buffer.data(),
			(DWORD)buffer.size());
		if (written == 0)
			return false;
		if ((size_t)written < buffer.size())
		{
			aOut.assign(buffer.data(), (size_t)written);
			return !aOut.empty();
		}
		buffer.resize((size_t)written + 1);
	}
}

// Lexical validation and canonicalisation of a local drive path. UNC paths,
// \\?\ and \\.\ device namespaces, drive-relative paths and root-relative
// paths are refused here before any file API sees them.
bool NormalizeLocalInput(const std::wstring &aInput, std::wstring &aOut, std::string &aError)
{
	aOut.clear();
	if (aInput.empty())
	{
		aError = "工作区路径为空";
		return false;
	}
	if (aInput.find(L'\0') != std::wstring::npos)
	{
		aError = "工作区路径包含 NUL 字符";
		return false;
	}
	const std::wstring raw = NormalizeSeparators(aInput);
	if (raw[0] == L'\\')
	{
		aError = "不接受 UNC、设备或根相对路径";
		return false;
	}
	const bool letter = (raw[0] >= L'A' && raw[0] <= L'Z')
		|| (raw[0] >= L'a' && raw[0] <= L'z');
	if (!letter || raw.size() < 3 || raw[1] != L':' || raw[2] != L'\\')
	{
		aError = "必须是带盘符的本地绝对目录路径";
		return false;
	}
	for (size_t i = 0; i < raw.size(); ++i)
	{
		const wchar_t c = raw[i];
		if (i == 1 && c == L':')
			continue;
		if (c < 0x20 || c == L':' || c == L'<' || c == L'>' || c == L'"'
			|| c == L'|' || c == L'?' || c == L'*')
		{
			aError = "路径包含无效字符";
			return false;
		}
	}
	std::wstring full;
	if (!GetFullPath(raw, full))
	{
		aError = Win32ErrorText("无法规范化路径", GetLastError());
		return false;
	}
	full = TrimTrailingSeparators(std::move(full));
	if (full.size() < 3 || full[1] != L':' || full[2] != L'\\')
	{
		aError = "规范化后的路径不是本地绝对目录路径";
		return false;
	}
	aOut = std::move(full);
	return true;
}

// aExisting=true requires a real directory and resolves its long name;
// aExisting=false is for managed roots, which may not exist yet.
bool NormalizeLocalPath(const std::wstring &aInput, bool aExisting,
	std::wstring &aOut, std::string &aError)
{
	std::wstring path;
	if (!NormalizeLocalInput(aInput, path, aError))
		return false;
	if (aExisting)
	{
		DWORD attrs = GetFileAttributesW(path.c_str());
		if (attrs == INVALID_FILE_ATTRIBUTES)
		{
			aError = Win32ErrorText("工作区目录不存在或无法访问", GetLastError());
			return false;
		}
		if (attrs & FILE_ATTRIBUTE_REPARSE_POINT)
		{
			aError = "不允许使用 reparse point（链接）作为工作区根目录";
			return false;
		}
		if (!(attrs & FILE_ATTRIBUTE_DIRECTORY))
		{
			aError = "工作区路径不是目录";
			return false;
		}
		std::wstring longPath;
		if (TryGetLongPath(path, longPath))
		{
			longPath = TrimTrailingSeparators(
				NormalizeSeparators(std::move(longPath)));
			attrs = GetFileAttributesW(longPath.c_str());
			if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY)
				|| (attrs & FILE_ATTRIBUTE_REPARSE_POINT))
			{
				aError = "工作区目录在规范化后不可用";
				return false;
			}
			path = std::move(longPath);
		}
	}
	std::string ignored;
	if (!WideToUtf8(path, ignored))
	{
		aError = "工作区路径无法无损转换为 UTF-8";
		return false;
	}
	aOut = std::move(path);
	return true;
}

bool NormalizeManagedRoot(const std::wstring &aInput, std::wstring &aOut, std::string &aError)
{
	aOut.clear();
	if (aInput.empty())
		return true;
	if (!NormalizeLocalPath(aInput, false, aOut, aError))
	{
		aError = "受管目录路径无效：" + aError;
		return false;
	}
	std::wstring longPath;
	if (TryGetLongPath(aOut, longPath))
	{
		longPath = TrimTrailingSeparators(NormalizeSeparators(std::move(longPath)));
		DWORD attrs = GetFileAttributesW(longPath.c_str());
		if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY))
			aOut = std::move(longPath);
	}
	return true;
}

bool IsSameOrWithin(const std::wstring &aChild, const std::wstring &aParent)
{
	if (aParent.empty())
		return false;
	if (EqualNoCase(aChild, aParent))
		return true;
	if (aChild.size() <= aParent.size())
		return false;
	if (IsDriveRoot(aParent))
		return StartsWithNoCase(aChild, aParent);
	return aChild[aParent.size()] == L'\\' && StartsWithNoCase(aChild, aParent);
}

bool ValidateNewPath(const std::wstring &aInput, const std::wstring &aScriptsRoot,
	const std::wstring &aTempRoot, std::wstring &aCanonical, std::string &aError)
{
	if (!NormalizeLocalPath(aInput, true, aCanonical, aError))
		return false;
	std::wstring scripts;
	std::wstring temp;
	if (!NormalizeManagedRoot(aScriptsRoot, scripts, aError)
		|| !NormalizeManagedRoot(aTempRoot, temp, aError))
		return false;
	if ((!scripts.empty() && (IsSameOrWithin(aCanonical, scripts)
			|| IsSameOrWithin(scripts, aCanonical)))
		|| (!temp.empty() && (IsSameOrWithin(aCanonical, temp)
			|| IsSameOrWithin(temp, aCanonical))))
	{
		aError = "工作区目录不能与受管的程序脚本目录或临时目录重叠";
		return false;
	}
	return true;
}

std::wstring DefaultAliasWide(const std::wstring &aPath)
{
	if (IsDriveRoot(aPath))
		return aPath;
	const size_t slash = aPath.find_last_of(L'\\');
	if (slash == std::wstring::npos)
		return aPath;
	return aPath.substr(slash + 1);
}

bool DefaultAliasUtf8(const std::wstring &aPath, std::string &aAlias)
{
	return WideToUtf8(DefaultAliasWide(aPath), aAlias) && !aAlias.empty();
}

std::wstring FoldForId(const std::wstring &aPath)
{
	const int length = (int)aPath.size();
	if (length <= 0)
		return aPath;
	std::vector<wchar_t> buffer((size_t)length);
	const int mapped = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE,
		aPath.data(), length, buffer.data(), length, nullptr, nullptr, 0);
	if (mapped <= 0)
		return aPath;
	return std::wstring(buffer.data(), (size_t)mapped);
}

bool MakeWorkspaceId(const std::wstring &aCanonicalPath, std::string &aId)
{
	const std::wstring folded = FoldForId(aCanonicalPath);
	std::string bytes;
	if (!WideToUtf8(folded, bytes) || bytes.empty())
		return false;
	std::uint64_t hash = 14695981039346656037ULL;
	for (unsigned char c : bytes)
	{
		hash ^= (std::uint64_t)c;
		hash *= 1099511628211ULL;
	}
	char text[32];
	std::snprintf(text, sizeof(text), "ws-%016llx", (unsigned long long)hash);
	aId = text;
	return true;
}

std::string TrimAlias(const std::string &aText)
{
	size_t begin = 0;
	size_t end = aText.size();
	auto isSpace = [](unsigned char c) {
		return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
	};
	while (begin < end && isSpace((unsigned char)aText[begin]))
		++begin;
	while (end > begin && isSpace((unsigned char)aText[end - 1]))
		--end;
	return aText.substr(begin, end - begin);
}

bool ValidateAlias(const std::string &aText, std::string &aNormalized)
{
	aNormalized = TrimAlias(aText);
	if (aNormalized.empty())
		return false;
	std::wstring wide;
	if (!Utf8ToWide(aNormalized, wide) || wide.empty())
		return false;
	for (wchar_t c : wide)
	{
		if (c < 0x20 || c == 0x7F)
			return false;
	}
	return true;
}

bool SameNameNoCase(const std::string &aLeft, const std::string &aRight)
{
	if (aLeft.size() != aRight.size())
		return false;
	for (size_t i = 0; i < aLeft.size(); ++i)
	{
		unsigned char left = (unsigned char)aLeft[i];
		unsigned char right = (unsigned char)aRight[i];
		if (left >= 'A' && left <= 'Z') left = (unsigned char)(left - 'A' + 'a');
		if (right >= 'A' && right <= 'Z') right = (unsigned char)(right - 'A' + 'a');
		if (left != right)
			return false;
	}
	return true;
}

bool ValidateGroupFolderName(const std::string &aName, std::string &aNormalized)
{
	if (!ValidateAlias(aName, aNormalized) || aNormalized == "." || aNormalized == ".."
		|| aNormalized.back() == '.' || aNormalized.back() == ' ')
		return false;
	for (unsigned char c : aNormalized)
		if (c < 0x20 || c == 0x7F || std::strchr("<>:\"/\\|?*=", c))
			return false;
	return true;
}

struct ScannedScript
{
	std::wstring group;
	std::wstring leaf;
	std::wstring relativeKey;
};

// aComplete is false when the directory could not be opened or enumeration
// stopped before ERROR_NO_MORE_FILES; callers must then discard aOut additions.
size_t CollectGroupScripts(const std::wstring &aGroupDir, const std::wstring &aGroupName,
	std::vector<ScannedScript> &aOut, bool *aComplete)
{
	if (aComplete)
		*aComplete = false;
	WIN32_FIND_DATAW fd = {};
	const std::wstring pattern = JoinPath(aGroupDir, L"*");
	HANDLE find = FindFirstFileW(pattern.c_str(), &fd);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	size_t count = 0;
	do
	{
		const std::wstring leaf = fd.cFileName;
		if (leaf == L"." || leaf == L"..")
			continue;
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
			continue;
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;
		if (!HasAhkExtension(leaf) || HasPreviewPrefix(leaf))
			continue;
		ScannedScript script;
		script.group = aGroupName;
		script.leaf = leaf;
		script.relativeKey = aGroupName + L"\\" + leaf;
		aOut.push_back(std::move(script));
		++count;
	} while (FindNextFileW(find, &fd));
	const DWORD enumError = GetLastError();
	FindClose(find);
	if (aComplete)
		*aComplete = (enumError == ERROR_NO_MORE_FILES);
	return count;
}

} // namespace

const char *Workspaces::BuiltinId()
{
	return kBuiltinId;
}

bool Workspaces::ValidateGroupName(const std::string &aName, std::string *aOut)
{
	std::string normalized;
	if (!ValidateGroupFolderName(aName, normalized))
	{
		if (aOut)
			aOut->clear();
		return false;
	}
	if (aOut)
		*aOut = std::move(normalized);
	return true;
}

void Workspaces::Load(const Json &aRoot)
{
	mItems.clear();
	mBuiltinGroups.clear();
	const Json &node = aRoot["workspaces"];
	if (!node.IsObject())
		return;
	auto readGroups = [](const Json &aArray, std::vector<std::string> &aOut) {
		if (!aArray.IsArray())
			return;
		for (size_t i = 0; i < aArray.Size(); ++i)
		{
			std::string name;
			if (!aArray[i].IsString() || !ValidateGroupFolderName(aArray[i].AsString(), name))
				continue;
			bool duplicate = false;
			for (const std::string &existing : aOut)
				if (SameNameNoCase(existing, name))
				{
					duplicate = true;
					break;
				}
			if (!duplicate)
				aOut.push_back(std::move(name));
		}
	};
	readGroups(node["builtinGroups"], mBuiltinGroups);
	const Json &items = node["items"];
	if (!items.IsArray())
		return;

	for (size_t i = 0; i < items.Size(); ++i)
	{
		const Json &item = items[i];
		if (!item.IsObject())
			continue;
		if (!item["id"].IsString() || !item["path"].IsString())
			continue;
		std::string id = item["id"].AsString();
		if (id.empty() || IsBuiltinId(id))
			continue;

		std::wstring storedPath;
		if (!Utf8ToWide(item["path"].AsString(), storedPath))
			continue;
		std::wstring path;
		std::string ignored;
		if (!NormalizeLocalInput(storedPath, path, ignored))
			continue;

		std::string alias;
		if (item.Has("alias"))
		{
			if (!item["alias"].IsString())
				continue;
			const std::string storedAlias = TrimAlias(item["alias"].AsString());
			if (!storedAlias.empty() && !ValidateAlias(storedAlias, alias))
				continue;
		}
		if (alias.empty() && !DefaultAliasUtf8(path, alias))
			continue;

		bool enabled = true;
		if (item.Has("enabled"))
		{
			if (!item["enabled"].IsBool())
				continue;
			enabled = item["enabled"].AsBool(true);
		}
		bool collapsed = false;
		if (item.Has("collapsed"))
		{
			if (!item["collapsed"].IsBool())
				continue;
			collapsed = item["collapsed"].AsBool(false);
		}

		bool duplicate = false;
		for (const Workspace &existing : mItems)
		{
			if (SameNameNoCase(existing.id, id) || EqualNoCase(existing.path, path))
			{
				duplicate = true;
				break;
			}
		}
		if (duplicate)
			continue;

		Workspace workspace;
		workspace.id = std::move(id);
		workspace.path = std::move(path);
		workspace.alias = std::move(alias);
		workspace.enabled = enabled;
		workspace.collapsed = collapsed;
		if (item.Has("registeredGroups"))
			readGroups(item["registeredGroups"], workspace.registeredGroups);
		mItems.push_back(std::move(workspace));
	}
}

void Workspaces::Save(Json &aRoot) const
{
	// Keep both the root's siblings and any unknown members already inside the
	// workspaces node; only version and items belong to this class.
	const Json &existing = aRoot["workspaces"];
	Json node = existing.IsObject() ? existing : Json::MakeObject();
	Json items = Json::MakeArray();
	for (const Workspace &workspace : mItems)
	{
		std::string path;
		if (!WideToUtf8(workspace.path, path))
			continue;
		Json item = Json::MakeObject();
		item.Set("id", Json(workspace.id));
		item.Set("path", Json(path));
		item.Set("alias", Json(workspace.alias));
		item.Set("enabled", Json(workspace.enabled));
		item.Set("collapsed", Json(workspace.collapsed));
		Json groups = Json::MakeArray();
		for (const std::string &name : workspace.registeredGroups)
			groups.Push(Json(name));
		item.Set("registeredGroups", std::move(groups));
		items.Push(std::move(item));
	}
	Json builtinGroups = Json::MakeArray();
	for (const std::string &name : mBuiltinGroups)
		builtinGroups.Push(Json(name));
	node.Set("builtinGroups", std::move(builtinGroups));
	node.Set("version", Json(1.0));
	node.Set("items", items);
	aRoot.Set("workspaces", std::move(node));
}

int Workspaces::Find(const std::string &id) const
{
	for (size_t i = 0; i < mItems.size(); ++i)
	{
		if (mItems[i].id == id)
			return (int)i;
	}
	return -1;
}

bool Workspaces::AddLocal(const std::wstring &aPath, const std::wstring &aScriptsRoot,
	const std::wstring &aTempRoot, Workspace *aOut, std::string *aError)
{
	std::wstring path;
	std::string error;
	if (!ValidateNewPath(aPath, aScriptsRoot, aTempRoot, path, error))
	{
		SetError(aError, error);
		return false;
	}
	for (const Workspace &existing : mItems)
	{
		if (EqualNoCase(existing.path, path))
		{
			SetError(aError, "该目录已经添加为工作区");
			return false;
		}
	}
	std::string baseId;
	if (!MakeWorkspaceId(path, baseId))
	{
		SetError(aError, "无法生成工作区 ID");
		return false;
	}
	// Relocate keeps a workspace's source id while changing its path. Adding
	// the old path back therefore collides with that retained id even though
	// the path is free; assign a deterministic suffixed id instead of refusing
	// a legitimate re-add. Existing case-sensitive stored ids are compared
	// ASCII-insensitively, matching Load's duplicate rule.
	std::string id = baseId;
	for (int suffix = 2;; ++suffix)
	{
		bool clash = false;
		for (const Workspace &existing : mItems)
		{
			if (SameNameNoCase(existing.id, id))
			{
				clash = true;
				break;
			}
		}
		if (!clash)
			break;
		id = baseId + "-" + std::to_string(suffix);
	}
	Workspace workspace;
	workspace.id = std::move(id);
	workspace.path = std::move(path);
	workspace.enabled = true;
	workspace.collapsed = false;
	if (!DefaultAliasUtf8(workspace.path, workspace.alias))
	{
		SetError(aError, "无法生成默认别名");
		return false;
	}
	mItems.push_back(workspace);
	if (aOut)
		*aOut = workspace;
	ClearError(aError);
	return true;
}

bool Workspaces::Remove(const std::string &id)
{
	const int index = Find(id);
	if (index < 0)
		return false;
	mItems.erase(mItems.begin() + index);
	return true;
}

bool Workspaces::SetEnabled(const std::string &id, bool aEnabled)
{
	const int index = Find(id);
	if (index < 0)
		return false;
	mItems[(size_t)index].enabled = aEnabled;
	return true;
}

bool Workspaces::SetCollapsed(const std::string &id, bool aCollapsed)
{
	const int index = Find(id);
	if (index < 0)
		return false;
	mItems[(size_t)index].collapsed = aCollapsed;
	return true;
}

const std::vector<std::string> &Workspaces::RegisteredGroups(const std::string &id) const
{
	static const std::vector<std::string> empty;
	if (IsBuiltinId(id))
		return mBuiltinGroups;
	const int index = Find(id);
	return index >= 0 ? mItems[(size_t)index].registeredGroups : empty;
}

bool Workspaces::RegisterGroup(const std::string &id, const std::string &aName, std::string *aError)
{
	std::vector<std::string> *groups = nullptr;
	if (IsBuiltinId(id))
		groups = &mBuiltinGroups;
	else
	{
		const int index = Find(id);
		if (index >= 0)
			groups = &mItems[(size_t)index].registeredGroups;
	}
	if (!groups)
	{
		SetError(aError, "工作区不存在");
		return false;
	}
	std::string name;
	if (!ValidateGroupFolderName(aName, name))
	{
		SetError(aError, "分组名称不能包含 \\ / : * ? \" < > | =，也不能是 . 或 .. 或以点、空格结尾");
		return false;
	}
	for (const std::string &existing : *groups)
		if (SameNameNoCase(existing, name))
		{
			ClearError(aError);
			return true;
		}
	groups->push_back(std::move(name));
	ClearError(aError);
	return true;
}

bool Workspaces::UnregisterGroup(const std::string &id, const std::string &aName)
{
	std::vector<std::string> *groups = nullptr;
	if (IsBuiltinId(id))
		groups = &mBuiltinGroups;
	else
	{
		const int index = Find(id);
		if (index >= 0)
			groups = &mItems[(size_t)index].registeredGroups;
	}
	if (!groups)
		return false;
	for (auto it = groups->begin(); it != groups->end(); ++it)
		if (SameNameNoCase(*it, aName))
		{
			groups->erase(it);
			return true;
		}
	return false;
}

bool Workspaces::RenameRegisteredGroup(const std::string &id, const std::string &aOldName,
	const std::string &aNewName, std::string *aError)
{
	std::vector<std::string> *groups = nullptr;
	if (IsBuiltinId(id))
		groups = &mBuiltinGroups;
	else
	{
		const int index = Find(id);
		if (index >= 0)
			groups = &mItems[(size_t)index].registeredGroups;
	}
	if (!groups)
	{
		SetError(aError, "工作区不存在");
		return false;
	}
	std::string name;
	if (!ValidateGroupFolderName(aNewName, name))
	{
		SetError(aError, "分组名称不能包含 \\ / : * ? \" < > | =，也不能是 . 或 .. 或以点、空格结尾");
		return false;
	}
	size_t target = groups->size();
	for (size_t i = 0; i < groups->size(); ++i)
		if (SameNameNoCase((*groups)[i], aOldName))
		{
			target = i;
			break;
		}
	if (target == groups->size())
	{
		SetError(aError, "分组没有登记");
		return false;
	}
	for (size_t i = 0; i < groups->size(); ++i)
		if (i != target && SameNameNoCase((*groups)[i], name))
		{
			SetError(aError, "同名分组已经登记");
			return false;
		}
	(*groups)[target] = std::move(name);
	ClearError(aError);
	return true;
}

bool Workspaces::SetAlias(const std::string &id, const std::string &aAlias, std::string *aError)
{
	const int index = Find(id);
	if (index < 0)
	{
		SetError(aError, "工作区不存在");
		return false;
	}
	std::string alias;
	if (!ValidateAlias(aAlias, alias))
	{
		SetError(aError, "别名不能为空、包含控制字符或不是有效的 UTF-8");
		return false;
	}
	mItems[(size_t)index].alias = std::move(alias);
	ClearError(aError);
	return true;
}

bool Workspaces::Relocate(const std::string &id, const std::wstring &aNewPath,
	const std::wstring &aScriptsRoot, const std::wstring &aTempRoot, std::string *aError)
{
	const int index = Find(id);
	if (index < 0)
	{
		SetError(aError, "工作区不存在");
		return false;
	}
	std::wstring path;
	std::string error;
	if (!ValidateNewPath(aNewPath, aScriptsRoot, aTempRoot, path, error))
	{
		SetError(aError, error);
		return false;
	}
	for (size_t i = 0; i < mItems.size(); ++i)
	{
		if ((int)i != index && EqualNoCase(mItems[i].path, path))
		{
			SetError(aError, "目标目录已被其他工作区使用");
			return false;
		}
	}
	mItems[(size_t)index].path = std::move(path);
	ClearError(aError);
	return true;
}

void Workspaces::Scan(const Workspace &aWorkspace, WorkspaceScan &aOut)
{
	aOut = ScanDirectory(aWorkspace.path, aWorkspace.registeredGroups);
	for (WorkspaceScript &script : aOut.scripts)
		script.workspaceId = aWorkspace.id;
}

WorkspaceScan Workspaces::ScanDirectory(const std::wstring &aRoot,
	const std::vector<std::string> &aRegisteredGroups)
{
	WorkspaceScan out;
	if (aRoot.empty())
	{
		out.error = "工作区目录路径为空";
		return out;
	}
	if (aRoot.find(L'\0') != std::wstring::npos)
	{
		out.error = "工作区目录路径包含无效字符";
		return out;
	}
	const std::wstring base = TrimTrailingSeparators(NormalizeSeparators(aRoot));
	if (base.empty())
	{
		out.error = "工作区目录路径为空";
		return out;
	}

	DWORD attrs = GetFileAttributesW(base.c_str());
	if (attrs == INVALID_FILE_ATTRIBUTES)
	{
		out.error = Win32ErrorText("工作区目录不存在或不可访问", GetLastError());
		return out;
	}
	if (attrs & FILE_ATTRIBUTE_REPARSE_POINT)
	{
		out.error = "工作区根目录是 reparse point，拒绝扫描";
		return out;
	}
	if (!(attrs & FILE_ATTRIBUTE_DIRECTORY))
	{
		out.error = "工作区路径不是目录";
		return out;
	}

	std::vector<std::wstring> rootFiles;
	std::vector<std::wstring> dirs;
	WIN32_FIND_DATAW fd = {};
	HANDLE find = FindFirstFileW(JoinPath(base, L"*").c_str(), &fd);
	if (find == INVALID_HANDLE_VALUE)
	{
		out.error = Win32ErrorText("无法读取工作区目录", GetLastError());
		return out;
	}
	bool complete = true;
	DWORD enumError = 0;
	do
	{
		std::wstring name = fd.cFileName;
		if (name == L"." || name == L"..")
			continue;
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
			continue;
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			if (!(fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)))
				dirs.push_back(std::move(name));
			continue;
		}
		if (!HasAhkExtension(name) || HasPreviewPrefix(name))
			continue;
		rootFiles.push_back(std::move(name));
	} while (FindNextFileW(find, &fd));
	if (GetLastError() != ERROR_NO_MORE_FILES)
	{
		complete = false;
		enumError = GetLastError();
	}
	FindClose(find);
	if (!complete)
	{
		out.error = Win32ErrorText("读取工作区目录时中断", enumError);
		return out;
	}

	std::vector<std::wstring> stems;
	stems.reserve(rootFiles.size());
	for (const std::wstring &name : rootFiles)
		stems.push_back(name.substr(0, name.size() - 4));

	std::vector<std::wstring> groups;
	std::vector<ScannedScript> scripts;
	scripts.reserve(rootFiles.size());
	for (const std::wstring &name : rootFiles)
	{
		ScannedScript script;
		script.leaf = name;
		script.relativeKey = name;
		scripts.push_back(std::move(script));
	}
	std::vector<std::wstring> registered;
	for (const std::string &name : aRegisteredGroups)
	{
		std::wstring wide;
		if (Utf8ToWide(name, wide) && !wide.empty())
			registered.push_back(std::move(wide));
	}
	for (const std::wstring &dir : dirs)
	{
		bool attachment = false;
		for (const std::wstring &stem : stems)
		{
			if (EqualNoCase(dir, stem))
			{
				attachment = true;
				break;
			}
		}
		if (attachment)
			continue;
		const size_t before = scripts.size();
		bool groupComplete = false;
		CollectGroupScripts(JoinPath(base, dir), dir, scripts, &groupComplete);
		if (!groupComplete)
			scripts.resize(before);
		bool explicitlyRegistered = false;
		for (const std::wstring &name : registered)
			if (EqualNoCase(dir, name))
			{
				explicitlyRegistered = true;
				break;
			}
		if ((groupComplete && scripts.size() > before) || explicitlyRegistered)
			groups.push_back(dir);
	}

	std::sort(groups.begin(), groups.end(),
		[](const std::wstring &a, const std::wstring &b)
		{
			const int byName = OrdinalCompare(a, b, true);
			if (byName != 0)
				return byName < 0;
			return OrdinalCompare(a, b, false) < 0;
		});
	std::sort(scripts.begin(), scripts.end(),
		[](const ScannedScript &a, const ScannedScript &b)
		{
			int cmp = OrdinalCompare(a.leaf, b.leaf, true);
			if (cmp != 0)
				return cmp < 0;
			cmp = OrdinalCompare(a.relativeKey, b.relativeKey, true);
			if (cmp != 0)
				return cmp < 0;
			cmp = OrdinalCompare(a.leaf, b.leaf, false);
			if (cmp != 0)
				return cmp < 0;
			return OrdinalCompare(a.relativeKey, b.relativeKey, false) < 0;
		});

	for (const std::wstring &group : groups)
	{
		std::string name;
		if (!WideToUtf8(group, name) || name.empty())
			continue;
		out.groups.push_back(std::move(name));
	}
	for (const ScannedScript &script : scripts)
	{
		std::string group;
		std::string leaf;
		std::string relativeKey;
		std::string path;
		if (!WideToUtf8(script.group, group) || !WideToUtf8(script.leaf, leaf)
			|| !WideToUtf8(script.relativeKey, relativeKey)
			|| !WideToUtf8(JoinPath(base, script.relativeKey), path))
			continue;
		WorkspaceScript item;
		item.group = std::move(group);
		item.relativeKey = std::move(relativeKey);
		item.path = std::move(path);
		item.name = std::move(leaf);
		out.scripts.push_back(std::move(item));
	}
	out.available = true;
	out.error.clear();
	return out;
}

} // namespace ahkdeck
