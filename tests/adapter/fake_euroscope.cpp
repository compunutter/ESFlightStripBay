// A stand-in for EuroScope that the finished plugin is run in: just enough of its interface to
// have aircraft, controllers and runways, and to see what the plugin does to them.
//   run <ESFlightStripBay.dll> [folder for pictures]
// All of it happens on a desktop of its own, so nothing of it can be seen or gets in the way.
#include <winsock2.h>
#include <windows.h>
#include <gdiplus.h>

#pragma comment(lib, "ws2_32.lib")

#include "EuroScopePlugIn.h"		// a copy that exports instead of imports, made by build.ps1

#include "../sample.hpp"
#include "../../ESFlightStripBay/BayWindow.hpp"
#include "../../ESFlightStripBay/Codes.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using ESFlightStripBay::Control;
using ESFlightStripBay::Flight;
using ESFlightStripBay::GroundState;

namespace
{

struct Aircraft
{
	Flight flight;
	std::string pad;			// the scratch pad
	std::string by;				// callsign of who tracks it
	bool correlated = true;
	EuroScopePlugIn::CPosition there;
};

struct Airport
{
	std::string name;
	bool arrivals, departures;
};

struct Runway
{
	std::string airport, names[2];
	bool arrivals[2], departures[2];
};

struct Controller
{
	std::string callsign, id;
	double frequency;
	bool controls;
};

// Something that was sent to the server and is not back yet.
struct Sent
{
	std::string callsign, code;
	int seconds;
};

struct World
{
	std::vector<Aircraft> aircraft;
	std::vector<Controller> controllers = {
		{ "EGCC_TWR", "MTW", 118.625, true }, { "EGCC_GND", "MGD", 121.855, true }, { "MAN_E_CTR", "MNE", 133.8, true },
		{ "MAN_W_CTR", "MNW", 128.055, true }, { "EGCC_ATIS", "ATI", 128.175, true }, { "EGLL_OBS", "OBS", 199.998, false } };
	// Runways stay active at an airport that no longer is, as at Leeds.
	std::vector<Airport> airports = { { "EGCC", true, true }, { "EGGP", true, false }, { "EGNM", false, false } };
	std::vector<Runway> runways = {
		{ "EGNM Leeds", { "14", "32" }, { false, true }, { false, true } },
		{ "EGCC Manchester", { "05L", "23R" }, { false, true }, { false, false } },
		{ "EGCC Manchester", { "05R", "23L" }, { false, false }, { false, true } },
		{ "EGGP Liverpool", { "09", "27" }, { false, true }, { false, true } },
		{ "EGNT Newcastle", { "07", "25" }, { false, false }, { false, false } } };
	std::map<std::string, std::string> settings;
	std::vector<std::string> messages, log, functions, items;
	bool unread = false;
	std::vector<Sent> sent;
	POINT point = {};					// where a function of another plugin was asked for
	std::vector<std::string> popup;		// "DS Deconfliction 5", with a * when it is the current one
	std::string asel;
	std::string myself = "EGCC_TWR";
	int connection = EuroScopePlugIn::CONNECTION_TYPE_DIRECT;
	int saved = 0;
	int answer = 0;				// seconds until the server knows
	bool sectorSelected = false;
};

World g_World;
int g_Failed = 0, g_Checked = 0;

#define CHECK(condition) \
	do { ++g_Checked; if (!(condition)) { ++g_Failed; std::printf("FAILED line %d: %s\n", __LINE__, #condition); } } while (false)

// Handles are one more than the number of the thing, so that none of them is null.
Aircraft* Of(void* handle) { return handle == nullptr ? nullptr : &g_World.aircraft[reinterpret_cast<std::size_t>(handle) - 1]; }
void* HandleOf(const std::string& callsign)
{
	for (std::size_t i = 0; i < g_World.aircraft.size(); ++i)
		if (g_World.aircraft[i].flight.callsign == callsign)
			return reinterpret_cast<void*>(i + 1);
	return nullptr;
}
Flight& Get(const std::string& callsign) { return Of(HandleOf(callsign))->flight; }

bool Log(const std::string& text)
{
	g_World.log.push_back(text);
	return true;
}

// The codes, as in EuroScope 3.2's own table of them.
bool Apply(Flight& flight, const std::string& code)
{
	if (code == "CLEA" || code == "NOTC")
		flight.clearance = code == "CLEA";
	else if (code == "NSTS" || code == "STUP" || code == "ST-UP" || code == "PUSH" || code == "TAXI" || code == "DEPA" || code == "ARR" || code == "TXIN" || code == "PARK")
		flight.ground = ESFlightStripBay::ParseGroundState(code);
	else
		return false;
	return true;
}

// EuroScope lets nobody change an aircraft that another controller is tracking.
bool Locked(void* handle) { return !Of(handle)->by.empty() && Of(handle)->by != g_World.myself; }

} // namespace

// The members of these classes are private, but each of them is only a handle or two.
template <typename Class> Class WithHandle(void* first)
{
	Class object;
	void* const handles[2] = { first, first };
	std::memcpy(&object, handles, sizeof(Class) < sizeof handles ? sizeof(Class) : sizeof handles);
	return object;
}
template <typename Class> void* HandleIn(const Class& object)
{
	void* handle;
	std::memcpy(&handle, &object, sizeof handle);
	return handle;
}

namespace EuroScopePlugIn
{

const char* CRadarTargetPositionData::GetSquawk(void) const { return Of(HandleIn(*this))->flight.squawking.c_str(); }
CPosition CRadarTargetPositionData::GetPosition(void) const { return Of(HandleIn(*this))->there; }
int CRadarTargetPositionData::GetPressureAltitude(void) const { return Of(HandleIn(*this))->flight.altitude; }
int CRadarTargetPositionData::GetFlightLevel(void) const { return Of(HandleIn(*this))->flight.altitude; }
int CRadarTargetPositionData::GetReportedGS(void) const { return Of(HandleIn(*this))->flight.groundSpeed; }
CRadarTargetPositionData CRadarTarget::GetPosition(void) const { return WithHandle<CRadarTargetPositionData>(HandleIn(*this)); }
int CRadarTarget::GetVerticalSpeed(void) const { return Of(HandleIn(*this))->flight.verticalSpeed; }

const char* CFlightPlanData::GetPlanType(void) const { return Of(HandleIn(*this))->flight.rules == 'V' ? "V" : "I"; }
const char* CFlightPlanData::GetRemarks(void) const { return Of(HandleIn(*this))->flight.remarks.c_str(); }
char CFlightPlanData::GetAircraftWtc(void) const { return Of(HandleIn(*this))->flight.wake; }
const char* CFlightPlanData::GetAircraftFPType(void) const { return Of(HandleIn(*this))->flight.type.c_str(); }
const char* CFlightPlanData::GetOrigin(void) const { return Of(HandleIn(*this))->flight.origin.c_str(); }
const char* CFlightPlanData::GetDestination(void) const { return Of(HandleIn(*this))->flight.destination.c_str(); }
const char* CFlightPlanData::GetRoute(void) const { return Of(HandleIn(*this))->flight.route.c_str(); }
const char* CFlightPlanData::GetSidName(void) const { return Of(HandleIn(*this))->flight.sid.c_str(); }
const char* CFlightPlanData::GetStarName(void) const { return Of(HandleIn(*this))->flight.star.c_str(); }
const char* CFlightPlanData::GetDepartureRwy(void) const { return Of(HandleIn(*this))->flight.departureRunway.c_str(); }
const char* CFlightPlanData::GetArrivalRwy(void) const { return Of(HandleIn(*this))->flight.arrivalRunway.c_str(); }
const char* CFlightPlanData::GetEstimatedDepartureTime(void) const { return Of(HandleIn(*this))->flight.departureTime.c_str(); }
int CFlightPlanData::GetFinalAltitude(void) const { return Of(HandleIn(*this))->flight.filedCruise; }
int CFlightPlanData::GetTrueAirspeed(void) const { return Of(HandleIn(*this))->flight.trueAirspeed; }
const char* CFlightPlanData::GetEnrouteHours(void) const { static std::string text; return (text = std::to_string(Of(HandleIn(*this))->flight.enroute / 60)).c_str(); }
const char* CFlightPlanData::GetEnrouteMinutes(void) const { static std::string text; return (text = std::to_string(Of(HandleIn(*this))->flight.enroute % 60)).c_str(); }

int CFlightPlanExtractedRoute::GetPointsNumber(void) const { return static_cast<int>(Of(HandleIn(*this))->flight.fixes.size()); }
int CFlightPlanExtractedRoute::GetPointsCalculatedIndex(void) const { return -1; }
CPosition CFlightPlanExtractedRoute::GetPointPosition(int) const { return Of(HandleIn(*this))->there; }
const char* CFlightPlanExtractedRoute::GetPointName(int Index) const { return Of(HandleIn(*this))->flight.fixes[Index].c_str(); }

const char* CFlightPlanControllerAssignedData::GetSquawk(void) const { return Of(HandleIn(*this))->flight.squawk.c_str(); }
int CFlightPlanControllerAssignedData::GetClearedAltitude(void) const { return Of(HandleIn(*this))->flight.cleared; }
int CFlightPlanControllerAssignedData::GetAssignedMach(void) const { return Of(HandleIn(*this))->flight.mach; }
int CFlightPlanControllerAssignedData::GetAssignedSpeed(void) const { return Of(HandleIn(*this))->flight.speed; }
int CFlightPlanControllerAssignedData::GetAssignedHeading(void) const { return Of(HandleIn(*this))->flight.heading; }
const char* CFlightPlanControllerAssignedData::GetDirectToPointName(void) const { return Of(HandleIn(*this))->flight.direct.c_str(); }
const char* CFlightPlanControllerAssignedData::GetScratchPadString(void) const { return Of(HandleIn(*this))->pad.c_str(); }
const char* CFlightPlanControllerAssignedData::GetFlightStripAnnotation(int Index) const { return Index == 3 ? Of(HandleIn(*this))->flight.stand.c_str() : ""; }

#define UNLESS_LOCKED if (Locked(HandleIn(*this))) return false; Aircraft& aircraft = *Of(HandleIn(*this)); const std::string& callsign = aircraft.flight.callsign
bool CFlightPlanControllerAssignedData::SetSquawk(const char* sSquawk) { UNLESS_LOCKED; aircraft.flight.squawk = sSquawk; return Log(callsign + " squawk " + sSquawk); }
bool CFlightPlanControllerAssignedData::SetClearedAltitude(int ClearedAltitude) { UNLESS_LOCKED; aircraft.flight.cleared = ClearedAltitude; return Log(callsign + " level " + std::to_string(ClearedAltitude)); }
bool CFlightPlanControllerAssignedData::SetFinalAltitude(int FinalAltitude) { UNLESS_LOCKED; if (FinalAltitude > 0) aircraft.flight.cruise = FinalAltitude; return Log(callsign + " cruise " + std::to_string(FinalAltitude)); }
bool CFlightPlanControllerAssignedData::SetAssignedMach(int AssignedMach) { UNLESS_LOCKED; aircraft.flight.mach = AssignedMach; return Log(callsign + " mach " + std::to_string(AssignedMach)); }
bool CFlightPlanControllerAssignedData::SetAssignedSpeed(int AssignedSpeed) { UNLESS_LOCKED; aircraft.flight.speed = AssignedSpeed; return Log(callsign + " speed " + std::to_string(AssignedSpeed)); }
bool CFlightPlanControllerAssignedData::SetAssignedHeading(int AssignedHeading) { UNLESS_LOCKED; aircraft.flight.heading = AssignedHeading; return Log(callsign + " heading " + std::to_string(AssignedHeading)); }
bool CFlightPlanControllerAssignedData::SetDirectToPointName(const char* sPointName) { UNLESS_LOCKED; aircraft.flight.direct = sPointName; return Log(callsign + " direct " + sPointName); }
bool CFlightPlanControllerAssignedData::SetScratchPadString(const char* sString)
{
	UNLESS_LOCKED;
	Flight unused = aircraft.flight;
	aircraft.pad = sString;
	if (!Apply(unused, sString))
		return true;
	if (g_World.answer > 0)
		g_World.sent.push_back({ callsign, sString, g_World.answer });
	else
		Apply(aircraft.flight, sString);
	return Log(callsign + " " + sString);
}

int CFlightPlan::GetState(void) const
{
	switch (Of(HandleIn(*this))->flight.control)
	{
	case Control::Notified: return FLIGHT_PLAN_STATE_NOTIFIED;
	case Control::Coordinated: return FLIGHT_PLAN_STATE_COORDINATED;
	case Control::OfferedToMe: return FLIGHT_PLAN_STATE_TRANSFER_TO_ME_INITIATED;
	case Control::OfferedByMe: return FLIGHT_PLAN_STATE_TRANSFER_FROM_ME_INITIATED;
	case Control::Mine: return FLIGHT_PLAN_STATE_ASSUMED;
	case Control::Redundant: return FLIGHT_PLAN_STATE_REDUNDANT;
	default: return FLIGHT_PLAN_STATE_NON_CONCERNED;
	}
}
const char* CFlightPlan::GetCallsign(void) const { return Of(HandleIn(*this))->flight.callsign.c_str(); }
int CFlightPlan::GetFPState(void) const { return FLIGHT_PLAN_STATE_SIMULATED; }
const char* CFlightPlan::GetTrackingControllerId(void) const { return Of(HandleIn(*this))->flight.tracker.c_str(); }
bool CFlightPlan::GetTrackingControllerIsMe(void) const { return Of(HandleIn(*this))->by == g_World.myself; }
const char* CFlightPlan::GetHandoffTargetControllerCallsign(void) const { return Of(HandleIn(*this))->flight.nextController.c_str(); }
double CFlightPlan::GetDistanceToDestination(void) const { return Of(HandleIn(*this))->flight.toDestination; }
double CFlightPlan::GetDistanceFromOrigin(void) const { return Of(HandleIn(*this))->flight.fromOrigin; }
const char* CFlightPlan::GetNextCopxPointName(void) const { return "NEXT"; }
int CFlightPlan::GetSectorEntryMinutes(void) const { return Of(HandleIn(*this))->flight.entryMinutes; }
int CFlightPlan::GetSectorExitMinutes(void) const { return Of(HandleIn(*this))->flight.exitMinutes; }
const char* CFlightPlan::GetGroundState(void) const
{
	switch (Of(HandleIn(*this))->flight.ground)
	{
	case GroundState::StartUp: return "STUP";
	case GroundState::Push: return "PUSH";
	case GroundState::Taxi: return "TAXI";
	case GroundState::Depart: return "DEPA";
	case GroundState::Arrived: return "ARR";
	case GroundState::TaxiIn: return "TAXIIN";
	case GroundState::Parked: return "PARK";
	default: return "";
	}
}
bool CFlightPlan::GetClearenceFlag(void) const { return Of(HandleIn(*this))->flight.clearance; }
int CFlightPlan::GetFinalAltitude(void) const { return Of(HandleIn(*this))->flight.cruise; }
const char* CFlightPlan::GetEntryCoordinationPointName(void) const { return Of(HandleIn(*this))->flight.entryFix.c_str(); }
int CFlightPlan::GetEntryCoordinationAltitude(void) const { return Of(HandleIn(*this))->flight.entryLevel; }
const char* CFlightPlan::GetExitCoordinationPointName(void) const { return Of(HandleIn(*this))->flight.exitFix.c_str(); }
int CFlightPlan::GetExitCoordinationAltitude(void) const { return Of(HandleIn(*this))->flight.exitLevel; }
const char* CFlightPlan::GetCoordinatedNextController(void) const { return Of(HandleIn(*this))->flight.nextController.c_str(); }
CRadarTarget CFlightPlan::GetCorrelatedRadarTarget(void) const { return Of(HandleIn(*this))->flight.radar && Of(HandleIn(*this))->correlated ? WithHandle<CRadarTarget>(HandleIn(*this)) : CRadarTarget(); }
CFlightPlanExtractedRoute CFlightPlan::GetExtractedRoute(void) const { return WithHandle<CFlightPlanExtractedRoute>(HandleIn(*this)); }
CFlightPlanData CFlightPlan::GetFlightPlanData(void) const { return WithHandle<CFlightPlanData>(HandleIn(*this)); }
CFlightPlanControllerAssignedData CFlightPlan::GetControllerAssignedData(void) const { return WithHandle<CFlightPlanControllerAssignedData>(HandleIn(*this)); }

bool CFlightPlan::StartTracking(void) { UNLESS_LOCKED; aircraft.by = g_World.myself; aircraft.flight.control = Control::Mine; return Log(callsign + " track"); }
bool CFlightPlan::EndTracking(void) { UNLESS_LOCKED; aircraft.by.clear(); aircraft.flight.control = Control::NotConcerned; return Log(callsign + " release"); }
void CFlightPlan::AcceptHandoff(void)
{
	Of(HandleIn(*this))->by = g_World.myself;
	Of(HandleIn(*this))->flight.control = Control::Mine;
	Log(Of(HandleIn(*this))->flight.callsign + " accept");
}
void CFlightPlan::RefuseHandoff(void)
{
	Of(HandleIn(*this))->flight.control = Control::Coordinated;
	Log(Of(HandleIn(*this))->flight.callsign + " refuse");
}
bool CFlightPlan::InitiateHandoff(const char* sTargetController)
{
	UNLESS_LOCKED;
	aircraft.flight.control = Control::OfferedByMe;
	aircraft.flight.nextController = sTargetController;
	return Log(callsign + " handoff " + sTargetController);
}
void CFlightPlan::PushFlightStrip(const char* sTargetController) { Log(Of(HandleIn(*this))->flight.callsign + " strip " + sTargetController); }

const Controller& Who(void* handle) { return g_World.controllers[reinterpret_cast<std::size_t>(handle) - 1]; }
const char* CController::GetCallsign(void) const { return Who(HandleIn(*this)).callsign.c_str(); }
const char* CController::GetPositionId(void) const { return Who(HandleIn(*this)).id.c_str(); }
double CController::GetPrimaryFrequency(void) const { return Who(HandleIn(*this)).frequency; }
bool CController::IsController(void) const { return Who(HandleIn(*this)).controls; }

CPlugIn::CPlugIn(int CompatibilityCode, const char* sPlugInName, const char*, const char*, const char*) : m_pPluginData(NULL)
{
	CHECK(CompatibilityCode == COMPATIBILITY_CODE);
	CHECK(std::string(sPlugInName) == "ESFlightStripBay");
}
CPlugIn::~CPlugIn(void) {}
const char* CPlugIn::GetDataFromSettings(const char* sVariableName)
{
	const auto found = g_World.settings.find(sVariableName);
	return found == g_World.settings.end() ? NULL : found->second.c_str();
}
void CPlugIn::SaveDataToSettings(const char* sVariableName, const char* sVariableDescription, const char* sValue)
{
	CHECK(std::strchr(sValue, ':') == nullptr && std::strchr(sVariableName, ':') == nullptr && *sVariableDescription != '\0');
	g_World.settings[sVariableName] = sValue;
	++g_World.saved;
}
void CPlugIn::DisplayUserMessage(const char*, const char*, const char* sMessage, bool, bool ShowUnread, bool, bool, bool)
{
	g_World.messages.push_back(sMessage);
	g_World.unread = ShowUnread;
}
void CPlugIn::RegisterTagItemFunction(const char* sDisplayName, int Code) { CHECK(Code > 0); g_World.functions.push_back(sDisplayName); }
void CPlugIn::RegisterTagItemType(const char* sDisplayName, int Code) { CHECK(Code > 0); g_World.items.push_back(sDisplayName); }
void CPlugIn::OpenPopupList(RECT, const char* sTitle, int ColumnNumber) { CHECK(sTitle != nullptr && (ColumnNumber == 1 || ColumnNumber == 2)); g_World.popup.clear(); }
void CPlugIn::AddPopupListElement(const char* sString1, const char* sString2, int FunctionId, bool Selected, int, bool, bool)
{
	g_World.popup.push_back(std::string(sString1) + " " + sString2 + " " + std::to_string(FunctionId) + (Selected ? "*" : ""));
}
int CPlugIn::GetConnectionType(void) const { return g_World.connection; }
int CPlugIn::GetTransitionAltitude(void) { return 5000; }

CController CPlugIn::ControllerSelect(const char* sCallsign) const
{
	for (std::size_t i = 0; i < g_World.controllers.size(); ++i)
		if (g_World.controllers[i].callsign == sCallsign)
			return WithHandle<CController>(reinterpret_cast<void*>(i + 1));
	return CController();
}
CController CPlugIn::ControllerMyself(void) const { return ControllerSelect(g_World.myself.c_str()); }
CController CPlugIn::ControllerSelectFirst(void) const { return WithHandle<CController>(reinterpret_cast<void*>(1)); }
CController CPlugIn::ControllerSelectNext(CController CurrentController) const
{
	const std::size_t next = reinterpret_cast<std::size_t>(HandleIn(CurrentController)) + 1;
	return WithHandle<CController>(next > g_World.controllers.size() ? nullptr : reinterpret_cast<void*>(next));
}
CFlightPlan CPlugIn::FlightPlanSelect(const char* sCallsign) const { return WithHandle<CFlightPlan>(HandleOf(sCallsign)); }
CRadarTarget CPlugIn::RadarTargetSelect(const char* sCallsign) const
{
	void* const handle = HandleOf(sCallsign);
	return handle != nullptr && Of(handle)->flight.radar ? WithHandle<CRadarTarget>(handle) : CRadarTarget();
}
CFlightPlan CPlugIn::FlightPlanSelectASEL(void) const { return WithHandle<CFlightPlan>(HandleOf(g_World.asel)); }
CFlightPlan CPlugIn::FlightPlanSelectFirst(void) const { return WithHandle<CFlightPlan>(g_World.aircraft.empty() ? nullptr : reinterpret_cast<void*>(1)); }
CFlightPlan CPlugIn::FlightPlanSelectNext(CFlightPlan CurrentFlightPlan) const
{
	const std::size_t next = reinterpret_cast<std::size_t>(HandleIn(CurrentFlightPlan)) + 1;
	return WithHandle<CFlightPlan>(next > g_World.aircraft.size() ? nullptr : reinterpret_cast<void*>(next));
}
void CPlugIn::SetASELAircraft(const CFlightPlan FlightPlan) { g_World.asel = Of(HandleIn(FlightPlan))->flight.callsign; }

void CPlugIn::SelectActiveSectorfile(void) { g_World.sectorSelected = true; }
static int ElementsOf(int type)
{
	return static_cast<int>(type == SECTOR_ELEMENT_RUNWAY ? g_World.runways.size() : type == SECTOR_ELEMENT_AIRPORT ? g_World.airports.size() : 0);
}
CSectorElement CPlugIn::SectorFileElementSelectFirst(int ElementType) const
{
	CSectorElement element;
	element.m_ElementType = ElementType;
	element.m_Position = g_World.sectorSelected && ElementsOf(ElementType) > 0 ? 0 : -1;
	return element;
}
CSectorElement CPlugIn::SectorFileElementSelectNext(CSectorElement CurrentElement, int ElementType) const
{
	CHECK(ElementType == CurrentElement.m_ElementType);
	if (++CurrentElement.m_Position >= ElementsOf(ElementType))
		CurrentElement.m_Position = -1;
	return CurrentElement;
}
const char* CSectorElement::GetName(void) const
{
	CHECK(m_ElementType == SECTOR_ELEMENT_AIRPORT);
	return g_World.airports[m_Position].name.c_str();
}
const char* CSectorElement::GetAirportName(void) const { return g_World.runways[m_Position].airport.c_str(); }
const char* CSectorElement::GetRunwayName(int Index) const { return g_World.runways[m_Position].names[Index].c_str(); }
bool CSectorElement::GetPosition(CPosition* pPosition, int)
{
	pPosition->m_Latitude = 53.35;
	pPosition->m_Longitude = -2.28;
	return true;
}
bool CSectorElement::IsElementActive(bool Departure, int Index)
{
	if (m_ElementType == SECTOR_ELEMENT_AIRPORT)
		return Departure ? g_World.airports[m_Position].departures : g_World.airports[m_Position].arrivals;
	return (Departure ? g_World.runways[m_Position].departures : g_World.runways[m_Position].arrivals)[Index];
}

CRadarScreen::CRadarScreen(void) : m_pRadarView(NULL), m_pPlugIn(NULL) {}
void CRadarScreen::StartTagFunction(const char* sCallsign, const char*, int, const char*, const char* sFunctionPlugInName, int FunctionId, POINT Pt, RECT)
{
	g_World.log.push_back(std::string(sCallsign) + " function " + (sFunctionPlugInName == NULL ? "EuroScope" : sFunctionPlugInName) + " " + std::to_string(FunctionId) + " with " + g_World.asel);
	g_World.point = Pt;
}
RECT CRadarScreen::GetRadarArea(void) { return { 0, 0, 1599, 920 }; }
RECT CRadarScreen::GetToolbarArea(void) { return { 0, 0, 1599, 28 }; }
RECT CRadarScreen::GetChatArea(void) { return { 0, 800, 1599, 920 }; }

} // namespace EuroScopePlugIn

namespace
{

using ESFlightStripBay::Look;
using ESFlightStripBay::BayWindow;
using ESFlightStripBay::BoxArea;
using ESFlightStripBay::BoxId;

EuroScopePlugIn::CPlugIn* g_Plugin = nullptr;
int g_Second = 0;
std::string g_Folder;

void Messages()
{
	MSG message;
	while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE))
	{
		TranslateMessage(&message);
		DispatchMessageA(&message);
	}
}

// Lets time pass, but without waiting for it.
void Tick(int seconds = 1)
{
	for (; seconds > 0; --seconds)
	{
		for (Sent& each : g_World.sent)
			if (--each.seconds <= 0)
				Apply(Get(each.callsign), each.code);
		g_World.sent.erase(std::remove_if(g_World.sent.begin(), g_World.sent.end(), [](const Sent& each) { return each.seconds <= 0; }), g_World.sent.end());
		g_Plugin->OnTimer(++g_Second);
		Messages();
	}
}

bool Say(const char* command)
{
	const bool handled = g_Plugin->OnCompileCommand(command);
	Messages();
	return handled;
}

bool Last(const std::string& text) { return !g_World.log.empty() && g_World.log.back() == text; }
bool Told(const std::string& text) { return !g_World.messages.empty() && g_World.messages.back().find(text) != std::string::npos; }

// What is wrong, and then what to do about it.
bool ToldNoScreen()
{
	const std::vector<std::string>& told = g_World.messages;
	return told.size() >= 3 && told[told.size() - 3].find("can not reach one") != std::string::npos
		&& told[told.size() - 2].find("Allowed to draw on types") != std::string::npos && Told("open it again");
}

BOOL CALLBACK VisitWindow(HWND window, LPARAM parameter)
{
	char name[64] = "";
	GetClassNameA(window, name, sizeof name);
	if (std::string(name) == "ESFlightStripBayWindow")
		reinterpret_cast<std::vector<HWND>*>(parameter)->push_back(window);
	return TRUE;
}

BayWindow* In(HWND window) { return reinterpret_cast<BayWindow*>(GetWindowLongPtrA(window, GWLP_USERDATA)); }

// By number.
std::vector<HWND> Windows()
{
	std::vector<HWND> windows;
	EnumThreadWindows(GetCurrentThreadId(), &VisitWindow, reinterpret_cast<LPARAM>(&windows));
	std::sort(windows.begin(), windows.end(), [](HWND left, HWND right) { return In(left)->Number() < In(right)->Number(); });
	return windows;
}

const ESFlightStripBay::StripArea* Strip(HWND window, const std::string& callsign) { return In(window)->Layout().scene.Find(callsign); }

ESFlightStripBay::BayId BayOf(HWND window, const std::string& callsign)
{
	for (const auto& bay : In(window)->Layout().scene.bays)
		for (const auto& strip : bay.strips)
			if (strip.id == callsign)
				return bay.bay->id;
	return ESFlightStripBay::BayId::Hidden;
}

bool Click(HWND window, const std::string& callsign, BoxId box)
{
	const auto strip = Strip(window, callsign);
	if (strip == nullptr)
		return false;
	for (const BoxArea& each : strip->boxes)
	{
		if (each.id != box)
			continue;
		const LPARAM point = MAKELPARAM((each.area.left + each.area.right) / 2, (each.area.top + each.area.bottom) / 2);
		PostMessageA(window, WM_LBUTTONDOWN, MK_LBUTTON, point);
		PostMessageA(window, WM_LBUTTONUP, 0, point);
		Messages();
		return true;
	}
	return false;
}

void Picture(HWND window, const char* name)
{
	if (g_Folder.empty())
		return;
	RECT client;
	GetClientRect(window, &client);
	const HDC screen = GetDC(nullptr);
	const HDC dc = CreateCompatibleDC(screen);
	const HBITMAP bitmap = CreateCompatibleBitmap(screen, client.right, client.bottom);
	const HGDIOBJ old = SelectObject(dc, bitmap);
	SendMessageA(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
	SelectObject(dc, old);
	const CLSID png = { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
	const std::string path = g_Folder + "\\" + name;
	CHECK(Gdiplus::Bitmap(bitmap, nullptr).Save(std::wstring(path.begin(), path.end()).c_str(), &png, nullptr) == Gdiplus::Ok);
	DeleteObject(bitmap);
	DeleteDC(dc);
	ReleaseDC(nullptr, screen);
}

void Traffic()
{
	std::vector<Flight> flights = {
		Sample::Out("EZY73KM", "A320", 'M', "EGPH", "POL5R", "12", "", "1240", 24000, GroundState::None, false),
		Sample::Out("EXS41G", "B738", 'M', "LEPA", "LISTO2R", "31", "4650", "1235", 37000, GroundState::None, true),
		Sample::Out("LOG5WF", "E145", 'M', "EGPD", "POL5R", "44", "4651", "1230", 23000, GroundState::Taxi, true),
		Sample::Out("VIR75B", "A333", 'H', "KMCO", "EKLAD2R", "212", "4652", "1220", 36000, GroundState::Depart, true),
		Sample::In("RYR9ZT", "B738", 'M', "EIDW", "PENIL1M", "", "4653", 6.0, 2000, ESFlightStripBay::kClearedIls, Control::NotConcerned),
		Sample::In("BAW1387", "A320", 'M', "EGLL", "DAYNE2A", "", "4654", 14.0, 5000, 4000, Control::NotConcerned) };
	Flight elsewhere = Sample::Out("EZY1LP", "A320", 'M', "EHAM", "REXAM2T", "", "5001", "1240", 35000, GroundState::Taxi, true);
	elsewhere.origin = "EGGP";
	flights.push_back(elsewhere);
	Flight distant = Sample::In("AFR12", "A320", 'M', "LFPG", "", "", "1000", 100.0, 30000, 0, Control::NotConcerned);
	distant.destination = "EGLL";
	flights.push_back(distant);
	g_World.aircraft.clear();
	for (const Flight& flight : flights)
		g_World.aircraft.push_back({ flight, "", "" });

	// Its transponder is not on the code that EuroScope expects.
	Of(HandleOf("RYR9ZT"))->correlated = false;
}

void TestStart(HWND main, HWND view)
{
	CHECK(g_World.functions.size() == 4 && g_World.items.size() == 3);

	// EuroScope loads plugins before its window is there.
	ShowWindow(main, SW_HIDE);
	Tick();
	CHECK(Windows().empty());
	CHECK(Say(".strips list") && Told("not found"));
	ShowWindow(main, SW_SHOWNOACTIVATE);
	Tick();
	CHECK(Windows().size() == 1);
	const HWND window = Windows()[0];
	CHECK(IsWindowVisible(window) && GetWindow(window, GW_OWNER) == main && g_World.settings.size() == 1);
	CHECK(In(window)->Settings().position == Sample::Position::Tower);
	CHECK(Strip(window, "VIR75B") != nullptr && Strip(window, "RYR9ZT") != nullptr);
	CHECK(Strip(window, "EZY1LP") == nullptr && Strip(window, "AFR12") == nullptr);
	CHECK(GetForegroundWindow() != window && GetFocus() != window);
	Picture(window, "plugin-tower.png");

	// Docked, it stays clear of the tool bar and the chat.
	EuroScopePlugIn::CRadarScreen* const screen = g_Plugin->OnRadarScreenCreated("Standard ES radar screen", true, true, true, true);
	CHECK(screen != nullptr);
	for (int phase = 0; phase <= 3; ++phase)
		screen->OnRefresh(NULL, phase);
	const auto area = [&]() { RECT place; GetWindowRect(window, &place); MapWindowPoints(NULL, view, reinterpret_cast<POINT*>(&place), 2); return place; };
	Say(".strips left");
	CHECK(area().left == 0 && area().top == 28 && area().bottom == 800);
	Say(".strips bottom");
	CHECK(area().left == 0 && area().bottom == 800 && area().right >= 1598 && area().top > 300);
	Picture(window, "plugin-bottom.png");

	// It follows when EuroScope's window gets another size.
	SetWindowPos(main, NULL, 0, 0, 1400, 900, SWP_NOZORDER | SWP_NOACTIVATE);
	SetWindowPos(view, NULL, 0, 0, 1384, 800, SWP_NOZORDER | SWP_NOACTIVATE);
	Tick();
	CHECK(area().right <= 1385 && area().right > 1380);
	SetWindowPos(main, NULL, 0, 0, 1616, 1000, SWP_NOZORDER | SWP_NOACTIVATE);
	SetWindowPos(view, NULL, 0, 0, 1599, 920, SWP_NOZORDER | SWP_NOACTIVATE);
	Tick();
	screen->OnAsrContentToBeClosed();
	Tick();
	Say(".strips float");
	CHECK(area().bottom - area().top == 600);
}

void TestLogin()
{
	const HWND window = Windows()[0];
	const std::pair<const char*, Sample::Position> logins[] = { { "EGCC_GND", Sample::Position::Ground }, { "EGCC_DEL", Sample::Position::Ground },
		{ "EGCC_S_APP", Sample::Position::Approach }, { "MAN_E_CTR", Sample::Position::Area }, { "EGCC_TWR", Sample::Position::Tower } };
	for (const auto& login : logins)
	{
		g_World.controllers[0].callsign = g_World.myself = login.first;
		Tick();
		CHECK(In(window)->Settings().position == login.second);
		if (login.second != Sample::Position::Area)
			CHECK(In(window)->Layout().desk->Airports() == std::vector<std::string>{ "EGCC" });
		else	// all active airports, but not one that only has an active runway
		{
			CHECK(In(window)->Layout().desk->Airports() == (std::vector<std::string>{ "EGCC", "EGGP" }));
			const std::vector<std::string> names = In(window)->Layout().desk->RunwayNames();
			CHECK(!names.empty() && std::find(names.begin(), names.end(), "EGNM 32") == names.end());

			g_World.airports[1].arrivals = false;
			g_Plugin->OnAirportRunwayActivityChanged();
			Tick();
			CHECK(In(window)->Layout().desk->Airports() == std::vector<std::string>{ "EGCC" });
			g_World.airports[1].arrivals = true;
			g_Plugin->OnAirportRunwayActivityChanged();
			Tick();
		}
	}

	// A centre with only the board of a tower on the screen. Its IFR traffic is on the one for Area.
	g_World.controllers[0].callsign = g_World.myself = "MAN_E_CTR";
	Say(".strips twr");
	Tick();
	const auto board = [&](Sample::Position position) { const ESFlightStripBay::Strip* const strip = In(window)->Layout().desk->FindStrip(position, "AFR12"); return strip == nullptr ? ESFlightStripBay::BayId::Hidden : strip->bay; };
	Aircraft& passing = *Of(HandleOf("AFR12"));
	const Aircraft before = passing;
	g_Plugin->OnFlightPlanFlightStripPushed(g_Plugin->FlightPlanSelect("AFR12"), "EGPH_APP", "MAN_E_CTR");
	CHECK(Told("EGPH_APP passed the strip of AFR12. It is on the board AREA"));
	passing.by = "EGPH_APP";
	passing.flight.control = Control::OfferedToMe;
	Tick();
	CHECK(board(Sample::Position::Tower) == ESFlightStripBay::BayId::Hidden && board(Sample::Position::Area) == ESFlightStripBay::BayId::Offered);
	passing.by = "MAN_E_CTR";
	passing.flight.control = Control::Mine;
	Tick();
	CHECK(board(Sample::Position::Tower) == ESFlightStripBay::BayId::Hidden && board(Sample::Position::Area) == ESFlightStripBay::BayId::Accepted);
	passing = before;
	Tick();
	CHECK(board(Sample::Position::Area) == ESFlightStripBay::BayId::Hidden);
	g_World.controllers[0].callsign = g_World.myself = "EGCC_TWR";
	Tick();

	// Everything on one board. How much of it there is depends on whether the login has radar.
	Say(".strips all");
	Tick();
	CHECK(In(window)->Settings().position == Sample::Position::All);
	const auto bays = [&] { return In(window)->Layout().desk->Shown(Sample::Position::All).size(); };
	const std::size_t few = bays();
	g_World.controllers[0].callsign = g_World.myself = "EGCC_S_APP";
	Tick();
	CHECK(In(window)->Settings().position == Sample::Position::All && bays() == 15 && few < 15 && Strip(window, "VIR75B") != nullptr);
	g_World.controllers[0].callsign = g_World.myself = "EGCC_TWR";
	Tick();
	CHECK(bays() == few);

	// Chosen by hand, it stays where it is.
	Say(".strips area");
	Tick();
	CHECK(In(window)->Settings().position == Sample::Position::Area);
	Say(".strips auto");
	Tick();
	CHECK(In(window)->Settings().position == Sample::Position::Tower);

	Say(".strips airports eggp");
	CHECK(Strip(window, "EZY1LP") != nullptr && Strip(window, "VIR75B") == nullptr && g_World.settings["Airports"] == "EGGP");
	Say(".strips airports");
	CHECK(Strip(window, "EZY1LP") == nullptr && Strip(window, "VIR75B") != nullptr && g_World.settings["Airports"].empty());

	// No strips without a connection, but it says why.
	g_World.connection = EuroScopePlugIn::CONNECTION_TYPE_NO;
	const std::vector<Aircraft> aircraft = g_World.aircraft;
	g_World.aircraft.clear();
	Tick();
	CHECK(In(window)->Layout().hint == "Not connected");
	g_World.connection = EuroScopePlugIn::CONNECTION_TYPE_DIRECT;
	g_World.aircraft = aircraft;
	Tick();
	CHECK(In(window)->Layout().hint.empty() && Strip(window, "VIR75B") != nullptr);

	g_Plugin->OnNewMetarReceived("EGCC", "EGCC 251220Z 24012KT 9999 FEW020 11/07 Q1013 NOSIG");
	Tick();
	bool shown = false;
	for (const auto& item : In(window)->Layout().frame.items)
		shown = shown || item.text.find("1013") != std::string::npos;
	CHECK(shown || In(window)->Layout().frame.items.empty());
	CHECK(In(window)->Layout().desk->PressureAt("EGCC") == "Q1013");
}

void TestStates()
{
	const HWND window = Windows()[0];
	Say(".strips gnd");
	Tick();

	// The scratch pad has its own text back after each code.
	Of(HandleOf("EZY73KM"))->pad = "REQ LEVEL";
	CHECK(Click(window, "EZY73KM", BoxId::Next) && Last("EZY73KM CLEA") && Get("EZY73KM").clearance && Of(HandleOf("EZY73KM"))->pad == "REQ LEVEL");
	Tick();
	CHECK(BayOf(window, "EZY73KM") == ESFlightStripBay::BayId::Cleared);
	const std::pair<const char*, GroundState> steps[] = { { "EZY73KM STUP", GroundState::StartUp }, { "EZY73KM PUSH", GroundState::Push }, { "EZY73KM TAXI", GroundState::Taxi } };
	for (const auto& step : steps)
	{
		CHECK(Click(window, "EZY73KM", BoxId::Next));
		CHECK(Last(step.first) && Get("EZY73KM").ground == step.second && Of(HandleOf("EZY73KM"))->pad == "REQ LEVEL");
		Tick();
	}
	CHECK(BayOf(window, "EZY73KM") == ESFlightStripBay::BayId::TaxiOut);

	// A strip that waits for the server's answer does not jump back meanwhile.
	g_World.answer = 3;
	CHECK(Click(window, "EXS41G", BoxId::Next) && Last("EXS41G STUP"));
	const ESFlightStripBay::BayId after = BayOf(window, "EXS41G");
	CHECK(after != ESFlightStripBay::BayId::Hidden && Get("EXS41G").ground == GroundState::None);
	for (int i = 0; i < 4; ++i)
	{
		Tick();
		CHECK(BayOf(window, "EXS41G") == after);
	}
	CHECK(Get("EXS41G").ground == GroundState::StartUp);
	g_World.answer = 0;

	// Another controller's aircraft can't be changed, and the strip has to show that in the end.
	Of(HandleOf("LOG5WF"))->by = "MAN_E_CTR";
	g_World.asel = "LOG5WF";
	const std::size_t messages = g_World.messages.size();
	const std::size_t logged = g_World.log.size();
	Say(".strips twr");
	Say(".strip lineup");
	CHECK(g_World.log.size() == logged || g_World.messages.size() > messages);
	Of(HandleOf("LOG5WF"))->by.clear();
	Tick();
}

void TestCommands()
{
	const HWND window = Windows()[0];
	Say(".strips twr");
	Tick();
	CHECK(!Say(".striptease") && !Say(".mini") && !Say("strips"));
	CHECK(Say(".strips nonsense") && Told("Usage: .strips"));
	CHECK(Say(".strip nonsense") && Told("Usage: .strip "));
	CHECK(Say(".strips off") && !IsWindowVisible(window));
	CHECK(Say(".strips") && IsWindowVisible(window));

	// Radio callsigns from a file that is chosen by hand, which is kept without the colon of its path.
	char folder[MAX_PATH] = "";
	GetTempPathA(MAX_PATH, folder);
	const std::string file = std::string(folder) + "strips-test-airlines.txt";
	if (std::FILE* const airlines = std::fopen(file.c_str(), "w"))
	{
		std::fputs("BAW\tBRITISH AIRWAYS\tSPEEDBIRD\tUNITED KINGDOM\n", airlines);
		std::fclose(airlines);
	}
	CHECK(Say((".strips airlines " + file).c_str()) && Told("of 1 airlines from " + file));
	CHECK(!g_World.settings["Airlines"].empty() && g_World.settings["Airlines"].find(':') == std::string::npos);
	CHECK(Say(".strips airlines C:\\nowhere.txt") && Told("There are no airlines in"));
	const ESFlightStripBay::StripArea* const strip = In(window)->Layout().scene.Find("BAW1387");
	CHECK(strip != nullptr);
	for (const ESFlightStripBay::BoxArea& box : strip == nullptr ? std::vector<ESFlightStripBay::BoxArea>() : strip->boxes)
		if (box.id == ESFlightStripBay::BoxId::Callsign)
			SendMessageA(window, WM_MOUSEMOVE, 0, MAKELPARAM(box.area.left + 5, box.area.top + 5));
	CHECK(In(window)->Layout().tip == "SPEEDBIRD 1387");
	Picture(window, "plugin-radio-callsign.png");

	CHECK(Say(".strips update on") && Told("look for a new version when") && g_World.settings["Updates"].empty());
	CHECK(Say(".strips update off") && Told("no longer look") && g_World.settings["Updates"] == "off");

	// The types of aircraft are found beside the airlines.
	const std::string beside = std::string(folder) + "ICAO_Aircraft.txt";
	if (std::FILE* const types = std::fopen(beside.c_str(), "w"))
	{
		std::fputs("A320\tML2J\tAIRBUS\tA320\n", types);
		std::fclose(types);
	}
	for (const ESFlightStripBay::BoxArea& box : strip == nullptr ? std::vector<ESFlightStripBay::BoxArea>() : In(window)->Layout().scene.Find("BAW1387")->boxes)
		if (box.id == ESFlightStripBay::BoxId::Type)
			SendMessageA(window, WM_MOUSEMOVE, 0, MAKELPARAM(box.area.left + 5, box.area.top + 5));
	CHECK(In(window)->Layout().tip == "AIRBUS A320");
	CHECK(Say(".strips aircraft C:\\nowhere.txt") && Told("There are no types of aircraft in"));
	CHECK(Say(".strips aircraft") && Told("of 1 types of aircraft from " + beside));
	DeleteFileA(beside.c_str());
	SendMessageA(window, WM_MOUSELEAVE, 0, 0);
	DeleteFileA(file.c_str());

	// The next step of the selected aircraft, all the way to the climb.
	g_World.asel = "VIR75B";
	Say(".strip");
	CHECK(In(window)->Layout().desk->MarksOf("VIR75B").takeOff || In(window)->Layout().desk->MarksOf("VIR75B").linedUp);
	Say(".strip note left turn 160");
	CHECK(In(window)->Layout().desk->MarksOf("VIR75B").note == "left turn 160" && Of(HandleOf("VIR75B"))->pad == ".left turn 160");

	// Changed in EuroScope, and a scratch pad that another controller or plugin has.
	const auto note = [&] { return In(window)->Layout().desk->MarksOf("VIR75B").note; };
	Of(HandleOf("VIR75B"))->pad = "/D1";
	Tick();
	CHECK(note() == "D1");
	Of(HandleOf("VIR75B"))->pad = "/ASP=/";
	Say(".strip note wait");
	Tick();
	CHECK(note() == "wait" && Of(HandleOf("VIR75B"))->pad == "/ASP=/" && Told("only on the strip"));
	Of(HandleOf("VIR75B"))->pad = "/D1";
	Of(HandleOf("VIR75B"))->by = "MAN_E_CTR";
	Say(".strip note mine");
	Tick();
	CHECK(note() == "mine" && Of(HandleOf("VIR75B"))->pad == "/D1" && Told("did not accept the note"));
	Of(HandleOf("VIR75B"))->by.clear();
	Say(".strip note");
	CHECK(note().empty() && Of(HandleOf("VIR75B"))->pad.empty());

	// Ticked in the menu, the scratch pad is empty after the take-off clearance, but not that of another plugin.
	RECT tick;
	const auto choose = [&]
	{
		for (const auto& each : std::vector<ESFlightStripBay::BarItem>(In(window)->Layout().frame.items))
			if (each.id == ESFlightStripBay::BarId::Menu)
			{
				const LPARAM point = MAKELPARAM((each.area.left + each.area.right) / 2, (each.area.top + each.area.bottom) / 2);
				SendMessageA(window, WM_LBUTTONDOWN, MK_LBUTTON, point);
				SendMessageA(window, WM_LBUTTONUP, 0, point);
				break;
			}
		CHECK(In(window)->Popup().Find("clearpad", tick));
		SendMessageA(In(window)->Popup().Window(), WM_LBUTTONUP, 0, MAKELPARAM((tick.left + tick.right) / 2, (tick.top + tick.bottom) / 2));
	};
	choose();
	CHECK(g_World.settings["ClearNotes"] == "1");
	Say(".strip note D1");
	Say(".strip takeoff");
	Tick();
	CHECK(note().empty() && Of(HandleOf("VIR75B"))->pad.empty() && Get("VIR75B").ground == GroundState::Depart);
	Of(HandleOf("VIR75B"))->pad = "/ASP=/";
	Say(".strip note wait");
	Say(".strip takeoff");
	Tick();
	CHECK(note().empty() && Of(HandleOf("VIR75B"))->pad == "/ASP=/");
	Of(HandleOf("VIR75B"))->pad.clear();
	Tick();

	Say(".strip note left turn 160");
	char item[16] = "";
	int colour = 0;
	COLORREF rgb = 0;
	double size = 0.0;
	g_Plugin->OnGetTagItem(g_Plugin->FlightPlanSelect("VIR75B"), EuroScopePlugIn::CRadarTarget(), 1, 0, item, &colour, &rgb, &size);
	CHECK(std::string(item) == "left turn 160");
	CHECK(Say(".strip park") && Told("does not go with"));
	g_World.asel.clear();
	CHECK(Say(".strip") && Told("Select an aircraft"));
	g_World.asel = "AFR12";
	CHECK(Say(".strip") && Told("no strip for AFR12"));

	g_World.asel = "RYR9ZT";
	Say(".strip land");
	CHECK(In(window)->Layout().desk->MarksOf("RYR9ZT").land);
	Say(".strip goaround");
	CHECK(In(window)->Layout().desk->MarksOf("RYR9ZT").goAround && !In(window)->Layout().desk->MarksOf("RYR9ZT").land);
	Say(".strip remove");
	CHECK(Strip(window, "RYR9ZT") == nullptr);
	Say(".strip undo");
	CHECK(Strip(window, "RYR9ZT") != nullptr);
	Say(".strip new GABCD PA28 circuits");
	CHECK(Strip(window, "GABCD") != nullptr);
	Say(".strip info WORK IN PROGRESS A1");
	CHECK(Strip(window, "#1") != nullptr);

	// From a tag. EuroScope has selected the aircraft by then.
	g_World.asel = "EZY73KM";
	g_Plugin->OnFunctionCall(2, "", {}, {});
	CHECK(In(window)->Popup().IsOpen());
	In(window)->Popup().Close();
	g_World.asel = "AFR12";
	g_Plugin->OnFunctionCall(1, "", {}, {});
	CHECK(Told("no strip for AFR12"));

	// The service of an aircraft, from a list and also without a strip.
	const auto tag = [&](const char* callsign, int code)
	{
		char text[16] = "";
		g_Plugin->OnGetTagItem(g_Plugin->FlightPlanSelect(callsign), EuroScopePlugIn::CRadarTarget(), code, 0, text, &colour, &rgb, &size);
		return std::string(text);
	};
	CHECK(Strip(window, "AFR12") == nullptr && tag("AFR12", 2) == "FIS" && tag("AFR12", 3).empty());
	g_Plugin->OnFunctionCall(4, "", { 300, 200 }, {});
	CHECK((g_World.popup == std::vector<std::string>{ "BS Basic 5", "TS Traffic 5", "DS Deconfliction 5", "PS Procedural 5", "-- None 5*" }));
	g_World.asel = "EZY73KM";		// meanwhile
	g_Plugin->OnFunctionCall(5, "DS", {}, {});
	Tick();
	CHECK(tag("AFR12", 2) == "DS" && tag("AFR12", 3) == "DS" && tag("EZY73KM", 2) == "FIS");
	g_World.asel = "AFR12";
	g_Plugin->OnFunctionCall(4, "", { 300, 200 }, {});
	CHECK(g_World.popup.size() == 5 && g_World.popup[2] == "DS Deconfliction 5*");
	g_Plugin->OnFunctionCall(5, "nonsense", {}, {});
	CHECK(tag("AFR12", 2) == "DS");
	g_Plugin->OnFunctionCall(5, "TS", {}, {});
	CHECK(tag("AFR12", 2) == "DS");		// that list was used up
	g_Plugin->OnFunctionCall(4, "", { 300, 200 }, {});
	g_Plugin->OnFunctionCall(5, "--", {}, {});
	CHECK(tag("AFR12", 2) == "FIS" && tag("AFR12", 3).empty());
	CHECK(Say(".strip fis ts") && tag("AFR12", 3) == "TS" && Say(".strip fis") && tag("AFR12", 3).empty());
	g_World.asel.clear();
	g_World.popup.clear();
	g_Plugin->OnFunctionCall(4, "", { 300, 200 }, {});
	CHECK(g_World.popup.empty());
	g_World.asel = "AFR12";

	// Another controller passes a strip.
	g_Plugin->OnFlightPlanFlightStripPushed(g_Plugin->FlightPlanSelect("AFR12"), "MAN_E_CTR", "EGCC_TWR");
	Tick();
	CHECK(Strip(window, "AFR12") == nullptr && Told("MAN_E_CTR passed the strip of AFR12, which is between other airports"));
	Get("AFR12").rules = 'V';
	g_Plugin->OnFlightPlanFlightStripPushed(g_Plugin->FlightPlanSelect("AFR12"), "MAN_E_CTR", "EGCC_TWR");
	CHECK(Strip(window, "AFR12") != nullptr && Told("MAN_E_CTR passed the strip of AFR12") && g_World.unread);
	g_Plugin->OnFlightPlanFlightStripPushed(g_Plugin->FlightPlanSelect("EZY1LP"), "EGCC_TWR", "MAN_E_CTR");
	CHECK(Strip(window, "EZY1LP") == nullptr);

	// One for a departure that is taxiing at another airport.
	g_Plugin->OnFlightPlanFlightStripPushed(g_Plugin->FlightPlanSelect("EZY1LP"), "EGGP_GND", "EGCC_TWR");
	Tick();
	CHECK(Strip(window, "EZY1LP") == nullptr && Told("EGGP_GND passed the strip of EZY1LP, which is between other airports") && !g_World.unread);

	// It is said once for each controller, and again after another login.
	const auto pass = [&](const char* target)
	{
		const std::size_t before = g_World.messages.size();
		g_Plugin->OnFlightPlanFlightStripPushed(g_Plugin->FlightPlanSelect("EZY1LP"), "EGGP_GND", target);
		Tick();
		CHECK(Strip(window, "EZY1LP") == nullptr);
		return g_World.messages.size() - before;
	};
	CHECK(pass("EGCC_TWR") == 0 && pass("EGCC_TWR") == 0);
	const std::string myself = g_World.myself, controller = g_World.controllers[0].callsign;
	g_World.controllers[0].callsign = g_World.myself = "EGCC_GND";
	Tick();
	CHECK(pass("EGCC_GND") == 1 && pass("EGCC_GND") == 0);
	g_World.myself = myself;
	g_World.controllers[0].callsign = controller;
	Tick();
}

// The UK Controller Plugin opens its own windows for the releases, on the radar and not below the strips.
// A stand-in for the server of the UK Controller Plugin, on this computer only.
class Server
{
public:
	Server()
	{
		WSADATA data;
		CHECK(WSAStartup(MAKEWORD(2, 2), &data) == 0);
		m_Socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		sockaddr_in place = {};
		place.sin_family = AF_INET;
		place.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		int size = sizeof(place);
		CHECK(bind(m_Socket, reinterpret_cast<sockaddr*>(&place), size) == 0 && listen(m_Socket, 5) == 0 && getsockname(m_Socket, reinterpret_cast<sockaddr*>(&place), &size) == 0);
		port = ntohs(place.sin_port);
		m_Thread = std::thread([this] { Run(); });
	}

	~Server()
	{
		closesocket(m_Socket);
		m_Thread.join();
		WSACleanup();
	}

	void Answer(const std::string& request, const std::string& status, const std::string& body)
	{
		const std::lock_guard<std::mutex> guard(m_Lock);
		m_Answers[request] = { status, body };
	}

	// The whole of the last request that begins like this, or nothing.
	std::string Heard(const std::string& start)
	{
		const std::lock_guard<std::mutex> guard(m_Lock);
		for (auto each = m_Requests.rbegin(); each != m_Requests.rend(); ++each)
			if (each->compare(0, start.size(), start) == 0)
				return *each;
		return std::string();
	}

	std::size_t Count()
	{
		const std::lock_guard<std::mutex> guard(m_Lock);
		return m_Requests.size();
	}

	int port = 0;

private:
	void Run()
	{
		for (;;)
		{
			const SOCKET client = accept(m_Socket, NULL, NULL);
			if (client == INVALID_SOCKET)
				return;
			std::string request;
			std::size_t whole = std::string::npos;
			char buffer[4096];
			while (request.size() < whole)
			{
				const int got = recv(client, buffer, sizeof(buffer), 0);
				if (got <= 0)
					break;
				request.append(buffer, static_cast<std::size_t>(got));
				const std::size_t head = request.find("\r\n\r\n"), length = request.find("Content-Length: ");
				if (head != std::string::npos)
					whole = head + 4 + (length < head ? static_cast<std::size_t>(std::atoi(request.c_str() + length + 16)) : 0);
			}
			std::pair<std::string, std::string> answer = { "404 Not Found", "{}" };
			{
				const std::lock_guard<std::mutex> guard(m_Lock);
				m_Requests.push_back(request);
				const auto found = m_Answers.find(request.substr(0, request.find(" HTTP/")));
				if (found != m_Answers.end())
					answer = found->second;
			}
			const std::string text = "HTTP/1.1 " + answer.first + "\r\nContent-Length: " + std::to_string(answer.second.size()) + "\r\nConnection: close\r\n\r\n" + answer.second;
			send(client, text.data(), static_cast<int>(text.size()), 0);
			shutdown(client, SD_SEND);
			while (recv(client, buffer, sizeof(buffer), 0) > 0) {}
			closesocket(client);
		}
	}

	SOCKET m_Socket = INVALID_SOCKET;
	std::thread m_Thread;
	std::mutex m_Lock;
	std::map<std::string, std::pair<std::string, std::string>> m_Answers;
	std::vector<std::string> m_Requests;
};

// Where the plugin looks for the settings of the UK Controller Plugin. Never the real ones.
std::string g_LocalData;

void WriteKey(const std::string& address)
{
	const std::string folder = g_LocalData + "\\UKControllerPlugin";
	CreateDirectoryA(folder.c_str(), NULL);
	CreateDirectoryA((folder + "\\settings").c_str(), NULL);
	FILE* file = nullptr;
	CHECK(fopen_s(&file, (folder + "\\settings\\api-settings.json").c_str(), "wb") == 0 && file != nullptr);
	if (file == nullptr)
		return;
	std::fprintf(file, "{\"api-key\":\"made-up-key\",\"api-url\":\"%s\"}", address.c_str());
	std::fclose(file);
}

void TestReleases()
{
	const HWND window = Windows()[0];
	Say(".strips twr");
	Tick();
	RECT area;
	const auto press = [&](const char* value)
	{
		CHECK(In(window)->Popup().Find(value, area));
		SendMessageA(In(window)->Popup().Window(), WM_LBUTTONUP, 0, MAKELPARAM((area.left + area.right) / 2, (area.top + area.bottom) / 2));
	};
	const auto menu = [&]
	{
		for (const auto& each : std::vector<ESFlightStripBay::BarItem>(In(window)->Layout().frame.items))
			if (each.id == ESFlightStripBay::BarId::Menu)
			{
				const LPARAM point = MAKELPARAM((each.area.left + each.area.right) / 2, (each.area.top + each.area.bottom) / 2);
				SendMessageA(window, WM_LBUTTONDOWN, MK_LBUTTON, point);
				SendMessageA(window, WM_LBUTTONUP, 0, point);
				break;
			}
	};
	menu();
	press("headings");
	CHECK(g_World.settings["HeadingToggle"] == "1");
	menu();
	press("releases");
	CHECK(g_World.settings["Releases"] == "1");
	const auto ask = [&](const char* value)
	{
		CHECK(Click(window, "LOG5WF", BoxId::Release) && In(window)->Popup().IsOpen());
		press(value);
	};
	// Until something is so, or for ten seconds. The plugin asks again every ten seconds itself.
	const auto wait = [&](const auto& done, int seconds = 10)
	{
		for (int i = 0; i < seconds * 20; ++i)
		{
			if (done())
				return true;
			Sleep(50);
			Tick();
		}
		return false;
	};
	const auto state = [&] { return In(window)->Layout().desk->ReleaseOf("LOG5WF"); };
	using ESFlightStripBay::Released;

	// Without the key of the UK Controller Plugin nothing is sent, and the menu says so.
	ESFlightStripBay::ReleaseBook& book = In(window)->Releases();
	CHECK(wait([&] { return !book.Problem().empty(); }));
	CHECK(Click(window, "LOG5WF", BoxId::Release) && In(window)->Popup().IsOpen() && In(window)->Popup().Content().choices[0].text == book.Problem());
	In(window)->Popup().Close();
	{
		Server server;
		const std::string positions = "[{\"id\":11,\"callsign\":\"EGCC_TWR\",\"frequency\":118.625,\"requests_departure_releases\":true,\"receives_departure_releases\":false},"
			"{\"id\":22,\"callsign\":\"MAN_E_CTR\",\"frequency\":133.8,\"requests_departure_releases\":true,\"receives_departure_releases\":true}]";
		server.Answer("GET /api/controller-positions-v2", "200 OK", positions);
		server.Answer("GET /api/plugin-events/sync", "200 OK", "{\"event_id\":40}");
		server.Answer("GET /api/plugin-events/recent?previous=40", "200 OK", "[]");
		server.Answer("POST /api/departure/release/request", "201 Created", "{\"id\":5}");

		// A key does not go over the network in the open, except on this computer.
		WriteKey("http://localhost:" + std::to_string(server.port));
		ESFlightStripBay::ApiLink link;
		ESFlightStripBay::ApiCall call;
		call.method = "GET";
		call.path = "/plugin-events/sync";
		ESFlightStripBay::ApiAnswer answer;
		link.Send(call);
		CHECK(wait([&] { return link.Receive(answer); }) && answer.status == ESFlightStripBay::kNoKey && server.Count() == 0);

		const std::string address = "http://127.0.0.1:" + std::to_string(server.port);
		WriteKey(address);
		server.Answer("GET /api/elsewhere", "302 Found\r\nLocation: " + address + "/api/plugin-events/sync", "");
		call.path = "/elsewhere";
		link.Send(call);
		CHECK(wait([&] { return link.Receive(answer); }) && answer.status == 302 && server.Count() == 1);

		// From here it is the plugin. It looks for the key again after a minute, or at once after another login.
		g_World.connection = EuroScopePlugIn::CONNECTION_TYPE_NO;
		Tick();
		g_World.connection = EuroScopePlugIn::CONNECTION_TYPE_DIRECT;
		CHECK(wait([&] { return book.Problem().empty() && !book.Targets("LOG5WF").empty(); }));
		CHECK(server.Heard("GET /api/controller-positions-v2").find("Authorization") == std::string::npos);
		CHECK(wait([&] { return !server.Heard("GET /api/plugin-events/sync").empty(); }));
		CHECK(server.Heard("GET /api/plugin-events/sync").find("Authorization: Bearer made-up-key\r\n") != std::string::npos);
		CHECK(server.Heard("GET /api/plugin-events/sync").find("User-Agent: ESFlightStripBay/") != std::string::npos);
		ask("ask:MAN_E_CTR");
		CHECK(wait([&] { return state() == Released::Asked; }));
		const std::string request = server.Heard("POST /api/departure/release/request");
		CHECK(request.find("{\"callsign\":\"LOG5WF\",\"requesting_controller_id\":11,\"target_controller_id\":22,\"expires_in_seconds\":300}") != std::string::npos);
		server.Answer("GET /api/plugin-events/recent?previous=40", "200 OK", "[{\"id\":41,\"event\":{\"channel\":\"private-departure-releases\",\"event\":\"departure_release.approved\","
			"\"data\":{\"id\":5,\"expires_at\":null,\"released_at\":\"2020-01-01 00:00:00\",\"remarks\":\"HDG 230\"}}}]");
		server.Answer("GET /api/plugin-events/recent?previous=41", "200 OK", "[]");
		CHECK(wait([&] { return state() == Released::Yes; }, 15) && Told("MAN_E_CTR released LOG5WF: HDG 230"));
		server.Answer("DELETE /api/departure/release/request/5", "403 Forbidden", "{}");
		ask("cancel:5");
		CHECK(wait([&] { return Told("not yours"); }) && state() == Released::Yes);
		server.Answer("DELETE /api/departure/release/request/5", "200 OK", "null");
		ask("cancel:5");
		CHECK(wait([&] { return state() == Released::No; }));

		// Nothing is asked in a simulation, or once nobody looks at releases.
		for (const std::string& message : g_World.messages)
			CHECK(message.find("made-up-key") == std::string::npos);
		g_World.connection = EuroScopePlugIn::CONNECTION_TYPE_PLAYBACK;
		Tick();
		Sleep(300);
		const std::size_t quiet = server.Count();
		for (int i = 0; i < 12; ++i)
		{
			Sleep(1000);
			Tick();
		}
		CHECK(server.Count() == quiet);
		g_World.connection = EuroScopePlugIn::CONNECTION_TYPE_DIRECT;
	}
	DeleteFileA((g_LocalData + "\\UKControllerPlugin\\settings\\api-settings.json").c_str());

	Say(".strips digital");
	EuroScopePlugIn::CRadarScreen* const screen = g_Plugin->OnRadarScreenCreated("Standard ES radar screen", true, true, true, true);
	screen->OnRefresh(NULL, EuroScopePlugIn::REFRESH_PHASE_AFTER_LISTS);

	// At Jersey the FPL button opens the flight plan of the selected aircraft, and the arrows list those without a strip.
	Say(".strips jersey");
	g_World.asel = "LOG5WF";
	const auto click = [&](const RECT& place)
	{
		const LPARAM point = MAKELPARAM((place.left + place.right) / 2, (place.top + place.bottom) / 2);
		SendMessageA(window, WM_LBUTTONDOWN, MK_LBUTTON, point);
		SendMessageA(window, WM_LBUTTONUP, 0, point);
	};
	for (const auto& each : std::vector<ESFlightStripBay::BarItem>(In(window)->Layout().frame.items))
		if (each.id == ESFlightStripBay::BarId::NewStrip)
			click(each.area);
	CHECK(Last("LOG5WF function EuroScope 7 with LOG5WF"));
	const auto search = [&] { click(In(window)->Layout().scene.FindBay(ESFlightStripBay::BayId::Pending)->sort); };
	const auto shown = [&] { return In(window)->Layout().desk->FindStrip(In(window)->Board(), "LOG5WF")->bay != ESFlightStripBay::BayId::Hidden; };
	search();
	CHECK(shown() && In(window)->Popup().IsOpen() && !In(window)->Popup().Find("LOG5WF", area));
	In(window)->Popup().Close();
	Say(".strip remove");
	CHECK(!shown());
	search();
	press("LOG5WF");
	CHECK(shown());
	Say(".strips digital");
	Tick();
	screen->OnAsrContentToBeClosed();
	Say(".strips jersey");
	Tick();
	for (const auto& each : std::vector<ESFlightStripBay::BarItem>(In(window)->Layout().frame.items))
		if (each.id == ESFlightStripBay::BarId::NewStrip)
			click(each.area);
	CHECK(ToldNoScreen());
	Say(".strips digital");
	Tick();
}

void TestHandoffs()
{
	const HWND window = Windows()[0];
	Say(".strips app");
	Aircraft& arrival = *Of(HandleOf("BAW1387"));
	arrival.by = "MAN_E_CTR";
	arrival.flight.control = Control::OfferedToMe;
	Tick();
	g_World.asel = "BAW1387";
	Say(".strip assume");
	CHECK(Last("BAW1387 accept"));
	Tick();
	CHECK(BayOf(window, "BAW1387") != ESFlightStripBay::BayId::Hidden);
	CHECK(Click(window, "BAW1387", BoxId::Cleared) && In(window)->Popup().IsOpen());
	RECT area;
	CHECK(In(window)->Popup().Find("A30", area));
	SendMessageA(In(window)->Popup().Window(), WM_LBUTTONUP, 0, MAKELPARAM((area.left + area.right) / 2, (area.top + area.bottom) / 2));
	CHECK(Last("BAW1387 level 3000"));
	Say(".strip menu");
	CHECK(In(window)->Popup().Find("cruise", area));
	SendMessageA(In(window)->Popup().Window(), WM_LBUTTONUP, 0, MAKELPARAM((area.left + area.right) / 2, (area.top + area.bottom) / 2));
	CHECK(In(window)->Popup().Find("240", area));
	SendMessageA(In(window)->Popup().Window(), WM_LBUTTONUP, 0, MAKELPARAM((area.left + area.right) / 2, (area.top + area.bottom) / 2));
	CHECK(Last("BAW1387 cruise 24000"));
	Get("BAW1387").filedCruise = 37000;
	Tick();
	Say(".strip menu");
	CHECK(In(window)->Popup().Find("cruise", area));
	SendMessageA(In(window)->Popup().Window(), WM_LBUTTONUP, 0, MAKELPARAM((area.left + area.right) / 2, (area.top + area.bottom) / 2));
	CHECK(In(window)->Popup().Find("0", area));
	SendMessageA(In(window)->Popup().Window(), WM_LBUTTONUP, 0, MAKELPARAM((area.left + area.right) / 2, (area.top + area.bottom) / 2));
	CHECK(Last("BAW1387 cruise 37000"));
	Tick();
	CHECK(In(window)->Layout().desk->Find("BAW1387")->cruise == 37000);

	// Neither the ATIS, an observer nor myself can be handed anything.
	const auto button = [&]() { return ESFlightStripBay::Fill(*In(window)->Layout().desk, Sample::Position::Approach, *In(window)->Layout().desk->Find("BAW1387"), BoxId::Next).text; };
	CHECK(button() == "APP");
	Say(".strip handoff");
	CHECK(In(window)->Popup().IsOpen() && In(window)->Popup().Find("MAN_W_CTR", area));
	CHECK(!In(window)->Popup().Find("EGCC_ATIS", area) && !In(window)->Popup().Find("EGLL_OBS", area) && !In(window)->Popup().Find("EGCC_TWR", area));
	CHECK(In(window)->Popup().Find("MAN_W_CTR", area));
	SendMessageA(In(window)->Popup().Window(), WM_LBUTTONUP, 0, MAKELPARAM((area.left + area.right) / 2, (area.top + area.bottom) / 2));
	CHECK(Last("BAW1387 handoff MAN_W_CTR"));
	Tick();
	CHECK(button() == "> MNW");
	Picture(window, "plugin-approach.png");
}

// A window outside EuroScope does not go with it, but still belongs to the same strips.
void TestOutside(HWND main)
{
	Say(".strips twr+gnd");
	Tick();
	CHECK(In(Windows()[0])->Settings().position == Sample::Position::TowerGround && Strip(Windows()[0], "VIR75B") != nullptr && Strip(Windows()[0], "EXS41G") != nullptr);
	Picture(Windows()[0], "plugin-tower-ground.png");
	Say(".strips outside");
	Tick();
	const HWND window = Windows()[0];
	CHECK(Windows().size() == 1 && IsWindowVisible(window) && GetWindow(window, GW_OWNER) == NULL && Strip(window, "VIR75B") != nullptr);
	const auto above = [&] { for (HWND below = window; below != NULL; below = GetWindow(below, GW_HWNDNEXT)) if (below == main) return true; return false; };
	CHECK(above());
	RECT area = {};
	GetWindowRect(window, &area);
	ShowWindow(main, SW_MINIMIZE);
	Tick();
	RECT now = {};
	GetWindowRect(window, &now);
	CHECK(IsIconic(main) && IsWindowVisible(window) && !IsIconic(window) && EqualRect(&area, &now));
	ShowWindow(main, SW_SHOWNOACTIVATE);
	Tick();
	SetWindowPos(main, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	CHECK(!above());		// like any other window
	Say(".strips off");
	CHECK(!IsWindowVisible(window));
	Say(".strips on");
	CHECK(IsWindowVisible(window) && above());

	// Another one comes beside it, also outside.
	Say(".strips columns 1");
	Say(".strips new");
	CHECK(Windows().size() == 2 && GetWindow(Windows()[1], GW_OWNER) == NULL && In(Windows()[1])->Settings().position == Sample::Position::TowerGroundApproach);
	for (const HWND each : Windows())
		CHECK(In(each)->Layout().scene.columns == 1);
	CHECK(g_World.settings["Window1"].find("columns=1") != std::string::npos);
	Say(".strips 2 remove");
	Say(".strips columns auto");
	Say(".strips float");
	Say(".strips twr");
	Tick();
	CHECK(Windows().size() == 1 && GetWindow(Windows()[0], GW_OWNER) == main && In(Windows()[0])->Settings().columns == 0);
}

void TestWindows()
{
	Say(".strips new");
	CHECK(Windows().size() == 2 && g_World.settings["Windows"] == "1,2");
	Say(".strips 2 gnd");
	Say(".strips 1 twr");
	Say(".strips 2 detach");
	Tick();
	CHECK(Windows().size() == 2 && GetWindow(Windows()[1], GW_OWNER) == NULL && GetWindow(Windows()[0], GW_OWNER) != NULL);
	CHECK(In(Windows()[1])->Settings().position == Sample::Position::Ground && In(Windows()[0])->Settings().position == Sample::Position::Tower);
	Picture(Windows()[1], "plugin-second.png");
	Say(".strips 2 paper");
	CHECK(In(Windows()[1])->Settings().look == Look::Paper && In(Windows()[0])->Settings().look != Look::Paper);
	Say(".strips touch");
	CHECK(In(Windows()[1])->Settings().size == ESFlightStripBay::Size::Large && In(Windows()[0])->Settings().size == ESFlightStripBay::Size::Large);
	CHECK(Say(".strips 7") && Told("no strip window 7"));
	Say(".strips 2 remove");
	Tick();
	CHECK(Windows().size() == 1 && g_World.settings["Windows"] == "1");
	CHECK(Say(".strips 1 remove") && Told("last strip window") && Windows().size() == 1);
	for (int i = 0; i < 20; ++i)
		Say(".strips new");
	CHECK(Windows().size() == 12 && Told("No more than 12"));
	for (int i = 12; i > 2; --i)
		Say((".strips " + std::to_string(i) + " remove").c_str());
	Tick();
	CHECK(Windows().size() == 2);
}

int Main(const char* library)
{
	const HWND main = CreateWindowExA(0, "#32770", "EuroScope v3.2.3.2 - stand-in", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 1616, 1000, NULL, NULL, NULL, NULL);
	WNDCLASSA viewClass = {};
	viewClass.lpfnWndProc = &DefWindowProcA;
	viewClass.lpszClassName = "AfxWnd140";
	RegisterClassA(&viewClass);
	const HWND view = CreateWindowExA(0, "AfxWnd140", "", WS_CHILD | WS_VISIBLE, 0, 0, 1599, 920, main, NULL, NULL, NULL);
	const HWND line = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE, 0, 925, 1599, 20, main, NULL, NULL, NULL);
	SetFocus(line);

	Traffic();
	g_World.settings["Updates"] = "off";	// the tests do without the internet
	char folder[MAX_PATH] = "";
	GetTempPathA(MAX_PATH, folder);
	g_LocalData = std::string(folder) + "ESFlightStripBayTest";
	CreateDirectoryA(g_LocalData.c_str(), NULL);
	SetEnvironmentVariableA("LOCALAPPDATA", g_LocalData.c_str());
	DWORD left[4][2] = {};
	HMODULE plugin = NULL;
	for (int round = 0; round < 4; ++round)
	{
		plugin = LoadLibraryA(library);
		const auto init = reinterpret_cast<void (*)(EuroScopePlugIn::CPlugIn**)>(GetProcAddress(plugin, "EuroScopePlugInInit"));
		const auto exit = reinterpret_cast<void (*)()>(GetProcAddress(plugin, "EuroScopePlugInExit"));
		CHECK(plugin != NULL && init != NULL && exit != NULL);
		if (init == NULL || exit == NULL)
			return 1;
		init(&g_Plugin);
		CHECK(g_Plugin != nullptr);
		if (round == 0)
		{
			TestStart(main, view);
			TestLogin();
			TestStates();
			TestCommands();
			TestReleases();
			TestHandoffs();
			TestOutside(main);
			TestWindows();
		}
		else if (round < 3)
		{
			// As it was left, and nothing is saved when nothing changes.
			g_World.saved = 0;
			Tick(3);
			CHECK(Windows().size() == 2 && In(Windows()[0])->Settings().size == ESFlightStripBay::Size::Large && g_World.saved == 0);
			CHECK(In(Windows()[0])->Settings().position == Sample::Position::Tower);
			CHECK(In(Windows()[0])->Layout().desk->ClearsNotes() && In(Windows()[0])->Layout().desk->Releases() && In(Windows()[0])->Layout().desk->TogglesHeadings());

			LARGE_INTEGER frequency, from, to;
			for (int i = 0; i < 1500; ++i)
			{
				Flight flight = Sample::Out(("TST" + std::to_string(i)).c_str(), "A320", 'M', "EHAM", "", "", "1000", "1240", 35000, GroundState::None, false);
				flight.origin = i < 60 ? "EGCC" : "KJFK";
				g_World.aircraft.push_back({ flight, "", "" });
			}
			Tick();
			QueryPerformanceFrequency(&frequency);
			QueryPerformanceCounter(&from);
			for (int i = 0; i < 20; ++i)
				g_Plugin->OnTimer(++g_Second);
			QueryPerformanceCounter(&to);
			std::printf("a second with 1500 aircraft takes %.2f ms\n", (to.QuadPart - from.QuadPart) * 1000.0 / frequency.QuadPart / 20);
			Traffic();
		}
		else
		{
			// EuroScope's window goes first when it is closed.
			Tick();
			DestroyWindow(main);
			Messages();
			Tick();
		}
		exit();
		Messages();
		CHECK(Windows().empty());
		FreeLibrary(plugin);
		left[round][0] = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
		left[round][1] = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
		CHECK(GetModuleHandleA(library) == NULL);
		WNDCLASSA found;
		CHECK(!GetClassInfoA(plugin, "ESFlightStripBayWindow", &found) && !GetClassInfoA(plugin, "ESFlightStripBayPicker", &found));
	}
	// Loading it again and again leaves nothing behind.
	CHECK(left[2][0] <= left[1][0] && left[2][1] <= left[1][1]);
	return 0;
}

struct Job
{
	HDESK desktop;
	const char* library;
};

DWORD WINAPI Work(void* parameter)
{
	const Job& job = *static_cast<const Job*>(parameter);
	if (!SetThreadDesktop(job.desktop))
		return std::printf("FAILED: no desktop of its own\n"), 1;
	return Main(job.library);
}

} // namespace

extern "C" __declspec(dllexport) int Run(int count, char** arguments)
{
	if (count < 2)
		return std::puts("run <ESFlightStripBay.dll> [folder for pictures]"), 2;
	if (count > 2)
		g_Folder = arguments[2];
	Gdiplus::GdiplusStartupInput input;
	ULONG_PTR token = 0;
	Gdiplus::GdiplusStartup(&token, &input, nullptr);
	Job job = { CreateDesktopA("ESFlightStripBayTest", NULL, NULL, 0, GENERIC_ALL, NULL), arguments[1] };
	if (job.desktop == NULL)
		return std::puts("FAILED: could not make a desktop"), 2;
	const HANDLE thread = CreateThread(NULL, 0, &Work, &job, 0, NULL);
	DWORD code = 3;
	if (thread != NULL && WaitForSingleObject(thread, 180000) == WAIT_OBJECT_0)
		GetExitCodeThread(thread, &code);
	else
		std::puts("FAILED: did not finish");
	CloseDesktop(job.desktop);
	std::printf("%d checks, %d failed\n", g_Checked, g_Failed);
	std::fflush(stdout);
	if (code == 3)
		TerminateProcess(GetCurrentProcess(), 3);
	Gdiplus::GdiplusShutdown(token);
	return g_Failed == 0 && code == 0 ? 0 : 1;
}
