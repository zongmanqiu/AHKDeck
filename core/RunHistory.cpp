#include "core/RunHistory.h"

#include "core/TextFile.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>

namespace ahkdeck
{

std::string RunIsoTime()
{
	SYSTEMTIME st;
	GetLocalTime(&st);
	char buf[40];
	std::snprintf(buf, sizeof(buf), "%04u-%02u-%02uT%02u:%02u:%02u.%03u",
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
	return buf;
}

namespace
{
std::string CompactStamp()
{
	SYSTEMTIME st;
	GetLocalTime(&st);
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%04u%02u%02u-%02u%02u%02u",
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	return buf;
}
} // namespace

Json BuildRunRecord(const RunFields &aFields, const std::string &aIsoTime)
{
	Json rec = Json::MakeObject();
	rec.Set("ts", Json(aIsoTime));
	rec.Set("trigger", Json(aFields.trigger));
	rec.Set("script", Json(aFields.script));
	rec.Set("verdict", Json(aFields.verdict));
	rec.Set("session", Json((double)aFields.session));
	rec.Set("durationMs", Json((double)aFields.durationMs));
	rec.Set("rc", Json((double)aFields.rc));
	rec.Set("finished", Json(aFields.finished));
	rec.Set("fatal", Json(aFields.fatal));
	rec.Set("logPath", Json(aFields.logPath));
	return rec;
}

std::string RunRecordLeaf(unsigned long aSession, const std::string &aStamp)
{
	return "run-" + aStamp + "-" + std::to_string(aSession) + ".jsonl";
}

std::wstring AppendRun(const std::wstring &aDir, const RunFields &aFields)
{
	if (aDir.empty())
		return std::wstring();
	CreateDirectoryW(aDir.c_str(), nullptr);
	const std::string leaf = RunRecordLeaf(aFields.session, CompactStamp());
	const std::wstring path = aDir + L"\\" + std::wstring(leaf.begin(), leaf.end());
	const Json rec = BuildRunRecord(aFields, RunIsoTime());
	std::string error;
	if (!WriteTextDocument(path, rec.Dump() + "\n", TextEncoding::Utf8NoBom,
			false, nullptr, error))
		return std::wstring();
	return path;
}

std::vector<Json> ListRuns(const std::wstring &aDir, size_t aLimit)
{
	std::vector<Json> out;
	if (aDir.empty() || aLimit == 0)
		return out;
	WIN32_FIND_DATAW data;
	const std::wstring pattern = aDir + L"\\run-*.jsonl";
	HANDLE h = FindFirstFileW(pattern.c_str(), &data);
	if (h == INVALID_HANDLE_VALUE)
		return out;
	std::vector<std::wstring> names;
	do
	{
		if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			names.push_back(data.cFileName);
	} while (FindNextFileW(h, &data));
	FindClose(h);

	// Newest first. The leaf encodes <YYYYMMDD-HHMMSS>-<session>. The stamp is
	// fixed-width so its lexicographic order is chronological, but the session
	// suffix is a decimal number: a whole-name reverse string sort would put
	// "...-9.jsonl" ahead of "...-10.jsonl" ('9' > '1') whenever two runs land
	// in the same second and the id crosses a digit boundary. Compare the two
	// parts separately, session numerically, so the order stays correct.
	struct RunKey { std::wstring stamp; unsigned long long session; };
	const auto parseKey = [](const std::wstring &aName) -> RunKey
	{
		const std::wstring prefix = L"run-";
		const std::wstring ext = L".jsonl";
		if (aName.size() <= prefix.size() + ext.size())
			return RunKey{ std::wstring(), 0 };
		const std::wstring core = aName.substr(
			prefix.size(), aName.size() - prefix.size() - ext.size());
		const size_t dash = core.rfind(L'-'); // stamp itself contains one '-'
		if (dash == std::wstring::npos)
			return RunKey{ core, 0 };
		unsigned long long n = 0;
		const std::wstring suffix = core.substr(dash + 1);
		for (wchar_t c : suffix)
		{
			if (c < L'0' || c > L'9')
			{
				n = 0;
				break;
			}
			n = n * 10 + (unsigned long long)(c - L'0');
		}
		return RunKey{ core.substr(0, dash), n };
	};
	std::sort(names.begin(), names.end(),
		[&parseKey](const std::wstring &a, const std::wstring &b)
		{
			const RunKey ka = parseKey(a);
			const RunKey kb = parseKey(b);
			if (ka.stamp != kb.stamp)
				return ka.stamp > kb.stamp;   // newer stamp first
			return ka.session > kb.session;   // higher id first within a second
		});
	for (const auto &name : names)
	{
		if (out.size() >= aLimit)
			break;
		TextDocument doc;
		std::string error;
		if (!ReadTextDocument(aDir + L"\\" + name, doc, error))
			continue;
		if (doc.utf8.empty())
			continue;
		Json rec;
		std::string parseError;
		if (!Json::Parse(doc.utf8, rec, parseError))
			continue;
		out.push_back(std::move(rec));
	}
	return out;
}

} // namespace ahkdeck
