#include "FlightSource.hpp"

#include "Codes.hpp"

#include <algorithm>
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

Flight Read(CPlugIn& euroscope, const CFlightPlan& plan, Control control, int transition)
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
	flight.trueAirspeed = filed.GetTrueAirspeed();
	flight.enroute = std::atoi(Text(filed.GetEnrouteHours()).c_str()) * 60 + std::atoi(Text(filed.GetEnrouteMinutes()).c_str());

	flight.squawk = Text(assigned.GetSquawk());
	if (flight.squawk == "0000")
		flight.squawk.clear();		// EuroScope has not given one
	flight.stand = Text(assigned.GetFlightStripAnnotation(kStandAnnotation));
	flight.pad = Text(assigned.GetScratchPadString());
	flight.cleared = assigned.GetClearedAltitude();
	flight.heading = assigned.GetAssignedHeading();
	flight.speed = assigned.GetAssignedSpeed();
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
	}
	flight.fromOrigin = plan.GetDistanceFromOrigin();
	flight.toDestination = plan.GetDistanceToDestination();

	flight.control = control;
	flight.tracker = Text(plan.GetTrackingControllerId());
	flight.nextController = Text(control == Control::OfferedByMe ? plan.GetHandoffTargetControllerCallsign() : plan.GetCoordinatedNextController());
	if (!flight.nextController.empty())
	{
		const CController next = euroscope.ControllerSelect(flight.nextController.c_str());
		if (next.IsValid())
			flight.nextId = Text(next.GetPositionId());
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
	return Read(euroscope, plan, ControlOf(plan), euroscope.GetTransitionAltitude());
}

std::vector<Flight> CollectFlights(CPlugIn& euroscope, const Desk& desk)
{
	std::vector<Flight> flights;
	const int transition = euroscope.GetTransitionAltitude();
	for (CFlightPlan plan = euroscope.FlightPlanSelectFirst(); plan.IsValid(); plan = euroscope.FlightPlanSelectNext(plan))
	{
		// Most of the aircraft in sight are of no concern, and this runs every second.
		if (plan.GetFPState() == FLIGHT_PLAN_STATE_TERMINATED && plan.GetState() == FLIGHT_PLAN_STATE_NON_CONCERNED && !TargetOf(euroscope, plan).IsValid())
			continue;
		const Control control = ControlOf(plan);
		const CFlightPlanData filed = plan.GetFlightPlanData();
		const std::string callsign = Text(plan.GetCallsign());
		if (!callsign.empty() && desk.Wants(callsign, Text(filed.GetOrigin()), Text(filed.GetDestination()), control))
			flights.push_back(Read(euroscope, plan, control, transition));
	}
	return flights;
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
			const std::string airport = Text(element.GetAirportName());	// "EGCC Manchester"
			runway.airport = airport.substr(0, airport.find(' '));
			runway.name = Text(element.GetRunwayName(end));
			runway.name.erase(runway.name.find_last_not_of(' ') + 1);
			runways.push_back(runway);
		}
	}
	return runways;
}

} // namespace ESFlightStripBay
