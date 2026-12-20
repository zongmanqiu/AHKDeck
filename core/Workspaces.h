// core/Workspaces.h - external local workspaces (read-only references).
//
// Items() contains external workspaces only. The built-in workspace id is
// always "builtin" and is never stored in settings.json. Workspace::path is a
// canonical wide local drive path; every other string that crosses this API is
// UTF-8 (Workspace::alias, every WorkspaceScript field, WorkspaceScan names and
// error). Wide file names that cannot be encoded losslessly as UTF-8 are left
// out of a scan instead of being returned with replacement characters.
#pragma once

#include "core/Json.h"

#include <string>
#include <vector>

namespace ahkdeck
{

struct Workspace
{
	std::string id;
	std::wstring path;
	std::string alias;
	bool enabled = true;
	bool collapsed = false;
	std::vector<std::string> registeredGroups; // user-created groups that stay visible while empty
};

struct WorkspaceScript
{
	std::string workspaceId;
	std::string group;        // leaf of the first-level group folder, empty at root
	std::string relativeKey;  // relative to the workspace root, '\' separators
	std::string path;         // full script path
	std::string name;         // file leaf
};

struct WorkspaceScan
{
	bool available = false;
	std::vector<std::string> groups;
	std::vector<WorkspaceScript> scripts;
	std::string error; // set when the workspace root is unavailable
};

class Workspaces
{
public:
	// Persisted as root["workspaces"] = {version: 1, items: [...]}. Unknown
	// root members and unknown members of the workspaces node are preserved.
	void Load(const Json &aRoot);
	void Save(Json &aRoot) const;

	static const char *BuiltinId(); // "builtin"

	const std::vector<Workspace> &Items() const { return mItems; }
	int Find(const std::string &id) const; // -1 when absent

	// Local absolute existing directories only: rejects files, UNC/device and
	// relative paths, reparse-point roots, duplicates and any overlap (equal,
	// ancestor or descendant) with aScriptsRoot or aTempRoot. An empty managed
	// root means that root is not configured. The generated id is
	// "ws-" + 16 lowercase hex digits of FNV-1a 64 over the invariant-uppercase
	// canonical path in UTF-8. If that id is still retained by another workspace
	// (e.g. a relocated record whose old path is being re-added), a deterministic
	// "-2", "-3", ... suffix is appended. Default alias is the leaf (drive root:
	// full path). On failure nothing is stored and aOut is untouched.
	bool AddLocal(const std::wstring &aPath, const std::wstring &aScriptsRoot,
		const std::wstring &aTempRoot, Workspace *aOut, std::string *aError);

	bool Remove(const std::string &id);
	bool SetEnabled(const std::string &id, bool aEnabled);
	bool SetCollapsed(const std::string &id, bool aCollapsed);
	// Registered groups are returned in registration order. The builtin id is
	// matched ASCII case-insensitively; an unknown id has no groups.
	const std::vector<std::string> &RegisteredGroups(const std::string &id) const;

	// Group folder name rule shared by registration, renaming and migration:
	// trims surrounding ASCII whitespace, requires valid UTF-8, a non-empty
	// name other than "." or "..", no trailing dot or space, and no
	// \ / : * ? " < > | = or control characters. On success returns true and,
	// when aOut is non-null, writes the normalised (trimmed) name. On failure
	// returns false and clears aOut when aOut is non-null.
	static bool ValidateGroupName(const std::string &aName, std::string *aOut = nullptr);

	// Names are stored normalised. RegisterGroup is idempotent for a name that
	// is already registered ASCII case-insensitively. RenameRegisteredGroup
	// matches both the old and new names ASCII case-insensitively, excluding
	// the renamed entry itself from the duplicate check. On failure the
	// registered groups are left unchanged.
	bool RegisterGroup(const std::string &id, const std::string &aName, std::string *aError);
	bool UnregisterGroup(const std::string &id, const std::string &aName);
	bool RenameRegisteredGroup(const std::string &id, const std::string &aOldName,
		const std::string &aNewName, std::string *aError);

	// Trims surrounding ASCII whitespace; empty, control-bearing or malformed
	// UTF-8 aliases are refused and leave the old alias in place.
	bool SetAlias(const std::string &id, const std::string &aAlias, std::string *aError);

	// Same path validation as AddLocal. Keeps id, alias, enabled and collapsed;
	// only path changes. Re-normalising to the workspace's own path is a no-op.
	bool Relocate(const std::string &id, const std::wstring &aNewPath,
		const std::wstring &aScriptsRoot, const std::wstring &aTempRoot,
		std::string *aError);

	// Read-only scan; fills workspaceId on every returned script.
	static void Scan(const Workspace &aWorkspace, WorkspaceScan &aOut);

	// Never writes, creates, renames or deletes. Only direct root *.ahk files
	// (ASCII case-insensitive extension, preview files skipped) and direct
	// *.ahk files of first-level group folders are returned. Directories named
	// like a root script stem (case-insensitive) are attachments, not groups.
	// Every other first-level ordinary directory becomes a group when it holds
	// at least one direct .ahk script; a registered group stays visible even
	// when empty; a directory without direct scripts that is not registered is
	// ignored. Hidden, system and reparse-point directories are ignored, and
	// nothing below the first level is scanned. When a group directory cannot
	// be enumerated completely, the scripts collected from it are rolled back
	// and it is not treated as an automatic group (a registered group may
	// still remain as an empty header). Groups sort by name and scripts by
	// name then relativeKey, both case-insensitive ordinal with a
	// case-sensitive tie-break. A root that is missing, unreadable, not a
	// directory or a reparse point yields available=false and a non-empty
	// error.
	static WorkspaceScan ScanDirectory(const std::wstring &aRoot,
		const std::vector<std::string> &aRegisteredGroups = {});

private:
	std::vector<Workspace> mItems;
	std::vector<std::string> mBuiltinGroups;
};

} // namespace ahkdeck
