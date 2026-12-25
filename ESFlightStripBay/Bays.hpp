#pragma once

#include "Flight.hpp"

#include <string>
#include <vector>

namespace ESFlightStripBay
{

// All is every position on one board, for a controller who covers those below as well.
enum class Position { Ground, Tower, Approach, Area, All };
const int kPositions = 5;

// The colours of CAP 493 Appendix D: departures blue, arrivals buff, local flights pink and
// transits green.
enum class Kind { Departure, Arrival, Local, Transit };

enum class BayId
{
	Hidden,		// not on the board
	Pending, Cleared, StartPush, TaxiOut, WithTower, Arrivals, TaxiIn,
	TowerPending, TowerTaxi, Final, Runway, Holding, Inbound, Circuit, Airborne, Vacated,
	PendingArrivals, Stack, ActiveArrivals, FinalApproach, PendingDepartures, ActiveDepartures, Transits,
	Offered, AreaPending, Accepted, AreaHold, Transferred
};

enum class Order { Queue, Time, Level };		// how strips sort until the user sorts them
enum class Grouping { None, Runway, ExitFix };	// designator strips within a bay

struct Bay
{
	BayId id;
	const char* title;
	const char* brief;		// for the collapsed window
	int column;				// of three, or four with all positions, when the window is wide enough
	int weight;				// share of the height of its column
	bool fromBottom;		// the next to act is at the bottom, as on a real strip board
	Order order;
	Grouping grouping;
	int stage;				// how far along the flight is. See Desk::Place
	bool radar = false;		// of no use without radar control. See Desk::Shown
};

const std::vector<Bay>& BaysOf(Position position);
const Bay* FindBay(Position position, BayId id);
const char* NameOf(Position position);		// "TOWER"
const char* TabOf(Position position);		// "TWR"

// The position that goes with a login callsign such as EGCC_S_TWR, or false.
bool PositionFor(const std::string& login, Position& position);

} // namespace ESFlightStripBay
