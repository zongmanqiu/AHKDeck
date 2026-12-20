// m023: the hotkey layer has two jobs the UI must not redo - turn an AHK string
// into Win32 modifiers + a virtual key, and keep one binding per script across
// runs. Both are pure logic, so both are pinned here (cwd = .temp/hotkey_gate).
//
// The parser fixtures are written against the shapes that broke while writing
// it: "^!c" without any '+' is the spelling v1.3 users already have in their
// AHKDeck.ini, so a splitter that only knows '+' would reject it.

#include "core/Hotkeys.h"
#include "core/TextFile.h"

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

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

struct Parsed
{
	bool ok = false;
	unsigned int mods = 0;
	unsigned int key = 0;
	std::string canonical;
	std::string error;
};

Parsed Parse(const char *aText)
{
	Parsed out;
	out.ok = ahkdeck::ParseAhkHotkey(aText, out.mods, out.key, out.canonical, out.error);
	return out;
}

void CheckError(const Parsed &aParsed, const char *aNeedle, const char *aWhat)
{
	// Assert the branch, not a substring of the whole screen: the message must
	// name the reason the user has to act on.
	Check(!aParsed.ok && aParsed.error.find(aNeedle) != std::string::npos, aWhat);
}

} // namespace

int main()
{
	// --- the modifier prefixes, in the two spellings users type ---------------
	{
		const Parsed ctrlAlt = Parse("^!c");
		Check(ctrlAlt.ok, "^!c parses (no '+' anywhere)");
		Check(ctrlAlt.mods == (ahkdeck::kHotkeyControl | ahkdeck::kHotkeyAlt | ahkdeck::kHotkeyNoRepeat),
			"^!c -> CONTROL|ALT|NOREPEAT");
		Check(ctrlAlt.key == 'C', "^!c -> VK 0x43 for the letter, upper-cased");
		Check(ctrlAlt.canonical == "^!C", "^!c canonicalises to ^!C");

		const Parsed spelled = Parse("ctrl + alt + F12");
		Check(spelled.ok, "ctrl + alt + F12 parses with spaces and names");
		Check(spelled.key == 0x7B, "F12 -> VK_F12 (0x7B)");
		Check(spelled.canonical == "^!F12", "spelled form canonicalises to ^!F12");

		const Parsed win = Parse("#z");
		Check(win.ok && win.mods == (ahkdeck::kHotkeyWin | ahkdeck::kHotkeyNoRepeat) && win.key == 'Z',
			"#z -> WIN + Z");

		const Parsed shift = Parse("^+b");
		Check(shift.ok && shift.key == 'B' && shift.canonical == "^+B", "^+b -> CONTROL|SHIFT + B");

		// '+' is both the separator and the Shift symbol; "=" is a real key.
		const Parsed plusEquals = Parse("^+=");
		Check(plusEquals.ok && plusEquals.key == 0xBB /*VK_OEM_PLUS*/, "^+= -> Shift is a modifier, = is the key");
		Check(plusEquals.canonical == "^+=", "^+= keeps its punctuation in the display form");

		// m254: Shift+letter/digit alone is normal typing; rejected for BOTH
		// scopes so the inline recorder and the dialog agree.
		CheckError(Parse("+A"), "Shift", "Shift+letter is refused for a global hotkey");
		CheckError(Parse("+1"), "Shift", "Shift+digit is refused for a global hotkey");
		unsigned int menuMods = 0, menuKey = 0;
		std::string menuCanonical, menuError;
		Check(!ahkdeck::ParseMenuShortcut("+B", menuMods, menuKey, menuCanonical, menuError)
			&& menuError.find("Shift") != std::string::npos,
			"Shift+letter is refused for a menu shortcut too");
		Check(!ahkdeck::ParseMenuShortcut("+2", menuMods, menuKey, menuCanonical, menuError)
			&& menuError.find("Shift") != std::string::npos,
			"Shift+digit is refused for a menu shortcut too");
		Check(ahkdeck::ParseMenuShortcut("^+A", menuMods, menuKey, menuCanonical, menuError)
			&& menuCanonical == "^+A", "Ctrl+Shift+A remains a valid binding");
	}

	// --- named keys keep the kernel's own spelling ----------------------------
	{
		const Parsed enter = Parse("^Enter");
		Check(enter.ok && enter.key == 0x0D && enter.canonical == "^Enter", "^Enter -> VK_RETURN, canonical ^Enter");

		const Parsed pgdn = Parse("^+pgdn");
		Check(pgdn.ok && pgdn.key == 0x22 && pgdn.canonical == "^+PgDn", "pgdn is case-insensitive, canonical is PgDn");

		const Parsed apps = Parse("!AppsKey");
		Check(apps.ok && apps.key == 0x5D, "!AppsKey -> VK_APPS");

		const Parsed unknown = Parse("^Return");
		CheckError(unknown, "无法识别", "Return is not an alias for Enter (the kernel spells it Enter)");
	}

	// m117: a bare function key is the one modifier-free binding the system
	// scope accepts, because RegisterHotKey may own an F-key without eating
	// typing; every other bare key stays refused.
	const Parsed bareF6 = Parse("F6");
	Check(bareF6.ok && bareF6.key == 0x75, "bare F6 is a system-wide binding");
	Check((bareF6.mods & ahkdeck::kHotkeyNoRepeat) != 0, "a system binding never repeats while held");
	Check(bareF6.canonical == "F6", "bare F6 keeps its canonical spelling");
	const Parsed bareF24 = Parse("f24");
	Check(bareF24.ok && bareF24.key == 0x87 && bareF24.canonical == "F24", "bare f24 is F24");
	CheckError(Parse("F25"), "修饰键", "F25 is outside the supported range");
	CheckError(Parse("Escape"), "修饰键", "a bare Escape would swallow dialog dismissal");

	// --- rejections name the branch, so the console line is actionable -------
	{
		CheckError(Parse("a"), "修饰键", "a bare letter needs a modifier");
		CheckError(Parse(""), "为空", "an empty string is not a binding");
		CheckError(Parse("^+"), "主键", "a trailing modifier has no key");
		CheckError(Parse("~^c"), "~", "the ~ pass-through prefix is refused, not silently dropped");
		CheckError(Parse("^^"), "主键", "two carets are two Ctrl symbols, so no key is left");
		CheckError(Parse("^%"), "无法识别", "a symbol that is not a key names the key it cannot find");
		CheckError(Parse("Enter"), "修饰键", "Enter without a modifier is refused");
		// "Win" without a following '+' is a key press, so it must not be eaten
		// as a prefix and then reported as a missing key.
		const Parsed bareWin = Parse("Win");
		Check(!bareWin.ok && bareWin.error.find("修饰键") != std::string::npos, "bare Win is a key, not a prefix");
		const Parsed winPlus = Parse("Win+F2");
		Check(winPlus.ok && winPlus.key == 0x71, "Win+F2 treats Win as the modifier");
	}

	// --- the stored map ------------------------------------------------------
	const std::wstring dir = L"hotkey_gate";
	CreateDirectoryW(dir.c_str(), nullptr);
	const std::wstring path = dir + L"\\hotkeys.txt";

	{
		std::vector<ahkdeck::HotkeyEntry> entries;
		ahkdeck::SetHotkeyEntry(entries, "mouse-double.ahk", "^!d");
		ahkdeck::SetHotkeyEntry(entries, "心跳.ahk", "^!h");
		ahkdeck::SetHotkeyEntry(entries, "mouse-double.ahk", "^!m"); // rebind, not duplicate
		ahkdeck::SetHotkeyEntry(entries, "示例-报错.ahk", "");       // clear

		std::string error;
		Check(ahkdeck::SaveHotkeys(path, entries, error), "save hotkeys");
		(void)error.clear();

		std::vector<ahkdeck::HotkeyEntry> loaded;
		Check(ahkdeck::LoadHotkeys(path, loaded, error), "load hotkeys");
		Check(loaded.size() == 2, "the cleared binding and the rebind collapse to 2 rows");
		Check(ahkdeck::HotkeyOf(loaded, "mouse-double.ahk") == "^!m", "the rebind is what came back");
		Check(ahkdeck::HotkeyOf(loaded, "示例-报错.ahk").empty(), "an unbound script has no hotkey");

		// Conflict lookup is by parsed key + modifiers, not by spelling.
		Check(ahkdeck::OwnerOfHotkey(loaded, "other.ahk", "^!M") == "mouse-double.ahk",
			"^!M collides with ^!m regardless of case");
		Check(ahkdeck::OwnerOfHotkey(loaded, "mouse-double.ahk", "^!m").empty(),
			"a script changing its own binding does not collide with itself");
		Check(ahkdeck::OwnerOfHotkey(loaded, "other.ahk", "^!d").empty(), "a free hotkey reports no owner");
		Check(ahkdeck::OwnerOfHotkey(loaded, "other.ahk", "^m") != "mouse-double.ahk", "^m (no Alt) is not ^!m");
	}

	// m254: a legal script leaf may start with a space; the key must survive a
	// save/load round trip byte-exact instead of being trimmed onto another name.
	{
		const std::wstring spacePath = dir + L"\\leading-space.txt";
		std::vector<ahkdeck::HotkeyEntry> entries;
		ahkdeck::SetHotkeyEntry(entries, " leading.ahk", "^!l");
		std::string error;
		Check(ahkdeck::SaveHotkeys(spacePath, entries, error), "save a leading-space script key");
		std::vector<ahkdeck::HotkeyEntry> loaded;
		Check(ahkdeck::LoadHotkeys(spacePath, loaded, error), "load a leading-space script key");
		Check(loaded.size() == 1 && loaded[0].name == " leading.ahk"
			&& ahkdeck::HotkeyOf(loaded, " leading.ahk") == "^!l"
			&& ahkdeck::HotkeyOf(loaded, "leading.ahk").empty(),
			"leading-space key round-trips without being reassigned to the trimmed name");
	}

	// m090: one combo, one action - a duplicate clears the earlier row, and the
	// comparison is by parsed key + modifiers, in the wider menu scope.
	{
		Check(ahkdeck::SameShortcut("^!m", "^!M"), "SameShortcut ignores spelling case");
		Check(!ahkdeck::SameShortcut("^!m", "^m"), "^m (no Alt) is not ^!m");
		Check(!ahkdeck::SameShortcut("F3", "^!m"), "a menu key and a script binding can differ");
		Check(!ahkdeck::SameShortcut("", "^!m"), "an empty row never collides");

		std::vector<std::pair<std::string, std::string>> rows = {
			{"menu.save", "^!m"},
			{"one.ahk", "^!A"},
			{"menu.find", "F3"},
			{"two.ahk", "^!a"},
		};
		ahkdeck::MakeShortcutsUnique(rows);
		Check(rows[0].second == "^!m", "a unique combo survives");
		Check(rows[1].second.empty(), "the earlier duplicate is cleared");
		Check(rows[3].second == "^!a", "the later duplicate keeps the combo");
		Check(rows[2].second == "F3", "an unrelated row is untouched");
	}

	// m090: emptying a menu command must survive the round trip ("menu.save="),
	// while a cleared script row still drops its line (it has no default).
	{
		const std::wstring menuPath = dir + L"\\menu.txt";
		std::vector<ahkdeck::HotkeyEntry> entries;
		ahkdeck::SetHotkeyEntry(entries, "menu.save", "");
		ahkdeck::SetHotkeyEntry(entries, "示例-报错.ahk", "");
		std::string error;
		Check(ahkdeck::SaveHotkeys(menuPath, entries, error), "save menu overrides");
		std::vector<ahkdeck::HotkeyEntry> loaded;
		Check(ahkdeck::LoadHotkeys(menuPath, loaded, error), "load menu overrides");
		Check(loaded.size() == 1, "only the menu row comes back");
		Check(loaded[0].name == "menu.save" && loaded[0].hotkey.empty(),
			"an emptied menu command keeps its empty entry");
	}

	// m108: the window's own action ("window.show", the tray menu's 主窗口).
	// It is an ordinary entry in the file, so it round-trips like a script row and
	// takes part in the conflict lookup; it just has no built-in default.
	{
		const std::wstring windowPath = dir + L"\\window.txt";
		std::vector<ahkdeck::HotkeyEntry> entries;
		ahkdeck::SetHotkeyEntry(entries, "window.show", "^!d");
		std::string error;
		Check(ahkdeck::SaveHotkeys(windowPath, entries, error), "save the window binding");
		std::vector<ahkdeck::HotkeyEntry> loaded;
		Check(ahkdeck::LoadHotkeys(windowPath, loaded, error), "load the window binding");
		Check(loaded.size() == 1 && ahkdeck::HotkeyOf(loaded, "window.show") == "^!d",
			"window.show keeps its combo");
		Check(ahkdeck::AuditHotkeys(loaded).empty(), "the window binding audits clean");
		Check(ahkdeck::OwnerOfHotkey(loaded, "other.ahk", "^!D") == "window.show",
			"window.show owns its combo against a script");
		DeleteFileW(windowPath.c_str());
	}

	// m106: what a hand-edited file can hold that the dialog prevents. The
	// audit reports each later duplicate and each unparseable binding, and it
	// never reports a free combo or an empty row.
	{
		std::vector<ahkdeck::HotkeyEntry> entries = {
			{"one.ahk", "^!a"},
			{"two.ahk", "^!A"},
			{"bad.ahk", "not-a-key"},
			{"free.ahk", ""},
			{"three.ahk", "^!b"},
		};
		const std::vector<ahkdeck::HotkeyIssue> issues = ahkdeck::AuditHotkeys(entries);
		Check(issues.size() == 2, "audit reports exactly the duplicate and the broken binding");
		Check(issues[0].name == "two.ahk" && issues[0].message.find("one.ahk") != std::string::npos,
			"the later duplicate names the earlier owner");
		Check(issues[1].name == "bad.ahk" && !issues[1].message.empty(),
			"an unparseable binding carries the parser's reason");
		Check(ahkdeck::AuditHotkeys({{"only.ahk", "^!x"}}).empty(),
			"a clean file has no issues");
	}

	// A name containing '=' could never be read back: say so, do not write a row
	// that silently loses a binding.
	{
		std::vector<ahkdeck::HotkeyEntry> entries;
		entries.push_back({"a=b.ahk", "^!x"});
		std::string error;
		Check(!ahkdeck::SaveHotkeys(dir + L"\\eq.txt", entries, error), "save refuses a name containing =");
		Check(error.find("a=b.ahk") != std::string::npos, "the error names the script");
	}

	// Hand-edited file: last row for a name wins, junk lines are skipped.
	{
		std::string error;
		Check(ahkdeck::WriteTextDocument(dir + L"\\hand.txt",
			"one.ahk=^!a\nnot a binding line\n\none.ahk=^!b\ntwo.ahk=#t\n",
			ahkdeck::TextEncoding::Utf8NoBom, true, nullptr, error), "write hand-edited hotkeys");
		std::vector<ahkdeck::HotkeyEntry> loaded;
		Check(ahkdeck::LoadHotkeys(dir + L"\\hand.txt", loaded, error), "load hand-edited hotkeys");
		Check(loaded.size() == 2, "the malformed line and the blank line were skipped");
		Check(ahkdeck::HotkeyOf(loaded, "one.ahk") == "^!b", "the last row for a name wins");
	}

	// A missing file is the first run, not an error.
	{
		std::vector<ahkdeck::HotkeyEntry> loaded;
		loaded.push_back({"sentinel", "^!s"});
		std::string error;
		Check(ahkdeck::LoadHotkeys(dir + L"\\missing.txt", loaded, error), "missing file is not an error");
		Check(loaded.empty(), "missing file yields an empty map");
	}

	// m254: a failed read must not erase the bindings already in memory.
	{
		const std::wstring failPath = dir + L"\\load-fail-directory";
		CreateDirectoryW(failPath.c_str(), nullptr);
		std::vector<ahkdeck::HotkeyEntry> loaded;
		loaded.push_back({"keep.ahk", "^!k"});
		std::string error;
		Check(!ahkdeck::LoadHotkeys(failPath, loaded, error)
			&& loaded.size() == 1 && ahkdeck::HotkeyOf(loaded, "keep.ahk") == "^!k",
			"failed load preserves the previously loaded hotkey table");
	}

	// Default path: the override wins so the UI gate never touches real bindings.
	{
		SetEnvironmentVariableW(L"AHKDECK_HOTKEYS", L"Z:\\explicit\\hotkeys.txt");
		Check(ahkdeck::DefaultHotkeyPath() == L"Z:\\explicit\\hotkeys.txt", "AHKDECK_HOTKEYS overrides the default path");
		SetEnvironmentVariableW(L"AHKDECK_HOTKEYS", nullptr);

		std::wstring fallback = ahkdeck::DefaultHotkeyPath();
		wchar_t self[MAX_PATH] = {0};
		DWORD n = GetModuleFileNameW(nullptr, self, MAX_PATH);
		std::wstring exeDir(self, n > 0 ? n : 0);
		const size_t cut = exeDir.find_last_of(L"\\/");
		if (cut != std::wstring::npos)
			exeDir.resize(cut);
		Check(fallback == exeDir + L"\\hotkeys.txt", "default path is portable (next to the exe)");
	}

	DeleteFileW(path.c_str());
	DeleteFileW((dir + L"\\hand.txt").c_str());
	DeleteFileW((dir + L"\\menu.txt").c_str());

	if (gFailures)
	{
		std::printf("hotkeys: %d failure(s)\n", gFailures);
		return 1;
	}
	std::printf("hotkeys: all checks passed\n");
	return 0;
}
