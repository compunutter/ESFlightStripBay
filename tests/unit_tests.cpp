// Tests of the strips, their boxes and the layout, without EuroScope.

#include "../ESFlightStripBay/Airlines.hpp"
#include "../ESFlightStripBay/Boxes.hpp"
#include "../ESFlightStripBay/Codes.hpp"
#include "../ESFlightStripBay/Commands.hpp"
#include "../ESFlightStripBay/Desk.hpp"
#include "../ESFlightStripBay/Frame.hpp"
#include "../ESFlightStripBay/Painter.hpp"
#include "../ESFlightStripBay/Scene.hpp"
#include "../ESFlightStripBay/Json.hpp"
#include "../ESFlightStripBay/ReleaseBook.hpp"
#include "../ESFlightStripBay/Updates.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace ESFlightStripBay;

namespace
{

int g_Failures = 0;
int g_Checks = 0;

#define CHECK(condition) \
	do { ++g_Checks; if (!(condition)) { ++g_Failures; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (false)

// Notes what would have been changed in EuroScope.
class Recorder : public Controls
{
public:
	std::vector<std::string> calls;

	void SetGroundState(const std::string& callsign, GroundState state) override { calls.push_back(callsign + " ground " + std::to_string(static_cast<int>(state))); }
	void SetClearance(const std::string& callsign, bool cleared) override { calls.push_back(callsign + (cleared ? " clear" : " unclear")); }
	void SetLevel(const std::string& callsign, int feet) override { calls.push_back(callsign + " level " + std::to_string(feet)); }
	void SetCruise(const std::string& callsign, int feet) override { calls.push_back(callsign + " cruise " + std::to_string(feet)); }
	void SetHeading(const std::string& callsign, int degrees) override { calls.push_back(callsign + " heading " + std::to_string(degrees)); }
	void SetSpeed(const std::string& callsign, int knots) override { calls.push_back(callsign + " speed " + std::to_string(knots)); }
	void SetMach(const std::string& callsign, int hundredths) override { calls.push_back(callsign + " mach " + std::to_string(hundredths)); }
	void SetSquawk(const std::string& callsign, const std::string& code) override { calls.push_back(callsign + " squawk " + code); }
	void SetDirect(const std::string& callsign, const std::string& fix) override { calls.push_back(callsign + " direct " + fix); }
	void SetNote(const std::string& callsign, const std::string& note) override { calls.push_back(callsign + " note " + note); }
	void Assume(const std::string& callsign) override { calls.push_back(callsign + " assume"); }
	void Refuse(const std::string& callsign) override { calls.push_back(callsign + " refuse"); }
	void Release(const std::string& callsign) override { calls.push_back(callsign + " release"); }
	void Handoff(const std::string& callsign, const std::string& controller) override { calls.push_back(callsign + " handoff " + controller); }

	bool Last(const std::string& call) const { return !calls.empty() && calls.back() == call; }
};

struct Table
{
	Recorder euroscope;
	Desk desk{ euroscope };
	std::vector<Flight> flights;
	Clock clock;

	explicit Table(const std::string& airport = "EGCC")
	{
		clock.hour = 12;
		clock.minute = 0;
		clock.ticks = 1000000;
		flights.reserve(100);	// the tests keep references
		if (!airport.empty())
			desk.SetAirports({ airport });
		desk.SetRunways({ { "EGCC", "23R", false, true }, { "EGCC", "23L", true, false }, { "EGGP", "27", true, true } });
	}

	Flight& Add(const std::string& callsign, const std::string& from, const std::string& to)
	{
		Flight flight;
		flight.callsign = callsign;
		flight.type = "A320";
		flight.wake = 'M';
		flight.origin = from;
		flight.destination = to;
		flight.radar = true;
		flight.fromOrigin = 0.4;
		flight.toDestination = 200.0;
		flights.push_back(flight);
		return flights.back();
	}

	Flight& AddInbound(const std::string& callsign, double distance)
	{
		Flight& flight = Add(callsign, "EHAM", "EGCC");
		flight.fromOrigin = 300.0;
		flight.toDestination = distance;
		flight.altitude = static_cast<int>(distance * 300);
		flight.groundSpeed = 180;
		flight.verticalSpeed = -800;
		return flight;
	}

	Flight& Of(const std::string& callsign)
	{
		return *std::find_if(flights.begin(), flights.end(), [&](const Flight& flight) { return flight.callsign == callsign; });
	}

	void Tick(int seconds = 1)
	{
		clock.ticks += seconds * 1000ULL;
		clock.minute += seconds / 60;
		desk.Update(flights, clock);
	}

	BayId Bay(Position position, const std::string& callsign) const
	{
		const Strip* const strip = desk.FindStrip(position, callsign);
		return strip == nullptr ? BayId::Hidden : strip->bay;
	}

	// EuroScope reports back what the plugin has set.
	void Echo(const std::string& callsign)
	{
		const Flight* const known = desk.Find(callsign);
		Flight& flight = Of(callsign);
		flight.ground = known->ground;
		flight.clearance = known->clearance;
		flight.cleared = known->cleared;
	}

	void Do(Position position, const std::string& callsign, Action action)
	{
		desk.Perform(position, callsign, action);
		Echo(callsign);
		Tick();
	}
};

const Position G = Position::Ground, T = Position::Tower, A = Position::Approach, C = Position::Area, E = Position::All;
const Position TG = Position::TowerGround, TGA = Position::TowerGroundApproach;

bool Has(const std::vector<Action>& actions, Action action)
{
	return std::find(actions.begin(), actions.end(), action) != actions.end();
}

// On how many bays of a combined board a strip is.
int Places(const Table& t, const std::string& callsign, Position position = E)
{
	int places = 0;
	for (const auto& bay : t.desk.At(position).bays)
		places += static_cast<int>(std::count(bay.second.begin(), bay.second.end(), callsign));
	return places;
}

// One controller for everything: the button alone takes a departure from the stand to the next
// sector.
void TestAllDeparture()
{
	Table t;
	Flight& flight = t.Add("EZY12AB", "EGCC", "EGPF");
	t.Tick();
	const auto next = [&] { const Action action = t.desk.Next(E, "EZY12AB"); t.Do(E, "EZY12AB", action); return action; };
	const auto at = [&](BayId bay) { return t.Bay(E, "EZY12AB") == bay && Places(t, "EZY12AB") == 1; };
	CHECK(at(BayId::Pending) && t.desk.RoleFor(E, "EZY12AB") == G);
	CHECK(next() == Action::Clear && t.euroscope.Last("EZY12AB clear") && at(BayId::Cleared));
	CHECK(next() == Action::Start && at(BayId::StartPush));
	CHECK(next() == Action::Push && t.euroscope.Last("EZY12AB ground 2") && at(BayId::StartPush));
	CHECK(next() == Action::Taxi && t.euroscope.Last("EZY12AB ground 3") && at(BayId::TaxiOut));
	CHECK(next() == Action::HoldingPoint && at(BayId::Holding) && t.desk.RoleFor(E, "EZY12AB") == T);	// not to a tower
	t.Tick(60);
	CHECK(at(BayId::Holding));
	CHECK(next() == Action::LineUp && at(BayId::Runway) && t.desk.MarksOf("EZY12AB").linedUp);
	const std::vector<Action> lined = t.desk.Actions(E, "EZY12AB");
	CHECK(Has(lined, Action::HoldingPoint) && !Has(lined, Action::Land) && !Has(lined, Action::ToTower) && !Has(lined, Action::Hold));
	CHECK(next() == Action::TakeOff && t.euroscope.Last("EZY12AB ground 4") && at(BayId::Runway));

	flight.groundSpeed = 160;
	flight.verticalSpeed = 2200;
	flight.altitude = 900;
	flight.fromOrigin = 1.5;
	t.Tick();
	CHECK(at(BayId::ActiveDepartures) && t.desk.RoleFor(E, "EZY12AB") == A && t.desk.MarksOf("EZY12AB").airborneAt == "1201");
	CHECK(next() == Action::Assume && t.euroscope.Last("EZY12AB assume"));
	flight.control = Control::Mine;
	flight.tracker = "MS";
	flight.fromOrigin = 60.0;
	t.Tick();
	CHECK(at(BayId::ActiveDepartures) && t.desk.Next(E, "EZY12AB") == Action::Handoff);
	const std::vector<Action> climbing = t.desk.Actions(E, "EZY12AB");
	CHECK(Has(climbing, Action::Hold) && !Has(climbing, Action::TakeOff) && !Has(climbing, Action::Vacated));
	flight.control = Control::OfferedByMe;
	t.Tick();
	CHECK(at(BayId::ActiveDepartures) && t.desk.IsWaiting(E, "EZY12AB") && t.desk.Next(E, "EZY12AB") == Action::None);
	flight.control = Control::NotConcerned;
	flight.tracker = "LC";
	t.Tick();
	CHECK(t.Bay(E, "EZY12AB") == BayId::Hidden && Places(t, "EZY12AB") == 0);

	// Take-off cancelled, and a departure offered to the next controller before it rolls.
	Flight& early = t.Add("BAW1", "EGCC", "EGLL");
	early.ground = GroundState::Taxi;
	t.Tick();
	t.Do(E, "BAW1", Action::TakeOff);
	CHECK(t.Bay(E, "BAW1") == BayId::Runway && early.ground == GroundState::Depart);
	t.Do(E, "BAW1", Action::CancelTakeOff);
	CHECK(t.Bay(E, "BAW1") == BayId::Runway && early.ground == GroundState::Taxi && !t.desk.MarksOf("BAW1").takeOff);
	early.control = Control::OfferedByMe;
	t.Tick();
	CHECK(!t.desk.IsWaiting(E, "BAW1") && t.desk.Next(E, "BAW1") == Action::TakeOff);
}

// From Newquay to Perranporth, ten miles away. EuroScope keeps the ground state of the departure.
void TestShortHop()
{
	const Position JT = Position::JerseyTower, JZ = Position::JerseyZone;
	const Position all[] = { G, T, A, E, TG, TGA, JT, JZ };
	for (const bool radar : { true, false })
		for (const bool circuit : { false, true })
		{
			Table t;
			t.desk.SetRadar(radar);
			Flight& flight = t.Add("GHOPP", "EGCC", circuit ? "EGCC" : "EGCB");
			flight.rules = 'V';
			flight.ground = GroundState::Depart;
			flight.toDestination = circuit ? 0.4 : 10.0;
			t.Tick();
			CHECK(t.Bay(T, "GHOPP") == BayId::Runway && t.Bay(TG, "GHOPP") == BayId::Runway);
			const auto at = [&](double from, int speed, int climb)
			{
				flight.fromOrigin = from;
				flight.toDestination = circuit ? from : 10.0 - from;
				flight.groundSpeed = speed;
				flight.verticalSpeed = climb;
				t.Tick();
			};
			const auto back = [&]
			{
				return std::any_of(std::begin(all), std::end(all), [&](Position each)
				{
					const BayId bay = t.Bay(each, "GHOPP");
					return bay == BayId::Runway || bay == BayId::WithTower || bay == BayId::TowerTaxi || bay == BayId::TaxiOut;		// that of departures on Approach is also for those that fly
				});
			};
			const BayId flying = circuit ? BayId::Circuit : BayId::Airborne;
			at(1.0, 90, 600);
			CHECK(t.Bay(T, "GHOPP") == flying);
			at(6.0, 55, 0);			// into the wind
			CHECK(t.Bay(T, "GHOPP") == flying && !back());
			at(8.5, 65, -100);		// over the threshold there
			CHECK(t.Bay(T, "GHOPP") == flying && !back());
			at(9.5, 30, 0);
			CHECK(!back() && t.Bay(T, "GHOPP") == (circuit ? flying : BayId::Hidden));
			at(9.5, 0, 0);
			for (const Position each : all)
				CHECK(t.Bay(each, "GHOPP") == BayId::Hidden);
			at(9.6, 15, 0);			// to its parking place
			CHECK(t.Bay(T, "GHOPP") == BayId::Hidden && !back());

			// Off again, and back to where it came from.
			at(7.0, 90, 500);
			CHECK(t.Bay(T, "GHOPP") == flying);
			flight.destination = "EGCC";
			flight.toDestination = 0.3;
			at(0.3, 30, 0);
			CHECK(t.Bay(T, "GHOPP") == BayId::Runway);
		}

	// While somebody here still tracks it, the strip stays with what flies.
	Table t;
	Flight& flight = t.Add("GHOPP", "EGCC", "EGCB");
	flight.ground = GroundState::Depart;
	flight.control = Control::Mine;
	flight.groundSpeed = 90;
	flight.verticalSpeed = 600;
	t.Tick();
	flight.fromOrigin = 10.0;
	flight.toDestination = 0.2;
	flight.groundSpeed = flight.verticalSpeed = 0;
	t.Tick();
	CHECK(t.Bay(A, "GHOPP") == BayId::ActiveDepartures && t.Bay(TGA, "GHOPP") == BayId::ActiveDepartures && t.Bay(C, "GHOPP") == BayId::Accepted);
	flight.control = Control::NotConcerned;
	t.Tick();
	CHECK(t.Bay(A, "GHOPP") == BayId::Hidden && t.Bay(TGA, "GHOPP") == BayId::Hidden);
}

void TestAllArrival()
{
	Table t;
	Flight& flight = t.AddInbound("SHT4C", 90.0);
	flight.control = Control::OfferedToMe;
	flight.tracker = "LC";
	t.Tick();
	const auto at = [&](BayId bay) { return t.Bay(E, "SHT4C") == bay && Places(t, "SHT4C") == 1; };
	CHECK(at(BayId::PendingArrivals) && t.desk.Next(E, "SHT4C") == Action::Assume);
	flight.control = Control::Mine;
	flight.toDestination = 30.0;
	t.Tick();
	CHECK(at(BayId::ActiveArrivals) && t.desk.Next(E, "SHT4C") == Action::ClearedApproach);

	// The hold and back, then past the airport on radar vectors.
	t.Do(E, "SHT4C", Action::Hold);
	CHECK(at(BayId::Stack) && t.desk.Next(E, "SHT4C") == Action::LeaveHold);
	t.Tick(60);
	CHECK(at(BayId::Stack));
	t.Do(E, "SHT4C", Action::LeaveHold);
	CHECK(at(BayId::ActiveArrivals));
	flight.toDestination = 7.0;
	t.Tick();
	CHECK(at(BayId::ActiveArrivals));
	flight.toDestination = 14.0;
	t.Do(E, "SHT4C", Action::ClearedApproach);
	CHECK(t.euroscope.Last("SHT4C level 1") && at(BayId::Final) && t.desk.RoleFor(E, "SHT4C") == A);
	CHECK(t.desk.Next(E, "SHT4C") == Action::Land);
	t.Do(E, "SHT4C", Action::Land);
	CHECK(at(BayId::Runway) && t.desk.MarksOf("SHT4C").land);

	// Around again with the old clearance still in EuroScope.
	flight.toDestination = 1.0;
	t.Do(E, "SHT4C", Action::GoAround);
	CHECK(at(BayId::ActiveArrivals) && t.desk.MarksOf("SHT4C").goAround);
	flight.toDestination = 12.0;
	t.Tick();
	CHECK(at(BayId::ActiveArrivals) && t.desk.Next(E, "SHT4C") == Action::ClearedApproach);
	t.Do(E, "SHT4C", Action::ClearedApproach);
	CHECK(at(BayId::Final));
	t.Do(E, "SHT4C", Action::Land);

	flight.toDestination = 0.3;
	flight.groundSpeed = 40;
	flight.verticalSpeed = 0;
	flight.altitude = 250;
	t.Tick();
	CHECK(at(BayId::Runway) && t.desk.Next(E, "SHT4C") == Action::Vacated);
	t.Do(E, "SHT4C", Action::Vacated);
	CHECK(at(BayId::TaxiIn) && t.euroscope.Last("SHT4C ground 6") && t.desk.RoleFor(E, "SHT4C") == G);
	CHECK(t.desk.Next(E, "SHT4C") == Action::Park);
	t.Do(E, "SHT4C", Action::Park);
	CHECK(t.euroscope.Last("SHT4C ground 7") && t.Bay(E, "SHT4C") == BayId::Hidden);

	// The approach clearance cancelled.
	Flight& other = t.AddInbound("EXS1", 14.0);
	other.control = Control::Mine;
	other.cleared = kClearedVisual;
	t.Tick();
	CHECK(t.Bay(E, "EXS1") == BayId::Final && Has(t.desk.Actions(E, "EXS1"), Action::CancelApproach));
	t.Do(E, "EXS1", Action::CancelApproach);
	CHECK(t.Bay(E, "EXS1") == BayId::ActiveArrivals);

	// On the ground when this controller comes: one taxis and one is parked.
	Flight& taxis = t.Add("TOM1", "LEPA", "EGCC");
	Flight& parked = t.Add("TOM2", "LEPA", "EGCC");
	taxis.toDestination = parked.toDestination = 0.5;
	taxis.fromOrigin = parked.fromOrigin = 900.0;
	taxis.groundSpeed = 12;
	t.Tick();
	CHECK(t.Bay(E, "TOM1") == BayId::TaxiIn && t.Bay(E, "TOM2") == BayId::Hidden);
	taxis.groundSpeed = 0;
	t.Tick();
	CHECK(t.Bay(E, "TOM1") == BayId::TaxiIn);
}

void TestAllOthers()
{
	// From one of the controller's airports to another.
	Table t;
	t.desk.SetAirports({ "EGCC", "EGGP" });
	Flight& hop = t.Add("LOG1", "EGCC", "EGGP");
	hop.control = Control::Mine;
	hop.groundSpeed = 200;
	hop.verticalSpeed = 1500;
	hop.fromOrigin = 4.0;
	hop.toDestination = 20.0;
	t.Tick();
	CHECK(t.Bay(E, "LOG1") == BayId::ActiveDepartures);
	hop.fromOrigin = 14.0;
	hop.toDestination = 10.0;
	t.Tick();
	CHECK(t.Bay(E, "LOG1") == BayId::ActiveArrivals && Places(t, "LOG1") == 1);

	// Through the sector.
	Flight& transit = t.Add("RYR40XC", "EGPF", "LEMD");
	transit.groundSpeed = 430;
	transit.altitude = 35000;
	transit.fromOrigin = transit.toDestination = 300.0;
	transit.control = Control::Notified;
	transit.entryMinutes = 45;
	t.Tick();
	CHECK(t.Bay(E, "RYR40XC") == BayId::Hidden);
	transit.entryMinutes = 20;
	t.Tick();
	CHECK(t.Bay(E, "RYR40XC") == BayId::AreaPending && t.desk.Next(E, "RYR40XC") == Action::Assume && t.desk.RoleFor(E, "RYR40XC") == C);
	transit.control = Control::Mine;
	t.Tick();
	CHECK(t.Bay(E, "RYR40XC") == BayId::Accepted && t.desk.Next(E, "RYR40XC") == Action::Handoff);
	CHECK(!Has(t.desk.Actions(E, "RYR40XC"), Action::Land));
	t.Do(E, "RYR40XC", Action::Hold);
	CHECK(t.Bay(E, "RYR40XC") == BayId::Stack);
	t.Do(E, "RYR40XC", Action::LeaveHold);
	CHECK(t.Bay(E, "RYR40XC") == BayId::Accepted);
	transit.control = Control::Redundant;
	t.Tick();
	CHECK(t.Bay(E, "RYR40XC") == BayId::Hidden);

	// Circuits, for a strip without a flight plan and for one with.
	CHECK(t.desk.Write(E, "GABCD PA28 circuits") && t.Bay(E, "GABCD") == BayId::Circuit && t.desk.Next(E, "GABCD") == Action::Land);
	Flight& local = t.Add("GBZNN", "EGCC", "EGCC");
	local.toDestination = 0.4;
	local.ground = GroundState::Taxi;
	t.Tick();
	CHECK(t.Bay(E, "GBZNN") == BayId::TaxiOut);
	t.Do(E, "GBZNN", Action::TakeOff);
	local.groundSpeed = 80;
	local.verticalSpeed = 700;
	t.Tick();
	CHECK(t.Bay(E, "GBZNN") == BayId::Circuit);
	t.Do(E, "GBZNN", Action::TouchAndGo);
	CHECK(t.Bay(E, "GBZNN") == BayId::Runway && t.desk.Next(E, "GBZNN") == Action::Airborne);
	t.Do(E, "GBZNN", Action::Airborne);
	CHECK(t.Bay(E, "GBZNN") == BayId::Circuit);

	// Moving a strip by hand does the same as on the other boards.
	Flight& moved = t.Add("BAW9", "EGCC", "EGLL");
	t.Tick();
	t.desk.Move(E, "BAW9", BayId::TaxiOut, std::string());
	CHECK(t.euroscope.Last("BAW9 ground 3") && t.Bay(E, "BAW9") == BayId::TaxiOut);
	t.Echo("BAW9");
	t.Tick();
	CHECK(t.Bay(E, "BAW9") == BayId::TaxiOut && moved.ground == GroundState::Taxi && t.Bay(G, "BAW9") == BayId::TaxiOut);
	t.Do(E, "BAW9", Action::Remove);
	CHECK(t.Bay(E, "BAW9") == BayId::Hidden && t.Bay(G, "BAW9") == BayId::TaxiOut);
	CHECK(t.desk.Recover(E) && t.Bay(E, "BAW9") == BayId::TaxiOut);
}

// Ground and tower on one board. In the air it is the same as the board for Tower, whatever the
// login is.
void TestTowerGround()
{
	for (const bool login : { false, true })
	{
		Table t;
		t.desk.SetRadar(login);
		Flight& flight = t.Add("EZY12AB", "EGCC", "EGPF");
		t.Tick();
		const auto next = [&] { const Action action = t.desk.Next(TG, "EZY12AB"); t.Do(TG, "EZY12AB", action); return action; };
		const auto at = [&](BayId bay) { return t.Bay(TG, "EZY12AB") == bay && Places(t, "EZY12AB", TG) == 1; };
		CHECK(at(BayId::Pending) && t.desk.RoleFor(TG, "EZY12AB") == G);
		CHECK(next() == Action::Clear && at(BayId::Cleared));
		CHECK(next() == Action::Start && at(BayId::StartPush));
		CHECK(next() == Action::Push && at(BayId::StartPush));
		CHECK(next() == Action::Taxi && at(BayId::TaxiOut));
		CHECK(next() == Action::HoldingPoint && at(BayId::Holding) && t.desk.RoleFor(TG, "EZY12AB") == T);
		CHECK(next() == Action::LineUp && at(BayId::Runway));
		CHECK(next() == Action::TakeOff && t.euroscope.Last("EZY12AB ground 4") && at(BayId::Runway));
		flight.groundSpeed = 160;
		flight.verticalSpeed = 2200;
		flight.altitude = 900;
		flight.fromOrigin = 1.5;
		t.Tick();
		CHECK(at(BayId::Airborne) && t.desk.RoleFor(TG, "EZY12AB") == T && t.desk.Next(TG, "EZY12AB") == Action::ToRadar);
		const std::vector<Action> climbing = t.desk.Actions(TG, "EZY12AB");
		CHECK(!Has(climbing, Action::Hold) && !Has(climbing, Action::ClearedApproach) && Has(climbing, Action::Assume));
		flight.fromOrigin = 20.0;
		t.Tick();
		CHECK(t.Bay(TG, "EZY12AB") == BayId::Hidden && Places(t, "EZY12AB", TG) == 0);

		// An arrival, also one that this controller tracks for another board.
		Flight& arrival = t.AddInbound("SHT4C", 60.0);
		arrival.control = Control::Mine;
		t.Tick();
		CHECK(t.Bay(TG, "SHT4C") == BayId::Hidden);
		arrival.toDestination = 25.0;
		t.Tick();
		CHECK(t.Bay(TG, "SHT4C") == BayId::Inbound && !Has(t.desk.Actions(TG, "SHT4C"), Action::ClearedApproach));
		arrival.toDestination = 11.0;
		t.Tick();
		CHECK(t.Bay(TG, "SHT4C") == BayId::Final && t.desk.RoleFor(TG, "SHT4C") == T && t.desk.Next(TG, "SHT4C") == Action::Land);
		t.Do(TG, "SHT4C", Action::Land);
		t.Do(TG, "SHT4C", Action::GoAround);
		CHECK(t.Bay(TG, "SHT4C") == BayId::Airborne && t.desk.MarksOf("SHT4C").goAround);
		arrival.toDestination = 16.0;
		t.Tick();
		CHECK(t.Bay(TG, "SHT4C") == BayId::Inbound);
		arrival.toDestination = 8.0;
		t.Tick();
		CHECK(t.Bay(TG, "SHT4C") == BayId::Final);
		t.Do(TG, "SHT4C", Action::Land);
		arrival.toDestination = 0.3;
		arrival.groundSpeed = 40;
		arrival.verticalSpeed = 0;
		t.Tick();
		CHECK(t.Bay(TG, "SHT4C") == BayId::Runway && t.desk.Next(TG, "SHT4C") == Action::Vacated);
		t.Do(TG, "SHT4C", Action::Vacated);
		CHECK(t.Bay(TG, "SHT4C") == BayId::TaxiIn && t.euroscope.Last("SHT4C ground 6") && t.desk.Next(TG, "SHT4C") == Action::Park);

		// The state for taxiing in, set too early.
		Flight& early = t.AddInbound("TOM5", 5.0);
		early.ground = GroundState::TaxiIn;
		t.Tick();
		CHECK(t.Bay(TG, "TOM5") == BayId::TaxiIn && t.Bay(T, "TOM5") == BayId::Vacated);
		t.Do(TG, "SHT4C", Action::Park);
		CHECK(t.Bay(TG, "SHT4C") == BayId::Hidden);

		// Somebody who only passes, and circuits.
		Flight& transit = t.Add("GMPS15", "EGNH", "EGNX");
		transit.groundSpeed = 110;
		transit.altitude = 1500;
		transit.fromOrigin = transit.toDestination = 30.0;
		t.Tick();
		CHECK(t.Bay(TG, "GMPS15") == BayId::Hidden);
		transit.control = Control::Mine;
		t.Tick();
		CHECK(t.Bay(TG, "GMPS15") == (login ? BayId::Hidden : BayId::Circuit) && t.Bay(T, "GMPS15") == t.Bay(TG, "GMPS15"));
		CHECK(t.Bay(A, "GMPS15") == BayId::Transits);		// where a radar controller works the IFR ones
		transit.rules = 'V';
		t.Tick();
		CHECK(t.Bay(TG, "GMPS15") == BayId::Circuit && t.desk.Next(TG, "GMPS15") == Action::Handoff);
		CHECK(t.desk.Write(TG, "GABCD PA28 circuits") && t.Bay(TG, "GABCD") == BayId::Circuit);
		CHECK(!t.desk.AddInfo(TG, BayId::Runway, "RUNWAY BLOCKED", InfoColour::Red).empty());

		// All of its bays are always there.
		CHECK(t.desk.Shown(TG).size() == BaysOf(TG).size());
		const Scene two = Arrange(t.desk, TG, { 0, 0, 700, 1200 }, Size::Medium, {}, {});
		CHECK(two.columns == 2 && Arrange(t.desk, TG, { 0, 0, 1600, 900 }, Size::Medium, {}, {}).columns == 3);
		for (const BayArea& bay : two.bays)
			CHECK((bay.area.left < 300) == (FindBay(G, bay.bay->id) != nullptr));	// Ground on the left, Tower on the right
	}
}

// Approach with everything below it, but without the sector.
void TestTowerGroundApproach()
{
	for (const bool login : { false, true })
	{
		Table t;
		t.desk.SetRadar(login);
		Flight& flight = t.Add("EZY12AB", "EGCC", "EGPF");
		flight.ground = GroundState::Taxi;
		t.Tick();
		CHECK(t.Bay(TGA, "EZY12AB") == BayId::TaxiOut && t.desk.Next(TGA, "EZY12AB") == Action::HoldingPoint);
		t.Do(TGA, "EZY12AB", Action::TakeOff);
		flight.groundSpeed = 160;
		flight.verticalSpeed = 2200;
		flight.fromOrigin = 1.5;
		t.Tick();
		CHECK(t.Bay(TGA, "EZY12AB") == BayId::ActiveDepartures && t.desk.RoleFor(TGA, "EZY12AB") == A && t.desk.Next(TGA, "EZY12AB") == Action::Assume);
		flight.control = Control::OfferedByMe;
		flight.fromOrigin = 40.0;
		t.Tick();
		CHECK(t.Bay(TGA, "EZY12AB") == BayId::ActiveDepartures && t.desk.IsWaiting(TGA, "EZY12AB"));
		flight.control = Control::NotConcerned;
		flight.tracker = "LC";
		t.Tick();
		CHECK(t.Bay(TGA, "EZY12AB") == BayId::Hidden);

		Flight& arrival = t.AddInbound("SHT4C", 90.0);
		t.Tick();
		CHECK(t.Bay(TGA, "SHT4C") == BayId::PendingArrivals && t.desk.Next(TGA, "SHT4C") == Action::Assume);
		arrival.control = Control::Mine;
		arrival.toDestination = 30.0;
		t.Tick();
		CHECK(t.Bay(TGA, "SHT4C") == BayId::ActiveArrivals && t.desk.Next(TGA, "SHT4C") == Action::ClearedApproach);
		t.Do(TGA, "SHT4C", Action::Hold);
		CHECK(t.Bay(TGA, "SHT4C") == BayId::Stack);
		t.Do(TGA, "SHT4C", Action::LeaveHold);
		CHECK(t.Bay(TGA, "SHT4C") == BayId::ActiveArrivals);
		t.Do(TGA, "SHT4C", Action::ClearedApproach);
		CHECK(t.Bay(TGA, "SHT4C") == BayId::Final && t.desk.RoleFor(TGA, "SHT4C") == A && t.desk.Next(TGA, "SHT4C") == Action::Land);
		t.Do(TGA, "SHT4C", Action::Land);
		t.Do(TGA, "SHT4C", Action::GoAround);
		CHECK(t.Bay(TGA, "SHT4C") == BayId::ActiveArrivals);
		t.Do(TGA, "SHT4C", Action::Vacated);
		CHECK(t.Bay(TGA, "SHT4C") == BayId::TaxiIn && Places(t, "SHT4C", TGA) == 1);

		// Who flies through the sector is not for this board, until they come to this controller.
		Flight& transit = t.Add("RYR40XC", "EGPF", "LEMD");
		transit.groundSpeed = 430;
		transit.altitude = 35000;
		transit.fromOrigin = transit.toDestination = 300.0;
		transit.control = Control::Notified;
		transit.entryMinutes = 5;
		t.Tick();
		CHECK(t.Bay(TGA, "RYR40XC") == BayId::Hidden && t.Bay(C, "RYR40XC") == BayId::AreaPending);
		transit.control = Control::OfferedToMe;
		t.Tick();
		CHECK(t.Bay(TGA, "RYR40XC") == BayId::Transits && t.desk.Next(TGA, "RYR40XC") == Action::Assume && t.desk.RoleFor(TGA, "RYR40XC") == A);
		transit.control = Control::Mine;
		t.Tick();
		CHECK(t.Bay(TGA, "RYR40XC") == BayId::Transits && t.desk.Next(TGA, "RYR40XC") == Action::Handoff);
		t.Do(TGA, "RYR40XC", Action::Hold);
		t.Do(TGA, "RYR40XC", Action::LeaveHold);
		CHECK(t.Bay(TGA, "RYR40XC") == BayId::Transits);

		CHECK(t.desk.Shown(TGA).size() == BaysOf(TGA).size() && Arrange(t.desk, TGA, { 0, 0, 1600, 900 }, Size::Medium, {}, {}).columns == 4);
		for (const Bay& bay : BaysOf(TGA))
			CHECK(FindBay(G, bay.id) != nullptr || FindBay(T, bay.id) != nullptr || FindBay(A, bay.id) != nullptr);
	}
}

// Every step that a combined board offers has a bay on that board to go to.
void TestCombinedSteps()
{
	for (const Position position : { TG, TGA, E })
	{
		for (int step = 1; step <= static_cast<int>(Action::Remove); ++step)
		{
			const Action action = static_cast<Action>(step);
			for (int i = 0; i < 9; ++i)
			{
				Table t;
				Flight& flight = i < 3 ? t.Add("A1", "EGCC", i == 2 ? "EGCC" : "EGPF") : i < 7 ? t.AddInbound("A1", i == 3 ? 60.0 : i == 4 ? 20.0 : i == 5 ? 8.0 : 0.3) : t.Add("A1", "EGPF", "LEMD");
				if (i == 1 || i == 2)
				{
					flight.groundSpeed = 160;
					flight.verticalSpeed = 1500;
					flight.fromOrigin = 3.0;
				}
				if (i == 6)
					flight.groundSpeed = 20;
				if (i >= 7)
				{
					flight.groundSpeed = 400;
					flight.fromOrigin = flight.toDestination = 200.0;
				}
				if (i == 4 || i >= 7)
					flight.control = i == 8 ? Control::OfferedToMe : Control::Mine;
				t.Tick();
				const std::vector<Action> actions = t.desk.Actions(position, "A1");
				if (t.Bay(position, "A1") == BayId::Hidden || (action != t.desk.Next(position, "A1") && !Has(actions, action)))
					continue;
				t.Do(position, "A1", action);
				const BayId bay = t.Bay(position, "A1");
				CHECK(bay == BayId::Hidden || FindBay(position, bay) != nullptr);
			}
		}
	}
}

// In one column a combined board has a few merged bays, and nothing is lost by that.
void TestMerged()
{
	const RECT slim = { 0, 0, 600, 1200 };
	for (const Position position : { TG, TGA, E })
	{
		const std::vector<Bay>& merged = MergedBaysOf(position);
		CHECK(merged.size() == 5);
		for (const Bay& bay : BaysOf(position))
		{
			int homes = 0;
			for (const Bay& each : merged)
				homes += each.id == bay.id || std::count(each.parts.begin(), each.parts.end(), bay.id) == 1;
			CHECK(homes == 1);
		}
		for (const Bay& each : merged)
			for (const BayId part : each.parts)
				CHECK(FindBay(position, part) != nullptr && FindBay(position, each.id) == nullptr);

		// Only in one column, whether that is chosen or there is no room for more.
		Table t;
		for (const int width : { 200, 500, 639, 640, 900, 2000 })
			for (int columns = 0; columns <= kMostColumns; ++columns)
				CHECK(IsMerged(position, width, Size::Medium, columns) == (Arrange(t.desk, position, { 0, 0, width, 900 }, Size::Medium, {}, {}, columns).bays.size() == 5));
	}
	for (const Position position : { G, T, A, C })
		CHECK(!IsMerged(position, 300, Size::Medium, 1));

	for (const Position position : { TG, TGA, E })
	{
		Table t;
		t.Add("PEND1", "EGCC", "EGPF");
		t.Add("PEND2", "EGCC", "EGPF");
		t.Add("CLRD1", "EGCC", "EGPF").clearance = true;
		t.Add("PUSH1", "EGCC", "EGPF").ground = GroundState::Push;
		t.Add("TAXI1", "EGCC", "EGPF").ground = GroundState::Taxi;
		t.Add("TAXI2", "EGCC", "EGPF").ground = GroundState::Taxi;
		t.AddInbound("ARR1", 5.0);
		t.AddInbound("ARR2", 8.0);
		t.AddInbound("ARR3", 25.0);
		t.Tick();
		t.Do(position, "TAXI1", Action::HoldingPoint);
		CHECK(t.Bay(position, "TAXI1") == BayId::Holding && t.Bay(position, "CLRD1") == BayId::Cleared && t.Bay(position, "PUSH1") == BayId::StartPush);

		const auto look = [&] { return Arrange(t.desk, position, slim, Size::Medium, {}, {}); };
		const auto order = [&](BayId bay)
		{
			const Scene scene = look();
			std::vector<std::string> found;
			for (const StripArea& strip : scene.FindBay(bay)->strips)
				found.push_back(strip.id);
			return found;
		};
		typedef std::vector<std::string> Strips;
		const Strips first = order(BayId::MergedDepartures);
		CHECK(first.size() == 6 && Strips(first.begin(), first.begin() + 4) == (Strips{ "TAXI1", "TAXI2", "PUSH1", "CLRD1" }));
		CHECK((order(BayId::MergedArrivals) == Strips{ "ARR1", "ARR2", "ARR3" }));
		{
			// The next departure is at the top and the next arrival at the bottom, both at the runway.
			const Scene scene = look();
			CHECK(scene.Find("TAXI1")->area.bottom < scene.Find("PUSH1")->area.top && scene.Find("ARR1")->area.top > scene.Find("ARR3")->area.bottom);
			CHECK(scene.FindBay(BayId::MergedArrivals)->area.bottom == scene.FindBay(BayId::Runway)->area.top);
			CHECK(scene.FindBay(BayId::Runway)->area.bottom == scene.FindBay(BayId::MergedDepartures)->area.top);
			CHECK(scene.Find("PEND1")->boxes.back().id == BoxId::Next);
		}

		// Puts a strip above or below another one, and says what it is there.
		const auto aim = [&](const std::string& id, const std::string& other, bool above)
		{
			const Scene scene = look();
			const RECT& area = scene.Find(other)->area;
			return TargetAt(scene, t.desk, position, { 200, above ? area.top + 5 : area.bottom - 5 }, id);
		};
		const auto drop = [&](const std::string& id, const Target& target)
		{
			CHECK(target.valid && FindBay(position, target.bay) != nullptr);
			t.desk.Move(position, id, target.bay, target.before, target.group);
			if (t.desk.Find(id) != nullptr)
				t.Echo(id);
			t.Tick();
		};

		// Among its own kind only the order changes, and at the edge of them as well.
		Target target = aim("PEND1", "PEND2", true);
		CHECK(target.bay == BayId::Pending && *target.into == '\0');
		target = aim("PEND1", "CLRD1", false);
		CHECK(target.bay == BayId::Pending && *target.into == '\0' && target.before == (order(BayId::MergedDepartures)[4] == "PEND1" ? "PEND2" : order(BayId::MergedDepartures)[4]));
		target = aim("PUSH1", "CLRD1", true);
		CHECK(target.bay == BayId::StartPush && target.before.empty() && *target.into == '\0');

		// Put before one that is further on it becomes the same, and the line says so.
		target = aim("CLRD1", "PUSH1", true);
		CHECK(target.bay == BayId::StartPush && target.before == "PUSH1" && std::string(target.into) == "START / PUSH");
		drop("CLRD1", target);
		CHECK(t.Bay(position, "CLRD1") == BayId::StartPush && t.Of("CLRD1").ground == GroundState::StartUp);
		CHECK((Strips{ order(BayId::MergedDepartures)[2], order(BayId::MergedDepartures)[3] } == Strips{ "CLRD1", "PUSH1" }));

		// In the empty space behind all of them nothing changes but the order.
		{
			const Scene scene = look();
			const BayArea& bay = *scene.FindBay(BayId::MergedDepartures);
			target = TargetAt(scene, t.desk, position, { 200, bay.body.bottom - 3 }, "TAXI2");
			if (bay.strips.back().area.bottom + 40 < bay.body.bottom)
				CHECK(target.bay == BayId::TaxiOut && target.before.empty() && *target.into == '\0' && target.mark.top < scene.Find("PUSH1")->area.top);
		}

		// To the runway and back. One that is taxiing is at the holding point again.
		const auto to = [&](const std::string& id, BayId bay)
		{
			const Scene scene = look();
			const RECT& body = scene.FindBay(bay)->body;
			return TargetAt(scene, t.desk, position, { 200, bay == BayId::MergedDepartures ? body.top + 4 : (body.top + body.bottom) / 2 }, id);
		};
		drop("TAXI1", to("TAXI1", BayId::Runway));
		CHECK(t.Bay(position, "TAXI1") == BayId::Runway);
		target = to("TAXI1", BayId::MergedDepartures);
		CHECK(target.bay == BayId::Holding && std::string(target.into) == "HOLDING POINT");
		drop("TAXI1", target);
		CHECK(t.Bay(position, "TAXI1") == BayId::Holding && order(BayId::MergedDepartures).front() == "TAXI1");

		// Wherever a strip is dropped it ends up in a bay that the board has, once, and where the line was.
		for (LONG y = slim.top; y < slim.bottom; y += 7)
		{
			for (const char* const id : { "PEND1", "TAXI2", "ARR2" })
			{
				const Scene scene = look();
				target = TargetAt(scene, t.desk, position, { 300, y }, id);
				CHECK(target.valid && FindBay(position, target.bay) != nullptr && scene.BayAt({ 300, y })->area.top <= target.mark.top && scene.BayAt({ 300, y })->area.bottom >= target.mark.bottom);
				CHECK(target.before.empty() || t.Bay(position, target.before) == target.bay);
				if (y % 5 == 0)
				{
					drop(id, target);
					CHECK(Places(t, id, position) <= 1);
				}
			}
		}

		// An information strip goes exactly where it is put, and is nobody's state.
		const std::string info = t.desk.AddInfo(position, BayId::Runway, "WORK IN PROGRESS", InfoColour::Orange);
		{
			const Scene scene = look();
			const std::vector<StripArea>& strips = scene.FindBay(BayId::MergedDepartures)->strips;
			if (strips.size() >= 2)
			{
				const std::string above = strips[0].id, under = strips[1].id;
				target = aim(info, above, false);
				CHECK(*target.into == '\0');
				drop(info, target);
				const Strips now = order(BayId::MergedDepartures);
				CHECK(now.size() > 2 && now[0] == above && now[1] == info && now[2] == under);
			}
		}

		// A folded one still takes strips.
		const Scene folded = Arrange(t.desk, position, slim, Size::Medium, {}, { BayId::MergedDepartures });
		CHECK(folded.FindBay(BayId::MergedDepartures)->folded && folded.FindBay(BayId::MergedDepartures)->strips.empty());
		const RECT& header = folded.FindBay(BayId::MergedDepartures)->header;
		CHECK(FindBay(position, TargetAt(folded, t.desk, position, { 200, header.top + 4 }, "ARR3").bay) != nullptr);
	}

	// One that has not left its stand is still there after a visit to the runway by mistake.
	Table t;
	t.Add("PEND1", "EGCC", "EGPF");
	t.Tick();
	t.desk.Move(TG, "PEND1", BayId::Runway, "", "");
	t.Tick();
	CHECK(t.Bay(TG, "PEND1") == BayId::Runway && t.desk.PartFor(TG, MergedBaysOf(TG)[3], "PEND1") == BayId::Pending);

	// Collapsed it counts the same bays as it shows.
	FrameState state;
	state.position = TG;
	state.collapsed = state.merged = true;
	std::vector<std::string> counts;
	for (const BarItem& item : Surround(t.desk, { 0, 0, 900, 24 }, state).items)
		if (item.id == BarId::BayCount)
			counts.push_back(item.text);
	CHECK((counts == std::vector<std::string>{ "AIR 0", "ARR 0", "RWY 1", "DEP 0", "IN 0" }));
}

// A tower that covers ground and delivery, with radar controllers above it.
void TestAllTower()
{
	Table t;
	Flight& inbound = t.AddInbound("SHT4C", 60.0);
	inbound.tracker = "MS";
	Flight& departure = t.Add("EZY12AB", "EGCC", "EGPF");
	departure.ground = GroundState::Depart;
	t.Tick();
	CHECK(t.Bay(E, "SHT4C") == BayId::PendingArrivals);
	CHECK(t.desk.Shown(E).size() == BaysOf(E).size());
	t.desk.SetRadar(false);
	t.Tick();
	CHECK(t.Bay(E, "SHT4C") == BayId::Hidden);		// still far away
	inbound.toDestination = 25.0;
	t.Tick();
	CHECK(t.Bay(E, "SHT4C") == BayId::PendingArrivals && t.desk.Next(E, "SHT4C") == Action::None && t.desk.RoleFor(E, "SHT4C") == T);
	inbound.toDestination = 11.0;
	t.Tick();
	CHECK(t.Bay(E, "SHT4C") == BayId::Final && t.desk.Next(E, "SHT4C") == Action::Land && t.desk.RoleFor(E, "SHT4C") == T);

	// A departure goes to radar, also when they already have it.
	departure.groundSpeed = 160;
	departure.verticalSpeed = 2200;
	departure.fromOrigin = 2.0;
	departure.tracker = "MS";
	t.Tick();
	CHECK(t.Bay(E, "EZY12AB") == BayId::ActiveDepartures && t.desk.Next(E, "EZY12AB") == Action::ToRadar);
	t.Do(E, "EZY12AB", Action::ToRadar);
	CHECK(t.Bay(E, "EZY12AB") == BayId::Hidden);

	// The bays for radar are gone, except while there is a strip in one.
	std::vector<const Bay*> shown = t.desk.Shown(E);
	const auto has = [&](BayId id) { return std::any_of(shown.begin(), shown.end(), [&](const Bay* bay) { return bay->id == id; }); };
	CHECK(shown.size() == 11 && !has(BayId::Stack) && !has(BayId::ActiveArrivals) && !has(BayId::Accepted) && has(BayId::PendingArrivals));
	const RECT area = { 0, 0, 1600, 900 };
	CHECK(Arrange(t.desk, E, area, Size::Medium, {}, {}).columns == 3);
	inbound.control = Control::Mine;
	inbound.toDestination = 20.0;
	t.Tick();
	shown = t.desk.Shown(E);
	CHECK(t.Bay(E, "SHT4C") == BayId::ActiveArrivals && shown.size() == 12 && has(BayId::ActiveArrivals));
	const Scene scene = Arrange(t.desk, E, area, Size::Medium, {}, {});
	CHECK(scene.Find("SHT4C") != nullptr && scene.bays.size() == 12);
	t.desk.SetRadar(true);
	CHECK(Arrange(t.desk, E, area, Size::Medium, {}, {}).columns == 4);
	CHECK(Arrange(t.desk, E, { 0, 0, 1000, 900 }, Size::Medium, {}, {}).columns == 3);
	CHECK(BaysOf(T).size() == t.desk.Shown(T).size());

	// In a small window full of strips others have to be scrolled, but not the runways. The title
	// of a folded bay is there as well.
	Table busy;
	for (int i = 0; i < 40; ++i)
		busy.Add("DEP" + std::to_string(i), "EGCC", "EGPF").ground = i < 2 ? GroundState::Depart : i < 20 ? GroundState::Taxi : GroundState::Push;
	busy.Tick();
	for (const Position position : { E, T })
	{
		const Scene full = Arrange(busy.desk, position, { 0, 0, 340, 800 }, Size::Small, {}, {});
		for (const BayArea& bay : full.bays)
		{
			if (bay.bay->id == BayId::Runway)
				CHECK(bay.strips.size() == 2 && bay.groups.size() == 2 && bay.strips.back().area.bottom <= bay.body.bottom && bay.groups.back().area.bottom <= bay.body.bottom);
			if (bay.bay->id == BayId::MergedDepartures || bay.bay->id == BayId::TowerTaxi)
				CHECK(bay.content > bay.body.bottom - bay.body.top && bay.body.bottom - bay.body.top > 60);
		}
		for (const int height : { 800, 300, 60 })
		{
			for (const Bay& bay : position == E ? MergedBaysOf(E) : BaysOf(T))
			{
				const Scene folded = Arrange(busy.desk, position, { 0, 0, 340, height }, Size::Small, {}, { bay.id });
				const RECT& header = folded.FindBay(bay.id)->header;
				CHECK(header.bottom - header.top == MetricsOf(Size::Small).header && header.bottom <= height && folded.bays.back().area.bottom <= height);
			}
		}
	}

	// Every bay has its place, and what the strips show goes with it.
	for (const Bay& bay : BaysOf(E))
		CHECK(bay.column >= 0 && bay.column < 4 && t.desk.RoleIn(E, bay.id) != E && t.desk.RoleIn(A, bay.id) == A);
	const Scene two = Arrange(t.desk, E, { 0, 0, 700, 1200 }, Size::Medium, {}, {});
	CHECK(two.columns == 2);
	for (const BayArea& bay : two.bays)
		CHECK((bay.area.left < 300) == (bay.bay->column < 2));		// the airport on the left, the air on the right
}

void TestDeparture()
{
	Table t;
	t.Add("EZY12AB", "EGCC", "EGPF").departureTime = "1210";
	t.Tick();
	CHECK(t.Bay(G, "EZY12AB") == BayId::Pending);
	CHECK(t.Bay(T, "EZY12AB") == BayId::Hidden);
	CHECK(t.desk.KindOf(G, *t.desk.Find("EZY12AB")) == Kind::Departure);

	// The button of the strip leads through the whole departure.
	const auto next = [&](Position position) { const Action action = t.desk.Next(position, "EZY12AB"); t.Do(position, "EZY12AB", action); return action; };
	CHECK(next(G) == Action::Clear && t.euroscope.Last("EZY12AB clear") && t.Bay(G, "EZY12AB") == BayId::Cleared);
	CHECK(next(G) == Action::Start && t.euroscope.Last("EZY12AB ground 1") && t.Bay(G, "EZY12AB") == BayId::StartPush);
	CHECK(t.Bay(T, "EZY12AB") == BayId::TowerPending);
	CHECK(next(G) == Action::Push && t.euroscope.Last("EZY12AB ground 2") && t.Bay(G, "EZY12AB") == BayId::StartPush);
	CHECK(next(G) == Action::Taxi && t.euroscope.Last("EZY12AB ground 3") && t.Bay(G, "EZY12AB") == BayId::TaxiOut);
	CHECK(t.Bay(T, "EZY12AB") == BayId::TowerTaxi && t.Bay(A, "EZY12AB") == BayId::PendingDepartures);
	CHECK(next(G) == Action::ToTower && t.Bay(G, "EZY12AB") == BayId::WithTower);
	CHECK(next(T) == Action::HoldingPoint && t.Bay(T, "EZY12AB") == BayId::Holding);
	CHECK(next(T) == Action::LineUp && t.Bay(T, "EZY12AB") == BayId::Runway && t.desk.MarksOf("EZY12AB").linedUp);
	CHECK(t.desk.Now().Text() == "1200");
	CHECK(next(T) == Action::TakeOff && t.euroscope.Last("EZY12AB ground 4") && t.Bay(T, "EZY12AB") == BayId::Runway);
	CHECK(t.Bay(G, "EZY12AB") == BayId::WithTower);

	// It rolls and climbs away, which the radar tells.
	Flight& flight = t.Of("EZY12AB");
	flight.groundSpeed = 90;
	t.Tick();
	CHECK(t.Bay(T, "EZY12AB") == BayId::Runway && t.desk.MarksOf("EZY12AB").airborneAt.empty());
	flight.groundSpeed = 160;
	flight.verticalSpeed = 2200;
	flight.altitude = 900;
	flight.fromOrigin = 1.5;
	t.Tick();
	CHECK(t.Bay(T, "EZY12AB") == BayId::Airborne && t.Bay(G, "EZY12AB") == BayId::Hidden);
	CHECK(t.desk.MarksOf("EZY12AB").airborneAt == "1200");
	CHECK(t.desk.LastFrom("23L") != nullptr && t.desk.LastFrom("23L")->callsign == "EZY12AB" && t.desk.LastFrom("23R") == nullptr);
	CHECK(t.Bay(A, "EZY12AB") == BayId::PendingDepartures);

	// Radar takes it and passes it on.
	CHECK(next(A) == Action::Assume && t.euroscope.Last("EZY12AB assume"));
	flight.control = Control::Mine;
	flight.tracker = "MS";
	t.Tick();
	CHECK(t.Bay(A, "EZY12AB") == BayId::ActiveDepartures && t.desk.Next(A, "EZY12AB") == Action::Handoff);
	flight.control = Control::NotConcerned;
	flight.fromOrigin = 40.0;
	t.Tick();
	CHECK(t.Bay(A, "EZY12AB") == BayId::Hidden && t.Bay(T, "EZY12AB") == BayId::Hidden);
	CHECK(t.desk.At(A).strips.empty());
}

// Nobody sets ground states, so all there is to go by is that it moves.
void TestUncontrolledGround()
{
	Table t;
	Flight& flight = t.Add("EZY12AB", "EGCC", "EGPF");
	flight.groundSpeed = 3;
	t.Tick();
	CHECK(t.Bay(G, "EZY12AB") == BayId::Pending && t.Bay(T, "EZY12AB") == BayId::Hidden && t.Bay(A, "EZY12AB") == BayId::Hidden);
	flight.groundSpeed = 15;
	t.Tick();
	CHECK(t.Bay(T, "EZY12AB") == BayId::TowerTaxi && t.Bay(A, "EZY12AB") == BayId::PendingDepartures);
	CHECK(t.Bay(G, "EZY12AB") == BayId::Pending && t.Bay(TG, "EZY12AB") == BayId::Pending);
	flight.groundSpeed = 0;
	t.Tick(60);
	CHECK(t.Bay(T, "EZY12AB") == BayId::TowerTaxi && t.Bay(A, "EZY12AB") == BayId::PendingDepartures);
	t.Do(T, "EZY12AB", Action::HoldingPoint);
	t.Do(T, "EZY12AB", Action::LineUp);
	CHECK(t.Bay(T, "EZY12AB") == BayId::Runway);
	flight.groundSpeed = 160;
	flight.verticalSpeed = 2200;
	flight.fromOrigin = 1.5;
	t.Tick();
	CHECK(t.Bay(T, "EZY12AB") == BayId::Airborne && t.Bay(A, "EZY12AB") == BayId::PendingDepartures);

	// One that taxies in after its flight is not a departure.
	Flight& arrival = t.AddInbound("SHT4C", 3.0);
	t.Tick();
	arrival.toDestination = 0.4;
	arrival.groundSpeed = 15;
	arrival.verticalSpeed = 0;
	t.Tick();
	CHECK(t.Bay(T, "SHT4C") == BayId::Runway && !t.desk.MarksOf("SHT4C").taxied);
	Flight& local = t.Add("GBZNN", "EGCC", "EGCC");
	local.toDestination = local.fromOrigin = 3.0;
	local.groundSpeed = 90;
	local.verticalSpeed = 500;
	t.Tick();
	local.toDestination = local.fromOrigin = 0.4;
	local.groundSpeed = 15;
	local.verticalSpeed = 0;
	t.Tick();
	CHECK(t.Bay(T, "GBZNN") == BayId::Runway && !t.desk.MarksOf("GBZNN").taxied);
}

void TestArrival()
{
	Table t;
	t.AddInbound("SHT4C", 90.0);
	t.Tick();
	CHECK(t.Bay(A, "SHT4C") == BayId::PendingArrivals && t.Bay(T, "SHT4C") == BayId::Hidden);
	Flight& flight = t.Of("SHT4C");
	flight.control = Control::Mine;
	t.Tick();
	CHECK(t.Bay(A, "SHT4C") == BayId::ActiveArrivals);

	// Into the hold by hand, where it stays while its distance changes.
	t.Do(A, "SHT4C", Action::Hold);
	flight.toDestination = 28.0;
	t.Tick(30);
	CHECK(t.Bay(A, "SHT4C") == BayId::Stack && t.Bay(T, "SHT4C") == BayId::Inbound);
	t.Do(A, "SHT4C", t.desk.Next(A, "SHT4C"));
	CHECK(t.Bay(A, "SHT4C") == BayId::ActiveArrivals);
	t.Do(A, "SHT4C", t.desk.Next(A, "SHT4C"));
	CHECK(t.euroscope.Last("SHT4C level 1") && t.Bay(A, "SHT4C") == BayId::FinalApproach);
	CHECK(t.desk.Next(A, "SHT4C") == Action::Handoff);

	flight.toDestination = 10.0;
	flight.control = Control::NotConcerned;
	t.Tick();
	CHECK(t.Bay(T, "SHT4C") == BayId::Final && t.Bay(G, "SHT4C") == BayId::Arrivals);
	flight.toDestination = 13.0;	// on a distance limit it does not flicker
	t.Tick();
	CHECK(t.Bay(T, "SHT4C") == BayId::Final && t.Bay(G, "SHT4C") == BayId::Arrivals);
	flight.toDestination = 3.0;
	t.Do(T, "SHT4C", t.desk.Next(T, "SHT4C"));
	CHECK(t.Bay(T, "SHT4C") == BayId::Runway && t.desk.MarksOf("SHT4C").land);

	// It goes around and comes back.
	t.Do(T, "SHT4C", Action::GoAround);
	flight.toDestination = 1.0;
	flight.verticalSpeed = 2000;
	t.Tick();
	CHECK(t.Bay(T, "SHT4C") == BayId::Airborne && t.desk.MarksOf("SHT4C").goAround && !t.desk.MarksOf("SHT4C").land);
	flight.toDestination = 20.0;
	t.Tick();
	CHECK(t.Bay(T, "SHT4C") == BayId::Inbound);
	flight.toDestination = 6.0;
	flight.verticalSpeed = -700;
	t.Tick();
	CHECK(t.Bay(T, "SHT4C") == BayId::Final);
	t.Do(T, "SHT4C", Action::Land);
	CHECK(!t.desk.MarksOf("SHT4C").goAround);
	flight.toDestination = 0.5;
	flight.groundSpeed = 40;
	flight.verticalSpeed = 0;
	t.Tick();
	CHECK(t.Bay(T, "SHT4C") == BayId::Runway && t.desk.MarksOf("SHT4C").landedAt == "1200");
	CHECK(t.desk.Next(T, "SHT4C") == Action::Vacated);
	t.Do(T, "SHT4C", Action::Vacated);
	CHECK(t.Bay(T, "SHT4C") == BayId::Vacated && t.Bay(G, "SHT4C") == BayId::TaxiIn && t.euroscope.Last("SHT4C ground 6"));
	t.Do(G, "SHT4C", t.desk.Next(G, "SHT4C"));
	CHECK(t.euroscope.Last("SHT4C ground 7") && t.Bay(G, "SHT4C") == BayId::Hidden && t.Bay(T, "SHT4C") == BayId::Hidden);
	CHECK(t.desk.LastFrom("23R") == nullptr);
}

void TestCircuits()
{
	Table t("EGHH");
	t.desk.SetRunways({ { "EGHH", "26", true, true } });
	Flight& flight = t.Add("GBZNN", "EGHH", "EGHH");
	flight.toDestination = 0.4;
	flight.rules = 'V';
	flight.ground = GroundState::Taxi;
	t.Tick();
	CHECK(t.desk.KindOf(T, flight) == Kind::Local && t.Bay(T, "GBZNN") == BayId::TowerTaxi);
	t.Do(T, "GBZNN", Action::LineUp);
	t.Do(T, "GBZNN", Action::TakeOff);
	t.Of("GBZNN").groundSpeed = 80;
	t.Of("GBZNN").verticalSpeed = 600;
	t.Tick();
	CHECK(t.Bay(T, "GBZNN") == BayId::Circuit && t.desk.LastFrom("26") != nullptr);
	for (int round = 0; round < 3; ++round)
	{
		CHECK(t.desk.Next(T, "GBZNN") == Action::Land);
		t.Do(T, "GBZNN", Action::TouchAndGo);
		CHECK(t.Bay(T, "GBZNN") == BayId::Runway && t.desk.Next(T, "GBZNN") == Action::Airborne);
		t.Of("GBZNN").verticalSpeed = 0;
		t.Of("GBZNN").groundSpeed = 55;
		t.Tick();
		CHECK(t.Bay(T, "GBZNN") == BayId::Runway);
		t.Of("GBZNN").verticalSpeed = 600;
		t.Of("GBZNN").groundSpeed = 80;
		t.Tick();
		t.Do(T, "GBZNN", t.desk.Next(T, "GBZNN"));
		CHECK(t.Bay(T, "GBZNN") == BayId::Circuit && !t.desk.MarksOf("GBZNN").touchAndGo);
	}
	t.Do(T, "GBZNN", Action::Land);
	t.Of("GBZNN").verticalSpeed = 0;
	t.Of("GBZNN").groundSpeed = 20;
	t.Tick();
	CHECK(t.Bay(T, "GBZNN") == BayId::Runway && t.desk.Next(T, "GBZNN") == Action::Vacated);
	t.Do(T, "GBZNN", Action::Vacated);
	CHECK(t.Bay(T, "GBZNN") == BayId::Vacated && t.Bay(G, "GBZNN") == BayId::TaxiIn);

	// And again.
	t.Of("GBZNN").ground = GroundState::Taxi;
	t.Tick();
	CHECK(t.Bay(T, "GBZNN") == BayId::TowerTaxi && t.desk.MarksOf("GBZNN").airborneAt.empty());
}

void TestSector()
{
	Table t("");
	Flight& flight = t.Add("BAW1", "EGLL", "KJFK");
	flight.fromOrigin = 60.0;
	flight.altitude = 24000;
	flight.groundSpeed = 440;
	flight.control = Control::Notified;
	flight.entryMinutes = 45;
	flight.exitFix = "DVR";
	flight.nextController = "LON_D_CTR";
	t.Tick();
	CHECK(t.Bay(C, "BAW1") == BayId::Hidden && t.desk.KindOf(C, flight) == Kind::Departure);
	t.Of("BAW1").entryMinutes = 12;
	t.Tick();
	CHECK(t.Bay(C, "BAW1") == BayId::AreaPending);
	t.Of("BAW1").control = Control::OfferedToMe;
	t.Tick();
	CHECK(t.Bay(C, "BAW1") == BayId::Offered && t.desk.Next(C, "BAW1") == Action::Assume);
	const std::vector<Action> offered = t.desk.Actions(C, "BAW1");
	CHECK(std::count(offered.begin(), offered.end(), Action::Refuse) == 1);
	t.Of("BAW1").control = Control::Mine;
	t.Tick();
	CHECK(t.Bay(C, "BAW1") == BayId::Accepted && t.desk.Groups(C, BayId::Accepted) == std::vector<std::string>{ "DVR" });
	t.Do(C, "BAW1", Action::Hold);
	CHECK(t.Bay(C, "BAW1") == BayId::AreaHold);
	t.Do(C, "BAW1", Action::LeaveHold);
	t.desk.Perform(C, "BAW1", Action::Handoff, "LON_D_CTR");
	CHECK(t.euroscope.Last("BAW1 handoff LON_D_CTR") && t.Bay(C, "BAW1") == BayId::Accepted);
	t.Of("BAW1").control = Control::OfferedByMe;
	t.Tick();
	CHECK(t.Bay(C, "BAW1") == BayId::Transferred);
	t.Of("BAW1").control = Control::Mine;		// not accepted, and taken back
	t.Tick();
	CHECK(t.Bay(C, "BAW1") == BayId::Accepted);
	t.Of("BAW1").control = Control::NotConcerned;
	t.Tick();
	CHECK(t.Bay(C, "BAW1") == BayId::Hidden);
}

void TestByHand()
{
	Table t;
	for (const char* callsign : { "AAA1", "BBB2", "CCC3" })
		t.Add(callsign, "EGCC", "EGPF").departureTime = "1210";
	t.Of("CCC3").departureTime = "1205";
	t.Tick();
	CHECK((t.desk.At(G).In(BayId::Pending) == std::vector<std::string>{ "CCC3", "AAA1", "BBB2" }));

	// The user's order stays, and moving to a bay sets the state it stands for.
	t.desk.Move(G, "BBB2", BayId::Pending, "CCC3");
	t.Tick();
	CHECK((t.desk.At(G).In(BayId::Pending) == std::vector<std::string>{ "BBB2", "CCC3", "AAA1" }));
	t.desk.Move(G, "AAA1", BayId::TaxiOut, "");
	CHECK(t.euroscope.Last("AAA1 ground 3") && t.Bay(T, "AAA1") == BayId::TowerTaxi);
	t.Echo("AAA1");
	t.Tick();
	CHECK(t.Bay(G, "AAA1") == BayId::TaxiOut);
	t.desk.Move(G, "AAA1", BayId::Cleared, "");
	CHECK(t.Bay(G, "AAA1") == BayId::Cleared && t.desk.Find("AAA1")->clearance && t.desk.Find("AAA1")->ground == GroundState::None);
	t.Echo("AAA1");
	t.Tick();
	CHECK(t.Bay(G, "AAA1") == BayId::Cleared && t.Bay(T, "AAA1") == BayId::Hidden);

	// Another controller changes the state in EuroScope, also backwards.
	t.Of("AAA1").ground = GroundState::Taxi;
	t.Tick();
	CHECK(t.Bay(G, "AAA1") == BayId::TaxiOut);
	t.Of("AAA1").ground = GroundState::Push;
	t.Tick();
	CHECK(t.Bay(G, "AAA1") == BayId::StartPush);

	// A strip that is ahead of its state is not pulled back when the state catches up a little.
	t.Of("AAA1").ground = GroundState::Taxi;
	t.Tick();
	t.Do(T, "AAA1", Action::HoldingPoint);
	t.Tick();
	CHECK(t.Bay(T, "AAA1") == BayId::Holding);
	t.desk.Move(T, "AAA1", BayId::Runway, "", "23R");
	CHECK(t.desk.MarksOf("AAA1").runway == "23R" && t.desk.GroupOf(T, BayId::Runway, "AAA1") == "23R");
	CHECK(t.desk.Find("AAA1")->ground == GroundState::Taxi);	// a runway clearance takes more than that
	t.Do(T, "AAA1", Action::TakeOff);
	t.Do(T, "AAA1", Action::CancelTakeOff);
	CHECK(t.Bay(T, "AAA1") == BayId::Runway && !t.desk.MarksOf("AAA1").takeOff && t.euroscope.Last("AAA1 ground 3"));

	// Removed, it only returns when something happens or the user wants it back.
	t.desk.Perform(G, "BBB2", Action::Remove);
	t.Tick();
	CHECK(t.Bay(G, "BBB2") == BayId::Hidden);
	CHECK(t.desk.Recover(G) && t.Bay(G, "BBB2") == BayId::Pending && !t.desk.Recover(G));
	t.Tick();
	CHECK(t.Bay(G, "BBB2") == BayId::Pending);
	t.desk.Perform(G, "CCC3", Action::Remove);
	t.Of("CCC3").clearance = true;
	t.Tick();
	CHECK(t.Bay(G, "CCC3") == BayId::Cleared);

	// Disconnected and back: the note is still there.
	t.desk.SetNote("CCC3", "slot 1230");
	const Flight kept = t.Of("CCC3");
	t.flights.erase(t.flights.begin() + 2);
	t.Tick(60);
	CHECK(t.Bay(G, "CCC3") == BayId::Hidden && t.desk.Find("CCC3") == nullptr);
	t.flights.push_back(kept);
	t.Tick(60);
	CHECK(t.Bay(G, "CCC3") == BayId::Cleared && t.desk.MarksOf("CCC3").note == "slot 1230");
	t.flights.pop_back();
	t.Tick(60);
	t.Tick(1200);
	CHECK(t.desk.MarksOf("CCC3").note.empty());
}

// The note and the scratch pad follow each other.
void TestPad()
{
	Table t;
	Flight& flight = t.Add("AAA1", "EGCC", "EHAM");
	const auto note = [&] { return t.desk.MarksOf("AAA1").note; };
	const auto pad = [&](const std::string& text) { flight.pad = text; t.Tick(); return note(); };
	CHECK(pad("/D1") == "D1" && pad("REQ LEVEL") == "REQ LEVEL" && t.euroscope.calls.empty());
	CHECK(pad("CLEA") == "REQ LEVEL" && pad("/ASP=/") == "REQ LEVEL" && pad("H090") == "REQ LEVEL" && pad("REQ LEVEL") == "REQ LEVEL" && pad("").empty());

	// Written on the strip. It stays there while the scratch pad has not changed yet, or never does.
	pad(".old");
	t.desk.SetNote("AAA1", " slot 12:36 ");
	CHECK(t.euroscope.Last("AAA1 note slot 12.36") && note() == "slot 12.36");
	t.Tick(60);
	CHECK(note() == "slot 12.36" && pad(".slot 12.36") == "slot 12.36" && pad(".508") == "508");
	t.desk.SetNote("AAA1", "a long note");
	CHECK(pad(".a long") == "a long note" && pad(".a") == "a");		// no room for all of it, and then changed
	t.desk.SetNote("AAA1", "");
	CHECK(t.euroscope.Last("AAA1 note ") && note().empty());
	t.Tick();
	CHECK(note().empty() && pad("").empty() && pad(".new") == "new");

	// Gone and back with an empty scratch pad, or with another text.
	const Flight kept = flight;
	t.flights.clear();
	t.Tick();
	t.flights.push_back(kept);
	t.flights[0].pad.clear();
	t.Tick();
	CHECK(note() == "new");
	t.flights[0].pad = ".other";
	t.Tick();
	CHECK(note() == "other");

	// EuroScope knows nothing about a strip written by hand.
	const std::size_t calls = t.euroscope.calls.size();
	t.desk.Write(T, "GBZNN BE76 circuits");
	t.desk.SetNote("GBZNN", "full stop");
	CHECK(t.euroscope.calls.size() == calls && t.desk.MarksOf("GBZNN").note == "full stop");
	t.desk.Write(T, "AAA1 slot");
	CHECK(t.euroscope.Last("AAA1 note SLOT"));

	CHECK(PadOf("LAM") == ".LAM" && PadOf("").empty() && NoteIn(".LAM") == "LAM" && NoteIn("/508") == "508" && NoteIn(PadOf("a/c slow")) == "a/c slow");
	for (const char* const code : { "STUP", "NOTC", "S250", "M75", "R1500", "/PRESHDG/", "GRP/S/508" })
		CHECK(IsPadCode(code) && NoteIn(code).empty() && !IsPadCode(PadOf(code)));
	CHECK(!IsPadCode("") && !IsPadCode("/D1") && !IsPadCode("HOLD") && !IsPadCode("H1"));
}

// Only with the option, and only where this controller clears it for take-off or has it vacate.
void TestClearNotes()
{
	for (const bool on : { false, true })
	{
		for (const Position position : { T, TG, E })
		{
			Table t;
			t.desk.SetClearsNotes(on);
			t.Add("OUT1", "EGCC", "EHAM").ground = GroundState::Taxi;
			t.AddInbound("INB1", 5.0);
			t.AddInbound("INB2", 6.0);
			for (Flight& flight : t.flights)
				flight.pad = ".D1";
			t.Tick();
			const auto note = [&](const char* callsign) { return t.desk.MarksOf(callsign).note; };
			const auto cleared = [&](const std::string& callsign)
			{
				const auto& calls = t.euroscope.calls;
				const bool sent = std::find(calls.begin(), calls.end(), callsign + " note ") != calls.end();
				if (sent)
					t.Of(callsign).pad.clear();
				t.Tick();
				return sent && note(callsign.c_str()).empty();
			};
			const auto kept = [&](const char* callsign) { return !cleared(callsign) && note(callsign) == "D1"; };

			t.Do(position, "OUT1", Action::HoldingPoint);
			t.Do(position, "OUT1", Action::LineUp);
			CHECK(kept("OUT1"));
			t.Do(position, "OUT1", Action::TakeOff);
			CHECK(on ? cleared("OUT1") : kept("OUT1"));

			t.Do(position, "INB1", Action::Land);
			CHECK(kept("INB1"));
			t.Do(position, "INB1", Action::Vacated);
			CHECK(on ? cleared("INB1") : kept("INB1"));
			t.desk.Move(position, "INB2", position == T ? BayId::Vacated : BayId::TaxiIn, std::string());
			CHECK(on ? cleared("INB2") : kept("INB2"));
		}
	}

	// Ground's own step comes later, when the note may be the stand.
	Table t;
	t.desk.SetClearsNotes(true);
	Flight& flight = t.AddInbound("INB1", 5.0);
	flight.pad = ".12";
	t.Tick();
	t.Do(G, "INB1", Action::TaxiIn);
	CHECK(t.desk.MarksOf("INB1").note == "12");

	// Nothing to clear, and a strip written by hand.
	t.Add("OUT1", "EGCC", "EHAM").ground = GroundState::Taxi;
	t.Tick();
	t.Do(T, "OUT1", Action::TakeOff);
	CHECK(std::find(t.euroscope.calls.begin(), t.euroscope.calls.end(), "OUT1 note ") == t.euroscope.calls.end());
	t.desk.Write(T, "GBZNN BE76 circuits");
	t.desk.Perform(T, "GBZNN", Action::TakeOff);
	CHECK(t.desk.MarksOf("GBZNN").takeOff && t.desk.MarksOf("GBZNN").note == "CIRCUITS");
}

void TestWritten()
{
	Table t;
	t.Tick();
	CHECK(t.desk.Write(T, "gbznn be76 circuits rwy 23r") && t.Bay(T, "GBZNN") == BayId::Circuit);
	CHECK(t.desk.Find("GBZNN")->type == "BE76" && t.desk.MarksOf("GBZNN").note == "CIRCUITS RWY 23R");
	CHECK(!t.desk.Write(T, "  ") && !t.desk.Write(T, "#1"));
	t.Tick(3600);
	CHECK(t.Bay(T, "GBZNN") == BayId::Circuit && t.desk.MarksOf("GBZNN").note == "CIRCUITS RWY 23R");
	t.desk.Perform(T, "GBZNN", Action::Land);
	t.Tick();
	CHECK(t.Bay(T, "GBZNN") == BayId::Runway);
	t.desk.Perform(T, "GBZNN", Action::Vacated);
	t.Tick();
	CHECK(t.Bay(T, "GBZNN") == BayId::Vacated && t.euroscope.calls.empty());	// EuroScope does not know it
	t.desk.Perform(T, "GBZNN", Action::Remove);
	t.Tick();
	CHECK(t.Bay(T, "GBZNN") == BayId::Hidden);

	// Information strips keep their place and their text.
	const std::string info = t.desk.AddInfo(T, BayId::Runway, "RUNWAY BLOCKED", InfoColour::Red);
	CHECK(info == "#1" && t.Bay(T, info) == BayId::Runway && t.desk.GroupOf(T, BayId::Runway, info) == "23R");
	t.desk.Move(T, info, BayId::Runway, "", "23L");
	t.Tick(3600);
	CHECK(t.desk.GroupOf(T, BayId::Runway, info) == "23L");
	t.desk.SetInfo(T, info, "WORK IN PROGRESS", InfoColour::Yellow);
	CHECK(t.desk.FindStrip(T, info)->text == "WORK IN PROGRESS");
	t.desk.Perform(T, info, Action::Remove);
	CHECK(t.desk.FindStrip(T, info) == nullptr);

	// Another controller sends a strip that would not be here by itself.
	Flight& flight = t.Add("RRR55", "EGPF", "EGLL");
	flight.fromOrigin = 100.0;
	flight.groundSpeed = 300;
	flight.altitude = 9000;
	CHECK(!t.desk.Wants("RRR55", "EGPF", "EGLL", Control::NotConcerned));
	t.desk.Bring(A, "RRR55");
	CHECK(t.desk.Wants("RRR55", "EGPF", "EGLL", Control::NotConcerned));
	t.Tick();
	CHECK(t.Bay(A, "RRR55") == BayId::Transits && t.desk.KindOf(A, flight) == Kind::Transit);
	t.desk.Perform(A, "RRR55", Action::Remove);
	t.Tick();
	CHECK(t.Bay(A, "RRR55") == BayId::Hidden && !t.desk.Wants("RRR55", "EGPF", "EGLL", Control::NotConcerned));

	// A departure still on the ground elsewhere is nothing to a tower, and on no board is it a circuit.
	Flight& away = t.Add("CPA238", "EGLL", "VHHH");
	const auto taken = [&] { std::string by; for (const Position each : { G, T, A, TG, TGA, E }) by += t.desk.Accepts(each, away) ? '1' : '0'; return by; };
	CHECK(taken() == "001011");
	t.desk.Bring(TGA, "CPA238");
	t.desk.Bring(E, "CPA238");
	t.Tick();
	CHECK(t.Bay(TGA, "CPA238") == BayId::Transits && t.Bay(E, "CPA238") == BayId::AreaPending && t.Bay(T, "CPA238") == BayId::Hidden);
	away.rules = 'V';
	CHECK(taken() == "111111");
	away.rules = 'I';
	away.groundSpeed = 250;
	away.fromOrigin = 10.0;
	CHECK(taken() == "001011");		// flying past, or handed to the next controller by mistake
	away.groundSpeed = 0;
	away.destination = "EGCC";
	CHECK(taken() == "111111");

	// EuroScope passes the strip with a handoff, before or after it offers the aircraft. It is there as long as that is.
	for (const bool before : { true, false })
	{
		Table h;
		Flight& offered = h.Add("EZY9ED", "EGPH", "EGBB");
		offered.groundSpeed = 400;
		offered.altitude = 20000;
		offered.fromOrigin = offered.toDestination = 150.0;
		h.Tick();
		if (before)
			offered.control = Control::OfferedToMe;
		h.desk.Passed(C, "EZY9ED");
		h.Tick();
		offered.control = Control::OfferedToMe;
		h.Tick();
		CHECK(h.Bay(C, "EZY9ED") == BayId::Offered && h.Bay(T, "EZY9ED") == BayId::Hidden);
		offered.control = Control::NotConcerned;
		h.Tick();
		CHECK(h.Bay(C, "EZY9ED") == BayId::Hidden);
		offered.control = Control::Mine;
		h.Tick();
		CHECK(h.Bay(C, "EZY9ED") == BayId::Accepted && h.Bay(T, "EZY9ED") == BayId::Hidden);

		// One that was sent by hand stays, also when a handoff follows much later.
		h.Add("BAW7ED", "EGPH", "EGBB").groundSpeed = 400;
		h.desk.Passed(C, "BAW7ED");
		h.Tick(20);
		CHECK(h.Bay(C, "BAW7ED") == BayId::AreaPending);
		h.Of("BAW7ED").control = Control::OfferedToMe;
		h.Tick();
		h.Of("BAW7ED").control = Control::NotConcerned;
		h.Tick();
		CHECK(h.Bay(C, "BAW7ED") != BayId::Hidden);
	}

	// Written by hand it is there all the same.
	away.destination = "VHHH";
	CHECK(t.desk.Write(T, "CPA238") && t.Bay(T, "CPA238") != BayId::Hidden);
}

// The printer makes a strip once for each aircraft that is new to the controller.
void TestPrinted()
{
	Table t;
	const auto printed = [&](Position position) { return t.desk.At(position).printed; };
	t.Add("AAA1", "EGCC", "EGPF");
	t.Tick();
	CHECK(t.Bay(G, "AAA1") != BayId::Hidden && printed(G) == 0);		// it was there when the controller came
	t.Add("BBB2", "EGCC", "EGPF");
	t.Add("CCC3", "EGCC", "EGPF");
	t.Tick();
	CHECK(printed(G) == 2);
	t.Tick();
	CHECK(printed(G) == 2);
	t.desk.Perform(G, "BBB2", Action::Remove);
	CHECK(t.desk.Recover(G) && t.Bay(G, "BBB2") != BayId::Hidden && printed(G) == 2);
	const std::vector<std::string> airports = t.desk.Airports();
	t.desk.SetAirports({ "EGPF" });
	t.Tick();
	t.desk.SetAirports(airports);
	t.Tick();
	CHECK(t.Bay(G, "AAA1") != BayId::Hidden && printed(G) == 2);

	// One that another controller passes is new as well, but not twice.
	t.Add("DDD4", "EGCC", "EGPF");
	t.desk.Passed(G, "DDD4");
	t.Tick();
	t.desk.Passed(G, "DDD4");
	t.Tick();
	CHECK(printed(G) == 3);
}

void TestInkAndMarkers()
{
	Table t;
	t.Add("AAA1", "EGCC", "EGPF");
	t.Tick();
	CHECK(!t.desk.FindStrip(G, "AAA1")->fresh);		// everything was there when the controller came
	t.Add("BBB2", "EGCC", "EGPF");
	t.Tick();
	CHECK(t.desk.FindStrip(G, "BBB2")->fresh && !t.desk.FindStrip(G, "AAA1")->fresh);
	t.Tick(40);
	CHECK(!t.desk.FindStrip(G, "BBB2")->fresh);

	t.desk.AddInk(G, "AAA1", { { 0.1f, 0.1f }, { 0.2f, 0.2f } });
	t.desk.AddInk(G, "AAA1", { { 0.8f, 0.1f }, { 0.9f, 0.2f } });
	t.desk.AddInk(G, "AAA1", { { 0.8f, 0.1f } });
	CHECK(t.desk.FindStrip(G, "AAA1")->ink.size() == 2);
	CHECK(!t.desk.EraseInk(G, "AAA1", { 0.5f, 0.5f }, 0.05f, 0.1f));
	CHECK(t.desk.EraseInk(G, "AAA1", { 0.21f, 0.15f }, 0.05f, 0.1f) && t.desk.FindStrip(G, "AAA1")->ink.size() == 1);
	t.desk.Cock(G, "AAA1");
	t.desk.Perform(G, "AAA1", Action::Clear);
	CHECK(t.desk.FindStrip(G, "AAA1")->cocked && t.desk.FindStrip(G, "AAA1")->ink.size() == 1);
	t.desk.ClearInk(G, "AAA1");
	CHECK(t.desk.FindStrip(G, "AAA1")->ink.empty());
}

void TestSeveralAirports()
{
	Table t;
	t.desk.SetAirports({ "EGCC", "EGGP" });
	CHECK((t.desk.RunwayNames() == std::vector<std::string>{ "EGCC 23R", "EGCC 23L", "EGGP 27" }));
	Flight& flight = t.Add("EZY1", "EGGP", "EGPF");
	flight.departureRunway = "27";
	t.Tick();
	CHECK(t.desk.RunwayOf(T, flight) == "EGGP 27");
	t.Add("EZY2", "EGCC", "EGGP");		// from one of them to the other
	t.Tick();
	CHECK(t.desk.KindOf(G, *t.desk.Find("EZY2")) == Kind::Departure);
	t.Of("EZY2").fromOrigin = 20.0;
	t.Of("EZY2").toDestination = 5.0;
	t.Of("EZY2").groundSpeed = 160;
	t.Tick();
	CHECK(t.desk.KindOf(G, *t.desk.Find("EZY2")) == Kind::Arrival && t.Bay(T, "EZY2") == BayId::Final);
	t.desk.SetAirports({ "EGCC" });
	t.Tick();
	CHECK(t.Bay(T, "EZY2") != BayId::Final);
	CHECK((t.desk.RunwayNames() == std::vector<std::string>{ "23R", "23L" }));
}

void TestLevels()
{
	const int ta = 6000;
	CHECK(LevelText(0, ta).empty() && LevelText(1, ta) == "ILS" && LevelText(2, ta) == "VIS" && LevelText(3, ta) == "RNP" && LevelText(4, ta) == "VOR" && LevelText(5, ta) == "NDB");
	CHECK(LevelText(4000, ta) == "A40" && LevelText(6000, ta) == "A60" && LevelText(7000, ta) == "070" && LevelText(35000, ta) == "350");
	const auto parse = [&](const char* text) { int feet = -1; return ParseLevel(text, ta, feet) ? feet : -1; };
	const auto mach = [](const char* text, bool plain) { int hundredths = -1; return ParseMach(text, plain, hundredths) ? hundredths : -1; };
	CHECK(mach("78", true) == 78 && mach("M78", false) == 78 && mach("m.8", false) == 80 && mach("0.78", false) == 78 && mach(".78", true) == 78 && mach("1.02", false) == 102 && mach("M2.0", false) == 200);
	CHECK(mach("250", false) == -1 && mach("78", false) == -1 && mach("780", true) == -1 && mach("0", true) == -1 && mach("", true) == -1 && mach("M", false) == -1 && mach(".", true) == -1 && mach("MIRSI", true) == -1 && mach("10.5", true) == -1);
	CHECK(MachText(78) == "M78" && MachText(0).empty());
	CHECK(parse("80") == 8000 && parse("FL080") == 8000 && parse("fl 80") == 8000 && parse("350") == 35000);
	CHECK(parse("A40") == 4000 && parse("a4") == 4000 && parse("4000") == 4000 && parse("A2500") == 2500);
	CHECK(parse("ils") == 1 && parse("VIS") == 2 && parse("rnp") == 3 && parse("VOR") == 4 && parse("NDB") == 5 && parse("0") == 0);
	CHECK(parse("") == -1 && parse("A") == -1 && parse("FL") == -1 && parse("BIG") == -1 && parse("-80") == -1 && parse("99999") == -1 && parse("123456") == -1);
}

void TestBoxes()
{
	Table t;
	Flight& flight = t.AddInbound("SHT4C", 9.4);
	flight.squawk = "4601";
	flight.squawking = "4601";
	flight.cleared = 2000;
	flight.altitude = 3100;
	flight.star = "MIRSI1B";
	t.Tick();
	const auto text = [&](Position position, BoxId box) { return Fill(t.desk, position, *t.desk.Find("SHT4C"), box); };
	CHECK(text(T, BoxId::Squawk).tick && text(T, BoxId::Squawk).text == "4601");
	CHECK(text(A, BoxId::Cleared).text == "A20" && text(A, BoxId::Cleared).arrow == -1 && text(A, BoxId::Level).text == "A31");
	CHECK(text(T, BoxId::Distance).text == "9.4 NM" && text(T, BoxId::Arrival).text == "1203" && text(T, BoxId::Sequence).text == "1");
	CHECK(text(A, BoxId::Heading).text == "HDG" && text(A, BoxId::Heading).tone == Tone::Label);
	CHECK(text(T, BoxId::Runway).text == "23R" && text(T, BoxId::Type).text == "A320/M" && text(T, BoxId::Next).text == "LAND");
	t.Of("SHT4C").squawking = "7000";
	t.Tick();
	CHECK(!text(T, BoxId::Squawk).tick && text(T, BoxId::Squawk).tone == Tone::Alert);
	t.Of("SHT4C").squawking = "7700";
	t.Tick();
	CHECK(text(T, BoxId::Squawk).text == "7700" && text(T, BoxId::Squawk).tone == Tone::Alert);
	t.desk.SetDirect("SHT4C", "MIRSI");
	CHECK(text(A, BoxId::Heading).text == "MIRSI");
	t.desk.SetHeading("SHT4C", 45);
	CHECK(text(A, BoxId::Heading).text == "045");
	t.desk.SetLevel("SHT4C", kClearedIls);
	CHECK(text(A, BoxId::Cleared).text == "ILS" && text(A, BoxId::Cleared).tone == Tone::Good && text(A, BoxId::Cleared).arrow == 0);

	// EuroScope only has the ILS and the visual approach, so the others are an ILS approach there.
	t.Of("SHT4C").cleared = kClearedIls;
	for (const int approach : { kClearedRnp, kClearedVor, kClearedNdb })
	{
		t.euroscope.calls.clear();
		t.desk.SetLevel("SHT4C", approach);
		CHECK(t.euroscope.calls.size() == 1 && t.euroscope.calls[0] == "SHT4C level 1");
		for (int i = 0; i < 60; ++i)
			t.Tick();
		CHECK(text(A, BoxId::Cleared).text == LevelText(approach, 6000) && text(A, BoxId::Cleared).tone == Tone::Good && text(A, BoxId::Cleared).arrow == 0);
		CHECK(t.Bay(A, "SHT4C") == BayId::FinalApproach);
	}
	t.desk.SetLevel("SHT4C", kClearedIls);
	t.Tick();
	CHECK(text(A, BoxId::Cleared).text == "ILS");
	t.desk.SetLevel("SHT4C", kClearedRnp);
	t.Tick();
	t.Of("SHT4C").cleared = 3000;		// another controller cancels it
	for (int i = 0; i < 60; ++i)
		t.Tick();
	CHECK(text(A, BoxId::Cleared).text == "A30");
	t.Of("SHT4C").cleared = kClearedIls;
	t.Tick();
	CHECK(text(A, BoxId::Cleared).text == "ILS");

	for (int position = 0; position < kPositions; ++position)
	{
		for (const Kind kind : { Kind::Departure, Kind::Arrival, Kind::Local, Kind::Transit })
		{
			const std::vector<Cell>& cells = CellsOf(static_cast<Position>(position), kind);
			int callsigns = 0, next = 0;
			for (const Cell& cell : cells)
			{
				callsigns += cell.top == BoxId::Callsign && cell.rank == 0;
				next += cell.top == BoxId::Next && cell.rank == 0;
			}
			CHECK(callsigns == 1 && next == 1 && cells.back().top == BoxId::Next);
		}
	}
}

// The forms that strips of paper are printed on.
void TestPaper()
{
	const auto holds = [](Position role, Kind kind, BoxId box)
	{
		for (const Panel& panel : FormOf(role, kind))
			for (const Slot& slot : panel.slots)
				if (BoxIn(slot, CellsOf(role, kind)) == box)
					return true;
		return false;
	};
	for (const Position role : { G, T, A, C })
		for (const Kind kind : { Kind::Departure, Kind::Arrival, Kind::Local, Kind::Transit })
		{
			// Whatever can be changed or is worked out on an electronic strip has a place on paper. The
			// time of the last step is that of the departure or the arrival.
			for (const Cell& cell : CellsOf(role, kind))
				for (const BoxId box : { cell.top, cell.bottom })
					CHECK(box == BoxId::None || box == BoxId::StateTime || holds(role, kind, box));
			CHECK(FormOf(role, kind).back().slots.front().box == BoxId::Next);
			for (const Panel& panel : FormOf(role, kind))
				for (const Slot& slot : panel.slots)
					CHECK(slot.left >= 0 && slot.top >= 0 && slot.right <= 100 && slot.bottom <= 101 && slot.left < slot.right && slot.top < slot.bottom);
		}
	CHECK(!holds(T, Kind::Arrival, BoxId::Cleared) && !holds(G, Kind::Departure, BoxId::Service) && holds(A, Kind::Departure, BoxId::Level));

	Table t;
	Flight& flight = t.AddInbound("SHT4C", 9.4);
	flight.star = "MIRSI1B";
	flight.cruise = 18000;
	flight.trueAirspeed = 270;
	flight.enroute = 95;
	t.Add("DEP1", "EGCC", "EGPF").ground = GroundState::Taxi;
	t.Tick();
	const auto text = [&](BoxId box) { return FillPaper(t.desk, T, *t.desk.Find("SHT4C"), box).text; };
	CHECK(text(BoxId::Type) == "A320 /M" && text(BoxId::Rules) == "IFR" && text(BoxId::Cruise) == "F180" && text(BoxId::Star) == "MIRSI");
	CHECK(text(BoxId::Airspeed) == "N0270" && text(BoxId::Enroute) == "0135" && text(BoxId::Distance) == "9.4nm");
	t.Of("SHT4C").rules = 'V';
	t.Of("SHT4C").cruise = t.Of("SHT4C").trueAirspeed = t.Of("SHT4C").enroute = 0;
	t.Tick();
	CHECK(text(BoxId::Rules) == "VFR" && text(BoxId::Cruise).empty() && text(BoxId::Airspeed).empty() && text(BoxId::Enroute).empty());

	// Nothing overlaps or leaves the strip, and the button and the callsign are always there.
	t.desk.SetNote("DEP1", "slot 1236");
	Painter painter;
	const HDC dc = CreateCompatibleDC(nullptr);
	for (const Size size : { Size::Small, Size::Medium, Size::Large })
		for (const Position position : { G, T, A, TGA })
			for (int width = 120; width < 1400; width += 40)
			{
				const Scene scene = Arrange(t.desk, position, { 0, 0, width, 900 }, size, {}, {}, 1, Look::Paper);
				for (const BayArea& bay : scene.bays)
					for (const StripArea& strip : bay.strips)
					{
						const RECT inner = InnerOf(strip.area, MetricsOf(size, Look::Paper));
						bool callsign = false, note = false;
						for (std::size_t i = 0; i < strip.boxes.size(); ++i)
						{
							const RECT& box = strip.boxes[i].area;
							callsign = callsign || strip.boxes[i].id == BoxId::Callsign;
							note = note || strip.boxes[i].id == BoxId::Note;
							CHECK(box.left >= inner.left && box.right <= inner.right && box.top >= inner.top && box.bottom <= inner.bottom + 1);
							for (std::size_t j = 0; j < i; ++j)
							{
								// Lines of print may be a little closer than the height of their boxes.
								RECT common;
								CHECK(!IntersectRect(&common, &box, &strip.boxes[j].area) || common.bottom - common.top <= 3);
							}
						}
						for (const RECT& line : strip.lines)
							CHECK(line.left >= inner.left && line.right <= inner.right && line.top >= inner.top && line.bottom <= inner.bottom);
						CHECK(callsign && strip.boxes.back().id == BoxId::Next && (strip.id != "DEP1" || width < 340 || note));
						CHECK((width < 340 || strip.lines.empty() == (size == Size::Small)));

						// A level in handwriting is never cut off, also with the arrow beside it.
						if (width < 340 || size == Size::Small)
							continue;
						const int arrow = MetricsOf(size).text * 7 / 10 * 7 / 10 + 2;
						for (const BoxArea& box : strip.boxes)
							if (box.id == BoxId::Cleared)
								for (const char* const level : { "A50", "A80", "080", "240" })
									CHECK(painter.Fits(dc, size, Painter::Font::PenText, level, box.area.right - box.area.left - 4 - arrow));
					}
			}
	DeleteDC(dc);
}

// The type of service, on the strips of radar and of those who only pass.
void TestService()
{
	for (int position = 0; position < kPositions; ++position)
		for (const Kind kind : { Kind::Departure, Kind::Arrival, Kind::Local, Kind::Transit })
		{
			const Position role = static_cast<Position>(position);
			const bool airport = role == G || role == T;
			if (!IsCombined(role))		// a bay of a combined board has the strips of one of the others
				CHECK(HasBox(CellsOf(role, kind), BoxId::Service) == (!airport || kind == Kind::Transit || (kind == Kind::Local && role == T)));
		}

	Table t;
	t.AddInbound("SHT4C", 25.0).control = Control::Mine;
	t.Tick();
	const auto box = [&] { return Fill(t.desk, A, *t.desk.Find("SHT4C"), BoxId::Service); };
	CHECK(box().text == "FIS" && box().tone == Tone::Label && t.desk.Served().empty() && IsEditable(BoxId::Service));
	CHECK(!t.desk.SetService("SHT4C", "XS") && !t.desk.SetService("SHT4C", "ds") && !t.desk.SetService("", "DS") && t.desk.Served().empty());

	// In a narrow strip it takes the room of others only when there is something in it.
	const auto shown = [&](int width, Size size)
	{
		const Scene scene = Arrange(t.desk, A, { 0, 0, width, 700 }, size, {}, {}, 1);
		const std::vector<BoxArea>& boxes = scene.Find("SHT4C")->boxes;
		return std::any_of(boxes.begin(), boxes.end(), [](const BoxArea& each) { return each.id == BoxId::Service; });
	};
	CHECK(shown(700, Size::Medium) && !shown(340, Size::Medium) && !shown(300, Size::Small));
	for (const Service& service : kServices)
	{
		CHECK(t.desk.SetService("SHT4C", service.code) && box().text == service.code && box().tone == Tone::Plain);
		CHECK(shown(700, Size::Medium) && shown(340, Size::Medium) && shown(300, Size::Small) && shown(430, Size::Large));
	}
	CHECK(t.desk.SetService("SHT4C", "") && box().text == "FIS" && t.euroscope.calls.empty());

	// One without a strip is remembered as long as EuroScope knows it, and a while after that.
	CHECK(t.desk.SetService("AFR12", "DS") && t.desk.Served() == std::vector<std::string>{ "AFR12" });
	for (int minutes = 0; minutes < 40; minutes += 5)
	{
		t.desk.StillHere("AFR12");
		t.Tick(300);
	}
	CHECK(t.desk.MarksOf("AFR12").service == "DS");
	t.Tick(300);
	CHECK(t.desk.MarksOf("AFR12").service == "DS");
	t.Tick(400);
	CHECK(t.desk.MarksOf("AFR12").service.empty() && t.desk.Served().empty());
	t.desk.StillHere("NOBODY");
	CHECK(t.desk.MarksOf("NOBODY").seen == 0);
}

// The QNH that has been read back, on all strips.
void TestQnh()
{
	for (int position = 0; position < kPositions; ++position)
		for (const Kind kind : { Kind::Departure, Kind::Arrival, Kind::Local, Kind::Transit })
			if (!IsCombined(static_cast<Position>(position)))
				CHECK(HasBox(CellsOf(static_cast<Position>(position), kind), BoxId::Qnh));

	Table t;
	t.desk.SetAirports({ "EGCC", "EGGP" });
	t.Add("DEP1", "EGCC", "EHAM").ground = GroundState::Taxi;
	t.Add("DEP2", "EGGP", "EHAM").ground = GroundState::Taxi;
	t.AddInbound("ARR1", 25.0).control = Control::Mine;
	Flight& through = t.AddInbound("THRU", 25.0);
	through.destination = "EGPF";
	through.control = Control::Mine;
	t.Tick();
	const auto now = [&](const char* callsign) { return t.desk.QnhFor(A, *t.desk.Find(callsign)); };
	const auto box = [&](const char* callsign) { return Fill(t.desk, A, *t.desk.Find(callsign), BoxId::Qnh); };
	CHECK(now("DEP1").empty() && now("THRU").empty() && box("DEP1").text == "QNH" && box("DEP1").tone == Tone::Label && IsEditable(BoxId::Qnh));
	t.desk.SetPressure("EGGP", "Q1009");
	CHECK(now("DEP1").empty() && now("ARR1").empty() && now("DEP2") == "1009" && now("THRU") == "1009");
	t.desk.SetPressure("EGCC", "Q1013");
	CHECK(now("DEP1") == "1013" && now("ARR1") == "1013" && now("DEP2") == "1009" && now("THRU") == "1013");

	// Only one that was read back can be out of date, and only until the new one is.
	t.desk.SetQnh("DEP1", "1013");
	CHECK(box("DEP1").text == "1013" && box("DEP1").tone == Tone::Plain && box("ARR1").tone == Tone::Label);
	t.desk.SetPressure("EGGP", "Q1010");
	CHECK(box("DEP1").tone == Tone::Plain);
	t.desk.SetPressure("EGCC", "Q1012");
	CHECK(box("DEP1").text == "1013" && box("DEP1").tone == Tone::Caution && box("ARR1").tone == Tone::Label);
	t.desk.SetQnh("DEP1", "1012");
	CHECK(box("DEP1").text == "1012" && box("DEP1").tone == Tone::Plain && t.euroscope.calls.empty());

	// One that is out of date is seen however narrow the strip is, unless it is a single line of radar.
	const auto shown = [&](int width, bool paper)
	{
		const Scene scene = Arrange(t.desk, A, { 0, 0, width, 900 }, Size::Medium, {}, {}, 1, paper ? Look::Paper : Look::Digital);
		const std::vector<BoxArea>& boxes = scene.Find("ARR1")->boxes;
		return std::any_of(boxes.begin(), boxes.end(), [](const BoxArea& each) { return each.id == BoxId::Qnh; });
	};
	CHECK(shown(700, false) && shown(700, true) && !shown(300, false) && !shown(300, true));
	t.desk.SetQnh("ARR1", "1015");
	CHECK(shown(700, false) && shown(700, true) && shown(340, false) && shown(340, true));

	// There is room for all of it in handwriting.
	Painter painter;
	const HDC dc = CreateCompatibleDC(nullptr);
	for (const Size size : { Size::Medium, Size::Large })
		for (const Position position : { G, T, A, C, E })
			for (int width = size == Size::Large ? 500 : 380; width < 1400; width += 20)
			{
				const Scene scene = Arrange(t.desk, position, { 0, 0, width, 900 }, size, {}, {}, 1, Look::Paper);
				for (const BayArea& bay : scene.bays)
					for (const StripArea& strip : bay.strips)
						for (const BoxArea& each : strip.boxes)
							if (each.id == BoxId::Qnh)
								CHECK(painter.Fits(dc, size, Painter::Font::PenText, "1028", each.area.right - each.area.left - (each.place == Place::Left ? 6 : 4)));
			}
	DeleteDC(dc);

	// Ground in three columns has the level as well.
	const Scene ground = Arrange(t.desk, G, { 0, 0, 1200, 600 }, Size::Medium, {}, {});
	int both = 0;
	for (const BoxArea& each : ground.Find("DEP1")->boxes)
		both += each.id == BoxId::Qnh || each.id == BoxId::Cleared;
	CHECK(ground.columns == 3 && both == 2);
}

// Beside the squawk of a departure once it is cleared, whatever its transponder does.
void TestClearedTick()
{
	Table t;
	Flight& flight = t.Add("DEP1", "EGCC", "EHAM");
	flight.squawk = flight.squawking = "4601";
	t.Tick();
	const auto box = [&](Position position) { return Fill(t.desk, position, *t.desk.Find("DEP1"), BoxId::Squawk); };
	CHECK(!box(G).tick && box(G).tone == Tone::Plain);
	t.Of("DEP1").squawking = "2000";
	t.Do(G, "DEP1", Action::Clear);
	for (const Position position : { G, T, A, E, TG, TGA })
		CHECK(box(position).tick && box(position).text == "4601" && box(position).tone == Tone::Plain);
	t.Of("DEP1").radar = false;
	t.Tick();
	CHECK(box(G).tick);
	t.Do(G, "DEP1", Action::CancelClearance);
	CHECK(!box(G).tick);

	// In the air another code is still red, and there is nothing to tick without a code.
	t.Of("DEP1").radar = t.Of("DEP1").clearance = true;
	t.Of("DEP1").groundSpeed = 160;
	t.Tick();
	CHECK(!box(T).tick && box(T).tone == Tone::Alert);
	t.Of("DEP1").squawk.clear();
	t.Tick();
	CHECK(!box(T).tick && box(T).tone == Tone::Label);
}

// Where a departure has a box for its release, and that it takes nothing but the place of the heading.
void TestRelease()
{
	Table t;
	t.Add("DEP1", "EGCC", "EGPF").ground = GroundState::Taxi;
	t.Add("CCT1", "EGCC", "EGCC").ground = GroundState::Taxi;
	t.AddInbound("ARR1", 6.0);
	t.Tick();
	const auto shows = [&](Position position, const char* callsign, BoxId box, bool paper = false, int width = 1200)
	{
		const Scene scene = Arrange(t.desk, position, { 0, 0, width, 900 }, Size::Medium, {}, {}, 0, paper ? Look::Paper : Look::Digital);
		const StripArea* const strip = scene.Find(callsign);
		return strip != nullptr && std::any_of(strip->boxes.begin(), strip->boxes.end(), [&](const BoxArea& each) { return each.id == box; });
	};
	CHECK(!shows(T, "DEP1", BoxId::Release) && shows(T, "DEP1", BoxId::Heading) && !t.desk.HasReleaseBox(T, "DEP1"));
	t.desk.SetReleases(true);
	for (const Position position : { T, A, TG, TGA, E })
	{
		CHECK(shows(position, "DEP1", BoxId::Release) && !shows(position, "DEP1", BoxId::Heading));
		CHECK(!shows(position, "DEP1", BoxId::Release, true) && !shows(position, "ARR1", BoxId::Release) && !shows(position, "CCT1", BoxId::Release));
	}
	CHECK(!shows(G, "DEP1", BoxId::Release) && !shows(C, "DEP1", BoxId::Release));
	CHECK(Fill(t.desk, T, *t.desk.Find("DEP1"), BoxId::Release).text == "REL" && IsEditable(BoxId::Release));

	// The server goes before what was set by hand.
	const auto tone = [&] { return Fill(t.desk, T, *t.desk.Find("DEP1"), BoxId::Release).tone; };
	t.desk.SetReleased("DEP1", Released::Yes);
	CHECK(tone() == Tone::Good);
	for (const auto& each : std::map<Released, Tone>{ { Released::Asked, Tone::Plain }, { Released::Wanted, Tone::Caution }, { Released::Later, Tone::Caution }, { Released::Refused, Tone::Alert } })
	{
		t.desk.SetReleaseStates({ { "DEP1", each.first } });
		CHECK(tone() == each.second && Fill(t.desk, T, *t.desk.Find("DEP1"), BoxId::Release).pressed);
	}
	t.desk.SetReleaseStates({});
	t.desk.SetReleased("DEP1", Released::No);

	t.Do(T, "DEP1", Action::LineUp);
	CHECK(t.Bay(T, "DEP1") == BayId::Runway && shows(T, "DEP1", BoxId::Release));
	t.Do(T, "DEP1", Action::TakeOff);
	CHECK(!shows(T, "DEP1", BoxId::Release) && shows(T, "DEP1", BoxId::Heading));
}

void TestShare()
{
	CHECK((Share(100, { 1, 1 }, { 10, 10 }) == std::vector<int>{ 50, 50 }));
	CHECK((Share(100, { 1, 1 }, { 80, 10 }) == std::vector<int>{ 80, 20 }));		// takes from who has room
	CHECK((Share(100, { 1, 1 }, { 200, 10 }) == std::vector<int>{ 90, 10 }));
	CHECK((Share(100, { 3, 1 }, { 200, 200 }) == std::vector<int>{ 75, 25 }));
	CHECK((Share(100, { 0, 1 }, { 20, 10 }) == std::vector<int>{ 20, 80 }));
	CHECK((Share(100, { 0, 0 }, { 20, 20 }) == std::vector<int>{ 20, 20 }));
	const std::vector<int> odd = Share(101, { 1, 1, 1 }, { 0, 0, 0 });
	CHECK(odd[0] + odd[1] + odd[2] == 101);
}

void TestScene()
{
	Table t;
	for (int i = 0; i < 12; ++i)
	{
		Flight& flight = t.Add("DEP" + std::to_string(i), "EGCC", "EGPF");
		flight.ground = i < 6 ? GroundState::Taxi : GroundState::Depart;
	}
	for (int i = 0; i < 5; ++i)
		t.AddInbound("ARR" + std::to_string(i), 4.0 + i);
	t.Tick();
	t.desk.Cock(T, "DEP1");

	// Whatever the size of the window, nothing overlaps or leaves its bay.
	for (const Size size : { Size::Small, Size::Medium, Size::Large })
	{
		for (const int width : { 200, 430, 700, 1000, 1920, 3440 })
		{
			for (const int height : { 120, 400, 700, 1040 })
			{
				for (int p = 0; p < kPositions * (kMostColumns + 1); ++p)
				{
					const Position position = static_cast<Position>(p % kPositions);
					const int chosen = p / kPositions;
					const RECT area = { 10, 20, 10 + width, 20 + height };
					const Scene scene = Arrange(t.desk, position, area, size, {}, {}, chosen);
					CHECK(scene.bays.size() == (scene.columns == 1 && IsCombined(position) ? 5 : BaysOf(position).size()));
					CHECK(chosen == 0 || scene.columns == std::min(chosen, ColumnsOf(position)));
					std::vector<long> columns(static_cast<std::size_t>(scene.columns), 0);
					for (const BayArea& bay : scene.bays)
					{
						CHECK(bay.area.left >= area.left && bay.area.right <= area.right && bay.area.top >= area.top && bay.area.bottom <= area.bottom);
						CHECK(bay.area.bottom >= bay.area.top && bay.body.bottom >= bay.body.top);
						for (std::size_t i = 0; i < bay.strips.size(); ++i)
						{
							const StripArea& strip = bay.strips[i];
							CHECK(strip.area.left >= bay.body.left && strip.area.right <= bay.body.right);
							for (std::size_t j = 0; j < i; ++j)
							{
								RECT common;
								CHECK(!IntersectRect(&common, &strip.area, &bay.strips[j].area));
							}
							LONG x = 0;
							for (const BoxArea& box : strip.boxes)
							{
								CHECK(box.area.left >= strip.area.left && box.area.right <= strip.area.right && box.area.right > box.area.left);
								CHECK(box.area.left >= x || box.area.top > strip.area.top + 4);
								x = box.area.right;
							}
							CHECK(!strip.boxes.empty() && strip.boxes.back().id == BoxId::Next);
						}
					}
				}
			}
		}
	}

	// Everybody fits, so everybody is there to be seen.
	const RECT area = { 0, 0, 1200, 900 };
	Scene scene = Arrange(t.desk, T, area, Size::Medium, {}, {});
	CHECK(scene.columns == 3);
	for (const BayArea& bay : scene.bays)
		for (const StripArea& strip : bay.strips)
			CHECK(strip.area.top >= bay.body.top && strip.area.bottom <= bay.body.bottom);
	const auto bay = [&](BayId id) -> const BayArea& { return *std::find_if(scene.bays.begin(), scene.bays.end(), [&](const BayArea& area) { return area.bay->id == id; }); };

	// The next to land is right above the runway and the next to go right below it.
	CHECK(bay(BayId::Final).strips.front().id == "ARR0" && bay(BayId::Final).strips.front().area.top > bay(BayId::Final).strips.back().area.top);
	CHECK(bay(BayId::Final).area.bottom <= bay(BayId::Runway).area.top && bay(BayId::Runway).area.bottom <= bay(BayId::Holding).area.top);
	CHECK(bay(BayId::Runway).groups.size() == 2 && bay(BayId::Runway).groups[0].name == "23R" && bay(BayId::Runway).strips.size() == 6);
	CHECK(bay(BayId::Runway).strips.front().area.top > bay(BayId::Runway).groups[1].area.top);		// all depart from 23L

	const StripArea* const strip = scene.Find("DEP1");
	const POINT middle = { (strip->area.left + strip->area.right) / 2, (strip->area.top + strip->area.bottom) / 2 };
	CHECK(scene.StripAt(middle) == strip && scene.Find("nobody") == nullptr);
	CHECK(strip->area.left > scene.Find("DEP2")->area.left);
	const POINT callsign = { strip->boxes[2].area.left + 5, strip->boxes[2].area.top + 2 };
	CHECK(BoxAt(*strip, callsign) != BoxId::None);

	// A note is never left out for want of room.
	const auto noted = [&](const Scene& where) { const StripArea* const found = where.Find("DEP2"); return std::any_of(found->boxes.begin(), found->boxes.end(), [](const BoxArea& box) { return box.id == BoxId::Note; }); };
	const RECT slim = { 0, 0, 330, 900 };
	CHECK(!noted(Arrange(t.desk, T, slim, Size::Medium, {}, {})));
	t.desk.SetNote("DEP2", "slot");
	CHECK(noted(Arrange(t.desk, T, slim, Size::Medium, {}, {})));
	t.desk.SetNote("DEP2", "");

	// Dropping.
	const RECT first = scene.Find("DEP0")->area;
	Target target = TargetAt(scene, t.desk, T, { first.left + 20, first.bottom - 2 }, "DEP3");
	CHECK(target.valid && target.bay == BayId::TowerTaxi && target.before == "DEP0");
	target = TargetAt(scene, t.desk, T, { first.left + 20, first.top + 2 }, "DEP3");
	CHECK(target.before == "DEP1");
	target = TargetAt(scene, t.desk, T, { first.left + 20, bay(BayId::TowerTaxi).body.top + 1 }, "DEP3");
	CHECK(target.valid && target.before.empty());
	const RECT designator = bay(BayId::Runway).groups[0].area;
	target = TargetAt(scene, t.desk, T, { designator.left + 20, designator.bottom - 3 }, "DEP3");
	CHECK(target.bay == BayId::Runway && target.group == "23R" && target.before.empty());
	target = TargetAt(scene, t.desk, T, { designator.left + 20, bay(BayId::Runway).strips[0].area.top + 2 }, "DEP3");
	CHECK(target.group == "23L" && target.before == bay(BayId::Runway).strips[0].id);
	CHECK(!TargetAt(scene, t.desk, T, { -5, -5 }, "DEP3").valid);

	// Along the bottom of a wide screen every bay has a column.
	const RECT along = { 0, 0, 3440, 360 };
	scene = Arrange(t.desk, T, along, Size::Medium, {}, {});
	CHECK(scene.columns == 9 && std::all_of(scene.bays.begin(), scene.bays.end(), [](const BayArea& each) { return each.area.bottom == 360; }));
	CHECK(Arrange(t.desk, T, { 0, 0, 1920, 1040 }, Size::Medium, {}, {}).columns == 3);

	// One column stays one column, with every bay under the one before it.
	for (const RECT& each : { along, area, RECT{ 0, 0, 340, 900 } })
	{
		const Scene one = Arrange(t.desk, T, each, Size::Medium, {}, {}, 1);
		CHECK(one.columns == 1 && one.bays.size() == BaysOf(T).size());
		for (std::size_t i = 0; i < one.bays.size(); ++i)
		{
			CHECK(one.bays[i].bay->id == BaysOf(T)[i].id && one.bays[i].area.left == each.left && one.bays[i].area.right == each.right);
			CHECK(one.bays[i].area.top == (i == 0 ? each.top : one.bays[i - 1].area.bottom));
		}
	}

	// In columns that are too narrow the callsign and the button are still there.
	const Scene tight = Arrange(t.desk, TGA, { 0, 0, 400, 900 }, Size::Medium, {}, {}, 4);
	const StripArea* const squeezed = tight.Find("DEP2");
	CHECK(tight.columns == 4 && squeezed->boxes.front().id == BoxId::Callsign && squeezed->boxes.back().id == BoxId::Next);
	CHECK(squeezed->boxes.front().area.right - squeezed->boxes.front().area.left > 30 && squeezed->boxes.back().area.right - squeezed->boxes.back().area.left > 20);

	// Scrolling stops at the end, and a folded bay leaves its room to the others.
	const RECT low = { 0, 0, 1200, 220 };
	scene = Arrange(t.desk, T, low, Size::Medium, { { BayId::TowerTaxi, 100000 } }, { BayId::TowerPending });
	const BayArea& taxi = bay(BayId::TowerTaxi);
	CHECK(taxi.scroll > 0 && taxi.scroll < taxi.content && taxi.strips.back().area.top >= taxi.body.top);
	CHECK(bay(BayId::TowerPending).folded && bay(BayId::TowerPending).strips.empty());
	CHECK(bay(BayId::TowerPending).area.bottom - bay(BayId::TowerPending).area.top < 30);
}

void TestPositions()
{
	Position position = G;
	CHECK(PositionFor("EGCC_S_TWR", position) && position == T);
	CHECK(PositionFor("EGCC_DEL", position) && position == G);
	CHECK(PositionFor("MAN_WL_CTR", position) && position == C);
	CHECK(PositionFor("EGCC_N_APP", position) && position == A);
	CHECK(std::string(TabOf(E)) == "ALL" && std::string(TabOf(TG)) == "TWR+GND" && std::string(TabOf(TGA)) == "TWR+GND+APP");
	CHECK(IsCombined(E) && IsCombined(TG) && IsCombined(TGA) && !IsCombined(T) && !IsCombined(C));
	CHECK((std::set<Position>(PositionsIn(Look::Digital).begin(), PositionsIn(Look::Digital).end()).size() == kChoices && PositionsIn(Look::Jersey).size() == kChoices + 1));

	// When there is no room for all tabs, the long ones go first and the one in use never does.
	Table t;
	const auto tabs = [&](int width, Position chosen)
	{
		FrameState state;
		state.position = chosen;
		std::vector<Position> found;
		for (const BarItem& item : Surround(t.desk, { 0, 0, width, 600 }, state).items)
			if (item.id == BarId::Tab)
				found.push_back(static_cast<Position>(item.value));
		return found;
	};
	CHECK((tabs(900, T) == PositionsIn(Look::Digital)));
	CHECK((tabs(360, T) == std::vector<Position>{ G, T, A, C, TG, E }));
	CHECK((tabs(260, T) == std::vector<Position>{ G, T, A, C, E }));
	const std::vector<Position> few = tabs(200, TGA);
	CHECK(std::find(few.begin(), few.end(), TGA) != few.end());

	// Tabs do not touch, and there is more between those for one position, the combined ones and the airports.
	for (const Size size : { Size::Small, Size::Medium, Size::Large })
	{
		for (int width = 150; width < 1300; width += 25)
		{
			FrameState state;
			state.size = size;
			const Frame frame = Surround(t.desk, { 0, 0, width, 600 }, state);
			const BarItem* last = nullptr;
			for (const BarItem& item : frame.items)
			{
				if (item.id != BarId::Tab && item.id != BarId::Title)
					continue;
				if (last != nullptr)
				{
					const bool next = item.id != last->id || IsCombined(static_cast<Position>(item.value)) != IsCombined(static_cast<Position>(last->value));
					CHECK(item.area.left - last->area.right >= (next ? 6 : 1));
				}
				last = &item;
			}
		}
	}
	CHECK(!PositionFor("EGCC_ATIS", position) && !PositionFor("SOMEBODY", position) && !PositionFor("", position));
}

// EuroScope only knows of a change when the server has sent it back.
void TestAnswers()
{
	Table t;
	t.Add("BAW1", "EGCC", "EGLL").clearance = true;
	t.Tick();
	t.desk.Perform(G, "BAW1", Action::Push);	// without the answer that Do gives
	t.Tick();
	CHECK(t.Bay(G, "BAW1") == BayId::StartPush && t.desk.Next(G, "BAW1") == Action::Taxi);
	for (int i = 0; i < 3; ++i)
		t.Tick();
	CHECK(t.Bay(G, "BAW1") == BayId::StartPush && t.desk.Find("BAW1")->ground == GroundState::Push);
	t.Of("BAW1").ground = GroundState::Push;
	t.Tick();
	t.Of("BAW1").ground = GroundState::Taxi;	// by another controller, right after the answer
	t.Tick();
	CHECK(t.Bay(G, "BAW1") == BayId::TaxiOut);

	// It never comes, so the strip has to show how it really is.
	t.Add("BAW2", "EGCC", "EGLL").clearance = true;
	t.Tick();
	t.desk.Perform(G, "BAW2", Action::Start);
	t.Tick();
	CHECK(t.Bay(G, "BAW2") == BayId::StartPush);
	for (int i = 0; i < 8; ++i)
		t.Tick();
	CHECK(t.Bay(G, "BAW2") == BayId::Cleared && t.desk.Find("BAW2")->ground == GroundState::None);

	// A handoff that waits for the other controller.
	Flight& arrival = t.AddInbound("BAW3", 14.0);
	arrival.control = Control::Mine;
	t.Tick();
	CHECK(t.desk.Next(A, "BAW3") != Action::None);
	arrival.control = Control::OfferedByMe;
	arrival.nextController = "EGCC_S_TWR";
	t.Tick();
	CHECK(t.desk.Next(A, "BAW3") == Action::None && Fill(t.desk, A, *t.desk.Find("BAW3"), BoxId::Next).text == "> EGCC_S");
	arrival.nextId = "MST";
	t.Tick();
	CHECK(Fill(t.desk, A, *t.desk.Find("BAW3"), BoxId::Next).text == "> MST" && Fill(t.desk, A, *t.desk.Find("BAW3"), BoxId::Next).tone == Tone::Caution);
	arrival.control = Control::Mine;
	t.Tick();
	CHECK(t.desk.Next(A, "BAW3") != Action::None);
}

void TestCodes()
{
	for (int i = 0; i <= static_cast<int>(GroundState::Parked); ++i)
		CHECK(ParseGroundState(GroundCode(static_cast<GroundState>(i))) == static_cast<GroundState>(i));
	CHECK(ParseGroundState("ST-UP") == GroundState::StartUp && ParseGroundState("TAXIIN") == GroundState::TaxiIn && ParseGroundState("") == GroundState::None);
	CHECK(std::string(ClearanceCode(true)) == "CLEA" && std::string(ClearanceCode(false)) == "NOTC");
	CHECK(PressureIn("EGCC 251220Z AUTO 24012KT 9999 FEW020 11/07 Q1013 NOSIG") == "Q1013");
	CHECK(PressureIn("KJFK 251251Z 31015KT 10SM FEW250 M02/M14 A3042 RMK AO2 SLP301") == "A3042");
	CHECK(PressureIn("EGCC 251220Z Q//// RMK Q1013").empty() && PressureIn("").empty());
	CHECK(QnhOf("Q1013") == "1013" && QnhOf("Q0998") == "998" && QnhOf("A2992") == "2992" && QnhOf("q998") == "998" && QnhOf("1002") == "1002");
	CHECK(QnhOf("").empty() && QnhOf("Q").empty() && QnhOf("13").empty() && QnhOf("10133").empty() && QnhOf("0013").empty() && QnhOf("10l3").empty());
	CHECK(AirportOf("EGCC_TWR") == "EGCC" && AirportOf("EGCC_S_APP") == "EGCC");
	CHECK(AirportOf("MAN_E_CTR").empty() && AirportOf("ESSEX_APP").empty() && AirportOf("").empty() && AirportOf("EGCC").empty());
	CHECK(AirportsIn(" egcc,EGGP egcc  eg ") == (std::vector<std::string>{ "EGCC", "EGGP", "EG" }));
	CHECK(AirportsIn("").empty() && AirportsIn("E, MANCHESTER").empty());

	typedef std::vector<std::string> Points;
	CHECK(RouteBehind("DAWLY", "DCT DAWLY DCT ELRIP DCT OTMET OTMET1G") == (Points{ "DCT", "ELRIP", "DCT", "OTMET", "OTMET1G" }));
	CHECK(RouteBehind("EXMOR", "EXMOR DCT CDF") == (Points{ "DCT", "CDF" }) && RouteBehind("DAWLY", "DCT DAWLY").empty());
	CHECK(RouteBehind("MONTY1R", "MONTY1R MONTY UN862 MEDOG") == (Points{ "MONTY", "UN862", "MEDOG" }));
	CHECK(RouteBehind("MONTY1R", "DCT MONTY DCT MEDOG") == (Points{ "DCT", "MONTY", "DCT", "MEDOG" }));
	CHECK(RouteBehind("", "DCT DAWLY") == (Points{ "DCT", "DAWLY" }) && RouteBehind("DAWLY", "").empty());
}

void TestCommands()
{
	typedef Command::What What;
	Command command;
	const auto is = [&](const char* line, What what, int number = 0, int window = 0)
		{ return ParseCommand(line, command) && command.what == what && command.number == number && command.window == window; };
	CHECK(!ParseCommand("", command) && !ParseCommand("strips", command) && !ParseCommand(".stripes", command) && !ParseCommand("hello .strips", command));
	CHECK(is(".strips", What::Toggle) && is(".STRIPS  On ", What::Show) && is(".strips 2", What::Toggle, 0, 2) && is(".strips 2 off", What::Hide, 0, 2));
	CHECK(is(".strips twr", What::Position, 1) && is(".strips 3 area", What::Position, 3, 3) && is(".strips auto", What::Automatic));
	const auto service = [](const char* line) { Command c; return ParseCommand(line, c) && c.what == What::StripService ? c.text : std::string("no"); };
	CHECK(service(".strip fis ds") == "DS" && service(".STRIP FIS Basic") == "BS" && service(".strip fis  procedural ") == "PS");
	CHECK(service(".strip fis").empty() && service(".strip fis none").empty() && service(".strip fis xs") == "no" && service(".strip fis ds ts") == "no");
	CHECK(is(".strips paper", What::Look, 1) && is(".strips electronic", What::Look, 0) && is(".strips touch", What::Size, 2));
	CHECK(is(".strips bottom", What::Dock, static_cast<int>(Dock::Bottom)) && is(".strips detach", What::Dock, static_cast<int>(Dock::Apart)));
	CHECK(is(".strips TWR+GND", What::Position, 5) && is(".strips gnd+twr", What::Position, 5) && is(".strips 2 twr+gnd+app", What::Position, 6, 2));
	CHECK(is(".strips columns 1", What::Columns, 1) && is(".strips columns 4", What::Columns, 4) && is(".strips 2 columns AUTO", What::Columns, 0, 2));
	CHECK(is(".strips columns", What::Unknown) && is(".strips columns 0", What::Unknown) && is(".strips columns 5", What::Unknown) && is(".strips columns 1 2", What::Unknown));
	CHECK(is(".strips outside", What::Outside) && is(".strips 2 outside", What::Outside, 0, 2) && is(".strips outside now", What::Unknown));
	CHECK(is(".strips top", What::Top) && is(".strips 2 top", What::Top, 0, 2) && is(".strips top now", What::Unknown));
	CHECK(is(".strips opacity 80", What::Opacity, 80) && is(".strips opacity", What::Unknown) && is(".strips opacity lots", What::Unknown));
	CHECK(is(".strips airports egcc eggp", What::Airports) && command.text == "egcc eggp" && is(".strips airport", What::Airports) && command.text.empty());
	CHECK(is(".strips airlines \"C:\\My Files\\ICAO_Airlines.txt\"", What::Airlines) && command.text == "C:\\My Files\\ICAO_Airlines.txt" && is(".strips airlines", What::Airlines) && command.text.empty());
	CHECK(is(".strips aircraft D:\\a.txt", What::Aircraft) && command.text == "D:\\a.txt");
	CHECK(is(".strips update", What::Update) && command.text.empty() && is(".strips update OFF", What::Update) && command.text == "off" && is(".strips update now", What::Unknown));
	CHECK(is(".strips twr app", What::Unknown) && is(".strips 1234", What::Unknown) && is(".strips x", What::Unknown));
	CHECK(is(".strip", What::StripNext) && is(".strip next", What::StripNext) && is(".strip taxi", What::StripAction, static_cast<int>(Action::Taxi)));
	CHECK(is(".strip note", What::StripNote) && command.text.empty() && is(".strip NOTE Left turn", What::StripNote) && command.text == "Left turn");
	CHECK(is(".strip new", What::Unknown) && is(".strip info", What::Unknown) && is(".strip new gabcd pa28", What::StripWrite) && command.text == "gabcd pa28");
	CHECK(is(".strip taxi now", What::Unknown) && is(".strip 2", What::Unknown));
}

void TestSettings()
{
	WindowSettings settings;
	const auto same = [](const WindowSettings& a, const WindowSettings& b)
	{
		return a.position == b.position && a.automatic == b.automatic && a.size == b.size && a.columns == b.columns && a.look == b.look && a.dock == b.dock && a.shown == b.shown
			&& a.collapsed == b.collapsed && a.maximized == b.maximized && a.top == b.top && EqualRect(&a.place, &b.place) && EqualRect(&a.apart, &b.apart)
			&& a.extent == b.extent && a.opacity == b.opacity && a.folded == b.folded;
	};
	CHECK(same(FromText(ToText(settings)), settings) && same(FromText(""), settings));
	settings.position = Position::Area;
	settings.automatic = false;
	settings.size = Size::Large;
	settings.columns = 1;
	settings.look = Look::Paper;
	settings.dock = Dock::Apart;
	settings.shown = false;
	settings.collapsed = true;
	settings.maximized = true;
	settings.top = settings.sounds = true;
	settings.place = { 5, 6, 700, 800 };
	settings.apart = { -1900, -20, -100, 1000 };	// a second screen on the left
	settings.extent = 420;
	settings.opacity = 70;
	settings.folded = { BayId::Cleared, BayId::Transferred, BayId::MergedDepartures };
	const std::string text = ToText(settings);
	CHECK(same(FromText(text), settings) && text.find(':') == std::string::npos && text.find('\n') == std::string::npos);

	// The numbers of the positions are those that earlier versions have saved.
	CHECK(FromText("position=4 auto=0").position == E && FromText("position=5").position == TG && FromText("position=6").position == TGA);
	CHECK(FromText("position=1 size=1").columns == 0);

	// Whatever is wrong in a file that was changed by hand has no effect.
	const WindowSettings usual;
	CHECK(same(FromText("position=9 columns=5 size=-1 dock=77 opacity=3 extent=-5 place=1,2,3 apart=0,0,0,0 folded=999,-3 nonsense =4 x="), usual));
	for (std::size_t length = 0; length < text.size(); ++length)
	{
		const WindowSettings cut = FromText(text.substr(0, length));
		CHECK(cut.place.right > cut.place.left && cut.apart.right > cut.apart.left && cut.opacity >= 30 && cut.opacity <= 100 && cut.extent > 0);
	}
}

void TestAirlines()
{
	std::istringstream file("; code\tname\tcallsign\tcountry\r\nBAW\tBRITISH AIRWAYS\tSPEEDBIRD\tUNITED KINGDOM\r\n"
		"EXS\tJET2.COM\tCHANNEX\r\nXXX\tNO CALLSIGN\t\tNOWHERE\r\nBAD\r\n\r\nGAB\tGABON\tGABON\tGABON\r\n");
	Airlines airlines;
	CHECK(airlines.RadioCallsign("BAW12A").empty());
	airlines.Read(file);
	CHECK(airlines.Count() == 3);
	CHECK(airlines.RadioCallsign("BAW12A") == "SPEEDBIRD 12A" && airlines.RadioCallsign("EXS41G") == "CHANNEX 41G");
	CHECK(airlines.RadioCallsign("GABCD").empty() && airlines.RadioCallsign("XXX1").empty() && airlines.RadioCallsign("ZZZ1").empty());
	CHECK(airlines.RadioCallsign("BAW").empty() && airlines.RadioCallsign("").empty() && airlines.RadioCallsign("N123AB").empty());
	CHECK(!airlines.Load("no such file.txt") && airlines.Count() == 3);

	// As the profiles of the UK controller pack have it, and with a full path.
	std::istringstream relative("Settings\talias\t\\a.txt\r\nSettings\tairlines\t\\..\\Data\\Datafiles\\ICAO_Airlines.txt\r\n");
	CHECK(PathInProfile(relative, "C:\\UK\\Essex", kAirlineFile) == "C:\\UK\\Data\\Datafiles\\ICAO_Airlines.txt");
	std::istringstream full("Settings\tairlines\tD:\\ES\\ICAO_Airlines.txt\r\n");
	CHECK(PathInProfile(full, "C:\\UK\\Essex", kAirlineFile) == "D:\\ES\\ICAO_Airlines.txt");
	std::istringstream none("Settings\tairports\t\\a.txt\r\n");
	CHECK(PathInProfile(none, "C:\\UK", kAirlineFile).empty());
	std::istringstream both("Settings\tairlines\t\\a.txt\r\nSettings\taircraft\t\\b.txt\r\nSettings\taircraftcoords\t\\c.txt\r\n");
	CHECK(PathInProfile(both, "C:\\UK", kAircraftFile) == "C:\\UK\\b.txt");
}

void TestAircraftTypes()
{
	std::istringstream file("; type\tcategory\tmaker\tmodel\r\nA320\tML2J\tAIRBUS\tA320\r\nB738\tML2J\tBOEING\tB737-800 / BBJ2\r\n"
		"B738\tML2J\tBOEING\tANOTHER\r\nGLID\t-\t\tGlider\r\nBAD\tL1P\r\n\r\n");
	AircraftTypes types;
	CHECK(types.NameOf("A320").empty());
	types.Read(file);
	CHECK(types.Count() == 3 && types.NameOf("A320") == "AIRBUS A320" && types.NameOf("B738") == "BOEING B737-800 / BBJ2");
	CHECK(types.NameOf("a320") == "AIRBUS A320" && types.NameOf("A320/M") == "AIRBUS A320" && types.NameOf("GLID") == "Glider");
	CHECK(types.NameOf("").empty() && types.NameOf("ZZZZ").empty() && types.NameOf("BAD").empty() && types.NameOf("A32").empty());
	CHECK(!types.Load("no such file.txt") && types.Count() == 3);
}

void TestUpdates()
{
	CHECK(UpdateCheck::VersionIn(L"https://github.com/compunutter/ESFlightStripBay/releases/tag/v1.10.2") == "1.10.2");
	for (const wchar_t* const wrong : { L"", L"https://github.com/login", L"/releases/tag/v", L"/releases/tag/v1.4", L"/releases/tag/v1.4.0-beta", L"/releases/tag/v1.4.0/x", L"/releases/tag/v1.-4.0" })
		CHECK(UpdateCheck::VersionIn(wrong).empty());
	CHECK(UpdateCheck::IsNewer("1.10.0", "1.9.9") && UpdateCheck::IsNewer("2.0.0", "1.9.9") && UpdateCheck::IsNewer("1.4.1", "1.4.0"));
	CHECK(!UpdateCheck::IsNewer("1.4.0", "1.4.0") && !UpdateCheck::IsNewer("1.3.9", "1.4.0") && !UpdateCheck::IsNewer("", "1.4.0"));
	CHECK(!UpdateCheck::IsNewer(kVersion, kVersion) && UpdateCheck::IsNewer(kVersion, "1.3.0"));
}

const Position JT = Position::JerseyTower, JZ = Position::JerseyZone, JA = Position::JerseyApproach;

// The boards of Tower and of the radar controller at Jersey.
void TestJersey()
{
	CHECK(BoardFor(T, Look::Jersey) == JT && BoardFor(A, Look::Jersey) == JA && BoardFor(JZ, Look::Jersey) == JZ && BoardFor(JZ, Look::Digital) == A && BoardFor(G, Look::Jersey) == G && BoardFor(E, Look::Jersey) == E);
	for (int position = 0; position < kChoices; ++position)
		CHECK(BoardFor(static_cast<Position>(position), Look::Digital) == static_cast<Position>(position) && BoardFor(static_cast<Position>(position), Look::Paper) == static_cast<Position>(position));
	CHECK(BaysOf(JT).size() == 9 && BaysOf(JZ).size() == 13 && BaysOf(JA).size() == 9 && ColumnsOf(JA) == 3 && ColumnsOf(JT) == 3 && ColumnsOf(JZ) == 3);
	CHECK(std::string(FindBay(JT, BayId::Runway)->title) == "Active Runway" && StyleOf(*FindBay(JT, BayId::Runway)) == (kRed | kSorts | kPlans));
	CHECK((StyleOf(*FindBay(JZ, BayId::North)) & (kLight | kSorts | kPlans)) == 0);

	// A departure, by its button only.
	Table t("EGJJ");
	t.desk.SetRunways({ { "EGJJ", "26", true, true, 49.2, -2.2 } });
	CHECK(t.desk.Home() != nullptr && t.desk.Home()->name == "26");
	Flight& out = t.Add("DEP1", "EGJJ", "EGBB");
	out.sid = "ORIST2C";
	t.Tick();
	CHECK(t.Bay(JT, "DEP1") == BayId::Pending && t.Bay(T, "DEP1") == BayId::Hidden);
	const struct { Action action; BayId bay; } steps[] = { { Action::Clear, BayId::Cleared }, { Action::Start, BayId::Cleared }, { Action::Push, BayId::Cleared },
		{ Action::Taxi, BayId::TaxiOut }, { Action::HoldingPoint, BayId::Holding }, { Action::LineUp, BayId::Runway }, { Action::TakeOff, BayId::Runway } };
	for (const auto& step : steps)
	{
		CHECK(t.desk.Next(JT, "DEP1") == step.action);
		t.Do(JT, "DEP1", step.action);
		t.Tick();
		CHECK(t.Bay(JT, "DEP1") == step.bay);
	}
	CHECK(t.Bay(JZ, "DEP1") == BayId::PendingDepartures && t.desk.Next(JZ, "DEP1") == Action::None);
	CHECK(FillJersey(t.desk, JT, out, BoxId::Time).text == "ATD" && t.desk.MayRelease(JZ, "DEP1") && !t.desk.MayRelease(JT, "DEP1"));
	t.desk.Perform(JT, "DEP1", Action::Airborne);
	CHECK(t.Bay(JT, "DEP1") == BayId::Airborne && FillJersey(t.desk, JT, out, BoxId::Time).text == "1200");
	out.groundSpeed = 180;
	out.verticalSpeed = 1500;
	out.fromOrigin = 4.0;
	t.Tick();
	for (const Position radar : { JZ, JA })
		CHECK(t.Bay(radar, "DEP1") == BayId::PendingDepartures && t.desk.Next(radar, "DEP1") == Action::Assume);		// until it is assumed
	out.control = Control::Mine;
	t.Tick();
	CHECK(t.Bay(JZ, "DEP1") == BayId::North && t.desk.Next(JZ, "DEP1") == Action::Handoff && t.Bay(JA, "DEP1") == BayId::ActiveBay);

	// Who has been handed on does not come back, unless offered again.
	out.control = Control::NotConcerned;
	out.tracker = "LS";
	t.Tick();
	CHECK(t.Bay(JZ, "DEP1") == BayId::Hidden);
	out.control = Control::OfferedToMe;
	t.Tick();
	CHECK(t.Bay(JZ, "DEP1") == BayId::PendingDepartures);

	// Arrivals by the point that they come in at, by any way of naming it. Without one they are for the controller to assign.
	const struct { const char* star; const char* fix; const char* route; BayId pending, active; } sides[] = {
		{ "ORTAC1J", "", "", BayId::InNorth, BayId::North }, { "ORT1P", "", "", BayId::InNorth, BayId::North }, { "LELNA1P", "JJT", "", BayId::InNorth, BayId::North }, { "", "SKERY", "", BayId::InNorth, BayId::North }, { "", "", "N866 BIGNO DCT", BayId::InNorth, BayId::North },
		{ "KETIK1A", "", "", BayId::InEast, BayId::East }, { "", "LUSIT", "", BayId::InEast, BayId::East }, { "", "", "ORTAC Q41 BEVAV/N0300F190", BayId::InEast, BayId::East }, { "GUL1B", "", "", BayId::InEast, BayId::East },
		{ "MIN1A", "", "", BayId::InSouth, BayId::South }, { "", "LERAK", "", BayId::InSouth, BayId::South }, { "", "ORVAL", "", BayId::InSouth, BayId::South }, { "", "TUNIT", "", BayId::InWest, BayId::West },
		{ "", "", "DCT", BayId::NonAirways, BayId::NonAirways }, { "", "", "ORT", BayId::NonAirways, BayId::NonAirways } };
	for (const auto& side : sides)
	{
		Table z("EGJJ");
		Flight& in = z.AddInbound("ARR1", 60.0);
		in.destination = "EGJJ";
		in.star = side.star;
		in.entryFix = side.fix;
		in.route = side.route;
		in.bearing = 130;
		z.Tick();
		CHECK(z.Bay(JZ, "ARR1") == side.pending && z.desk.Next(JZ, "ARR1") == Action::Assume && z.Bay(JA, "ARR1") == BayId::PendingArrivals);
		in.control = Control::Mine;
		in.star.clear();
		in.entryFix.clear();
		in.route.clear();
		z.Tick();
		CHECK(z.Bay(JZ, "ARR1") == side.active && z.Bay(JA, "ARR1") == BayId::ActiveBay);

		// Handed on to Approach or Tower, until it has landed.
		in.control = Control::NotConcerned;
		in.toDestination = 20.0;
		z.Tick();
		CHECK(z.Bay(JZ, "ARR1") == BayId::FromTower && z.Bay(JA, "ARR1") == BayId::WithTower && z.desk.Next(JA, "ARR1") == Action::Remove);
		in.groundSpeed = 30;
		in.verticalSpeed = 0;
		in.toDestination = 0.5;
		z.Tick();
		CHECK(z.Bay(JZ, "ARR1") == BayId::Hidden && z.Bay(JA, "ARR1") == BayId::Hidden);
	}
	Table z("EGJJ");
	Flight& in = z.AddInbound("ARR1", 60.0);
	in.destination = "EGJJ";
	in.bearing = 0;
	z.Tick();
	z.desk.Move(JZ, "ARR1", BayId::InWest, "");
	in.control = Control::Mine;
	z.Tick();
	CHECK(z.Bay(JZ, "ARR1") == BayId::West);	// the side that was chosen by hand

	// A STAR that is not in the list counts by where its first point is, except for VFR.
	for (const auto& side : std::vector<std::pair<int, BayId>>{ { 10, BayId::InNorth }, { 90, BayId::InEast }, { 180, BayId::InSouth }, { 270, BayId::InWest }, { -1, BayId::NonAirways } })
	{
		Table y("EGJJ");
		Flight& other = y.AddInbound("ARR1", 60.0);
		other.destination = "EGJJ";
		other.star = "KOKOS1P";
		other.starBearing = side.first;
		other.bearing = 130;
		Flight& slow = y.AddInbound("GVFR", 30.0);
		slow = other;
		slow.callsign = "GVFR";
		slow.rules = 'V';
		y.Tick();
		CHECK(y.Bay(JZ, "ARR1") == side.second && y.Bay(JZ, "GVFR") == BayId::NonAirways);
	}

	// The other islands belong to the zone but not to Tower, and VFR has a bay of its own.
	CHECK(z.desk.Wants("X", "EGJB", "EGKK", Control::NotConcerned) && !t.desk.Wants("X", "EGHI", "EGKK", Control::NotConcerned) && !Table().desk.Wants("X", "EGJB", "EGKK", Control::NotConcerned));
	z.Add("GUR1", "EGJB", "EGKK").ground = GroundState::Taxi;
	z.Add("DOM1", "EGJJ", "EGJB").ground = GroundState::Taxi;
	Flight& vfr = z.AddInbound("GVFR", 30.0);
	vfr.destination = "EGJJ";
	vfr.rules = 'V';
	Flight& over = z.Add("OVER", "EIDW", "LEMD");
	over.control = Control::Mine;
	over.bearing = 200;
	over.fromOrigin = 200.0;
	z.Tick();
	CHECK(z.Bay(JA, "GUR1") == BayId::GuernseyDepartures && z.Bay(JA, "DOM1") == BayId::Domestic && z.Bay(JA, "OVER") == BayId::ActiveBay);
	vfr.control = Control::Mine;
	z.Tick();
	CHECK(z.Bay(JZ, "GVFR") == BayId::NonAirways && z.Bay(JA, "GVFR") == BayId::CrossCountry);
	z.desk.Move(JZ, "GVFR", BayId::West, "");
	z.desk.Move(JA, "GVFR", BayId::Locals, "");
	z.Tick();
	CHECK(z.Bay(JZ, "GVFR") == BayId::West && z.Bay(JA, "GVFR") == BayId::Locals);
	CHECK(z.Bay(JZ, "GUR1") == BayId::GuernseyDepartures && z.Bay(JZ, "DOM1") == BayId::Domestic && z.Bay(JZ, "OVER") == BayId::South);
	CHECK(z.desk.KindOf(JZ, z.Of("GUR1")) == Kind::Departure && z.desk.KindOf(JZ, z.Of("OVER")) == Kind::Transit);
	for (const Position other : { G, T, A, JT, TG, TGA, E })
		CHECK(z.Bay(other, "GUR1") == BayId::Hidden);

	// Circuits have no bay, so they are with the others that fly. Nothing is ever put in a bay that is not there.
	Table c("EGJJ");
	Flight& circuit = c.Add("GCCT", "EGJJ", "EGJJ");
	circuit.toDestination = 0.4;
	circuit.ground = GroundState::Taxi;
	c.Tick();
	c.Do(JT, "GCCT", Action::TakeOff);
	c.desk.Perform(JT, "GCCT", Action::Airborne);
	CHECK(c.Bay(JT, "GCCT") == BayId::Airborne && c.desk.Next(JT, "GCCT") == Action::Land);
	circuit.groundSpeed = 90;
	circuit.verticalSpeed = 500;
	c.Tick();
	CHECK(c.Bay(JT, "GCCT") == BayId::Airborne);
	for (const Action action : { Action::Land, Action::CancelLanding, Action::TouchAndGo, Action::Airborne, Action::Land, Action::GoAround })
	{
		c.desk.Perform(JT, "GCCT", action);
		CHECK(FindBay(JT, c.Bay(JT, "GCCT")) != nullptr);
	}
	CHECK(c.desk.Write(T, "GHAND PA28") && c.Bay(JT, "GHAND") == BayId::Pending);		// also after changing the look
	CHECK(c.desk.Write(JZ, "GZONE PA28") && c.Bay(A, "GZONE") == BayId::Transits && c.Bay(JZ, "GZONE") == BayId::NonAirways && c.Bay(JA, "GZONE") == BayId::CrossCountry);

	// The bin gives back the one that is chosen, and the button in a title undoes sorting by hand.
	Table b("EGJJ");
	for (const char* const callsign : { "AAA1", "AAA2", "AAA3" })
	{
		b.Add(callsign, "EGJJ", "EGBB").ground = GroundState::Taxi;
		b.Tick();
	}
	b.desk.Move(JT, "AAA3", BayId::TaxiOut, "AAA1");
	CHECK(b.desk.At(JT).In(BayId::TaxiOut).front() == "AAA3");
	b.Tick();
	b.desk.Perform(JT, "AAA1", Action::Remove);
	b.desk.Perform(JT, "AAA2", Action::Remove);
	CHECK(b.desk.Recover(JT, "AAA1") && !b.desk.Recover(JT, "AAA1") && b.Bay(JT, "AAA1") == BayId::TaxiOut && b.desk.At(JT).bin.size() == 1);
	Flight& late = b.AddInbound("ARR1", 20.0), &soon = b.AddInbound("ARR2", 15.0);
	late.destination = soon.destination = "EGJJ";
	b.Tick();
	b.desk.Move(JT, "ARR1", BayId::Inbound, "ARR2");
	b.Tick();
	CHECK(b.desk.At(JT).In(BayId::Inbound).front() == "ARR1");
	b.desk.Resort(JT, *FindBay(JT, BayId::Inbound));
	CHECK(b.desk.At(JT).In(BayId::Inbound).front() == "ARR2");

	// Who is offered to the next controller waits on every board but those of Tower.
	for (const bool radar : { true, false })
	{
		Table w;
		w.desk.SetRadar(radar);
		Flight& offered = w.AddInbound("OFF1", 8.0);
		offered.control = Control::OfferedByMe;
		w.Tick();
		CHECK(w.desk.IsWaiting(E, "OFF1") && w.desk.IsWaiting(A, "OFF1") && w.desk.IsWaiting(JZ, "OFF1") && w.desk.IsWaiting(JA, "OFF1") && !w.desk.IsWaiting(JT, "OFF1") && !w.desk.IsWaiting(TG, "OFF1") && !w.desk.IsWaiting(T, "OFF1"));
	}

	// What the strip says, as on the photograph.
	Flight& strip = b.Of("AAA3");
	strip.trueAirspeed = 351;
	strip.cruise = 15000;
	strip.stand = "11";
	strip.nextFrequency = "125.205";
	b.Tick();
	const auto text = [&](BoxId box) { return FillJersey(b.desk, JT, strip, box).text; };
	CHECK(text(BoxId::Airspeed) == "N0351" && text(BoxId::Cruise) == "F150" && text(BoxId::Type) == "A320/M" && text(BoxId::Stand) == "11" && text(BoxId::Point).empty() && text(BoxId::Unit) == "TWR");
	CHECK(text(BoxId::Frequency) == "125.205" && text(BoxId::Release) == "REL" && text(BoxId::Rules) == "I");
	b.desk.SetPoint("AAA3", "a1");
	b.desk.SetAtis("AAA3", "I");
	CHECK(text(BoxId::Point) == "A1" && text(BoxId::Atis) == "I" && text(BoxId::Next) == "XFER");

	// Orange: no QNH or letter yet, another one in force, another clearance, and a slot that is to come.
	const auto tone = [&](BoxId box) { return FillJersey(b.desk, JT, strip, box).tone; };
	CHECK(tone(BoxId::Atis) == Tone::Plain && tone(BoxId::Qnh) == Tone::Caution);
	b.desk.SetInformation("J");
	CHECK(tone(BoxId::Atis) == Tone::Caution);
	b.desk.SetAtis("AAA3", "J");
	b.desk.SetPressure("EGJJ", "Q1004");
	b.desk.SetQnh("AAA3", "1004");
	CHECK(tone(BoxId::Atis) == Tone::Plain && tone(BoxId::Qnh) == Tone::Plain && !b.desk.HasNewQnh("EGJJ"));
	b.desk.SetPressure("EGJJ", "Q1004");
	CHECK(!b.desk.HasNewQnh("EGJJ"));
	b.desk.SetPressure("EGJJ", "Q1005");
	CHECK(tone(BoxId::Qnh) == Tone::Caution && b.desk.HasNewQnh("EGJJ"));
	b.desk.NoteQnh("EGJJ");
	CHECK(!b.desk.HasNewQnh("EGJJ"));
	strip.sid = "RST2C";
	strip.clearance = true;
	b.Tick();
	CHECK(text(BoxId::Sid) == "RST2C" && tone(BoxId::Sid) == Tone::Plain);
	strip.sid = "LUS1C";
	b.Tick();
	CHECK(text(BoxId::Sid) == "LUS1C" && tone(BoxId::Sid) == Tone::Caution);
	b.desk.SetInstead("AAA3", "");
	CHECK(tone(BoxId::Sid) == Tone::Plain);
	b.desk.SetInstead("AAA3", "l180");
	CHECK(text(BoxId::Sid) == "L180" && tone(BoxId::Sid) == Tone::Caution);
	CHECK(text(BoxId::Slot).empty() && tone(BoxId::Slot) == Tone::Plain);
	b.desk.SetSlot("AAA3", "", true);
	CHECK(text(BoxId::Slot).empty() && tone(BoxId::Slot) == Tone::Caution);
	b.desk.SetSlot("AAA3", "1235", false);
	CHECK(text(BoxId::Slot) == "1235" && tone(BoxId::Slot) == Tone::Plain);
	for (const Released released : { Released::No, Released::Asked, Released::Yes })
	{
		b.desk.SetReleased("AAA3", released);
		CHECK(tone(BoxId::Release) == (released == Released::No ? Tone::Plain : released == Released::Asked ? Tone::Caution : Tone::Good) && FillJersey(b.desk, JT, strip, BoxId::Release).pressed == (released != Released::No));
	}

	// The remarks are those of the flight plan until there is a note.
	strip.remarks = "PBN/A1B1 DOF/270101 RMK/PAX FLT AO4DT /V/";
	b.Tick();
	CHECK(text(BoxId::Remarks) == "PAX FLT AO4DT" && RemarksIn("AO4DT") == "AO4DT" && RemarksIn("PBN/A1B1 S2 OPR/LOG").empty() && RemarksIn("RMK/TCAS N/S REG/GABCD X").compare("TCAS N/S") == 0);

	// Tower puts an arrival into the sequence by hand, and it gets there when Approach has made Tower the next controller.
	{
		Table a("EGJJ");
		Flight& arrival = a.AddInbound("ARR1", 9.0);
		arrival.destination = "EGJJ";
		arrival.tracker = "JJR";
		a.Tick();
		CHECK(a.Bay(JT, "ARR1") == BayId::Hidden && a.Bay(T, "ARR1") == BayId::Final);
		arrival.control = Control::Coordinated;
		a.Tick();
		CHECK(a.Bay(JT, "ARR1") == BayId::Inbound && FillJersey(a.desk, JT, arrival, BoxId::Time).text.size() == 4);
		a.desk.Move(JT, "ARR1", BayId::Final, "");
		arrival.control = Control::NotConcerned;
		arrival.toDestination = 3.0;
		a.Tick();
		CHECK(a.Bay(JT, "ARR1") == BayId::Final && a.desk.Next(JT, "ARR1") == Action::Land);
		a.Do(JT, "ARR1", Action::Land);
		CHECK(a.Bay(JT, "ARR1") == BayId::Runway && FillJersey(a.desk, JT, arrival, BoxId::Time).text == "ATA" && StepOf(a.desk, "ARR1", BoxId::DoVacated) == Action::Vacated);
		a.Do(JT, "ARR1", Action::TouchAndGo);
		a.Do(JT, "ARR1", Action::TouchAndGo);
		CHECK(FillJersey(a.desk, JT, arrival, BoxId::Touches).text == "2" && FillJersey(a.desk, JT, arrival, BoxId::DoTouchAndGo).pressed);
	}

	// Tower and Ground has no runway strips in this look, and every other combined board keeps them.
	{
		Table r;
		r.desk.SetRunways({ { "EGCC", "23R", true, false }, { "EGCC", "23L", false, true } });
		for (const char* const callsign : { "RWY1", "RWY2" })
		{
			r.Add(callsign, "EGCC", "EGLL").ground = GroundState::Taxi;
			r.Tick();
			r.Do(TG, callsign, Action::LineUp);
		}
		for (const Position position : { TG, TGA, E })
			for (const Look look : { Look::Digital, Look::Jersey, Look::Paper })
				for (const int columns : { 1, 3 })
				{
					const Scene scene = Arrange(r.desk, position, { 0, 0, 1200, 900 }, Size::Medium, {}, {}, columns, look);
					const BayArea& runway = *scene.FindBay(BayId::Runway);
					CHECK(runway.groups.size() == (position == TG && look == Look::Jersey ? 0u : 2u));
					if (position == TG)
						CHECK(runway.strips.size() == 2);
				}
		const Scene scene = Arrange(r.desk, TG, { 0, 0, 1200, 900 }, Size::Medium, {}, {}, 3, Look::Jersey);
		const RECT front = scene.Find("RWY1")->area;
		const Target target = TargetAt(scene, r.desk, TG, { front.left + 20, front.top + 2 }, "RWY2");
		CHECK(target.valid && target.bay == BayId::Runway && target.group.empty() && target.before == "RWY1");
		r.desk.Move(TG, "RWY2", target.bay, target.before, target.group);
		CHECK(r.desk.At(TG).In(BayId::Runway).front() == "RWY2");
	}

	// Nothing overlaps or leaves the strip, at any width, and what is needed most is always there.
	b.desk.SetNote("AAA3", "A04DT");
	for (const Size size : { Size::Small, Size::Medium, Size::Large })
		for (const Position position : { G, JT, JZ, JA, TGA, C })
			for (int width = 120; width < 1400; width += 40)
			{
				const Scene scene = Arrange(b.desk, position, { 0, 0, width, 900 }, size, {}, {}, 1, Look::Jersey);
				for (const BayArea& bay : scene.bays)
				{
					CHECK(bay.sort.left >= 0 && bay.plan.right <= bay.header.right && (bay.sort.right == 0 || bay.plan.right == 0 || bay.sort.right <= bay.plan.left));
					for (const StripArea& placed : bay.strips)
					{
						const RECT inner = InnerOf(placed.area, MetricsOf(size, Look::Jersey));
						int found = 0;
						for (std::size_t i = 0; i < placed.boxes.size(); ++i)
						{
							const RECT& box = placed.boxes[i].area;
							found += placed.boxes[i].id == BoxId::Callsign || placed.boxes[i].id == BoxId::Next || placed.boxes[i].id == BoxId::DoTaxi || placed.boxes[i].id == BoxId::DoTakeOff || placed.boxes[i].id == BoxId::DoVacated;
							CHECK(box.left >= inner.left && box.right <= inner.right && box.top >= inner.top && box.bottom <= inner.bottom);
							for (std::size_t j = 0; j < i; ++j)
							{
								RECT common;
								CHECK(!IntersectRect(&common, &box, &placed.boxes[j].area));
							}
						}
						CHECK(found == 2 && placed.area.left >= bay.rail.right);
					}
				}
			}
	for (const Position role : { G, T, A, C })
		for (const Kind kind : { Kind::Departure, Kind::Arrival, Kind::Local, Kind::Transit })
			for (const bool flown : { false, true })
				for (int id = 0; id <= static_cast<int>(kLastBay); ++id)
					for (const Panel& panel : JerseyFormOf(role, static_cast<BayId>(id), kind, flown))
						for (const Slot& slot : panel.slots)
							CHECK(*FieldName(slot.box) != '\0' || slot.box == BoxId::Next || slot.box == BoxId::None);

	WindowSettings settings;
	settings.look = Look::Jersey;
	CHECK(FromText(ToText(settings)).look == Look::Jersey && FromText("paper=1").look == Look::Paper && FromText("paper=0").look == Look::Digital && FromText("look=9").look == Look::Digital);
	settings.position = JZ;		// only in this look
	CHECK(FromText(ToText(settings)).position == JZ && FromText("position=8 look=0").position == A && FromText("position=7 look=2").position == T && FromText("position=9 look=2").position == T);
	Command command;
	CHECK(ParseCommand(".strips zone", command) && command.what == Command::What::Position && command.number == static_cast<int>(JZ));
	CHECK(ParseCommand(".strips jersey", command) && command.what == Command::What::Look && command.number == static_cast<int>(Look::Jersey));
	CHECK(ParseCommand(".strips digital", command) && command.what == Command::What::Look && command.number == static_cast<int>(Look::Digital));
}

} // namespace

void TestJson()
{
	Json value;
	CHECK(Json::Parse(" {\"a\" : [1, -2.5, true, null, \"x\\\"\\u00e9\\ud83d\\ude00\\n\"], \"b\":{\"c\":\"d\"}} ", value));
	CHECK(value["a"].Items().size() == 5 && value["a"].Items()[0].Integer() == 1 && value["a"].Items()[1].Number() == -2.5 && value["a"].Items()[2].IsTrue());
	CHECK(value["a"].Items()[4].Text() == "x\"\xC3\xA9\xF0\x9F\x98\x80\n" && value["b"]["c"].Text() == "d" && value["no"]["thing"].Integer() == 0);
	for (const char* const bad : { "", "{", "[1,]", "{\"a\"}", "\"x", "tru", "1 2", "[\"\\u12\"]", "[\"\\ud800\"]", "{\"a\":1,}", "<html>" })
		CHECK(!Json::Parse(bad, value) && value.Kind() == Json::Type::Null);
	CHECK(!Json::Parse(std::string(100000, '['), value));
	CHECK(Json::Parse("[]", value) && value.Kind() == Json::Type::List && value.Items().empty());
	CHECK(Json::Quote("a\"b\\c\n\xE9") == "\"a\\\"b\\\\c ?\"");
}

void TestReleaseBook()
{
	CHECK(ReleaseBook::TimeIn("1970-01-02 00:00:01") == 86401 && ReleaseBook::TimeIn("2026-12-29 20:05:00") == 1798574700);
	for (const long long time : { 0LL, 951782400LL, 1798574700LL, 1798761599LL, 1798761600LL, 1835395200LL })
		CHECK(ReleaseBook::TimeIn(ReleaseBook::TimeText(time)) == time);
	CHECK(ReleaseBook::TimeIn("") == 0 && ReleaseBook::TimeIn("tomorrow at around 5") == 0 && ReleaseBook::Shortly(1798574700) == "2005Z");

	std::vector<ApiCall> calls;
	ReleaseBook book([&](const ApiCall& call) { calls.push_back(call); });
	const Station tower{ "EGJJ_M_TWR", 119.455 };
	std::vector<Station> others = { { "EGJJ_C_APP", 118.55 }, { "LON_W_CTR", 126.08 }, { "EGJJ_GND", 121.9 }, { "LFRR_CTR", 125.5 } };
	long long now = 1798574400;		// 2000Z
	const auto update = [&](int seconds = 1, bool wanted = true) { now += seconds; book.Update(wanted, tower, others, now); };
	const auto answer = [&](int status, const std::string& body) { book.Receive({ calls.back().ticket, status, body }); update(0); };
	const auto last = [&](const std::string& method, const std::string& path) { return calls.back().method == method && calls.back().path == path; };
	const auto state = [&](const char* callsign) { const auto states = book.States(); const auto found = states.find(callsign); return found == states.end() ? Released::No : found->second; };
	int event = 100;
	const auto hear = [&](const std::string& name, const std::string& data)
	{
		update(10);
		CHECK(last("GET", "/plugin-events/recent?previous=" + std::to_string(event)));
		++event;
		answer(200, "[{\"id\":" + std::to_string(event) + ",\"event\":{\"channel\":\"private-departure-releases\",\"event\":\"" + name + "\",\"data\":" + data + "}}]");
	};
	const auto requested = [&](int id, const char* callsign, int from, int to)
	{
		hear("departure_release.requested", "{\"id\":" + std::to_string(id) + ",\"callsign\":\"" + callsign + "\",\"requesting_controller\":" + std::to_string(from)
			+ ",\"target_controller\":" + std::to_string(to) + ",\"expires_at\":\"" + ReleaseBook::TimeText(now + 300) + "\"}");
	};

	// Nobody is asked anything without a reason.
	update(1, false);
	CHECK(calls.empty());
	update();
	CHECK(calls.size() == 1 && last("GET", "/controller-positions-v2") && !calls.back().keyed);
	update();
	CHECK(calls.size() == 1);
	answer(kNoKey, "");
	CHECK(!book.Problem().empty() && calls.size() == 1);
	update(60);
	CHECK(calls.size() == 2);
	answer(200, "[{\"id\":1,\"callsign\":\"EGJJ_TWR\",\"frequency\":119.455,\"requests_departure_releases\":true,\"receives_departure_releases\":false},"
		"{\"id\":2,\"callsign\":\"EGJJ_APP\",\"frequency\":118.55,\"requests_departure_releases\":true,\"receives_departure_releases\":true},"
		"{\"id\":3,\"callsign\":\"LON_W_CTR\",\"frequency\":126.08,\"requests_departure_releases\":true,\"receives_departure_releases\":true},"
		"{\"id\":4,\"callsign\":\"EGJJ_GND\",\"frequency\":121.9,\"requests_departure_releases\":false,\"receives_departure_releases\":false}]");
	CHECK(last("GET", "/plugin-events/sync") && calls.back().keyed && book.Problem().empty());
	answer(200, "{\"event_id\":100}");
	const std::size_t before = calls.size();
	update(5);
	CHECK(calls.size() == before);

	// Only those who can release, by the names that they have logged in with.
	std::vector<Station> targets = book.Targets("BAW1");
	CHECK(targets.size() == 2 && targets[0].callsign == "EGJJ_C_APP" && targets[1].callsign == "LON_W_CTR");
	book.Request("BAW1", "EGJJ_GND");
	CHECK(calls.size() == before);
	book.Request("BAW1", "EGJJ_C_APP");
	CHECK(last("POST", "/departure/release/request") && calls.back().body == "{\"callsign\":\"BAW1\",\"requesting_controller_id\":1,\"target_controller_id\":2,\"expires_in_seconds\":300}");
	CHECK(state("BAW1") == Released::No);
	answer(201, "{\"id\":7}");
	CHECK(state("BAW1") == Released::Asked && book.Targets("BAW1").size() == 1 && book.Of("BAW1").size() == 1);
	requested(7, "BAW1", 1, 2);
	CHECK(state("BAW1") == Released::Asked && book.Of("BAW1").size() == 1 && book.TakeNews().empty());

	// It takes both controllers.
	requested(8, "BAW1", 1, 3);
	hear("departure_release.acknowledged", "{\"id\":8}");
	CHECK(state("BAW1") == Released::Asked && book.Of("BAW1")[1].state == ReleaseRequest::State::Acknowledged);
	hear("departure_release.approved", "{\"id\":7,\"released_at\":\"" + ReleaseBook::TimeText(now) + "\",\"expires_at\":null,\"remarks\":\"HDG 230 \\u2013 A060\"}");
	CHECK(state("BAW1") == Released::Asked);
	std::vector<std::string> news = book.TakeNews();
	CHECK(news.size() == 1 && news[0] == "EGJJ_C_APP released BAW1: HDG 230 ? A060");
	hear("departure_release.approved", "{\"id\":8,\"released_at\":\"" + ReleaseBook::TimeText(now + 30) + "\",\"expires_at\":\"" + ReleaseBook::TimeText(now + 90) + "\",\"remarks\":\"\"}");
	CHECK(state("BAW1") == Released::Later);
	update(25);
	CHECK(state("BAW1") == Released::Yes);
	answer(200, "[]");
	update(70);
	CHECK(state("BAW1") == Released::Refused && book.Targets("BAW1").size() == 1);
	answer(200, "[]");
	update(100);
	CHECK(state("BAW1") == Released::Yes && book.Of("BAW1").size() == 1);
	answer(200, "[]");
	hear("departure_release.request_cancelled", "{\"id\":7}");
	CHECK(state("BAW1") == Released::No);
	book.TakeNews();

	// Nobody answers, somebody refuses, and another try takes its place.
	requested(9, "BAW2", 1, 2);
	hear("departure_release.rejected", "{\"id\":9,\"remarks\":\"Traffic\"}");
	news = book.TakeNews();
	CHECK(state("BAW2") == Released::Refused && news.size() == 1 && news[0] == "EGJJ_C_APP rejected the release of BAW2: Traffic" && book.Targets("BAW2").size() == 2);
	requested(10, "BAW2", 1, 2);
	CHECK(state("BAW2") == Released::Asked && book.Of("BAW2").size() == 1);
	update(301);
	CHECK(state("BAW2") == Released::No);
	answer(200, "[]");

	// What the server does not take is said, and nothing of the answer of a stranger.
	requested(11, "BAW3", 1, 3);
	const std::size_t count = calls.size();
	book.Approve(11, 0, 60, "");
	book.Reject(11, "");
	book.Acknowledge(11);
	book.Cancel(99);
	CHECK(calls.size() == count);
	book.Cancel(11);
	CHECK(last("DELETE", "/departure/release/request/11"));
	answer(403, "{\"message\":\"no\"}");
	news = book.TakeNews();
	CHECK(news.size() == 1 && news[0].find("not yours") != std::string::npos && state("BAW3") == Released::Asked);
	book.Receive({ 9999, 200, "{}" });
	hear("departure_release.requested", "{\"id\":\"x\"}");
	hear("stand-assignments", "{\"id\":11}");
	CHECK(state("BAW3") == Released::Asked);

	// It waits longer each time that the server does not answer, and says so once.
	for (int i = 0; i < 6; ++i)
	{
		update(120);
		answer(i % 2 == 0 ? kNotReached : 502, "<html>");
	}
	news = book.TakeNews();
	CHECK(news.size() == 1 && !book.Problem().empty());
	const std::size_t slow = calls.size();
	update(100);
	CHECK(calls.size() == slow);
	update(20);
	CHECK(calls.size() == slow + 1 && last("GET", "/plugin-events/recent?previous=" + std::to_string(event)));
	answer(200, "[]");
	CHECK(book.TakeNews().size() == 1 && book.Problem().empty());

	// Another login begins anew, and an answer to the last one is nothing to it.
	requested(12, "BAW4", 2, 1);
	CHECK(state("BAW4") == Released::Wanted);
	update(10);
	const int old = calls.back().ticket;
	book.Update(true, { "EGJJ_APP", 118.55 }, { tower }, ++now);
	CHECK(state("BAW4") == Released::No && last("GET", "/plugin-events/sync"));
	book.Receive({ old, 200, "[{\"id\":500,\"event\":{\"event\":\"x\",\"data\":{}}}]" });
	CHECK(last("GET", "/plugin-events/sync"));
	book.Update(true, { "EGJJ_OBS", 199.998 }, {}, ++now);
	const std::size_t quiet = calls.size();
	book.Update(true, { "EGJJ_OBS", 199.998 }, {}, now += 60);
	CHECK(calls.size() == quiet && !book.Problem().empty() && book.Targets("BAW4").empty());
}

int main()
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	TestDeparture();
	TestUncontrolledGround();
	TestAllDeparture();
	TestShortHop();
	TestAllArrival();
	TestAllOthers();
	TestAllTower();
	TestTowerGround();
	TestTowerGroundApproach();
	TestCombinedSteps();
	TestMerged();
	TestArrival();
	TestCircuits();
	TestSector();
	TestByHand();
	TestPad();
	TestClearNotes();
	TestWritten();
	TestPrinted();
	TestInkAndMarkers();
	TestSeveralAirports();
	TestLevels();
	TestBoxes();
	TestPaper();
	TestJersey();
	TestShare();
	TestService();
	TestQnh();
	TestClearedTick();
	TestRelease();
	TestScene();
	TestPositions();
	TestAnswers();
	TestCodes();
	TestCommands();
	TestAirlines();
	TestAircraftTypes();
	TestSettings();
	TestUpdates();
	TestJson();
	TestReleaseBook();
	std::printf("%d checks, %d failed\n", g_Checks, g_Failures);
	return g_Failures == 0 ? 0 : 1;
}
