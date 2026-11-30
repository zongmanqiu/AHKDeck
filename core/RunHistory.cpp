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

	// Newest first: the leaf name encodes YYYYMMDD-HHMMSS-<session>, so a
	// reverse lexicographic sort is chronological without touching the FS.
	std::sort(names.rbegin(), names.rend());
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
