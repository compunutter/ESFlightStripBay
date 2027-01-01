#include "Desk.hpp"

#include "Codes.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <sstream>

namespace ESFlightStripBay
{
namespace
{

// Pilots who lose their connection are often back within minutes. What was written about them
// is kept for this long.
const unsigned long long kRemember = 10ULL * 60 * 1000;

const double kAirfield = 5.0;		// miles, within which an aircraft on the ground is at the airport
const int kTaxiSpeed = 5;			// knots, more than most pushbacks
const int kPendingMinutes = 30;		// how early a sector gets its strips
const unsigned long long kFresh = 30ULL * 1000;	// how long a strip that came by itself stands out
const unsigned long long kHandoff = 10ULL * 1000;	// how far apart a handoff and the strip that goes with it may come
const unsigned long long kAnswer = 5ULL * 1000;		// how long EuroScope may take to know what it was told

struct ActionText
{
	Action action;
	const char* button;
	const char* menu;
};

const ActionText kActionTexts[] =
{
	{ Action::Clear, "CLR", "Clearance given" },
	{ Action::CancelClearance, "UNCLR", "Cancel clearance" },
	{ Action::Start, "START", "Start approved" },
	{ Action::Push, "PUSH", "Push approved" },
	{ Action::Taxi, "TAXI", "Taxi" },
	{ Action::ToTower, "TWR", "Transfer to tower" },
	{ Action::TaxiIn, "TAXI", "Taxi in" },
	{ Action::Park, "PARK", "On stand" },
	{ Action::HoldingPoint, "HP", "At the holding point" },
	{ Action::LineUp, "LINE UP", "Line up" },
	{ Action::TakeOff, "T/O", "Cleared for take-off" },
	{ Action::CancelTakeOff, "STOP", "Cancel take-off" },
	{ Action::Land, "LAND", "Cleared to land" },
	{ Action::TouchAndGo, "T&G", "Cleared touch and go" },
	{ Action::CancelLanding, "CONT", "Cancel landing clearance" },
	{ Action::GoAround, "GA", "Go around" },
	{ Action::Vacated, "VAC", "Runway vacated" },
	{ Action::Airborne, "AIR", "Airborne" },
	{ Action::ToRadar, "RADAR", "Transfer to radar" },
	{ Action::Assume, "ASSUME", "Assume" },
	{ Action::Refuse, "REFUSE", "Refuse handoff" },
	{ Action::ClearedApproach, "APP", "Cleared approach (ILS)" },
	{ Action::CancelApproach, "UNAPP", "Cancel approach clearance" },
	{ Action::Hold, "HOLD", "Hold" },
	{ Action::LeaveHold, "LEAVE", "Leave the hold" },
	{ Action::Handoff, "XFER", "Transfer to next controller" },
	{ Action::Release, "DROP", "Release" },
	{ Action::Remove, "DONE", "Remove strip" },
};

bool InTheAir(const Flight& flight)
{
	return flight.radar && flight.groundSpeed >= 60 && (std::abs(flight.verticalSpeed) > 200
		|| (flight.fromOrigin > 2.0 && flight.toDestination > 2.0));
}

bool OnTheGround(const Flight& flight)
{
	return flight.radar && flight.groundSpeed < 50;
}

bool HasIt(const Flight& flight)
{
	return flight.control == Control::Mine || flight.control == Control::OfferedByMe;
}

// On its way into this sector.
bool IsExpected(const Flight& flight)
{
	return flight.control == Control::OfferedToMe || flight.control == Control::Coordinated
		|| (flight.control == Control::Notified && flight.entryMinutes >= 0 && flight.entryMinutes <= kPendingMinutes);
}

bool HasApproach(const Flight& flight)
{
	return IsApproach(flight.cleared);
}

bool HasLanded(const Flight& flight, const Marks& marks, Kind kind)
{
	const bool back = kind == Kind::Arrival || (kind == Kind::Local && marks.flown);
	return back && marks.flown && OnTheGround(flight) && (kind == Kind::Local ? flight.fromOrigin : flight.toDestination) < kAirfield;
}

// A departure or a circuit that is somewhere else by now. However slow it is, it is not at this airport, and
// EuroScope still has the ground state that it left with.
bool HasLeft(const Flight& flight, const Marks& marks, Kind kind)
{
	return (kind == Kind::Departure || kind == Kind::Local) && flight.radar && flight.fromOrigin >= kAirfield && (marks.flown || marks.away);
}

// Bays an aircraft's strip can go back and forth between.
bool Circles(BayId bay)
{
	return bay == BayId::Circuit;
}

std::string Upper(std::string text)
{
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
	return text;
}

} // namespace

const char* ButtonText(Action action)
{
	for (const ActionText& text : kActionTexts)
		if (text.action == action)
			return text.button;
	return "";
}

const char* MenuText(Action action)
{
	for (const ActionText& text : kActionTexts)
		if (text.action == action)
			return text.menu;
	return "";
}

const std::vector<std::string>& Board::In(BayId bay) const
{
	static const std::vector<std::string> kEmpty;
	const auto found = bays.find(bay);
	return found == bays.end() ? kEmpty : found->second;
}

Desk::Desk(Controls& controls)
	: m_Controls(controls)
{
}

// ---- airports and runways --------------------------------------------------------------

void Desk::SetAirports(const std::vector<std::string>& airports)
{
	if (airports == m_Airports)
		return;
	m_Airports = airports;
	for (const auto& entry : m_Flights)
		PlaceAll(entry.second);
}

void Desk::SetRunways(const std::vector<ActiveRunway>& runways)
{
	m_Runways = runways;
}

void Desk::SetRadar(bool radar)
{
	if (radar == m_Radar)
		return;
	m_Radar = radar;
	for (const auto& entry : m_Flights)
		PlaceAll(entry.second);
}

bool Desk::WithRadar(Position position) const
{
	return position == Position::All ? m_Radar : position != Position::TowerGround && position != Position::JerseyTower;
}

// Bays for radar are there without it only while something is in them, so no strip is ever out
// of sight.
std::vector<const Bay*> Desk::Shown(Position position) const
{
	std::vector<const Bay*> bays;
	for (const Bay& bay : BaysOf(position))
		if (WithRadar(position) || !bay.radar || !At(position).In(bay.id).empty())
			bays.push_back(&bay);
	return bays;
}

std::vector<std::string> Desk::StripsIn(Position position, const Bay& bay) const
{
	if (bay.parts.empty())
		return At(position).In(bay.id);
	std::vector<std::string> strips;
	for (const BayId part : bay.parts)
	{
		const std::vector<std::string>& more = At(position).In(part);
		strips.insert(strips.end(), more.begin(), more.end());
	}
	return strips;
}

// A strip that is in the merged bay already stays in its part of it. For one from elsewhere it is
// what its aircraft would do there.
BayId Desk::PartFor(Position position, const Bay& merged, const std::string& id) const
{
	const auto has = [&](BayId bay) { return std::find(merged.parts.begin(), merged.parts.end(), bay) != merged.parts.end(); };
	const Strip* const strip = FindStrip(position, id);
	const Flight* const flight = Find(id);
	if (strip != nullptr && has(strip->bay))
		return strip->bay;
	if (has(BayId::Holding) && (strip == nullptr || !has(strip->automatic) || strip->automatic == BayId::TaxiOut))
		return BayId::Holding;		// back from the runway
	if (strip != nullptr && has(strip->automatic))
		return strip->automatic;
	const Kind kind = flight == nullptr ? Kind::Departure : KindOf(position, *flight);
	for (const BayId bay : { BayId::Circuit, BayId::Transits, BayId::Accepted })
		if (has(bay) && kind == (bay == BayId::Circuit ? Kind::Local : Kind::Transit))
			return bay;
	return merged.parts.front();
}

// With several positions on one board every bay still belongs to one of them. Its strips have
// the boxes that are needed there.
Position Desk::RoleIn(Position position, BayId bay) const
{
	if (position == Position::JerseyZone || position == Position::JerseyApproach)
		return Position::Approach;
	if (!IsCombined(position))
		return position;
	const bool radar = WithRadar(position);
	if (bay == BayId::Final)
		return radar ? Position::Approach : Position::Tower;		// speeds matter until it lands
	if (!radar && (bay == BayId::PendingArrivals || bay == BayId::ActiveDepartures))
		return Position::Tower;
	for (const Position role : { Position::Ground, Position::Tower, Position::Approach, Position::Area })
		if (FindBay(role, bay) != nullptr)
			return role;
	return Position::Tower;
}

Position Desk::RoleFor(Position position, const std::string& id) const
{
	const Strip* const strip = FindStrip(position, id);
	return RoleIn(position, strip == nullptr ? BayId::Hidden : strip->bay);
}

// From taxiing until the take-off clearance, and on the boards for radar before they get it. Ground
// can not ask for a release.
bool Desk::HasReleaseBox(Position position, const std::string& callsign) const
{
	return m_Releases && MayRelease(position, callsign);
}

bool Desk::MayRelease(Position position, const std::string& callsign) const
{
	const Strip* const strip = FindStrip(position, callsign);
	const Flight* const flight = Find(callsign);
	if (strip == nullptr || flight == nullptr || flight->manual || KindOf(position, *flight) != Kind::Departure)
		return false;
	switch (strip->bay)
	{
	case BayId::TaxiOut: return position != Position::Ground;
	case BayId::TowerTaxi:
	case BayId::Holding:
	case BayId::GuernseyDepartures:
	case BayId::PendingDepartures: return true;
	case BayId::Runway: return !MarksOf(callsign).takeOff;
	default: return false;
	}
}

bool Desk::IsHome(const std::string& airport) const
{
	return !airport.empty() && std::any_of(m_Airports.begin(), m_Airports.end(),
		[&](const std::string& home) { return airport.compare(0, home.size(), home) == 0; });
}

// The Channel Islands are one area for the radar controller at Jersey, whichever of them is home.
bool Desk::IsNear(const std::string& airport) const
{
	const auto island = [](const std::string& code) { return code == "EGJJ" || code == "EGJB" || code == "EGJA"; };
	return IsHome(airport) || (island(airport) && std::any_of(m_Airports.begin(), m_Airports.end(), island));
}

const ActiveRunway* Desk::Home() const
{
	for (const std::string& airport : m_Airports)
		for (const ActiveRunway& runway : m_Runways)
			if (runway.airport.compare(0, airport.size(), airport) == 0 && (runway.latitude != 0.0 || runway.longitude != 0.0))
				return &runway;
	return nullptr;
}

// With one airport the runways need no more than their name.
std::vector<std::string> Desk::RunwayNames() const
{
	std::set<std::string> airports;
	for (const ActiveRunway& runway : m_Runways)
		if (IsHome(runway.airport))
			airports.insert(runway.airport);
	std::vector<std::string> names;
	for (const ActiveRunway& runway : m_Runways)
	{
		if (!IsHome(runway.airport))
			continue;
		const std::string name = airports.size() > 1 ? runway.airport + " " + runway.name : runway.name;
		if (std::find(names.begin(), names.end(), name) == names.end())
			names.push_back(name);
	}
	return names;
}

std::string Desk::RunwayOf(Position position, const Flight& flight) const
{
	const std::string& chosen = MarksOf(flight.callsign).runway;
	if (!chosen.empty())
		return chosen;
	const Kind kind = KindOf(position, flight);
	const bool arriving = kind == Kind::Arrival || (kind == Kind::Local && MarksOf(flight.callsign).flown);
	const std::string& airport = arriving ? flight.destination : flight.origin;
	const std::string& name = arriving ? flight.arrivalRunway : flight.departureRunway;
	const std::vector<std::string> names = RunwayNames();
	if (!name.empty())
	{
		const std::string full = airport + " " + name;
		return std::find(names.begin(), names.end(), full) != names.end() ? full : name;
	}

	// No runway in the flight plan, but when only one is in use for this it must be that.
	std::string only;
	for (const ActiveRunway& runway : m_Runways)
	{
		if (runway.airport != airport || !(arriving ? runway.arrivals : runway.departures))
			continue;
		if (!only.empty())
			return std::string();
		const std::string full = runway.airport + " " + runway.name;
		only = std::find(names.begin(), names.end(), full) != names.end() ? full : runway.name;
	}
	return only;
}

const LastDeparture* Desk::LastFrom(const std::string& runway) const
{
	const auto found = m_LastDepartures.find(runway);
	return found == m_LastDepartures.end() ? nullptr : &found->second;
}

// ---- flights ---------------------------------------------------------------------------

const Flight* Desk::Find(const std::string& callsign) const
{
	const auto found = m_Flights.find(callsign);
	return found == m_Flights.end() ? nullptr : &found->second;
}

const Marks& Desk::MarksOf(const std::string& callsign) const
{
	static const Marks kNone;
	const auto found = m_Marks.find(callsign);
	return found == m_Marks.end() ? kNone : found->second;
}

const Strip* Desk::FindStrip(Position position, const std::string& id) const
{
	const Board& board = At(position);
	const auto found = board.strips.find(id);
	return found == board.strips.end() ? nullptr : &found->second;
}

Strip* Desk::Get(Position position, const std::string& id)
{
	return const_cast<Strip*>(FindStrip(position, id));
}

Kind Desk::KindOf(Position position, const Flight& flight) const
{
	bool from = IsHome(flight.origin), to = IsHome(flight.destination);
	if (position == Position::Area)
	{
		// A sector does not have an airport. Its strips are about its region.
		const auto regional = [&](const std::string& airport)
		{
			if (m_Airports.empty())
				return airport.compare(0, 2, "EG") == 0;
			return std::any_of(m_Airports.begin(), m_Airports.end(), [&](const std::string& home)
				{ return airport.size() >= 2 && airport.compare(0, 2, home, 0, 2) == 0; });
		};
		from = regional(flight.origin);
		to = regional(flight.destination);
	}
	else if (position == Position::JerseyZone || position == Position::JerseyApproach)
	{
		from = IsNear(flight.origin);
		to = IsNear(flight.destination);
	}
	if (position != Position::Area && from && (flight.destination.empty() || flight.destination == flight.origin || flight.destination == "ZZZZ"))
		return Kind::Local;
	if (from && to)
		return flight.fromOrigin <= flight.toDestination ? Kind::Departure : Kind::Arrival;
	return from ? Kind::Departure : to ? Kind::Arrival : Kind::Transit;
}

std::string Desk::PressureAt(const std::string& airport) const
{
	const auto found = m_Pressures.find(airport);
	return found == m_Pressures.end() ? std::string() : found->second;
}

// The first one that comes in is not a change.
void Desk::SetPressure(const std::string& airport, const std::string& pressure)
{
	const std::string before = QnhOf(PressureAt(airport)), now = QnhOf(pressure);
	if (!before.empty() && !now.empty() && before != now)
		m_NewQnh.insert(airport);
	m_Pressures[airport] = pressure;
}

bool Desk::HasOldAtis(const Flight& flight) const
{
	const std::string& letter = MarksOf(flight.callsign).atis;
	return !letter.empty() && !m_Information.empty() && letter != m_Information;
}

bool Desk::HasNewClearance(const Flight& flight) const
{
	const std::string& cleared = MarksOf(flight.callsign).clearedSid;
	return flight.clearance && !cleared.empty() && cleared != flight.sid;
}

std::string Desk::QnhFor(Position position, const Flight& flight) const
{
	const Kind kind = KindOf(position, flight);
	if (kind != Kind::Transit)
		return QnhOf(PressureAt(kind == Kind::Arrival ? flight.destination : flight.origin));
	for (const std::string& airport : m_Airports)
	{
		const std::string qnh = QnhOf(PressureAt(airport));
		if (!qnh.empty())
			return qnh;
	}
	return std::string();
}

bool Desk::HasOldQnh(Position position, const Flight& flight) const
{
	const std::string& given = MarksOf(flight.callsign).qnh;
	const std::string now = QnhFor(position, flight);
	return !given.empty() && !now.empty() && given != now;
}

bool Desk::Wants(const std::string& callsign, const std::string& origin, const std::string& destination, Control control) const
{
	if (control != Control::NotConcerned || IsNear(origin) || IsNear(destination))
		return true;
	return std::any_of(std::begin(m_Pinned), std::end(m_Pinned),
		[&](const std::set<std::string>& pinned) { return pinned.count(callsign) != 0; });
}

// Where the state of an aircraft would put its strip. What it was before matters where a
// distance decides, so that a strip does not flicker between two bays.
BayId Desk::Automatic(Position position, const Flight& flight, const Marks& marks, BayId before) const
{
	const Kind kind = KindOf(position, flight);
	const bool left = HasLeft(flight, marks, kind);
	if (left && marks.away && !HasIt(flight) && position != Position::Area)
		return BayId::Hidden;		// has landed elsewhere
	const bool air = InTheAir(flight) || left;
	const bool ground = OnTheGround(flight);
	const bool back = kind == Kind::Arrival || (kind == Kind::Local && marks.flown);
	const bool landed = HasLanded(flight, marks, kind);
	const bool outbound = !back && kind != Kind::Transit;
	const auto within = [&](double distance, double near, BayId here) { return distance < (before == here ? near * 1.2 : near); };

	// Without anyone to set ground states, what the radar has seen has to do.
	const bool taxiing = flight.ground == GroundState::Taxi || (flight.ground == GroundState::None && marks.taxied);

	switch (position)
	{
	case Position::Ground:
		if (outbound)
		{
			if (air)
				return BayId::Hidden;
			switch (flight.ground)
			{
			case GroundState::StartUp:
			case GroundState::Push: return BayId::StartPush;
			case GroundState::Taxi: return BayId::TaxiOut;
			case GroundState::Depart: return BayId::WithTower;
			default: break;
			}
			if (flight.clearance)
				return BayId::Cleared;
			return ground && flight.fromOrigin < 5.0 ? BayId::Pending : BayId::Hidden;
		}
		if (!back || flight.ground == GroundState::Parked)
			return BayId::Hidden;
		if (flight.ground == GroundState::TaxiIn)
			return BayId::TaxiIn;
		if (landed || (kind == Kind::Arrival && air && within(flight.toDestination, 12.0, BayId::Arrivals)))
			return BayId::Arrivals;

		// Taxiing when this controller came. One that does not move is parked.
		return kind == Kind::Arrival && ground && flight.toDestination < 5.0 && (flight.groundSpeed > 2 || before == BayId::Arrivals)
			? BayId::Arrivals : BayId::Hidden;

	case Position::Tower:
		if (kind == Kind::Transit)
		{
			// Whoever has the radar as well works the IFR ones there, with Approach or Area.
			const bool here = flight.rules == 'V' || !m_Radar;
			return here && HasIt(flight) && air ? BayId::Circuit : BayId::Hidden;
		}
		if (kind == Kind::Local && (air || (marks.flown && flight.radar && !ground)))	// also while it touches and goes
			return within(flight.fromOrigin, 25.0, BayId::Circuit) ? BayId::Circuit : BayId::Hidden;
		if (outbound)
		{
			if (air)
				return within(flight.fromOrigin, 12.0, BayId::Airborne) ? BayId::Airborne : BayId::Hidden;
			switch (flight.ground)
			{
			case GroundState::StartUp:
			case GroundState::Push: return BayId::TowerPending;
			case GroundState::Taxi: return BayId::TowerTaxi;
			case GroundState::Depart: return BayId::Runway;
			default: return taxiing ? BayId::TowerTaxi : BayId::Hidden;
			}
		}
		if (flight.ground == GroundState::Parked)
			return BayId::Hidden;
		if (flight.ground == GroundState::TaxiIn)
			return BayId::Vacated;
		if (landed)
			return BayId::Runway;
		if (!flight.radar || ground)
			return BayId::Hidden;	// not here yet, or parked before this controller came
		if (within(flight.toDestination, 12.0, BayId::Final))
			return BayId::Final;
		return within(flight.toDestination, 30.0, BayId::Inbound) ? BayId::Inbound : BayId::Hidden;

	case Position::Approach:
		if (landed || flight.ground == GroundState::Parked || flight.ground == GroundState::TaxiIn)
			return BayId::Hidden;
		if (kind == Kind::Arrival)
		{
			if (!air)
				return BayId::Hidden;
			if (HasApproach(flight) || within(flight.toDestination, 8.0, BayId::FinalApproach))
				return BayId::FinalApproach;
			if (HasIt(flight))
				return BayId::ActiveArrivals;
			return flight.control == Control::OfferedToMe || within(flight.toDestination, 100.0, BayId::PendingArrivals)
				? BayId::PendingArrivals : BayId::Hidden;
		}
		if (kind == Kind::Transit || (kind == Kind::Local && air))
			return HasIt(flight) || flight.control == Control::OfferedToMe || flight.control == Control::Coordinated
				? BayId::Transits : BayId::Hidden;
		if (HasIt(flight))
			return BayId::ActiveDepartures;
		if (!air)
			return taxiing || flight.ground == GroundState::Depart ? BayId::PendingDepartures : BayId::Hidden;
		return flight.tracker.empty() && within(flight.fromOrigin, 30.0, BayId::PendingDepartures) ? BayId::PendingDepartures : BayId::Hidden;

	case Position::Area:
		switch (flight.control)
		{
		case Control::OfferedToMe: return BayId::Offered;
		case Control::Mine: return BayId::Accepted;
		case Control::OfferedByMe:
		case Control::Redundant: return BayId::Transferred;
		default: return IsExpected(flight) ? BayId::AreaPending : BayId::Hidden;
		}

	case Position::JerseyZone: return AutomaticZone(flight, marks, before);
	case Position::JerseyApproach: return AutomaticJerseyApproach(flight, marks, before);

	default:
		return AutomaticCombined(position, flight, marks, before);
	}
}

// The same with several positions on one board. There is no passing on between them, so a strip
// leaves only when the aircraft does.
BayId Desk::AutomaticCombined(Position position, const Flight& flight, const Marks& marks, BayId before) const
{
	const Kind kind = KindOf(position, flight);
	const bool air = InTheAir(flight) || HasLeft(flight, marks, kind), ground = OnTheGround(flight);
	const bool radar = WithRadar(position), tower = !radar && position != Position::All;
	const bool jersey = position == Position::JerseyTower;
	const auto within = [&](double distance, double near, BayId here) { return distance < (before == here ? near * 1.2 : near); };

	// Without radar on the board, whatever flies is there for as long as Tower has it.
	const auto forTower = [&]
	{
		// At Jersey there is no bay for circuits, so those are with the others that fly.
		const bool circles = kind == Kind::Local || kind == Kind::Transit;
		const bool held = flight.control != Control::NotConcerned && flight.control != Control::Redundant;
		if (jersey && !circles && kind == Kind::Arrival && air)
		{
			// One that Approach has comes when Tower is the next controller, and the sequence is up to Tower.
			// It stays when Approach changes that.
			const bool here = (held || flight.tracker.empty() || before == BayId::Inbound) && within(flight.toDestination, 30.0, BayId::Inbound);
			return here || HasIt(flight) || flight.control == Control::OfferedToMe || flight.control == Control::Coordinated ? BayId::Inbound : BayId::Hidden;
		}
		const BayId bay = Automatic(Position::Tower, flight, marks, jersey && circles && before == BayId::Airborne ? BayId::Circuit : before);
		return bay == BayId::Vacated ? BayId::TaxiIn : jersey && bay == BayId::Circuit ? BayId::Airborne : bay;
	};
	if (tower && (air || kind == Kind::Transit))
		return forTower();

	if (kind == Kind::Transit && position == Position::TowerGroundApproach)
		return HasIt(flight) || flight.control == Control::OfferedToMe || flight.control == Control::Coordinated ? BayId::Transits : BayId::Hidden;
	if (kind == Kind::Transit)
		return HasIt(flight) ? BayId::Accepted : IsExpected(flight) ? BayId::AreaPending : BayId::Hidden;
	if (kind == Kind::Local && (air || (marks.flown && flight.radar && !ground)))	// also while it touches and goes
		return HasIt(flight) || within(flight.fromOrigin, 25.0, BayId::Circuit) ? BayId::Circuit : BayId::Hidden;

	if (kind == Kind::Departure || (kind == Kind::Local && !marks.flown))
	{
		if (!air)
		{
			const BayId bay = Automatic(Position::Ground, flight, marks, before);
			return bay == BayId::WithTower ? BayId::Runway : jersey && bay == BayId::StartPush ? BayId::Cleared : bay;
		}
		if (HasIt(flight) || flight.control == Control::OfferedToMe)
			return BayId::ActiveDepartures;
		return (radar ? flight.tracker.empty() && within(flight.fromOrigin, 30.0, BayId::ActiveDepartures) : within(flight.fromOrigin, 12.0, BayId::ActiveDepartures))
			? BayId::ActiveDepartures : BayId::Hidden;
	}

	if (flight.ground == GroundState::Parked)
		return BayId::Hidden;
	if (flight.ground == GroundState::TaxiIn)
		return BayId::TaxiIn;
	if (HasLanded(flight, marks, kind))
		return BayId::Runway;
	if (!flight.radar)
		return BayId::Hidden;
	if (ground)		// taxiing when this controller came. One that does not move is parked
		return flight.toDestination < 5.0 && (flight.groundSpeed > 2 || before == BayId::TaxiIn) ? BayId::TaxiIn : BayId::Hidden;
	if (tower)
		return forTower();

	// Whoever vectors an aircraft takes it past the airport on the way to the approach.
	if (HasApproach(flight) || within(flight.toDestination, HasIt(flight) ? 5.0 : 12.0, BayId::Final))
		return BayId::Final;
	if (HasIt(flight))
		return BayId::ActiveArrivals;
	return IsExpected(flight) || within(flight.toDestination, radar ? 100.0 : 30.0, BayId::PendingArrivals) ? BayId::PendingArrivals : BayId::Hidden;
}

enum Side { kNoSide = -1, kWest, kNorth, kEast, kSouth };

// The points at the edge of the zone, and the SIDs and STARs that are named after them with all of
// their name or with three letters of it.
static Side SideAt(std::string name)
{
	static const std::pair<const char*, Side> kFixes[] = { { "ORIST", kNorth }, { "ORTAC", kNorth }, { "SKERY", kNorth }, { "BIGNO", kNorth }, { "LELNA", kNorth },
		{ "KETIK", kEast }, { "LUSIT", kEast }, { "GULDA", kEast }, { "BEVAV", kEast }, { "MINQI", kSouth }, { "LERAK", kSouth }, { "ORVAL", kSouth }, { "TUNIT", kWest } };
	name.erase(std::min(name.size(), name.find_first_of("0123456789/")));
	if (name == "RST")
		return kNorth;		// the SID to ORIST
	for (const auto& fix : kFixes)
		if (name == fix.first || (name.size() == 3 && name.compare(0, 3, fix.first, 3) == 0))
			return fix.second;
	return kNoSide;
}

static Side SideAt(int bearing)
{
	return bearing < 0 ? kNorth : bearing >= 315 || bearing < 45 ? kNorth : bearing < 135 ? kEast : bearing < 225 ? kSouth : kWest;
}

static Side SideOf(BayId bay)
{
	static const BayId kSided[] = { BayId::InWest, BayId::InNorth, BayId::InEast, BayId::InSouth, BayId::West, BayId::North, BayId::East, BayId::South };
	const auto same = std::find(std::begin(kSided), std::end(kSided), bay);
	return same == std::end(kSided) ? kNoSide : static_cast<Side>((same - std::begin(kSided)) % 4);
}

// By the point at which the aircraft leaves or comes in. A strip stays on its side, also when that was
// chosen by hand.
static Side SideOf(const Flight& flight, Kind kind, BayId before)
{
	const bool leaving = kind == Kind::Departure;
	if (const Side chosen = SideOf(before); chosen != kNoSide)
		return chosen;
	for (const std::string& name : { leaving ? flight.sid : flight.star, leaving ? flight.exitFix : flight.entryFix })
		if (const Side side = SideAt(name); side != kNoSide)
			return side;

	// Another STAR is an arrival by airway as well, so it counts by where its first point is.
	if (kind == Kind::Arrival && flight.rules != 'V' && flight.starBearing >= 0)
		return SideAt(flight.starBearing);

	// The last such point of the route for those that come here, and the first for the others.
	Side found = kNoSide;
	std::istringstream route(flight.route);
	for (std::string name; route >> name;)
		if (const Side side = SideAt(name); side != kNoSide && name.size() > 3 && (found == kNoSide || kind == Kind::Arrival))
			found = side;
	return found;
}

// The radar controller at Jersey, for all of the Channel Islands. Arrivals without a STAR or one of the
// usual points are for the controller to put on a side. Departures wait where they are until they are assumed.
BayId Desk::AutomaticZone(const Flight& flight, const Marks& marks, BayId before) const
{
	static const BayId kPendingSides[] = { BayId::InWest, BayId::InNorth, BayId::InEast, BayId::InSouth };
	static const BayId kActiveSides[] = { BayId::West, BayId::North, BayId::East, BayId::South };
	const Kind kind = KindOf(Position::JerseyZone, flight);
	const bool mine = HasIt(flight), offered = flight.control == Control::OfferedToMe, air = InTheAir(flight) || HasLeft(flight, marks, kind);
	const auto within = [&](double distance, double near, BayId here) { return distance < (before == here ? near * 1.2 : near); };
	if (HasLanded(flight, marks, kind) || flight.ground == GroundState::Parked || flight.ground == GroundState::TaxiIn)
		return BayId::Hidden;
	if (!mine && !offered && marks.worked)	// handed on, so an arrival is with Approach or Tower until it has landed
		return kind == Kind::Arrival && air && flight.toDestination < 100.0 ? BayId::FromTower : BayId::Hidden;
	const bool taxiing = flight.ground == GroundState::Taxi || flight.ground == GroundState::Depart || (flight.ground == GroundState::None && marks.taxied);

	if (kind == Kind::Local)
		return mine || offered ? BayId::NonAirways : BayId::Hidden;		// circuits are up to Tower
	if (kind != Kind::Transit && IsNear(flight.origin) && IsNear(flight.destination))
		return mine || offered || air || (taxiing && kind == Kind::Departure) ? BayId::Domestic : BayId::Hidden;
	Side side = SideOf(flight, kind, before);
	if (side == kNoSide && kind != Kind::Arrival)
		side = SideAt(kind == Kind::Departure ? flight.towards : flight.bearing);
	if (kind == Kind::Departure)
	{
		if (mine)
			return kActiveSides[side];
		const BayId home = flight.origin == "EGJB" || flight.origin == "EGJA" ? BayId::GuernseyDepartures : BayId::PendingDepartures;
		return offered || (air ? flight.tracker.empty() && within(flight.fromOrigin, 30.0, home) : taxiing) ? home : BayId::Hidden;
	}
	const bool visual = flight.rules == 'V' && SideOf(before) == kNoSide;		// until the controller gives it a side
	if (mine)
		return side == kNoSide || visual ? BayId::NonAirways : kActiveSides[side];
	const BayId pending = side == kNoSide || visual ? BayId::NonAirways : kPendingSides[side];
	if (kind == Kind::Transit)
		return IsExpected(flight) ? pending : BayId::Hidden;
	return air && (offered || within(flight.toDestination, 100.0, pending)) ? pending : BayId::Hidden;
}

// Approach there. What this controller has stays in the bay that it was put in by hand.
BayId Desk::AutomaticJerseyApproach(const Flight& flight, const Marks& marks, BayId before) const
{
	const Kind kind = KindOf(Position::JerseyApproach, flight);
	const bool mine = HasIt(flight), offered = flight.control == Control::OfferedToMe, air = InTheAir(flight) || HasLeft(flight, marks, kind);
	const auto within = [&](double distance, double near, BayId here) { return distance < (before == here ? near * 1.2 : near); };
	if (HasLanded(flight, marks, kind) || flight.ground == GroundState::Parked || flight.ground == GroundState::TaxiIn)
		return BayId::Hidden;
	if (!mine && !offered && marks.worked)
		return kind == Kind::Arrival && air && flight.toDestination < 30.0 ? BayId::WithTower : BayId::Hidden;
	if (mine && (before == BayId::West || before == BayId::ActiveBay || before == BayId::CrossCountry || before == BayId::Locals))
		return before;
	const bool taxiing = flight.ground == GroundState::Taxi || flight.ground == GroundState::Depart || (flight.ground == GroundState::None && marks.taxied);

	if (kind == Kind::Local)
		return mine || offered ? BayId::Locals : BayId::Hidden;
	if (kind != Kind::Transit && IsNear(flight.origin) && IsNear(flight.destination))
		return mine || offered || air || (taxiing && kind == Kind::Departure) ? BayId::Domestic : BayId::Hidden;
	if (mine)
		return flight.rules == 'V' ? BayId::CrossCountry : SideOf(flight, kind, before) == kWest ? BayId::West : BayId::ActiveBay;
	if (kind == Kind::Departure)
	{
		const BayId home = flight.origin == "EGJB" || flight.origin == "EGJA" ? BayId::GuernseyDepartures : BayId::PendingDepartures;
		return offered || (air ? flight.tracker.empty() && within(flight.fromOrigin, 30.0, home) : taxiing) ? home : BayId::Hidden;
	}
	if (kind == Kind::Transit)
		return offered || flight.control == Control::Coordinated ? BayId::PendingArrivals : BayId::Hidden;
	return air && (offered || within(flight.toDestination, 100.0, BayId::PendingArrivals)) ? BayId::PendingArrivals : BayId::Hidden;
}

// The strip follows the aircraft only when the state of the aircraft changes, and then only
// forwards, or backwards when the state itself went back. So a strip that was moved by hand,
// ahead of EuroScope or for another reason, stays where it was put.
void Desk::Place(Position position, const Flight& flight)
{
	const auto found = At(position).strips.find(flight.callsign);
	const bool known = found != At(position).strips.end();
	const Marks& marks = MarksOf(flight.callsign);
	const BayId wanted = Automatic(position, flight, marks, known ? found->second.automatic : BayId::Hidden);
	const bool pinned = m_Pinned[static_cast<int>(position)].count(flight.callsign) != 0;
	if (!known && wanted == BayId::Hidden && !pinned)
		return;

	Strip& strip = BoardOf(position).strips[flight.callsign];
	strip.id = flight.callsign;
	const BayId before = strip.automatic;
	const bool changed = wanted != before;
	strip.automatic = wanted;
	if (changed)
		strip.removed = false;
	if (strip.removed)
		return;
	if (wanted == BayId::Hidden)
	{
		if (pinned)
		{
			// Brought here by hand, so there has to be some place for it.
			if (strip.bay == BayId::Hidden)
			{
				NotePrinted(position, flight.callsign);
				const bool transit = KindOf(position, flight) == Kind::Transit;
				Put(position, strip, position == Position::JerseyZone ? BayId::NonAirways : position == Position::JerseyApproach ? BayId::CrossCountry
					: position == Position::JerseyTower ? (transit ? BayId::Airborne : BayId::Pending)
					: position == Position::Ground ? BayId::Pending
					: position == Position::Approach || (transit && position == Position::TowerGroundApproach) ? BayId::Transits
					: position == Position::Area || (transit && position == Position::All) ? BayId::AreaPending : BayId::Circuit, std::string());
			}
		}
		else
		{
			Take(position, flight.callsign);
			BoardOf(position).strips.erase(flight.callsign);
		}
		return;
	}
	if (strip.bay == BayId::Hidden)
	{
		NotePrinted(position, flight.callsign);
		strip.fresh = true;
		Put(position, strip, wanted, std::string());
		return;
	}
	if (!changed || wanted == strip.bay)
		return;

	const Bay* const now = FindBay(position, strip.bay);
	const Bay* const old = FindBay(position, before);
	const Bay* const next = FindBay(position, wanted);
	if (Circles(wanted) || Circles(before) || marks.goAround || now == nullptr || next->stage >= now->stage
		|| (old != nullptr && next->stage < old->stage))
	{
		strip.fresh = true;
		Put(position, strip, wanted, std::string());
	}
}

// Once for each aircraft, as one at the edge may come and go. All those that are there when a controller
// comes, or changes the airports, have had their strips printed before.
void Desk::NotePrinted(Position position, const std::string& callsign)
{
	unsigned& printed = m_Marks[callsign].printed;
	const unsigned here = 1u << static_cast<int>(position);
	if (m_Printing && (printed & here) == 0)
		++BoardOf(position).printed;
	printed |= here;
}

void Desk::PlaceAll(const Flight& flight)
{
	for (int position = 0; position < kPositions; ++position)
		Place(static_cast<Position>(position), flight);
}

// Leaves the strip where it is although the state is another one now. The other boards follow.
void Desk::Settle(Position position, Strip& strip, const Flight& flight)
{
	const BayId automatic = Automatic(position, flight, MarksOf(flight.callsign), position == Position::JerseyZone || position == Position::JerseyApproach ? strip.bay : strip.automatic);
	if (automatic != BayId::Hidden)
		strip.automatic = automatic;
	PlaceAll(flight);
}

void Desk::TookOff(const Flight& flight, Marks& marks)
{
	marks.airborneAt = m_Now.Text();
	const std::string runway = RunwayOf(Position::Tower, flight);
	if (!runway.empty())
		m_LastDepartures[runway] = { flight.callsign, flight.wake, m_Now.ticks };
}

void Desk::Update(const std::vector<Flight>& flights, const Clock& now)
{
	m_Now = now;
	const bool first = m_Flights.empty();	// everything is new to a controller who has just come
	m_Printing = !first;
	std::set<std::string> here;
	for (const Flight& reported : flights)
	{
		Flight flight = reported;
		Honour(flight);
		here.insert(flight.callsign);
		Marks& marks = m_Marks[flight.callsign];
		marks.seen = now.ticks;
		if (flight.cleared != kClearedIls)
			marks.approach = 0;
		else if (marks.approach != 0)
			flight.cleared = marks.approach;
		ReadPad(flight, marks);
		marks.worked = marks.worked || HasIt(flight);
		if (!flight.clearance)
			marks.clearedSid.clear();
		else if (marks.clearedSid.empty())
			marks.clearedSid = flight.sid;
		if (InTheAir(flight) || flight.fromOrigin < kAirfield)
			marks.away = false;
		else if (OnTheGround(flight) && (!marks.flown || flight.groundSpeed <= kTaxiSpeed || (flight.toDestination < kAirfield && flight.destination != "ZZZZ" && flight.destination != flight.origin)))
			marks.away = true;		// a light aircraft may fly this slowly, so elsewhere it has to stop
		if (InTheAir(flight))
		{
			// Only a departure that was watched from the ground has a time and a runway.
			if (!marks.flown && (marks.grounded || marks.takeOff))
				TookOff(flight, marks);
			marks.flown = true;
			marks.grounded = marks.taxied = marks.linedUp = marks.takeOff = false;
		}
		else if (!marks.flown)
			marks.grounded = OnTheGround(flight) && flight.fromOrigin < 5.0;
		else if (OnTheGround(flight) && flight.toDestination < 5.0)
		{
			if (marks.landedAt.empty())
				marks.landedAt = now.Text();
			marks.goAround = false;

			// Going again: from here it is a departure.
			if (flight.ground == GroundState::StartUp || flight.ground == GroundState::Push || flight.ground == GroundState::Taxi)
			{
				marks.flown = marks.land = marks.touchAndGo = marks.worked = false;
				marks.airborneAt.clear();
				marks.landedAt.clear();
				marks.printed = 0;
				marks.slot.clear();
				marks.slotDue = false;
				marks.instead.clear();
				marks.release = Released::No;
				marks.touches = 0;
			}
		}
		if (OnTheGround(flight) && flight.groundSpeed > kTaxiSpeed && flight.fromOrigin < 5.0 && !(marks.flown && flight.toDestination < 5.0))
			marks.taxied = true;
		Flight& known = m_Flights[flight.callsign];
		known = flight;
		PlaceAll(known);
		Unpin(known);
	}
	m_Printing = false;

	std::vector<std::string> gone;
	for (const auto& entry : m_Flights)
		if (!entry.second.manual && here.count(entry.first) == 0)
			gone.push_back(entry.first);
	for (const std::string& callsign : gone)
		Drop(callsign);
	for (auto entry = m_Marks.begin(); entry != m_Marks.end();)
	{
		if (entry->first[0] != '#' && m_Flights.count(entry->first) == 0 && now.ticks - entry->second.seen > kRemember)
			entry = m_Marks.erase(entry);
		else
			++entry;
	}
	for (int position = 0; position < kPositions; ++position)
	{
		Sort(static_cast<Position>(position));
		for (auto& entry : m_Boards[position].strips)
			if (first || now.ticks - entry.second.since > kFresh)
				entry.second.fresh = false;
	}
}

// EuroScope passes a strip with every handoff, also one that is taken back or was for somebody else.
// Where the offer itself has a place for the strip, it goes when the offer does.
void Desk::Unpin(const Flight& flight)
{
	const auto passed = m_Passed.find(flight.callsign);
	if (passed == m_Passed.end())
		return;
	const Position position = passed->second.first;
	const Strip* const strip = FindStrip(position, flight.callsign);
	if (flight.control == Control::OfferedToMe && strip != nullptr && strip->automatic != BayId::Hidden)
		m_Pinned[static_cast<int>(position)].erase(flight.callsign);
	else if (m_Now.ticks - passed->second.second <= kHandoff)
		return;
	m_Passed.erase(passed);
}

void Desk::Drop(const std::string& callsign)
{
	for (int position = 0; position < kPositions; ++position)
	{
		Take(static_cast<Position>(position), callsign);
		m_Boards[position].strips.erase(callsign);
		std::vector<std::string>& bin = m_Boards[position].bin;
		bin.erase(std::remove(bin.begin(), bin.end(), callsign), bin.end());
	}
	m_Flights.erase(callsign);
	m_Pads.erase(callsign);
}

// The note follows the scratch pad when that changes. One that EuroScope did not accept, or that was
// written before the aircraft was there, stays on the strip until then.
void Desk::ReadPad(const Flight& flight, Marks& marks)
{
	if (IsPadCode(flight.pad))
		return;		// usually only there for a moment, before the text returns
	const auto known = m_Pads.find(flight.callsign);
	if (known != m_Pads.end() && known->second.text == flight.pad)
		return;
	Pad& pad = m_Pads[flight.callsign];
	const std::string sent = pad.sent;
	pad.text = flight.pad;
	pad.sent.clear();
	if (known == m_Pads.end() && flight.pad.empty())
		return;		// new or back again, and nothing has been taken away
	if (!flight.pad.empty() && sent.compare(0, flight.pad.size(), flight.pad) == 0)
		return;		// the strip's own, or as much of it as there was room for
	marks.note = NoteIn(flight.pad);
}

// ---- order -----------------------------------------------------------------------------

void Desk::Take(Position position, const std::string& id)
{
	Board& board = BoardOf(position);
	const auto found = board.strips.find(id);
	if (found == board.strips.end())
		return;
	std::vector<std::string>& bay = board.bays[found->second.bay];
	bay.erase(std::remove(bay.begin(), bay.end(), id), bay.end());
	if (bay.empty())
		board.sortedByHand.erase(found->second.bay);
	found->second.bay = BayId::Hidden;
}

void Desk::Put(Position position, Strip& strip, BayId bay, const std::string& before)
{
	Take(position, strip.id);
	std::vector<std::string>& strips = BoardOf(position).bays[bay];
	strips.insert(std::find(strips.begin(), strips.end(), before), strip.id);
	strip.bay = bay;
	strip.removed = false;
	strip.since = m_Now.ticks;
}

double Desk::SortKey(const Bay& bay, const std::string& id) const
{
	const double last = 1e9;
	const Flight* const flight = Find(id);
	if (flight == nullptr)
		return last;
	if (bay.order == Order::Level)
		return flight->radar ? flight->altitude : last;
	if (bay.id == BayId::Pending)
	{
		// Times just after midnight come after those just before it.
		const std::string& filed = flight->departureTime;
		if (filed.size() != 4 || !std::all_of(filed.begin(), filed.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
			return last;
		const int time = std::atoi(filed.c_str());
		const int minutes = time / 100 * 60 + time % 100 - (m_Now.hour * 60 + m_Now.minute);
		return ((minutes + 720) % 1440 + 1440) % 1440;
	}
	if (bay.id == BayId::Accepted || bay.id == BayId::AreaPending)
	{
		const int minutes = bay.id == BayId::Accepted ? flight->exitMinutes : flight->entryMinutes;
		return minutes < 0 ? last : minutes;
	}
	return flight->radar ? flight->toDestination : last;
}

// Bays that sort themselves stop doing so once the user has changed the order, until they have
// been empty.
void Desk::Sort(Position position)
{
	Board& board = BoardOf(position);
	for (const Bay& bay : BaysOf(position))
	{
		if (bay.order == Order::Queue || board.sortedByHand.count(bay.id) != 0)
			continue;
		std::vector<std::string>& strips = board.bays[bay.id];
		std::stable_sort(strips.begin(), strips.end(), [&](const std::string& left, const std::string& right)
			{ return SortKey(bay, left) < SortKey(bay, right); });
	}
}

std::string Desk::GroupOf(Position position, BayId id, const std::string& strip) const
{
	const Bay* const bay = FindBay(position, id);
	const Flight* const flight = Find(strip);
	if (bay == nullptr || bay->grouping == Grouping::None)
		return std::string();
	if (bay->grouping == Grouping::ExitFix)
		return flight == nullptr || flight->exitFix.empty() ? "NO EXIT POINT" : flight->exitFix;

	const std::vector<std::string> names = RunwayNames();
	const std::string runway = flight != nullptr ? RunwayOf(position, *flight) : MarksOf(strip).runway;
	if (std::find(names.begin(), names.end(), runway) != names.end())
		return runway;
	return names.empty() ? std::string() : names.front();
}

// The runways are always there, as CAP 493 asks for. Exit points only while there is traffic.
std::vector<std::string> Desk::Groups(Position position, BayId id) const
{
	const Bay* const bay = FindBay(position, id);
	std::vector<std::string> groups;
	if (bay == nullptr || bay->grouping == Grouping::None)
		return groups;
	if (bay->grouping == Grouping::Runway)
	{
		groups = RunwayNames();
		if (groups.empty())
			groups.push_back(std::string());
		return groups;
	}
	for (const std::string& strip : At(position).In(id))
	{
		const std::string group = GroupOf(position, id, strip);
		if (std::find(groups.begin(), groups.end(), group) == groups.end())
			groups.push_back(group);
	}
	std::sort(groups.begin(), groups.end());
	return groups;
}

// ---- actions ---------------------------------------------------------------------------

bool Desk::IsWaiting(Position position, const std::string& callsign) const
{
	const Flight* const flight = Find(callsign);
	const Strip* const strip = FindStrip(position, callsign);
	if (flight == nullptr || strip == nullptr || flight->control != Control::OfferedByMe)
		return false;

	// On the runway the next step does not depend on another controller.
	return position == Position::Approach || position == Position::JerseyZone || position == Position::JerseyApproach || (IsCombined(position) && position != Position::TowerGround && position != Position::JerseyTower && InTheAir(*flight) && strip->bay != BayId::Runway);
}

Action Desk::Next(Position position, const std::string& callsign) const
{
	const Flight* const flight = Find(callsign);
	const Strip* const strip = FindStrip(position, callsign);
	if (flight == nullptr || strip == nullptr)
		return Action::None;
	const Marks& marks = MarksOf(callsign);
	const bool back = KindOf(position, *flight) == Kind::Arrival || marks.flown;
	if (IsWaiting(position, callsign))
		return Action::None;	// up to the other controller
	switch (strip->bay)
	{
	case BayId::Pending: return Action::Clear;
	case BayId::Cleared:
		if (position == Position::JerseyTower && flight->ground != GroundState::None)
			return flight->ground == GroundState::Push ? Action::Taxi : Action::Push;	// there is no bay for those
		return Action::Start;
	case BayId::StartPush: return flight->ground == GroundState::Push ? Action::Taxi : Action::Push;
	case BayId::TaxiOut: return IsCombined(position) ? Action::HoldingPoint : Action::ToTower;
	case BayId::FromTower:
	case BayId::WithTower: return flight->control == Control::OfferedToMe ? Action::Assume : Action::Remove;
	case BayId::Arrivals: return flight->manual || OnTheGround(*flight) ? Action::TaxiIn : Action::None;
	case BayId::TaxiIn: return Action::Park;

	case BayId::TowerPending: return Action::Taxi;
	case BayId::TowerTaxi: return Action::HoldingPoint;
	case BayId::Holding: return Action::LineUp;
	case BayId::Inbound: return Action::None;
	case BayId::Final: return Action::Land;
	case BayId::Circuit:
		return KindOf(position, *flight) != Kind::Transit ? Action::Land : HasIt(*flight) ? Action::Handoff : Action::Remove;
	case BayId::Runway: return marks.touchAndGo || marks.takeOff ? Action::Airborne : back ? Action::Vacated : Action::TakeOff;
	case BayId::Airborne:
		if (position == Position::JerseyTower && KindOf(position, *flight) != Kind::Departure)
			return KindOf(position, *flight) != Kind::Transit ? Action::Land : HasIt(*flight) ? Action::Handoff : Action::Remove;
		return position == Position::JerseyTower && !HasIt(*flight) ? Action::Remove : Action::ToRadar;
	case BayId::Vacated: return Action::Remove;

	case BayId::PendingArrivals:
		return HasIt(*flight) || (!WithRadar(position) && flight->control != Control::OfferedToMe) ? Action::None : Action::Assume;
	case BayId::PendingDepartures: return HasIt(*flight) || !InTheAir(*flight) ? Action::None : Action::Assume;
	case BayId::Stack: return Action::LeaveHold;
	case BayId::ActiveArrivals: return Action::ClearedApproach;
	case BayId::FinalApproach: return HasIt(*flight) ? Action::Handoff : Action::Remove;
	case BayId::ActiveDepartures:
		if (!WithRadar(position) && !HasIt(*flight) && flight->control != Control::OfferedToMe)
			return Action::ToRadar;
		return HasIt(*flight) ? Action::Handoff : flight->manual ? Action::Remove : Action::Assume;
	case BayId::Transits: return HasIt(*flight) ? Action::Handoff : flight->manual ? Action::Remove : Action::Assume;

	case BayId::Domestic:
	case BayId::NonAirways:
	case BayId::West:
	case BayId::North:
	case BayId::East:
	case BayId::South:
	case BayId::ActiveBay:
	case BayId::CrossCountry:
	case BayId::Locals:
		if (HasIt(*flight))
			return Action::Handoff;
		// fall through
	case BayId::InWest:
	case BayId::InNorth:
	case BayId::InEast:
	case BayId::InSouth:
	case BayId::GuernseyDepartures:
		return flight->manual ? Action::Remove : HasIt(*flight) || !(InTheAir(*flight) || flight->control == Control::OfferedToMe) ? Action::None : Action::Assume;

	case BayId::Offered:
	case BayId::AreaPending: return Action::Assume;
	case BayId::Accepted: return Action::Handoff;
	case BayId::AreaHold: return Action::LeaveHold;
	case BayId::Transferred: return Action::Remove;
	default: return Action::None;
	}
}

std::vector<Action> Desk::Actions(Position position, const std::string& callsign) const
{
	const Flight* const flight = Find(callsign);
	const Strip* const strip = FindStrip(position, callsign);
	std::vector<Action> actions;
	if (flight == nullptr || strip == nullptr)
		return actions;
	const Marks& marks = MarksOf(callsign);
	const bool back = KindOf(position, *flight) == Kind::Arrival || marks.flown;
	const auto add = [&](Action action, bool when) { if (when) actions.push_back(action); };

	switch (position)
	{
	case Position::Ground:
		add(Action::Start, !back && flight->ground == GroundState::None);
		add(Action::Push, !back && (flight->ground == GroundState::None || flight->ground == GroundState::StartUp));
		add(Action::Taxi, !back && flight->ground != GroundState::Taxi);
		add(Action::CancelClearance, !back && flight->clearance);
		break;
	case Position::Tower:
		add(Action::HoldingPoint, !back && strip->bay != BayId::Holding);
		add(Action::LineUp, !back && !marks.linedUp);
		add(Action::TakeOff, !back);
		add(Action::CancelTakeOff, !back && marks.takeOff);
		add(Action::Land, back);
		add(Action::TouchAndGo, back);
		add(Action::CancelLanding, back && (marks.land || marks.touchAndGo));
		add(Action::GoAround, back);
		add(Action::Vacated, back && strip->bay != BayId::Vacated);
		break;
	case Position::JerseyZone:
	case Position::JerseyApproach:
	case Position::Approach:
		add(Action::Hold, position == Position::Approach && strip->bay != BayId::Stack);
		add(Action::ClearedApproach, KindOf(position, *flight) != Kind::Departure);
		add(Action::CancelApproach, HasApproach(*flight));
		break;
	case Position::Area:
		add(Action::Hold, strip->bay != BayId::AreaHold);
		break;
	default:
	{
		// Only what goes with this part of the flight, or the menu would have everything.
		const Kind kind = KindOf(position, *flight);
		const bool air = InTheAir(*flight);
		const bool out = !air && (kind == Kind::Departure || kind == Kind::Local) && !marks.flown;
		const bool in = kind == Kind::Arrival || (kind == Kind::Local && marks.flown);
		const bool vectors = FindBay(position, BayId::ActiveArrivals) != nullptr;	// whether approach is a part of it
		add(Action::Start, out && flight->ground == GroundState::None);
		add(Action::Push, out && (flight->ground == GroundState::None || flight->ground == GroundState::StartUp));
		add(Action::Taxi, out && flight->ground != GroundState::Taxi);
		add(Action::HoldingPoint, out && strip->bay != BayId::Holding);
		add(Action::LineUp, out && !marks.linedUp);
		add(Action::TakeOff, out);
		add(Action::CancelTakeOff, out && marks.takeOff);
		add(Action::CancelClearance, out && flight->clearance);
		add(Action::ClearedApproach, vectors && in && air);
		add(Action::CancelApproach, vectors && HasApproach(*flight));
		add(Action::Land, in);
		add(Action::TouchAndGo, in);
		add(Action::CancelLanding, in && (marks.land || marks.touchAndGo));
		add(Action::GoAround, in);
		add(Action::Vacated, in && strip->bay != BayId::TaxiIn);
		add(Action::Hold, vectors && air && strip->bay != BayId::Stack);
		add(Action::ToRadar, air && kind == Kind::Departure);
		break;
	}
	}
	if (position != Position::Ground && !flight->manual)
	{
		add(Action::Assume, !HasIt(*flight));
		add(Action::Refuse, flight->control == Control::OfferedToMe);
		add(Action::Handoff, flight->control == Control::Mine);
		add(Action::Release, HasIt(*flight));
	}
	add(Action::Remove, true);
	const Action next = Next(position, callsign);
	actions.erase(std::remove(actions.begin(), actions.end(), next), actions.end());
	return actions;
}

Desk::Asked& Desk::Ask(const std::string& callsign)
{
	Asked& asked = m_Asked[callsign];
	asked.until = m_Now.ticks + kAnswer;
	return asked;
}

// Without this a strip would jump back for a moment after every step. If EuroScope still has
// something else after a while, it did not accept the change and the strip has to show that.
void Desk::Honour(Flight& flight)
{
	const auto found = m_Asked.find(flight.callsign);
	if (found == m_Asked.end())
		return;
	Asked& asked = found->second;
	asked.ground = asked.ground && asked.state != flight.ground;
	asked.clearance = asked.clearance && asked.cleared != flight.clearance;
	asked.level = asked.level && asked.feet != flight.cleared;
	if (m_Now.ticks > asked.until || (!asked.ground && !asked.clearance && !asked.level))
	{
		m_Asked.erase(found);
		return;
	}
	if (asked.ground)
		flight.ground = asked.state;
	if (asked.clearance)
		flight.clearance = asked.cleared;
	if (asked.level)
		flight.cleared = asked.feet;
}

void Desk::SetGround(Flight& flight, GroundState state)
{
	if (flight.ground == state)
		return;
	flight.ground = state;
	if (flight.manual)
		return;
	Asked& asked = Ask(flight.callsign);
	asked.ground = true;
	asked.state = state;
	m_Controls.SetGroundState(flight.callsign, state);
}

void Desk::SetClearance(Flight& flight, bool cleared)
{
	if (flight.clearance == cleared)
		return;
	flight.clearance = cleared;
	if (flight.manual)
		return;
	Asked& asked = Ask(flight.callsign);
	asked.clearance = true;
	asked.cleared = cleared;
	m_Controls.SetClearance(flight.callsign, cleared);
}

// A strip written by hand has no scratch pad, and its note says what the flight is.
void Desk::NoteDone(const Flight& flight)
{
	if (m_ClearsNotes && !flight.manual && !MarksOf(flight.callsign).note.empty())
		SetNote(flight.callsign, std::string());
}

void Desk::Perform(Position position, const std::string& callsign, Action action, const std::string& controller)
{
	const auto found = m_Flights.find(callsign);
	Strip* const strip = Get(position, callsign);
	if (strip != nullptr && strip->info && action == Action::Remove)
	{
		Take(position, callsign);
		BoardOf(position).strips.erase(callsign);
		m_Marks.erase(callsign);
		return;
	}
	if (found == m_Flights.end() || strip == nullptr)
		return;
	Flight& flight = found->second;
	Marks& marks = m_Marks[callsign];
	strip->fresh = false;
	const auto put = [&](BayId bay) { if (strip->bay != bay) Put(position, *strip, bay, std::string()); };
	const Kind kind = KindOf(position, flight);
	const bool combined = IsCombined(position), radar = WithRadar(position);
	const bool away = FindBay(position, BayId::Airborne) != nullptr;	// has a bay for those that leave Tower
	const BayId circuit = position == Position::JerseyTower ? BayId::Airborne : BayId::Circuit;

	switch (action)
	{
	case Action::Clear: SetClearance(flight, true); break;
	case Action::CancelClearance: SetClearance(flight, false); break;
	case Action::Start: SetGround(flight, GroundState::StartUp); break;
	case Action::Push: SetGround(flight, GroundState::Push); break;
	case Action::Taxi: SetGround(flight, GroundState::Taxi); break;
	case Action::ToTower: put(BayId::WithTower); return;
	case Action::TaxiIn: SetGround(flight, GroundState::TaxiIn); break;
	case Action::Park:
		SetGround(flight, GroundState::Parked);
		if (flight.manual)
			action = Action::Remove;
		break;

	case Action::HoldingPoint: put(BayId::Holding); return;
	case Action::LineUp:
		marks.linedUp = true;
		put(BayId::Runway);
		return;
	case Action::TakeOff:
		marks.takeOff = true;
		put(BayId::Runway);
		NoteDone(flight);
		SetGround(flight, GroundState::Depart);
		break;
	case Action::CancelTakeOff:
		marks.takeOff = false;
		SetGround(flight, GroundState::Taxi);
		Settle(position, *strip, flight);
		return;
	case Action::Airborne:
		// The radar tells by itself, but it does not see everyone.
		if (!marks.flown)
			TookOff(flight, marks);
		marks.flown = true;
		marks.grounded = marks.linedUp = marks.takeOff = marks.touchAndGo = false;
		put(kind == Kind::Local ? circuit : away ? BayId::Airborne : BayId::ActiveDepartures);
		return;
	case Action::Land:
	case Action::TouchAndGo:
		marks.land = action == Action::Land;
		marks.touchAndGo = !marks.land;
		marks.touches += marks.touchAndGo;
		marks.goAround = false;
		put(BayId::Runway);
		return;
	case Action::CancelLanding:
		marks.land = marks.touchAndGo = false;
		put(kind == Kind::Local ? circuit : BayId::Final);
		return;
	case Action::GoAround:
		marks.land = marks.touchAndGo = false;
		marks.goAround = true;
		put(kind == Kind::Local ? circuit : away ? BayId::Airborne : HasIt(flight) ? BayId::ActiveArrivals
			: radar ? BayId::PendingArrivals : BayId::ActiveDepartures);
		return;
	case Action::Vacated:
		marks.land = marks.touchAndGo = false;
		if (marks.landedAt.empty())
			marks.landedAt = m_Now.Text();
		put(combined ? BayId::TaxiIn : BayId::Vacated);
		NoteDone(flight);
		SetGround(flight, GroundState::TaxiIn);
		break;
	case Action::ToRadar:
		if (flight.control == Control::Mine && !controller.empty())
			m_Controls.Handoff(callsign, controller);
		action = Action::Remove;
		break;

	case Action::Assume: m_Controls.Assume(callsign); return;		// EuroScope says whether it worked
	case Action::Refuse: m_Controls.Refuse(callsign); return;
	case Action::Release: m_Controls.Release(callsign); return;
	case Action::Handoff: m_Controls.Handoff(callsign, controller); return;
	case Action::ClearedApproach:
		SetLevel(callsign, m_Marks[callsign].approach != 0 ? m_Marks[callsign].approach : kClearedIls);

		// After going around it may still have the old clearance, and then nothing has changed.
		if (Strip* const now = Get(position, callsign))
			if (combined && kind == Kind::Arrival && now->bay != BayId::Final)
				Put(position, *now, BayId::Final, std::string());
		return;
	case Action::CancelApproach: SetLevel(callsign, 0); return;
	case Action::Hold: put(position == Position::Area ? BayId::AreaHold : BayId::Stack); return;
	case Action::LeaveHold:
		if (combined && kind != Kind::Arrival)
			put(kind == Kind::Departure ? BayId::ActiveDepartures : kind == Kind::Local ? BayId::Circuit
				: position == Position::TowerGroundApproach ? BayId::Transits : HasIt(flight) ? BayId::Accepted : BayId::AreaPending);
		else
			put(position == Position::Area ? BayId::Accepted : HasIt(flight) ? BayId::ActiveArrivals : BayId::PendingArrivals);
		return;
	default: break;
	}

	if (action == Action::Remove)
	{
		marks.goAround = false;
		m_Pinned[static_cast<int>(position)].erase(callsign);
		Take(position, callsign);
		strip->removed = true;
		std::vector<std::string>& bin = BoardOf(position).bin;
		bin.erase(std::remove(bin.begin(), bin.end(), callsign), bin.end());
		bin.push_back(callsign);
		return;
	}
	PlaceAll(flight);
}

void Desk::Move(Position position, const std::string& id, BayId bay, const std::string& before, const std::string& group)
{
	Strip* const strip = Get(position, id);
	if (strip == nullptr || FindBay(position, bay) == nullptr || before == id)
		return;
	const bool sameBay = strip->bay == bay;
	Put(position, *strip, bay, before);
	strip->fresh = false;
	if (sameBay || !before.empty())
		BoardOf(position).sortedByHand.insert(bay);
	if (!group.empty() && FindBay(position, bay)->grouping == Grouping::Runway && group != GroupOf(position, bay, id))
		m_Marks[id].runway = group;

	const auto found = m_Flights.find(id);
	if (sameBay || found == m_Flights.end())
		return;
	Flight& flight = found->second;
	switch (bay)
	{
	case BayId::Pending:
		SetGround(flight, GroundState::None);
		SetClearance(flight, false);
		break;
	case BayId::Cleared:
		SetGround(flight, GroundState::None);
		SetClearance(flight, true);
		break;
	case BayId::StartPush:
	case BayId::TowerPending:
		if (flight.ground != GroundState::Push)
			SetGround(flight, GroundState::StartUp);
		break;
	case BayId::TaxiOut:
	case BayId::TowerTaxi:
	case BayId::Holding:
		SetGround(flight, GroundState::Taxi);
		break;
	case BayId::TaxiIn:
	case BayId::Vacated:
		if (position != Position::Ground)	// where it had vacated before
			NoteDone(flight);
		SetGround(flight, GroundState::TaxiIn);
		break;
	default:
		break;	// being on the runway or in a sector is not decided by moving a strip
	}

	Settle(position, *strip, flight);
}

// ---- values ----------------------------------------------------------------------------

void Desk::SetLevel(const std::string& callsign, int feet)
{
	const auto found = m_Flights.find(callsign);
	if (found == m_Flights.end())
		return;
	found->second.cleared = feet;
	if (!found->second.manual)
	{
		const bool ours = IsApproach(feet) && feet != kClearedIls && feet != kClearedVisual;
		Marks& marks = m_Marks[callsign];
		marks.approach = ours ? feet : 0;
		marks.seen = m_Now.ticks;
		if (ours)
			feet = kClearedIls;
		Asked& asked = Ask(callsign);
		asked.level = true;
		asked.feet = feet;
		m_Controls.SetLevel(callsign, feet);
	}
	PlaceAll(found->second);
}

void Desk::SetCruise(const std::string& callsign, int feet)
{
	const auto found = m_Flights.find(callsign);
	if (found == m_Flights.end())
		return;
	if (feet == 0)
		feet = found->second.filedCruise;	// EuroScope has no way to take its own away, and ignores 0
	if (feet == 0 && !found->second.manual)
		return;
	found->second.cruise = feet;
	if (!found->second.manual)
		m_Controls.SetCruise(callsign, feet);
}

void Desk::SetHeading(const std::string& callsign, int degrees)
{
	const auto found = m_Flights.find(callsign);
	if (found == m_Flights.end())
		return;
	found->second.heading = degrees;
	if (!found->second.manual)
		m_Controls.SetHeading(callsign, degrees);
}

void Desk::SetSpeed(const std::string& callsign, int knots)
{
	const auto found = m_Flights.find(callsign);
	if (found == m_Flights.end())
		return;
	const bool mach = found->second.mach != 0;
	found->second.speed = knots;
	found->second.mach = 0;
	if (found->second.manual)
		return;
	if (mach)
		m_Controls.SetMach(callsign, 0);
	m_Controls.SetSpeed(callsign, knots);
}

void Desk::SetMach(const std::string& callsign, int hundredths)
{
	const auto found = m_Flights.find(callsign);
	if (found == m_Flights.end())
		return;
	const bool speed = found->second.speed != 0;
	found->second.mach = hundredths;
	found->second.speed = 0;
	if (found->second.manual)
		return;
	if (speed)
		m_Controls.SetSpeed(callsign, 0);
	m_Controls.SetMach(callsign, hundredths);
}

void Desk::SetSquawk(const std::string& callsign, const std::string& code)
{
	const auto found = m_Flights.find(callsign);
	if (found == m_Flights.end())
		return;
	found->second.squawk = code;
	if (!found->second.manual)
		m_Controls.SetSquawk(callsign, code);
}

void Desk::SetDirect(const std::string& callsign, const std::string& fix)
{
	const auto found = m_Flights.find(callsign);
	if (found == m_Flights.end())
		return;
	found->second.direct = fix;
	if (!found->second.manual)
		m_Controls.SetDirect(callsign, fix);
}

void Desk::SetRunway(const std::string& callsign, const std::string& runway)
{
	m_Marks[callsign].runway = runway;
}

void Desk::SetNote(const std::string& id, const std::string& note)
{
	Marks& marks = m_Marks[id];
	marks.note = CleanNote(note);
	marks.seen = m_Now.ticks;
	const auto found = m_Flights.find(id);
	if (id.empty() || id[0] == '#' || (found != m_Flights.end() && found->second.manual))
		return;
	const auto pad = m_Pads.find(id);
	if (pad != m_Pads.end())
		pad->second.sent = PadOf(marks.note);
	m_Controls.SetNote(id, marks.note);
}

void Desk::SetQnh(const std::string& id, const std::string& qnh)
{
	m_Marks[id].qnh = qnh;
	m_Marks[id].seen = m_Now.ticks;
}

void Desk::SetPoint(const std::string& id, const std::string& point)
{
	m_Marks[id].point = Upper(point);
	m_Marks[id].seen = m_Now.ticks;
}

void Desk::SetAtis(const std::string& id, const std::string& letter)
{
	m_Marks[id].atis = letter;
	m_Marks[id].seen = m_Now.ticks;
}

void Desk::SetLanded(const std::string& id)
{
	m_Marks[id].landedAt = m_Now.Text();
	m_Marks[id].seen = m_Now.ticks;
}

void Desk::SetSlot(const std::string& id, const std::string& time, bool due)
{
	m_Marks[id].slot = time;
	m_Marks[id].slotDue = due;
	m_Marks[id].seen = m_Now.ticks;
}

void Desk::SetInstead(const std::string& id, const std::string& clearance)
{
	Marks& marks = m_Marks[id];
	marks.instead = Upper(clearance);
	marks.seen = m_Now.ticks;
	if (const Flight* const flight = Find(id))
		marks.clearedSid = flight->clearance ? flight->sid : std::string();
}

void Desk::SetReleased(const std::string& id, Released released)
{
	m_Marks[id].release = released;
	m_Marks[id].seen = m_Now.ticks;
}

Released Desk::ReleaseOf(const std::string& callsign) const
{
	const auto found = m_ReleaseStates.find(callsign);
	return found == m_ReleaseStates.end() ? MarksOf(callsign).release : found->second;
}

bool Desk::SetService(const std::string& callsign, const std::string& code)
{
	const bool known = std::any_of(std::begin(kServices), std::end(kServices), [&](const Service& service) { return code == service.code; });
	if (callsign.empty() || (!known && !code.empty()))
		return false;
	Marks& marks = m_Marks[callsign];
	marks.service = code;
	marks.seen = m_Now.ticks;
	return true;
}

std::vector<std::string> Desk::Served() const
{
	std::vector<std::string> callsigns;
	for (const auto& entry : m_Marks)
		if (!entry.second.service.empty())
			callsigns.push_back(entry.first);
	return callsigns;
}

void Desk::StillHere(const std::string& callsign)
{
	const auto found = m_Marks.find(callsign);
	if (found != m_Marks.end())
		found->second.seen = m_Now.ticks;
}

// ---- what is done to the strip itself ----------------------------------------------------

void Desk::Look(Position position, const std::string& id)
{
	if (Strip* const strip = Get(position, id))
		strip->fresh = false;
}

void Desk::Cock(Position position, const std::string& id)
{
	if (Strip* const strip = Get(position, id))
		strip->cocked = !strip->cocked;
}

void Desk::AddInk(Position position, const std::string& id, const Stroke& stroke)
{
	Strip* const strip = Get(position, id);
	if (strip != nullptr && stroke.size() > 1)
		strip->ink.push_back(stroke);
}

// Takes away whole strokes that come within reach, as the eraser end of a digital pen does.
bool Desk::EraseInk(Position position, const std::string& id, InkPoint at, float reachX, float reachY)
{
	Strip* const strip = Get(position, id);
	if (strip == nullptr)
		return false;
	const auto touches = [&](const Stroke& stroke)
	{
		return std::any_of(stroke.begin(), stroke.end(), [&](const InkPoint& point)
			{ return std::fabs(point.x - at.x) <= reachX && std::fabs(point.y - at.y) <= reachY; });
	};
	const auto end = std::remove_if(strip->ink.begin(), strip->ink.end(), touches);
	const bool any = end != strip->ink.end();
	strip->ink.erase(end, strip->ink.end());
	return any;
}

void Desk::ClearInk(Position position, const std::string& id)
{
	if (Strip* const strip = Get(position, id))
		strip->ink.clear();
}

bool Desk::Write(Position position, const std::string& text)
{
	std::istringstream words(Upper(text));
	std::string callsign, type, rest;
	if (!(words >> callsign) || callsign[0] == '#')
		return false;
	words >> type;
	std::getline(words, rest);
	rest.erase(0, rest.find_first_not_of(' '));

	m_Pinned[static_cast<int>(position)].insert(callsign);
	m_Passed.erase(callsign);
	if (Find(callsign) == nullptr)
	{
		Flight& flight = m_Flights[callsign];
		flight.callsign = callsign;
		flight.type = type;
		flight.rules = 'V';
		flight.manual = true;
		flight.origin = flight.destination = m_Airports.empty() ? std::string() : m_Airports.front();
		m_Marks[callsign].note = rest;
	}
	else if (!type.empty())
		SetNote(callsign, rest.empty() ? type : type + " " + rest);
	m_Marks[callsign].seen = m_Now.ticks;

	Board& board = BoardOf(position);
	const auto known = board.strips.find(callsign);
	if (known != board.strips.end())
		known->second.removed = false;
	Place(position, m_Flights[callsign]);

	// It stays when the same controller changes between the digital looks.
	const std::vector<Position> same[] = { { Position::Tower, Position::JerseyTower }, { Position::Approach, Position::JerseyApproach, Position::JerseyZone } };
	for (const std::vector<Position>& boards : same)
	{
		if (std::find(boards.begin(), boards.end(), position) == boards.end())
			continue;
		for (const Position other : boards)
		{
			if (other == position)
				continue;
			m_Pinned[static_cast<int>(other)].insert(callsign);
			Place(other, m_Flights[callsign]);
		}
	}
	return true;
}

std::string Desk::AddInfo(Position position, BayId bay, const std::string& text, InfoColour colour)
{
	if (text.empty() || FindBay(position, bay) == nullptr)
		return std::string();
	const std::string id = "#" + std::to_string(m_NextInfo++);
	Strip& strip = BoardOf(position).strips[id];
	strip.id = id;
	strip.info = true;
	strip.text = text;
	strip.colour = colour;
	Put(position, strip, bay, std::string());
	return id;
}

void Desk::SetInfo(Position position, const std::string& id, const std::string& text, InfoColour colour)
{
	Strip* const strip = Get(position, id);
	if (strip == nullptr || !strip->info || text.empty())
		return;
	strip->text = text;
	strip->colour = colour;
}

// An IFR flight between other airports is nothing to Ground or Tower. Their only bay for it is the
// one for circuits and VFR, where it would look like traffic of theirs.
bool Desk::Accepts(Position position, const Flight& flight) const
{
	const bool local = position == Position::Ground || position == Position::Tower || position == Position::TowerGround
		|| position == Position::JerseyTower;
	return !local || m_Airports.empty() || flight.rules == 'V' || KindOf(position, flight) != Kind::Transit;
}

void Desk::Passed(Position position, const std::string& callsign)
{
	if (m_Pinned[static_cast<int>(position)].count(callsign) == 0)
		m_Passed[callsign] = { position, m_Now.ticks };		// it is not there for another reason already
	m_Printing = true;
	Bring(position, callsign);
	m_Printing = false;
}

void Desk::Bring(Position position, const std::string& callsign)
{
	const auto found = m_Flights.find(callsign);
	m_Pinned[static_cast<int>(position)].insert(callsign);
	if (found == m_Flights.end())
		return;		// it is there after the next update
	Board& board = BoardOf(position);
	const auto known = board.strips.find(callsign);
	if (known != board.strips.end())
		known->second.removed = false;
	Place(position, found->second);
	if (Strip* const strip = Get(position, callsign))
		strip->fresh = true;
}

bool Desk::Recover(Position position)
{
	std::vector<std::string>& bin = BoardOf(position).bin;
	while (!bin.empty())
	{
		const std::string callsign = bin.back();
		bin.pop_back();
		if (Find(callsign) == nullptr)
			continue;
		Bring(position, callsign);
		return true;
	}
	return false;
}

bool Desk::Recover(Position position, const std::string& callsign)
{
	std::vector<std::string>& bin = BoardOf(position).bin;
	const auto found = std::find(bin.begin(), bin.end(), callsign);
	if (found == bin.end())
		return false;
	bin.erase(found);
	if (Find(callsign) == nullptr)
		return false;
	Bring(position, callsign);
	return true;
}

// Bays without an order of their own get that in which the strips came.
void Desk::Resort(Position position, const Bay& bay)
{
	Board& board = BoardOf(position);
	const std::vector<BayId> parts = bay.parts.empty() ? std::vector<BayId>{ bay.id } : bay.parts;
	for (const BayId part : parts)
	{
		board.sortedByHand.erase(part);
		std::vector<std::string>& strips = board.bays[part];
		std::stable_sort(strips.begin(), strips.end(), [&](const std::string& left, const std::string& right) { return board.strips[left].since < board.strips[right].since; });
	}
	Sort(position);
}

} // namespace ESFlightStripBay
