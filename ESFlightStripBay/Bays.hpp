#pragma once

#include "Flight.hpp"

#include <string>
#include <vector>

namespace ESFlightStripBay
{

// The last three are several positions on one board, for a controller who covers those below as
// well. Their numbers are in the settings of the windows, so new ones go at the end.
// The boards after those are as they are at Jersey. Zone is a position of its own there, which a window
// only has in that look. It never has the others as its position, but gets them from BoardFor.
enum class Position { Ground, Tower, Approach, Area, All, TowerGround, TowerGroundApproach, JerseyTower, JerseyZone, JerseyApproach };
const int kPositions = 10;
const int kChoices = 7;		// that the user has in every look

// What the strips are made to look like. Digital and Jersey are both electronic. The numbers are in
// the settings of the windows.
enum class Look { Digital, Paper, Jersey };
const int kLooks = 3;

// The board that a window shows. At Jersey, Tower and Approach have bays of their own.
Position BoardFor(Position position, Look look);

// What the user can choose from, in the order in which they see it, and what a position becomes in
// a look that does not have it.
const std::vector<Position>& PositionsIn(Look look);
Position PositionIn(Look look, Position position);

bool IsCombined(Position position);

// The colours of CAP 493 Appendix D: departures blue, arrivals buff, local flights pink and
// transits green.
enum class Kind { Departure, Arrival, Local, Transit };

enum class BayId
{
	Hidden,		// not on the board
	Pending, Cleared, StartPush, TaxiOut, WithTower, Arrivals, TaxiIn,
	TowerPending, TowerTaxi, Final, Runway, Holding, Inbound, Circuit, Airborne, Vacated,
	PendingArrivals, Stack, ActiveArrivals, FinalApproach, PendingDepartures, ActiveDepartures, Transits,
	Offered, AreaPending, Accepted, AreaHold, Transferred,

	// Several of these in one, see MergedBaysOf. No strip is ever in them itself. The numbers are
	// in the settings of the windows, so new ones go at the end.
	MergedAirborne, MergedArrivals, MergedDepartures,

	// Of the radar controller at Jersey.
	Domestic, InWest, InNorth, InEast, InSouth, West, North, East, South, NonAirways, FromTower, GuernseyDepartures,

	// Of Approach there, which shares some of those.
	ActiveBay, CrossCountry, Locals
};
const BayId kLastBay = BayId::Locals;

// How a bay looks at Jersey, and which buttons its title has.
enum BayStyle : unsigned { kLight = 1, kRed = 2, kSorts = 4, kPlans = 8 };

enum class Order { Queue, Time, Level };		// how strips sort until the user sorts them
enum class Grouping { None, Runway, ExitFix };	// designator strips within a bay

struct Bay
{
	BayId id;
	const char* title;
	const char* brief;		// for the collapsed window
	int column;				// of three, or four with radar on a combined board, when the window is wide enough
	int weight;				// share of the height of its column
	bool fromBottom;		// the next to act is at the bottom, as on a real strip board
	Order order;
	Grouping grouping;
	int stage;				// how far along the flight is. See Desk::Place
	bool radar = false;		// of no use without radar control. See Desk::Shown
	std::vector<BayId> parts = {};	// of a merged bay, from the next to act
	unsigned style = 0;		// of BayStyle, for the boards of Jersey
};

const std::vector<Bay>& BaysOf(Position position);
unsigned StyleOf(const Bay& bay);			// also for the boards that Jersey does not have
const Bay* FindBay(Position position, BayId id);	// never a merged one
const std::vector<Bay>& MergedBaysOf(Position position);	// of a combined board, for a single column
int ColumnsOf(Position position);			// the most it is divided into, from left to right
const char* NameOf(Position position);		// "TOWER"
const char* TabOf(Position position);		// "TWR"

// The position that goes with a login callsign such as EGCC_S_TWR, or false.
bool PositionFor(const std::string& login, Position& position);

} // namespace ESFlightStripBay
