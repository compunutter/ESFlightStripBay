#include "ApiLink.hpp"
#include "Json.hpp"
#include "Updates.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <winhttp.h>

#include <algorithm>
#include <deque>
#include <mutex>
#include <system_error>
#include <thread>

#pragma comment(lib, "winhttp.lib")

namespace ESFlightStripBay
{

namespace
{

const char kServer[] = "https://ukcp.vatsim.uk";	// unless the settings have another
const std::size_t kMostAnswer = 8 * 1024 * 1024;

struct Closer
{
	typedef void* pointer;
	void operator()(void* handle) const { WinHttpCloseHandle(handle); }
};
typedef std::unique_ptr<void, Closer> Handle;

std::wstring SettingsFile()
{
	wchar_t folder[MAX_PATH] = L"";
	const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", folder, MAX_PATH);
	if ((length == 0 || length >= MAX_PATH) && FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, folder)))
		return std::wstring();
	return std::wstring(folder) + L"\\UKControllerPlugin\\settings\\api-settings.json";
}

std::string ReadWhole(const std::wstring& path)
{
	const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return std::string();
	std::string text(64 * 1024, '\0');
	DWORD size = 0;
	if (!ReadFile(file, &text[0], static_cast<DWORD>(text.size()), &size, NULL))
		size = 0;
	CloseHandle(file);
	text.resize(size);
	if (text.compare(0, 3, "\xEF\xBB\xBF") == 0)
		text.erase(0, 3);
	return text;
}

// Both end up in a request, where a line break or a space would begin something else.
bool IsPlain(const std::string& text)
{
	return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return c > ' ' && c < 127; });
}

std::wstring Wide(const std::string& ascii) { return std::wstring(ascii.begin(), ascii.end()); }

ApiAnswer Ask(const ApiCall& call)
{
	ApiAnswer answer;
	answer.ticket = call.ticket;

	Json settings;
	Json::Parse(ReadWhole(SettingsFile()), settings);
	const std::string& key = settings["api-key"].Text();
	std::string address = settings["api-url"].Text().empty() ? kServer : settings["api-url"].Text();
	if (!IsPlain(key) || !IsPlain(address))
	{
		answer.status = kNoKey;
		return answer;
	}
	while (address.back() == '/' && address.size() > 1)
		address.pop_back();

	const std::wstring whole = Wide(address + "/api" + call.path);
	wchar_t host[256] = L"";
	URL_COMPONENTS parts = {};
	parts.dwStructSize = sizeof(parts);
	parts.lpszHostName = host;
	parts.dwHostNameLength = 256;
	parts.dwUrlPathLength = static_cast<DWORD>(-1);
	parts.dwExtraInfoLength = static_cast<DWORD>(-1);
	if (!WinHttpCrackUrl(whole.c_str(), 0, 0, &parts))
		return answer;
	// The key must not go over the network where others can read it.
	const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
	if (!secure && std::wstring(host) != L"127.0.0.1")
	{
		answer.status = kNoKey;
		return answer;
	}

	const Handle session(WinHttpOpen((L"ESFlightStripBay/" + Wide(kVersion)).c_str(), secure ? WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY : WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0));
	if (!session)
		return answer;
	WinHttpSetTimeouts(session.get(), 10000, 10000, 10000, 10000);
	const Handle connection(WinHttpConnect(session.get(), host, parts.nPort, 0));
	if (!connection)
		return answer;
	const Handle request(WinHttpOpenRequest(connection.get(), Wide(call.method).c_str(), parts.lpszUrlPath, NULL, NULL, NULL, secure ? WINHTTP_FLAG_SECURE : 0));
	if (!request)
		return answer;
	DWORD off = WINHTTP_DISABLE_REDIRECTS;	// the key would go along
	if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof(off)))
		return answer;
	std::wstring headers = L"Accept: application/json\r\nContent-Type: application/json";
	if (call.keyed)
		headers += L"\r\nAuthorization: Bearer " + Wide(key);
	const DWORD length = static_cast<DWORD>(call.body.size());
	const bool sent = WinHttpSendRequest(request.get(), headers.c_str(), static_cast<DWORD>(-1), length == 0 ? NULL : const_cast<char*>(call.body.data()), length, length, 0) != FALSE;
	SecureZeroMemory(&headers[0], headers.size() * sizeof(wchar_t));
	if (!sent || !WinHttpReceiveResponse(request.get(), NULL))
		return answer;

	DWORD status = 0, size = sizeof(status);
	if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status, &size, NULL))
		return answer;
	std::string body;
	for (char buffer[16 * 1024]; ; )
	{
		DWORD got = 0;
		if (!WinHttpReadData(request.get(), buffer, sizeof(buffer), &got) || body.size() + got > kMostAnswer)
			return answer;
		if (got == 0)
			break;
		body.append(buffer, got);
	}
	answer.status = static_cast<int>(status);
	answer.body = std::move(body);
	return answer;
}

} // namespace

struct ApiLink::Shared
{
	std::mutex lock;
	std::deque<ApiAnswer> answers;

	void Put(ApiAnswer answer)
	{
		const std::lock_guard<std::mutex> guard(lock);
		answers.push_back(std::move(answer));
	}
};

ApiLink::ApiLink() : m_Shared(std::make_shared<Shared>()) {}

void ApiLink::Send(const ApiCall& call)
{
	try
	{
		// It may outlive the plugin. The runtime keeps the DLL loaded for as long as it runs.
		std::thread([shared = m_Shared, call] { shared->Put(Ask(call)); }).detach();
	}
	catch (const std::system_error&)
	{
		ApiAnswer answer;
		answer.ticket = call.ticket;
		m_Shared->Put(answer);
	}
}

bool ApiLink::Receive(ApiAnswer& answer)
{
	const std::lock_guard<std::mutex> guard(m_Shared->lock);
	if (m_Shared->answers.empty())
		return false;
	answer = std::move(m_Shared->answers.front());
	m_Shared->answers.pop_front();
	return true;
}

} // namespace ESFlightStripBay
