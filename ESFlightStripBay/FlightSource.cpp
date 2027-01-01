#include "FlightSource.hpp"

#include "Codes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ESFlightStripBay
{
namespace
{

using namespace EuroScopePlugIn;

// The UK Controller Plugin keeps the stand it has assigned here.
const int kStandAnnotation = 3;

std::string Text(const char* text)
{
	return text == nullptr ? std::string() : std::string(text);
}

// The code in front of a name such as "EGCC Manchester".
std::string CodeOf(const std::string& airport)
{
	return airport.substr(0, airport.find(' '));
}

Control ControlOf(const CFlightPlan& plan)
{
	switch (plan.GetState())
	{
	case FLIGHT_PLAN_STATE_NOTIFIED: return Control::Notified;
	case FLIGHT_PLAN_STATE_COORDINATED: return Control::Coordinated;
	case FLIGHT_PLAN_STATE_TRANSFER_TO_ME_INITIATED: return Control::OfferedToMe;
	case FLIGHT_PLAN_STATE_TRANSFER_FROM_ME_INITIATED: return Control::OfferedByMe;
	case FLIGHT_PLAN_STATE_ASSUMED: return Control::Mine;
	case FLIGHT_PLAN_STATE_REDUNDANT: return Control::Redundant;
	default: return plan.GetTrackingControllerIsMe() ? Control::Mine : Control::NotConcerned;
	}
}

// EuroScope only correlates a target that squawks as it expects. The strips are also about those
// who do not, such as a departure that has no code yet or has its transponder off.
CRadarTarget TargetOf(const CPlugIn& euroscope, const CFlightPlan& plan)
{
	const CRadarTarget correlated = plan.GetCorrelatedRadarTarget();
	const char* const callsign = plan.GetCallsign();
	return correlated.IsValid() || callsign == nullptr ? correlated : euroscope.RadarTargetSelect(callsign);
}

// The first course of the shortest way, in degrees.
int BearingTo(const ActiveRunway& home, const CPosition& there)
{
	const double degree = 3.14159265358979 / 180.0;
	const double from = home.latitude * degree, to = there.m_Latitude * degree, turn = (there.m_Longitude - home.longitude) * degree;
	const double course = std::atan2(std::sin(turn) * std::cos(to), std::cos(from) * std::sin(to) - std::sin(from) * std::cos(to) * std::cos(turn));
	return (static_cast<int>(std::lround(course / degree)) + 360) % 360;
}

Flight Read(CPlugIn& euroscope, const CFlightPlan& plan, Control control, int transition, const ActiveRunway* home)
{
	Flight flight;
	const CFlightPlanData filed = plan.GetFlightPlanData();
	const CFlightPlanControllerAssignedData assigned = plan.GetControllerAssignedData();
	flight.callsign = Text(plan.GetCallsign());
	flight.type = Text(filed.GetAircraftFPType());
	flight.wake = filed.GetAircraftWtc();
	flight.rules = Text(filed.GetPlanType()) == "V" ? 'V' : 'I';
	flight.origin = Text(filed.GetOrigin());
	flight.destination = Text(filed.GetDestination());
	flight.route = Text(filed.GetRoute());
	flight.sid = Text(filed.GetSidName());
	flight.star = Text(filed.GetStarName());
	flight.departureRunway = Text(filed.GetDepartureRwy());
	flight.arrivalRunway = Text(filed.GetArrivalRwy());
	flight.departureTime = Text(filed.GetEstimatedDepartureTime());
	if (flight.departureTime.size() < 4)
		flight.departureTime.insert(0, flight.departureTime.empty() ? 0 : 4 - flight.departureTime.size(), '0');
	flight.cruise = plan.GetFinalAltitude();
	flight.filedCruise = filed.GetFinalAltitude();
	flight.trueAirspeed = filed.GetTrueAirspeed();
	flight.remarks = Text(filed.GetRemarks());
	flight.enroute = std::atoi(Text(filed.GetEnrouteHours()).c_str()) * 60 + std::atoi(Text(filed.GetEnrouteMinutes()).c_str());

	flight.squawk = Text(assigned.GetSquawk());
	if (flight.squawk == "0000")
		flight.squawk.clear();		// EuroScope has not given one
	flight.stand = Text(assigned.GetFlightStripAnnotation(kStandAnnotation));
	flight.pad = Text(assigned.GetScratchPadString());
	flight.cleared = assigned.GetClearedAltitude();
	flight.heading = assigned.GetAssignedHeading();
	flight.speed = assigned.GetAssignedSpeed();
	flight.mach = assigned.GetAssignedMach();
	flight.direct = Text(assigned.GetDirectToPointName());
	flight.ground = ParseGroundState(Text(plan.GetGroundState()));
	flight.clearance = plan.GetClearenceFlag();

	const CRadarTarget target = TargetOf(euroscope, plan);
	const CRadarTargetPositionData position = target.IsValid() ? target.GetPosition() : CRadarTargetPositionData();
	if (position.IsValid())
	{
		flight.radar = true;
		flight.squawking = Text(position.GetSquawk());
		flight.altitude = position.GetPressureAltitude() <= transition ? position.GetPressureAltitude() : position.GetFlightLevel();
		flight.groundSpeed = position.GetReportedGS();
		flight.verticalSpeed = target.GetVerticalSpeed();
		if (home != nullptr)
			flight.bearing = BearingTo(*home, position.GetPosition());
	}
	flight.fromOrigin = plan.GetDistanceFromOrigin();
	flight.toDestination = plan.GetDistanceToDestination();
	if (home != nullptr)
	{
		const CFlightPlanExtractedRoute whole = plan.GetExtractedRoute();
		if (whole.GetPointsNumber() > 1)
			flight.towards = BearingTo(*home, whole.GetPointPosition(whole.GetPointsNumber() - 1));
		const std::string star = flight.star.substr(0, flight.star.find_first_of("0123456789"));
		for (int i = 0; i < whole.GetPointsNumber() && star.size() >= 3 && flight.starBearing < 0; ++i)
			if (const std::string name = Text(whole.GetPointName(i)); name == star || (star.size() == 3 && name.size() == 5 && name.compare(0, 3, star) == 0))
				flight.starBearing = BearingTo(*home, whole.GetPointPosition(i));
	}

	flight.control = control;
	flight.tracker = Text(plan.GetTrackingControllerId());
	flight.nextController = Text(control == Control::OfferedByMe ? plan.GetHandoffTargetControllerCallsign() : plan.GetCoordinatedNextController());
	if (!flight.nextController.empty())
	{
		const CController next = euroscope.ControllerSelect(flight.nextController.c_str());
		if (next.IsValid())
		{
			char frequency[16];
			std::snprintf(frequency, sizeof(frequency), "%.3f", next.GetPrimaryFrequency());
			flight.nextId = Text(next.GetPositionId());
			flight.nextFrequency = frequency;
		}
	}
	if (control == Control::NotConcerned)
		return flight;

	flight.entryFix = Text(plan.GetEntryCoordinationPointName());
	flight.entryLevel = plan.GetEntryCoordinationAltitude();
	flight.entryMinutes = plan.GetSectorEntryMinutes();
	flight.exitFix = Text(plan.GetExitCoordinationPointName());
	if (flight.exitFix.empty())
		flight.exitFix = Text(plan.GetNextCopxPointName());
	flight.exitLevel = plan.GetExitCoordinationAltitude();
	flight.exitMinutes = plan.GetSectorExitMinutes();

	const CFlightPlanExtractedRoute route = plan.GetExtractedRoute();
	const int points = route.GetPointsNumber();
	for (int i = std::max(0, route.GetPointsCalculatedIndex() + 1); i < points && flight.fixes.size() < 40; ++i)
	{
		const std::string name = Text(route.GetPointName(i));
		if (!name.empty() && (flight.fixes.empty() || flight.fixes.back() != name))
			flight.fixes.push_back(name);
	}
	return flight;
}

} // namespace

Flight ReadFlight(CPlugIn& euroscope, const CFlightPlan& plan)
{
	return Read(euroscope, plan, ControlOf(plan), euroscope.GetTransitionAltitude(), nullptr);
}

std::vector<Flight> CollectFlights(CPlugIn& euroscope, const Desk& desk)
{
	std::vector<Flight> flights;
	const int transition = euroscope.GetTransitionAltitude();
	const ActiveRunway* const home = desk.Home();
	for (CFlightPlan plan = euroscope.FlightPlanSelectFirst(); plan.IsValid(); plan = euroscope.FlightPlanSelectNext(plan))
	{
		// Most of the aircraft in sight are of no concern, and this runs every second.
		if (plan.GetFPState() == FLIGHT_PLAN_STATE_TERMINATED && plan.GetState() == FLIGHT_PLAN_STATE_NON_CONCERNED && !TargetOf(euroscope, plan).IsValid())
			continue;
		const Control control = ControlOf(plan);
		const CFlightPlanData filed = plan.GetFlightPlanData();
		const std::string callsign = Text(plan.GetCallsign());
		if (!callsign.empty() && desk.Wants(callsign, Text(filed.GetOrigin()), Text(filed.GetDestination()), control))
			flights.push_back(Read(euroscope, plan, control, transition, home));
	}
	return flights;
}

std::vector<std::string> CollectActiveAirports(CPlugIn& euroscope)
{
	std::vector<std::string> airports;
	euroscope.SelectActiveSectorfile();
	for (CSectorElement element = euroscope.SectorFileElementSelectFirst(SECTOR_ELEMENT_AIRPORT); element.IsValid();
		element = euroscope.SectorFileElementSelectNext(element, SECTOR_ELEMENT_AIRPORT))
	{
		if (!element.IsElementActive(true) && !element.IsElementActive(false))
			continue;
		const std::string code = CodeOf(Text(element.GetName()));
		if (!code.empty() && std::find(airports.begin(), airports.end(), code) == airports.end())
			airports.push_back(code);
	}
	return airports;
}

std::vector<ActiveRunway> CollectRunways(CPlugIn& euroscope)
{
	std::vector<ActiveRunway> runways;
	euroscope.SelectActiveSectorfile();
	for (CSectorElement element = euroscope.SectorFileElementSelectFirst(SECTOR_ELEMENT_RUNWAY); element.IsValid();
		element = euroscope.SectorFileElementSelectNext(element, SECTOR_ELEMENT_RUNWAY))
	{
		for (int end = 0; end < 2; ++end)
		{
			ActiveRunway runway;
			runway.departures = element.IsElementActive(true, end);
			runway.arrivals = element.IsElementActive(false, end);
			if (!runway.departures && !runway.arrivals)
				continue;
			runway.airport = CodeOf(Text(element.GetAirportName()));
			runway.name = Text(element.GetRunwayName(end));
			runway.name.erase(runway.name.find_last_not_of(' ') + 1);
			CPosition threshold;
			if (element.GetPosition(&threshold, end))
			{
				runway.latitude = threshold.m_Latitude;
				runway.longitude = threshold.m_Longitude;
			}
			runways.push_back(runway);
		}
	}
	return runways;
}

} // namespace ESFlightStripBay
