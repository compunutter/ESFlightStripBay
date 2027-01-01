#pragma once

#include <string>
#include <vector>

namespace ESFlightStripBay
{

// What EuroScope calls the ground state, which all controllers share.
enum class GroundState { None, StartUp, Push, Taxi, Depart, Arrived, TaxiIn, Parked };

// Who has the aircraft, as seen from this controller.
enum class Control { NotConcerned, Notified, Coordinated, OfferedToMe, OfferedByMe, Mine, Redundant };

// Cleared levels that are not a level. The values of the first two are EuroScope's own. It has no others, so
// for it the rest are an ILS approach, and only this plugin knows which one it is.
const int kClearedIls = 1;
const int kClearedVisual = 2;
const int kClearedRnp = 3;
const int kClearedVor = 4;
const int kClearedNdb = 5;

inline bool IsApproach(int cleared)
{
	return cleared >= kClearedIls && cleared <= kClearedNdb;
}

// One aircraft as EuroScope knows it at this moment. Levels are in feet, distances in nautical
// miles and times in minutes from now, or -1 when there is none.
struct Flight
{
	std::string callsign;
	std::string type;
	char wake = ' ';
	char rules = 'I';
	std::string origin, destination, route, sid, star;
	std::string departureRunway, arrivalRunway;
	std::string departureTime;		// estimated off blocks, as "1235"
	int cruise = 0;					// as a controller has changed it, or as filed
	int filedCruise = 0;
	int trueAirspeed = 0;
	std::string remarks;
	int enroute = 0;				// filed time from take-off to landing, in minutes

	std::string squawk;				// assigned
	std::string squawking;			// received
	std::string stand;				// from the UK Controller Plugin
	std::string pad;				// what is in the scratch pad
	int cleared = 0;
	int heading = 0;
	int speed = 0;
	int mach = 0;					// in hundredths, and then there is no speed
	std::string direct;
	GroundState ground = GroundState::None;
	bool clearance = false;

	bool radar = false;				// the rest of this paragraph is only known with it
	int altitude = 0;
	int groundSpeed = 0;
	int verticalSpeed = 0;
	double fromOrigin = 0.0;
	double toDestination = 0.0;
	int bearing = -1;				// from the controller's airport to the aircraft, in degrees
	int towards = -1;				// and to its destination, also without radar
	int starBearing = -1;			// and to the point that its STAR is named after

	Control control = Control::NotConcerned;
	std::string tracker;			// position ID of whoever tracks it
	std::string nextController;		// callsign
	std::string nextId;				// its position ID
	std::string nextFrequency;
	std::string entryFix, exitFix;
	int entryLevel = 0, exitLevel = 0;
	int entryMinutes = -1, exitMinutes = -1;
	std::vector<std::string> fixes;	// still ahead on the route

	bool manual = false;			// written by hand, EuroScope does not know it
};

struct ActiveRunway
{
	std::string airport;
	std::string name;
	bool departures = false;
	bool arrivals = false;
	double latitude = 0.0, longitude = 0.0;	// both 0 when not known
};

struct Clock
{
	int hour = 0, minute = 0, second = 0;	// UTC
	unsigned long long ticks = 0;			// ms that only ever go up

	std::string Text(int minutesAhead = 0) const
	{
		const int at = ((hour * 60 + minute + minutesAhead) % 1440 + 1440) % 1440;
		std::string text = "0000";
		text[0] += static_cast<char>(at / 600);
		text[1] += static_cast<char>(at / 60 % 10);
		text[2] += static_cast<char>(at % 60 / 10);
		text[3] += static_cast<char>(at % 60 % 10);
		return text;
	}
};

// Everything the strips change in EuroScope. Each call follows something the user did.
class Controls
{
public:
	virtual void SetGroundState(const std::string& callsign, GroundState state) = 0;
	virtual void SetClearance(const std::string& callsign, bool cleared) = 0;
	virtual void SetLevel(const std::string& callsign, int feet) = 0;
	virtual void SetCruise(const std::string& callsign, int feet) = 0;
	virtual void SetHeading(const std::string& callsign, int degrees) = 0;
	virtual void SetSpeed(const std::string& callsign, int knots) = 0;
	virtual void SetMach(const std::string& callsign, int hundredths) = 0;
	virtual void SetSquawk(const std::string& callsign, const std::string& code) = 0;
	virtual void SetDirect(const std::string& callsign, const std::string& fix) = 0;
	virtual void SetNote(const std::string& callsign, const std::string& note) = 0;
	virtual void Assume(const std::string& callsign) = 0;
	virtual void Refuse(const std::string& callsign) = 0;
	virtual void Release(const std::string& callsign) = 0;
	virtual void Handoff(const std::string& callsign, const std::string& controller) = 0;

protected:
	~Controls() = default;
};

} // namespace ESFlightStripBay
