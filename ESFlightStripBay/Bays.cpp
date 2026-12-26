#include "Bays.hpp"

#include <algorithm>

namespace ESFlightStripBay
{
namespace
{

const std::vector<Bay> kGround =
{
	{ BayId::Pending, "PENDING DEPARTURES", "PEND", 0, 5, true, Order::Time, Grouping::None, 1 },
	{ BayId::Cleared, "CLEARED", "CLRD", 0, 4, true, Order::Queue, Grouping::None, 2 },
	{ BayId::StartPush, "START / PUSH", "PUSH", 1, 4, true, Order::Queue, Grouping::None, 3 },
	{ BayId::TaxiOut, "TAXI OUT", "TAXI", 1, 5, true, Order::Queue, Grouping::None, 4 },
	{ BayId::Arrivals, "ARRIVALS", "ARR", 2, 3, true, Order::Time, Grouping::None, 1 },
	{ BayId::TaxiIn, "TAXI IN", "IN", 2, 3, true, Order::Queue, Grouping::None, 2 },
	{ BayId::WithTower, "WITH TOWER", "TWR", 2, 3, true, Order::Queue, Grouping::None, 5 },
};

// Arrivals come down onto the runway and departures wait below it, so the middle column reads
// like the real board: whatever touches the runway designator is next.
const std::vector<Bay> kTower =
{
	{ BayId::TowerPending, "START / PUSH", "PUSH", 0, 3, true, Order::Queue, Grouping::None, 1 },
	{ BayId::TowerTaxi, "TAXI OUT", "TAXI", 0, 5, true, Order::Queue, Grouping::None, 2 },
	{ BayId::Final, "FINAL", "FINAL", 1, 4, true, Order::Time, Grouping::None, 2 },
	{ BayId::Runway, "RUNWAY", "RWY", 1, 3, false, Order::Queue, Grouping::Runway, 4 },
	{ BayId::Holding, "HOLDING POINT", "HOLD", 1, 4, false, Order::Queue, Grouping::None, 3 },
	{ BayId::Inbound, "INBOUND", "INB", 2, 3, true, Order::Time, Grouping::None, 1 },
	{ BayId::Circuit, "CIRCUIT / VFR", "CCT", 2, 3, true, Order::Queue, Grouping::None, 3 },
	{ BayId::Airborne, "AIRBORNE", "AIR", 2, 2, true, Order::Queue, Grouping::None, 5 },
	{ BayId::Vacated, "VACATED", "VAC", 2, 2, true, Order::Queue, Grouping::None, 5 },
};

const std::vector<Bay> kApproach =
{
	{ BayId::PendingArrivals, "PENDING ARRIVALS", "PEND", 0, 5, true, Order::Time, Grouping::None, 1 },
	{ BayId::Stack, "HOLD", "HOLD", 0, 4, true, Order::Level, Grouping::None, 2 },
	{ BayId::ActiveArrivals, "ACTIVE ARRIVALS", "ARR", 1, 5, true, Order::Queue, Grouping::None, 2 },
	{ BayId::FinalApproach, "FINAL", "FINAL", 1, 4, true, Order::Time, Grouping::None, 3 },
	{ BayId::PendingDepartures, "PENDING DEPARTURES", "DEP", 2, 3, true, Order::Queue, Grouping::None, 1 },
	{ BayId::ActiveDepartures, "ACTIVE DEPARTURES", "ACT", 2, 3, true, Order::Queue, Grouping::None, 2 },
	{ BayId::Transits, "TRANSIT / VFR", "VFR", 2, 3, true, Order::Queue, Grouping::None, 1 },
};

const std::vector<Bay> kArea =
{
	{ BayId::Offered, "OFFERED", "OFFR", 0, 2, false, Order::Queue, Grouping::None, 1 },
	{ BayId::AreaPending, "PENDING", "PEND", 0, 6, false, Order::Time, Grouping::None, 1 },
	{ BayId::Accepted, "ACCEPTED", "ACC", 1, 1, false, Order::Time, Grouping::ExitFix, 2 },
	{ BayId::AreaHold, "HOLD", "HOLD", 2, 4, true, Order::Level, Grouping::None, 2 },
	{ BayId::Transferred, "TRANSFERRED", "XFER", 2, 4, false, Order::Queue, Grouping::None, 3 },
};

// One strip for the whole flight. From the left: the ground, the runway, who comes in, and who
// goes out or passes.
const std::vector<Bay> kAll =
{
	{ BayId::Pending, "PENDING DEPARTURES", "PEND", 0, 5, true, Order::Time, Grouping::None, 1 },
	{ BayId::Cleared, "CLEARED", "CLRD", 0, 3, true, Order::Queue, Grouping::None, 2 },
	{ BayId::StartPush, "START / PUSH", "PUSH", 0, 3, true, Order::Queue, Grouping::None, 3 },
	{ BayId::TaxiOut, "TAXI OUT", "TAXI", 0, 4, true, Order::Queue, Grouping::None, 4 },
	{ BayId::Final, "FINAL", "FINAL", 1, 4, true, Order::Time, Grouping::None, 4 },
	{ BayId::Runway, "RUNWAY", "RWY", 1, 3, false, Order::Queue, Grouping::Runway, 6 },
	{ BayId::Holding, "HOLDING POINT", "HP", 1, 4, false, Order::Queue, Grouping::None, 5 },
	{ BayId::TaxiIn, "TAXI IN", "IN", 1, 2, true, Order::Queue, Grouping::None, 7 },
	{ BayId::PendingArrivals, "INBOUND", "INB", 2, 5, true, Order::Time, Grouping::None, 1 },
	{ BayId::Stack, "HOLD", "HOLD", 2, 3, true, Order::Level, Grouping::None, 2, true },
	{ BayId::ActiveArrivals, "ACTIVE ARRIVALS", "ARR", 2, 5, true, Order::Queue, Grouping::None, 2, true },
	{ BayId::ActiveDepartures, "ACTIVE DEPARTURES", "DEP", 3, 4, true, Order::Queue, Grouping::None, 7 },
	{ BayId::Circuit, "CIRCUIT / VFR", "CCT", 3, 3, true, Order::Queue, Grouping::None, 3 },
	{ BayId::AreaPending, "PENDING TRANSITS", "NEXT", 3, 3, true, Order::Time, Grouping::None, 1, true },
	{ BayId::Accepted, "ACTIVE TRANSITS", "TRN", 3, 3, true, Order::Time, Grouping::None, 2, true },
};

// The ground, the runway, and who is in the air. What is in the air is as on the board for Tower.
const std::vector<Bay> kTowerGround =
{
	{ BayId::Pending, "PENDING DEPARTURES", "PEND", 0, 5, true, Order::Time, Grouping::None, 1 },
	{ BayId::Cleared, "CLEARED", "CLRD", 0, 3, true, Order::Queue, Grouping::None, 2 },
	{ BayId::StartPush, "START / PUSH", "PUSH", 0, 3, true, Order::Queue, Grouping::None, 3 },
	{ BayId::TaxiOut, "TAXI OUT", "TAXI", 0, 4, true, Order::Queue, Grouping::None, 4 },
	{ BayId::TaxiIn, "TAXI IN", "IN", 0, 3, true, Order::Queue, Grouping::None, 7 },
	{ BayId::Final, "FINAL", "FINAL", 1, 4, true, Order::Time, Grouping::None, 4 },
	{ BayId::Runway, "RUNWAY", "RWY", 1, 3, false, Order::Queue, Grouping::Runway, 6 },
	{ BayId::Holding, "HOLDING POINT", "HP", 1, 4, false, Order::Queue, Grouping::None, 5 },
	{ BayId::Inbound, "INBOUND", "INB", 2, 3, true, Order::Time, Grouping::None, 1 },
	{ BayId::Circuit, "CIRCUIT / VFR", "CCT", 2, 3, true, Order::Queue, Grouping::None, 3 },
	{ BayId::Airborne, "AIRBORNE", "AIR", 2, 2, true, Order::Queue, Grouping::None, 7 },
};

// As with all positions, but who only passes is as on the board for Approach.
const std::vector<Bay> kTowerGroundApproach =
{
	{ BayId::Pending, "PENDING DEPARTURES", "PEND", 0, 5, true, Order::Time, Grouping::None, 1 },
	{ BayId::Cleared, "CLEARED", "CLRD", 0, 3, true, Order::Queue, Grouping::None, 2 },
	{ BayId::StartPush, "START / PUSH", "PUSH", 0, 3, true, Order::Queue, Grouping::None, 3 },
	{ BayId::TaxiOut, "TAXI OUT", "TAXI", 0, 4, true, Order::Queue, Grouping::None, 4 },
	{ BayId::Final, "FINAL", "FINAL", 1, 4, true, Order::Time, Grouping::None, 4 },
	{ BayId::Runway, "RUNWAY", "RWY", 1, 3, false, Order::Queue, Grouping::Runway, 6 },
	{ BayId::Holding, "HOLDING POINT", "HP", 1, 4, false, Order::Queue, Grouping::None, 5 },
	{ BayId::TaxiIn, "TAXI IN", "IN", 1, 2, true, Order::Queue, Grouping::None, 7 },
	{ BayId::PendingArrivals, "INBOUND", "INB", 2, 5, true, Order::Time, Grouping::None, 1 },
	{ BayId::Stack, "HOLD", "HOLD", 2, 3, true, Order::Level, Grouping::None, 2 },
	{ BayId::ActiveArrivals, "ACTIVE ARRIVALS", "ARR", 2, 5, true, Order::Queue, Grouping::None, 2 },
	{ BayId::ActiveDepartures, "ACTIVE DEPARTURES", "DEP", 3, 4, true, Order::Queue, Grouping::None, 7 },
	{ BayId::Circuit, "CIRCUIT / VFR", "CCT", 3, 3, true, Order::Queue, Grouping::None, 3 },
	{ BayId::Transits, "TRANSITS", "TRN", 3, 3, true, Order::Queue, Grouping::None, 1 },
};

// In one column a combined board would have more bays than anyone can read. What flies is above
// the runway and what is on the ground below it, and the closer to the runway the sooner it acts.
std::vector<Bay> Merge(Position position)
{
	std::vector<Bay> merged =
	{
		{ BayId::MergedAirborne, "AIRBORNE / VFR", "AIR", 0, 3, true, Order::Queue, Grouping::None, 0, false,
			{ BayId::Airborne, BayId::ActiveDepartures, BayId::Circuit, BayId::Transits, BayId::Accepted, BayId::AreaPending } },
		{ BayId::MergedArrivals, "ARRIVALS", "ARR", 0, 5, true, Order::Queue, Grouping::None, 0, false,
			{ BayId::Final, BayId::ActiveArrivals, BayId::Stack, BayId::Inbound, BayId::PendingArrivals } },
		*FindBay(position, BayId::Runway),
		{ BayId::MergedDepartures, "DEPARTURES", "DEP", 0, 5, false, Order::Queue, Grouping::None, 0, false,
			{ BayId::Holding, BayId::TaxiOut, BayId::StartPush, BayId::Cleared, BayId::Pending } },
		*FindBay(position, BayId::TaxiIn),
	};
	for (Bay& bay : merged)
		bay.parts.erase(std::remove_if(bay.parts.begin(), bay.parts.end(), [&](BayId part) { return FindBay(position, part) == nullptr; }), bay.parts.end());
	return merged;
}

} // namespace

bool IsCombined(Position position)
{
	return position == Position::All || position == Position::TowerGround || position == Position::TowerGroundApproach;
}

const std::vector<Bay>& BaysOf(Position position)
{
	switch (position)
	{
	case Position::Ground: return kGround;
	case Position::Tower: return kTower;
	case Position::Approach: return kApproach;
	case Position::Area: return kArea;
	case Position::TowerGround: return kTowerGround;
	case Position::TowerGroundApproach: return kTowerGroundApproach;
	default: return kAll;
	}
}

const Bay* FindBay(Position position, BayId id)
{
	for (const Bay& bay : BaysOf(position))
		if (bay.id == id)
			return &bay;
	return nullptr;
}

const std::vector<Bay>& MergedBaysOf(Position position)
{
	static const std::vector<Bay> kTowerGroundMerged = Merge(Position::TowerGround);
	static const std::vector<Bay> kTowerGroundApproachMerged = Merge(Position::TowerGroundApproach);
	static const std::vector<Bay> kAllMerged = Merge(Position::All);
	return position == Position::TowerGround ? kTowerGroundMerged : position == Position::TowerGroundApproach ? kTowerGroundApproachMerged : kAllMerged;
}

int ColumnsOf(Position position)
{
	return BaysOf(position).back().column + 1;
}

const char* NameOf(Position position)
{
	static const char* const names[kPositions] = { "GROUND", "TOWER", "APPROACH", "AREA", "ALL POSITIONS", "TOWER AND GROUND", "TOWER, GROUND AND APPROACH" };
	return names[static_cast<int>(position)];
}

const char* TabOf(Position position)
{
	static const char* const names[kPositions] = { "GND", "TWR", "APP", "AREA", "ALL", "TWR+GND", "TWR+GND+APP" };
	return names[static_cast<int>(position)];
}

bool PositionFor(const std::string& login, Position& position)
{
	const std::size_t last = login.rfind('_');
	if (last == std::string::npos)
		return false;
	const std::string suffix = login.substr(last + 1);
	if (suffix == "DEL" || suffix == "GND")
		position = Position::Ground;
	else if (suffix == "TWR")
		position = Position::Tower;
	else if (suffix == "APP" || suffix == "DEP")
		position = Position::Approach;
	else if (suffix == "CTR" || suffix == "FSS")
		position = Position::Area;
	else
		return false;
	return true;
}

} // namespace ESFlightStripBay
