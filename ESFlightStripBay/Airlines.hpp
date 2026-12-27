#pragma once

#include <filesystem>
#include <istream>
#include <map>
#include <string>
#include <vector>

namespace ESFlightStripBay
{

// What airlines are called on the radio, from the file that EuroScope has them in.
class Airlines
{
public:
	// Lines of code, name and radio callsign, with tabs between them: "BAW	BRITISH AIRWAYS	SPEEDBIRD	UNITED KINGDOM".
	void Read(std::istream& file);
	bool Load(const std::filesystem::path& path);	// false when there are none in it, and then those from before are kept
	std::size_t Count() const { return m_Spoken.size(); }

	// "SPEEDBIRD 12A" for BAW12A. Nothing for a registration or an airline that is not in the file.
	std::string RadioCallsign(const std::string& callsign) const;

private:
	std::map<std::string, std::string> m_Spoken;	// by the three letters
};

// What types of aircraft are called, from the file beside it.
class AircraftTypes
{
public:
	// Lines of type, category, manufacturer and model: "B738	ML2J	BOEING	B737-800 / BBJ2".
	void Read(std::istream& file);
	bool Load(const std::filesystem::path& path);	// as for the airlines
	std::size_t Count() const { return m_Names.size(); }

	// "BOEING B737-800 / BBJ2" for B738, also when a wake category follows. Nothing if it is not in the file.
	std::string NameOf(const std::string& type) const;

private:
	std::map<std::string, std::string> m_Names;
};

// One of EuroScope's own data files.
struct DataFile
{
	const char* name;
	const char* setting;	// in a profile
};
const DataFile kAirlineFile = { "ICAO_Airlines.txt", "airlines" };
const DataFile kAircraftFile = { "ICAO_Aircraft.txt", "aircraft" };

// The file that a EuroScope profile names, or nothing. Its paths begin with a backslash when they
// are relative to the folder of the profile.
std::filesystem::path PathInProfile(std::istream& profile, const std::filesystem::path& folder, const DataFile& file);

// Where the file could be, the best first. Plugins are not told which one EuroScope uses.
std::vector<std::filesystem::path> PlacesOf(const DataFile& file);

} // namespace ESFlightStripBay
