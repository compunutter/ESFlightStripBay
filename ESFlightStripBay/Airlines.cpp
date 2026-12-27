#include "Airlines.hpp"

#include "Picker.hpp"

#include <shellapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace ESFlightStripBay
{
namespace
{

std::vector<std::string> Fields(const std::string& line)
{
	std::vector<std::string> fields;
	std::istringstream parts(line);
	std::string field;
	while (std::getline(parts, field, '\t'))
	{
		field.erase(0, field.find_first_not_of(" \r"));
		field.erase(field.find_last_not_of(" \r") + 1);
		fields.push_back(field);
	}
	return fields;
}

// The three letters in capitals, or nothing.
std::string CodeOf(const std::string& text)
{
	std::string code = text.substr(0, 3);
	if (code.size() != 3 || !std::all_of(code.begin(), code.end(), [](unsigned char c) { return c < 128 && std::isalpha(c) != 0; }))
		return std::string();
	std::transform(code.begin(), code.end(), code.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
	return code;
}

// The type in capitals, without the wake category.
std::string TypeOf(const std::string& text)
{
	std::string type = text.substr(0, text.find('/'));
	std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
	return type;
}

fs::path PathOf(HMODULE module)
{
	wchar_t path[1024] = L"";
	const DWORD length = GetModuleFileNameW(module, path, 1024);
	return length == 0 || length >= 1024 ? fs::path() : fs::path(path);
}

// This plugin first and then the others. They are often in the folder of the sector files.
std::vector<fs::path> PluginFolders()
{
	std::vector<fs::path> folders = { PathOf(ModuleHandle()).parent_path() };
	wchar_t windows[MAX_PATH] = L"";
	GetWindowsDirectoryW(windows, MAX_PATH);
	const std::size_t length = wcslen(windows);
	const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
	if (snapshot == INVALID_HANDLE_VALUE)
		return folders;
	MODULEENTRY32W entry = {};
	entry.dwSize = sizeof(entry);
	for (BOOL more = Module32FirstW(snapshot, &entry); more; more = Module32NextW(snapshot, &entry))
	{
		if (_wcsnicmp(entry.szExePath, windows, length) == 0)
			continue;
		const fs::path folder = fs::path(entry.szExePath).parent_path();
		if (std::find(folders.begin(), folders.end(), folder) == folders.end())
			folders.push_back(folder);
	}
	CloseHandle(snapshot);
	return folders;
}

} // namespace

void Airlines::Read(std::istream& file)
{
	std::string line;
	while (std::getline(file, line))
	{
		const std::vector<std::string> fields = Fields(line);
		if (fields.size() >= 3 && fields[0].size() == 3 && !fields[2].empty() && !CodeOf(fields[0]).empty())
			m_Spoken.emplace(CodeOf(fields[0]), fields[2]);
	}
}

bool Airlines::Load(const fs::path& path)
{
	std::ifstream file(path, std::ios::binary);
	Airlines fresh;
	fresh.Read(file);
	if (fresh.m_Spoken.empty())
		return false;
	m_Spoken.swap(fresh.m_Spoken);
	return true;
}

std::string Airlines::RadioCallsign(const std::string& callsign) const
{
	// A flight number begins with a digit, and what is all letters is a registration.
	if (callsign.size() < 4 || callsign[3] < '0' || callsign[3] > '9')
		return std::string();
	const auto found = m_Spoken.find(CodeOf(callsign));
	return found == m_Spoken.end() ? std::string() : found->second + " " + callsign.substr(3);
}

void AircraftTypes::Read(std::istream& file)
{
	std::string line;
	while (std::getline(file, line))
	{
		const std::vector<std::string> fields = Fields(line);
		if (fields.size() < 4 || fields[0].empty() || fields[0][0] == ';' || fields[3].empty())
			continue;
		m_Names.emplace(TypeOf(fields[0]), fields[2].empty() ? fields[3] : fields[2] + " " + fields[3]);
	}
}

bool AircraftTypes::Load(const fs::path& path)
{
	std::ifstream file(path, std::ios::binary);
	AircraftTypes fresh;
	fresh.Read(file);
	if (fresh.m_Names.empty())
		return false;
	m_Names.swap(fresh.m_Names);
	return true;
}

std::string AircraftTypes::NameOf(const std::string& type) const
{
	const auto found = m_Names.find(TypeOf(type));
	return found == m_Names.end() ? std::string() : found->second;
}

fs::path PathInProfile(std::istream& profile, const fs::path& folder, const DataFile& file)
{
	std::string line;
	while (std::getline(profile, line))
	{
		const std::vector<std::string> fields = Fields(line);
		if (fields.size() < 3 || fields[0] != "Settings" || fields[1] != file.setting || fields[2].empty())
			continue;
		const std::string& path = fields[2];
		const bool relative = path[0] == '\\' && path.compare(0, 2, "\\\\") != 0;
		return (folder / (relative ? path.substr(1) : path)).lexically_normal();
	}
	return fs::path();
}

std::vector<fs::path> PlacesOf(const DataFile& file)
{
	std::vector<fs::path> files;

	// EuroScope can be started with a profile, which says it.
	int count = 0;
	if (wchar_t** const arguments = CommandLineToArgvW(GetCommandLineW(), &count))
	{
		for (int i = 1; i < count; ++i)
		{
			const fs::path argument(arguments[i]);
			if (_wcsicmp(argument.extension().c_str(), L".prf") != 0)
				continue;
			std::error_code error;
			std::ifstream profile(argument, std::ios::binary);
			const fs::path named = PathInProfile(profile, fs::absolute(argument, error).parent_path(), file);
			if (!named.empty())
				files.push_back(named);
		}
		LocalFree(arguments);
	}

	// Otherwise look around the plugins, in the folders that sector file packages have for it.
	const std::vector<fs::path> folders = PluginFolders();
	files.push_back(folders.front() / file.name);
	for (fs::path folder : folders)
	{
		for (int up = 0; up < 6 && folder.has_relative_path(); ++up, folder = folder.parent_path())
			for (const char* const place : { "Data\\Datafiles", "DataFiles", "ICAO" })
				files.push_back(folder / place / file.name);
	}

	// The one that comes with EuroScope.
	wchar_t roaming[MAX_PATH] = L"";
	const DWORD length = GetEnvironmentVariableW(L"APPDATA", roaming, MAX_PATH);
	if (length > 0 && length < MAX_PATH)
		files.push_back(fs::path(roaming) / "EuroScope" / "DataFiles" / file.name);
	return files;
}

} // namespace ESFlightStripBay
