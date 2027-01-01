#pragma once

// Made-up traffic at Manchester for the pictures and for the window tests.

#include "../ESFlightStripBay/Desk.hpp"

#include <string>
#include <vector>

struct NoControls : ESFlightStripBay::Controls
{
	void SetGroundState(const std::string&, ESFlightStripBay::GroundState) override {}
	void SetClearance(const std::string&, bool) override {}
	void SetLevel(const std::string&, int) override {}
	void SetCruise(const std::string&, int) override {}
	void SetHeading(const std::string&, int) override {}
	void SetSpeed(const std::string&, int) override {}
	void SetMach(const std::string&, int) override {}
	void SetSquawk(const std::string&, const std::string&) override {}
	void SetDirect(const std::string&, const std::string&) override {}
	void SetNote(const std::string&, const std::string&) override {}
	void Assume(const std::string&) override {}
	void Refuse(const std::string&) override {}
	void Release(const std::string&) override {}
	void Handoff(const std::string&, const std::string&) override {}
};

namespace Sample
{

using namespace ESFlightStripBay;

inline Clock At(int hour, int minute, int second)
{
	Clock clock;
	clock.hour = hour;
	clock.minute = minute;
	clock.second = second;
	clock.ticks = (hour * 3600ULL + minute * 60 + second) * 1000;
	return clock;
}

inline Flight Out(const char* callsign, const char* type, char wake, const char* to, const char* sid, const char* stand, const char* squawk, const char* time, int cruise,
	GroundState ground, bool clearance)
{
	Flight flight;
	flight.callsign = callsign;
	flight.type = type;
	flight.wake = wake;
	flight.origin = "EGCC";
	flight.destination = to;
	flight.sid = sid;
	flight.stand = stand;
	flight.squawk = squawk;
	flight.squawking = ground == GroundState::None ? "2000" : squawk;
	flight.departureTime = time;
	flight.cruise = flight.filedCruise = cruise;
	flight.trueAirspeed = cruise > 0 ? 250 + cruise / 200 : 0;
	flight.enroute = cruise > 0 ? 20 + cruise / 400 : 0;
	flight.ground = ground;
	flight.clearance = clearance;
	flight.cleared = clearance ? 5000 : 0;
	flight.departureRunway = "23L";
	flight.radar = true;
	flight.altitude = 200;
	flight.fromOrigin = 0.5;
	flight.toDestination = 400.0;
	flight.groundSpeed = ground == GroundState::Taxi ? 12 : 0;
	return flight;
}

inline Flight In(const char* callsign, const char* type, char wake, const char* from, const char* star, const char* stand, const char* squawk, double distance, int altitude, int cleared, Control control)
{
	Flight flight;
	flight.callsign = callsign;
	flight.type = type;
	flight.wake = wake;
	flight.origin = from;
	flight.destination = "EGCC";
	flight.star = star;
	flight.stand = stand;
	flight.squawk = flight.squawking = squawk;
	flight.arrivalRunway = "23R";
	flight.radar = true;
	flight.altitude = altitude;
	flight.cleared = cleared;
	flight.cruise = flight.filedCruise = 36000;
	flight.trueAirspeed = 440;
	flight.enroute = 85;
	flight.fromOrigin = 500.0;
	flight.toDestination = distance;
	flight.groundSpeed = distance < 12 ? 160 : 230;
	flight.verticalSpeed = -900;
	flight.control = control;
	return flight;
}

inline void Fill(Desk& desk)
{
	desk.SetAirports({ "EGCC" });
	desk.SetTransition(5000);
	desk.SetPressure("EGCC", "Q1013");
	desk.SetRunways({ { "EGCC", "23R", false, true }, { "EGCC", "23L", true, false } });

	const GroundState none = GroundState::None;
	std::vector<Flight> flights =
	{
		Out("EZY73KM", "A20N", 'M', "LEMG", "SANBA1R", "3", "", "1255", 37000, none, false),
		Out("TOM2TR", "B38M", 'M', "GCTS", "EKLAD1R", "26", "", "1300", 39000, none, false),
		Out("BAW37Z", "A319", 'M', "EGLL", "SANBA1R", "12", "", "1310", 25000, none, false),
		Out("SHT8L", "A320", 'M', "EGLL", "SANBA1R", "44", "5421", "1240", 25000, none, true),
		Out("EXS41G", "B738", 'M', "LPFR", "EKLAD1R", "29", "5423", "1245", 37000, none, true),
		Out("RYR6EK", "B738", 'M', "EIDW", "KUXEM1R", "31", "2241", "1235", 24000, GroundState::StartUp, true),
		Out("UAE20", "A388", 'J', "OMDB", "DESIG1S", "12", "2025", "1230", 39000, GroundState::Push, true),
		Out("LOG5WF", "E145", 'M', "EGPD", "POL5R", "57", "4632", "1225", 28000, GroundState::Taxi, true),
		Out("EZY39PB", "A320", 'M', "LFPG", "LISTO2S", "8", "7634", "1220", 33000, GroundState::Taxi, true),
		Out("VIR75Y", "A333", 'H', "KATL", "MONTY1R", "212", "2217", "1215", 38000, GroundState::Taxi, true),
		Out("EIN20P", "A320", 'M', "EIDW", "KUXEM1R", "24", "5432", "1212", 24000, GroundState::Taxi, true),
		Out("KLM60N", "E190", 'M', "EHAM", "DESIG1S", "21", "3051", "1210", 35000, GroundState::Taxi, true),
		In("EZY82VC", "A319", 'M', "EHAM", "DAYNE1M", "2", "4601", 2.1, 700, kClearedIls, Control::NotConcerned),
		In("RYR9ZT", "B738", 'M', "LEAL", "DAYNE1M", "33", "4603", 6.4, 2000, kClearedIls, Control::NotConcerned),
		In("DLH3KA", "A20N", 'M', "EDDF", "MIRSI1B", "10", "1022", 10.8, 3100, kClearedIls, Control::Mine),
		In("SHT4C", "A320", 'M', "EGLL", "DAYNE1M", "44", "5431", 17.0, 4100, 4000, Control::Mine),
		In("QTR27", "B77W", 'H', "OTHH", "MIRSI1B", "207", "3364", 24.0, 5600, 5000, Control::Mine),
		In("LOG66BJ", "AT76", 'M', "EGPE", "ROSUN1M", "", "4650", 29.0, 6900, 7000, Control::Mine),
		In("EXS7MR", "B738", 'M', "LEPA", "DAYNE1M", "", "6245", 34.0, 7000, 7000, Control::Mine),
		In("TOM53P", "B738", 'M', "LGKR", "DAYNE1M", "", "6250", 36.0, 8000, 8000, Control::Mine),
		In("EIN2AH", "AT76", 'M', "EIDW", "MIRSI1B", "", "7012", 48.0, 13000, 9000, Control::OfferedToMe),
		In("AFR52QC", "E190", 'M', "LFPG", "DAYNE1M", "", "7311", 71.0, 19000, 0, Control::Notified),
		In("SAS4603", "A20N", 'M', "ESSA", "ROSUN1M", "", "2716", 88.0, 24000, 0, Control::Notified),
		In("EZY17JB", "A320", 'M', "EGAA", "", "7", "4622", 0.6, 250, 0, Control::NotConcerned),
	};
	flights[9].route = "MONTY1R MONTY UN862 MEDOG";
	flights[14].verticalSpeed = -700;
	flights[14].control = Control::OfferedByMe;
	flights[14].nextController = "EGCC_TWR";
	flights[14].nextId = "MTW";
	flights[15].heading = 200;
	flights[15].speed = 160;
	flights[16].heading = 270;
	flights[16].speed = 180;
	flights[17].direct = "MIRSI";
	flights[23].groundSpeed = 14;
	flights[23].verticalSpeed = 0;
	flights[23].ground = GroundState::TaxiIn;

	Flight local = Out("GBZNN", "BE76", 'L', "EGCC", "", "", "7000", "1150", 0, none, false);
	local.rules = 'V';
	local.squawking = "7000";
	local.groundSpeed = 95;
	local.verticalSpeed = 0;
	local.altitude = 1200;
	local.fromOrigin = local.toDestination = 2.6;
	flights.push_back(local);
	Flight heli = local;
	heli.callsign = "GMPS15";
	heli.type = "EC45";
	heli.origin = heli.destination = "EGCB";
	heli.squawk = heli.squawking = "0032";
	heli.control = Control::Mine;
	heli.fromOrigin = heli.toDestination = 9.0;
	flights.push_back(heli);
	Flight gone = Out("DAL65", "A333", 'H', "KATL", "MONTY1R", "214", "2215", "1200", 37000, GroundState::Depart, true);
	gone.groundSpeed = 20;
	flights.push_back(gone);
	Flight away = Out("WUK4PD", "A21N", 'M', "EPKT", "DESIG1S", "209", "3055", "1155", 35000, GroundState::Depart, true);
	away.groundSpeed = 230;
	away.verticalSpeed = 2300;
	away.altitude = 3800;
	away.fromOrigin = 6.0;
	away.control = Control::Mine;
	away.nextController = "MAN_E_CTR";
	away.nextId = "MTR";
	flights.push_back(away);

	// A minute ago the last one was still on the ground.
	std::vector<Flight> before = flights;
	before.back().groundSpeed = 0;
	before.back().verticalSpeed = 0;
	before.back().fromOrigin = 0.4;
	before.back().control = Control::NotConcerned;
	desk.Update(before, At(12, 29, 10));
	desk.Perform(Position::Tower, "WUK4PD", Action::TakeOff);
	desk.Update(flights, At(12, 29, 30));

	const Position tower = Position::Tower, ground = Position::Ground, approach = Position::Approach;
	for (const Position combined : { Position::All, Position::TowerGround, Position::TowerGroundApproach })
	{
		for (const char* const callsign : { "KLM60N", "EIN20P", "VIR75Y" })
			desk.Perform(combined, callsign, Action::HoldingPoint);
		desk.Perform(combined, "DAL65", Action::LineUp);
		desk.Perform(combined, "EZY82VC", Action::Land);
		desk.Perform(combined, "EXS7MR", Action::Hold);
		desk.Perform(combined, "TOM53P", Action::Hold);
		desk.Cock(combined, "EIN20P");
	}
	desk.Perform(tower, "KLM60N", Action::HoldingPoint);
	desk.Perform(tower, "EIN20P", Action::HoldingPoint);
	desk.Perform(tower, "VIR75Y", Action::HoldingPoint);
	desk.Perform(ground, "KLM60N", Action::ToTower);
	desk.Perform(ground, "EIN20P", Action::ToTower);
	desk.Perform(ground, "VIR75Y", Action::ToTower);
	desk.Perform(tower, "DAL65", Action::LineUp);
	desk.Perform(tower, "EZY82VC", Action::Land);
	desk.Perform(approach, "EXS7MR", Action::Hold);
	desk.Perform(approach, "TOM53P", Action::Hold);
	desk.SetNote("VIR75Y", "slot 1236");
	desk.SetNote("EXS7MR", "EAT 1244");
	desk.SetNote("GBZNN", "circuits, right hand");
	desk.SetNote("UAE20", "J1");
	desk.SetService("GBZNN", "BS");
	for (const char* const callsign : { "EXS41G", "RYR6EK", "VIR75Y", "KLM60N", "DAL65", "QTR27", "RYR9ZT", "GBZNN" })
		desk.SetQnh(callsign, "1013");
	for (const char* const callsign : { "SHT8L", "EIN20P", "SHT4C", "GMPS15" })
		desk.SetQnh(callsign, "1014");		// before the last METAR
	desk.SetService("GMPS15", "TS");
	desk.SetNote("BAW37Z", "req start 1305");
	desk.Cock(tower, "EIN20P");
	desk.Cock(ground, "UAE20");
	desk.AddInfo(tower, BayId::TowerPending, "WIP TWY J SOUTH", InfoColour::Yellow);
	desk.AddInfo(approach, BayId::Transits, "WOODFORD OPEN", InfoColour::Orange);
	desk.AddInfo(ground, BayId::Arrivals, "STAND 27 CLOSED", InfoColour::Yellow);

	// Something written with the pen: "250" and a circle.
	const std::vector<Stroke> pen =
	{
		{ { 0.60f, 0.35f }, { 0.612f, 0.2f }, { 0.625f, 0.32f }, { 0.60f, 0.8f }, { 0.63f, 0.78f } },
		{ { 0.665f, 0.22f }, { 0.645f, 0.24f }, { 0.644f, 0.45f }, { 0.662f, 0.48f }, { 0.666f, 0.7f }, { 0.643f, 0.8f } },
		{ { 0.69f, 0.22f }, { 0.68f, 0.5f }, { 0.69f, 0.8f }, { 0.704f, 0.5f }, { 0.692f, 0.22f } },
	};
	for (const Stroke& stroke : pen)
		desk.AddInk(approach, "QTR27", stroke);
	desk.Update(flights, At(12, 30, 25));
}

inline Flight Through(const char* callsign, const char* type, char wake, const char* from, const char* to, const char* squawk, int altitude, int cleared, const char* entry, int entryLevel,
	int in, const char* exit, int exitLevel, int out, const char* next, Control control, const char* route)
{
	Flight flight;
	flight.callsign = callsign;
	flight.type = type;
	flight.wake = wake;
	flight.origin = from;
	flight.destination = to;
	flight.squawk = flight.squawking = squawk;
	flight.altitude = altitude;
	flight.cleared = cleared;
	flight.cruise = flight.filedCruise = 37000;
	flight.trueAirspeed = 450;
	flight.enroute = 95;
	flight.entryFix = entry;
	flight.entryLevel = entryLevel;
	flight.entryMinutes = in;
	flight.exitFix = exit;
	flight.exitLevel = exitLevel;
	flight.exitMinutes = out;
	flight.nextController = next;
	flight.nextId = std::string(next) == "LON_NW_CTR" ? "LNW" : std::string(next) == "BREST_CTR" ? "BR" : std::string(next) == "EIDW_CTR" ? "DC" : "";
	flight.control = control;
	flight.route = route;
	flight.radar = true;
	flight.groundSpeed = 440;
	flight.fromOrigin = 100.0;
	flight.toDestination = 300.0;
	return flight;
}

inline void FillSector(Desk& desk)
{
	desk.SetTransition(6000);
	std::vector<Flight> flights =
	{
		Through("BAW117", "B77W", 'H', "EGLL", "KJFK", "2205", 24000, 32000, "CPT", 24000, 0, "DIKAS", 32000, 11, "LON_NW_CTR", Control::Mine, "CPT5J CPT UL9 KENET UN14 MEDOG STU UP2 BAKUR"),
		Through("EIN16A", "A320", 'M', "EGLL", "EIDW", "7611", 28000, 28000, "CPT", 24000, 0, "DIKAS", 28000, 6, "LON_NW_CTR", Control::Mine, "CPT5J CPT UL9 STU UL18 SLANY"),
		Through("RYR40XC", "B738", 'M', "EIDW", "LEAL", "7352", 37000, 37000, "VATRY", 37000, 0, "NOTRO", 37000, 14, "BREST_CTR", Control::Mine, "NUPAN1A NUPAN UL18 SLANY UM17 BCN UN90 DAWLY N90 NOTRO"),
		Through("EZY61FB", "A319", 'M', "EGGD", "LEMG", "5277", 21000, 29000, "BADIM", 21000, 0, "NOTRO", 35000, 18, "BREST_CTR", Control::Mine, "BADIM1X BADIM N864 TELTU DCT NOTRO"),
		Through("SHT18H", "A320", 'M', "EGLL", "EGCC", "5442", 25000, 25000, "CPT", 15000, 0, "MONTY", 25000, 9, "MAN_W_CTR", Control::Mine, "WOD WOBUN HON N859 DAYNE"),
		Through("DLH8PK", "A321", 'M', "EDDM", "EGFF", "1035", 18000, 14000, "SAM", 24000, 0, "BCN", 16000, 7, "EGFF_APP", Control::Mine, "SAM Q63 BCN"),
		Through("VIR3N", "A35K", 'H', "KJFK", "EGLL", "2061", 39000, 39000, "DIKAS", 39000, 2, "OCK", 15000, 19, "LON_C_CTR", Control::OfferedToMe, "DOLUR DIKAS BCN OCK1A"),
		Through("AFR12VB", "A20N", 'M', "LFRS", "EIDW", "4133", 38000, 0, "NOTRO", 38000, 6, "VATRY", 38000, 21, "EIDW_CTR", Control::Coordinated, "NOTRO N90 DAWLY BCN VATRY"),
		Through("KLM935", "E295", 'M', "EHAM", "EIDW", "0455", 34000, 0, "WOTAN", 34000, 11, "SLANY", 34000, 25, "EIDW_CTR", Control::Notified, "REFSO L620 CLN L9 STU SLANY"),
		Through("ICE450", "B39M", 'M', "BIKF", "EGLL", "6677", 35000, 0, "MONTY", 35000, 17, "OCK", 15000, 33, "LON_C_CTR", Control::Notified, "RATSU MONTY OCK1A"),
		Through("GEOFF", "PA46", 'L', "EGHH", "EGNM", "5013", 19000, 19000, "SAM", 19000, 0, "MONTY", 19000, 16, "MAN_W_CTR", Control::Mine, "SAM MALBY MONTY"),
		Through("TOM8JT", "B38M", 'M', "GCRR", "EGBB", "3412", 26000, 0, "NOTRO", 38000, 0, "HON", 15000, 3, "EGBB_APP", Control::OfferedByMe, "NOTRO DAWLY HON"),
	};
	flights[2].heading = 165;
	flights[5].direct = "BCN";
	flights[4].speed = 280;
	desk.Update(flights, At(12, 30, 0));
	desk.Perform(Position::Area, "SHT18H", Action::Hold);
	desk.SetNote("RYR40XC", "ride rpts FL370");
	desk.SetService("GEOFF", "DS");
	desk.Update(flights, At(12, 30, 25));
}

// Jersey as in the photographs, for its Tower and for its radar controller.
inline void FillJersey(Desk& desk)
{
	desk.SetAirports({ "EGJJ" });
	desk.SetTransition(6000);
	desk.SetPressure("EGJJ", "Q1024");
	desk.SetRunways({ { "EGJJ", "26", true, true, 49.21, -2.18 } });
	const GroundState none = GroundState::None;
	const auto out = [](const char* callsign, const char* type, char wake, const char* to, const char* sid, const char* stand, const char* squawk, const char* time, int cruise, GroundState ground, bool clearance, int towards)
	{
		Flight flight = Out(callsign, type, wake, to, sid, stand, squawk, time, cruise, ground, clearance);
		flight.origin = "EGJJ";
		flight.departureRunway = "26";
		flight.towards = towards;
		flight.nextController = "EGJJ_C_APP";
		flight.nextId = "JJC";
		flight.nextFrequency = "125.205";
		return flight;
	};
	const auto in = [](const char* callsign, const char* type, char wake, const char* from, const char* star, const char* squawk, double distance, int altitude, int cleared, Control control, int bearing)
	{
		Flight flight = In(callsign, type, wake, from, star, "", squawk, distance, altitude, cleared, control);
		flight.destination = "EGJJ";
		flight.arrivalRunway = "26";
		flight.bearing = bearing;
		flight.nextController = "EGJJ_APP";
		flight.nextId = "JJR";
		flight.nextFrequency = "120.305";
		return flight;
	};
	std::vector<Flight> flights =
	{
		out("NJU644N", "C56X", 'L', "EGBB", "RST2C", "", "1206", "1210", 15000, GroundState::Taxi, true, 10),
		out("EZY38DB", "A320", 'M', "EGKK", "ORTAC2C", "11", "5241", "1225", 23000, GroundState::Taxi, true, 40),
		out("BAW9TK", "A319", 'M', "EGLL", "ORTAC2C", "8", "5243", "1235", 23000, GroundState::Push, true, 40),
		out("LOG41CJ", "AT76", 'M', "EGHI", "ORTAC2C", "4", "5246", "1240", 9000, none, true, 20),
		out("EZY61PV", "A320", 'M', "EGGP", "SKERY2C", "10", "", "1255", 32000, none, false, 350),
		out("GJSYA", "PA28", 'L', "LFRD", "", "", "", "1300", 0, none, false, 180),
		in("BAW2773", "A320", 'M', "EGLL", "ORTAC1J", "5230", 4.1, 1300, kClearedIls, Control::NotConcerned, 90),
		in("EXS1EA", "B738", 'M', "EGCC", "SKERY1J", "5233", 9.4, 3000, 3000, Control::NotConcerned, 60),
		in("EZY74NG", "A20N", 'M', "EGNT", "SKERY1J", "5235", 22.0, 7000, 6000, Control::NotConcerned, 340),
		in("NFA81R", "DA62", 'L', "LFRD", "", "5237", 27.0, 5000, 4000, Control::OfferedToMe, 170),
		in("BAW45KM", "A319", 'M', "EGLL", "ORTAC1J", "5250", 48.0, 16000, 9000, Control::Mine, 20),
		in("EZY19XA", "A320", 'M', "EGGW", "ORTAC1J", "5252", 66.0, 20000, 0, Control::Notified, 25),
		in("VJT773", "GLEX", 'M', "LFMN", "", "5254", 70.0, 24000, 0, Control::Notified, 110),
		in("DLH4RX", "E190", 'M', "EDDL", "", "5256", 44.0, 15000, 10000, Control::Mine, 80),
		in("RYR3CP", "B738", 'M', "LEPA", "", "5258", 52.0, 17000, 11000, Control::Mine, 175),
		in("GOJSY", "C172", 'L', "EGTE", "", "7010", 40.0, 2000, 0, Control::Notified, 330),
	};
	flights[15].rules = flights[5].rules = 'V';
	flights[15].cruise = 0;
	flights[3].cleared = 5000;

	Flight away = out("LOG66EK", "AT76", 'M', "EGHI", "ORTAC2C", "", "5247", "1200", 9000, GroundState::Depart, true, 20);
	away.groundSpeed = 180;
	away.altitude = 3100;
	away.verticalSpeed = 1400;
	away.fromOrigin = 5.0;
	flights.push_back(away);
	Flight guernsey = out("AUR2DH", "AT76", 'M', "EGKK", "ORTAC1W", "", "5261", "1220", 17000, GroundState::Taxi, true, 40);
	guernsey.origin = "EGJB";
	guernsey.departureRunway = "27";
	flights.push_back(guernsey);
	Flight domestic = out("AUR521", "D228", 'L', "EGJB", "", "", "1203", "1158", 2000, GroundState::Depart, true, 310);
	domestic.groundSpeed = 160;
	domestic.altitude = 2000;
	domestic.fromOrigin = 11.0;
	domestic.toDestination = 14.0;
	domestic.control = Control::Mine;
	flights.push_back(domestic);
	Flight over = Through("RYR8GK", "B738", 'M', "EIDW", "LEMD", "2217", 19000, 19000, "SKERY", 19000, -1, "DIN", 19000, 9, "LFRR_CTR", Control::Mine, "SKERY DIN");
	over.nextFrequency = "125.500";
	over.bearing = 300;
	flights.push_back(over);
	Flight west = Through("EIN44M", "A320", 'M', "EICK", "LFPG", "2231", 21000, 0, "TUNIT", 21000, 6, "LUSIT", 21000, 17, "LFRR_CTR", Control::Notified, "TUNIT LUSIT");
	west.bearing = 275;
	flights.push_back(west);

	Flight circuit = out("GJCKT", "C172", 'L', "EGJJ", "", "", "7010", "1150", 0, GroundState::Depart, true, 0);
	circuit.rules = 'V';
	circuit.groundSpeed = 90;
	circuit.altitude = 1000;
	circuit.verticalSpeed = 300;
	circuit.fromOrigin = circuit.toDestination = 1.5;
	flights.push_back(circuit);
	flights[2].remarks = "PBN/B1D1 DOF/270101 RMK/PAX FLT AO4DT /V/";
	flights[3].remarks = "RMK/AO4DT";

	std::vector<Flight> before = flights;
	before[16].groundSpeed = 0;
	before[16].verticalSpeed = 0;
	before[16].fromOrigin = 0.4;
	desk.Update(before, At(12, 6, 10));
	desk.Perform(Position::JerseyTower, "LOG66EK", Action::TakeOff);
	desk.Update(flights, At(12, 8, 30));
	const Position tower = Position::JerseyTower;
	desk.Perform(tower, "NJU644N", Action::HoldingPoint);
	desk.Perform(tower, "NJU644N", Action::LineUp);
	desk.SetPoint("NJU644N", "A1");
	desk.SetNote("NJU644N", "A04DT");
	desk.SetAtis("NJU644N", "I");
	desk.SetQnh("NJU644N", "1024");
	desk.SetPoint("EZY38DB", "A");
	desk.SetAtis("EZY38DB", "I");
	desk.SetQnh("EZY38DB", "1023");
	desk.SetQnh("BAW45KM", "1024");
	desk.SetService("GOJSY", "BS");
	desk.SetInformation("I");
	desk.SetReleased("NJU644N", Released::Yes);
	desk.SetReleased("EZY38DB", Released::Asked);
	desk.SetSlot("BAW9TK", "1250", false);
	desk.SetSlot("LOG41CJ", "", true);
	desk.SetInstead("EZY38DB", "L180");
	desk.Perform(tower, "GJCKT", Action::Airborne);
	desk.Move(tower, "EXS1EA", BayId::Final, "");
	desk.Move(tower, "BAW2773", BayId::Runway, "");
	desk.SetAtis("BAW2773", "H");
	desk.SetQnh("BAW2773", "1024");
	desk.AddInfo(tower, BayId::Pending, "RESCUE6", InfoColour::Orange);
	desk.Update(flights, At(12, 10, 25));
}

} // namespace Sample
