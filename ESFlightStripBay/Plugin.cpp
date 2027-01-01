#include "Plugin.hpp"

#include "Codes.hpp"
#include "FlightSource.hpp"

#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>
#include <iterator>

using namespace ESFlightStripBay;

namespace
{

const char kName[] = "ESFlightStripBay";
const std::size_t kMostWindows = 12;

// The settings of tags and lists have these numbers in them, so they never change.
enum TagFunction { kFunctionNext = 1, kFunctionMenu, kFunctionNote, kFunctionService, kFunctionServiceChosen };
enum TagItem { kItemNote = 1, kItemService, kItemServiceOrBlank };

const char kNoService[] = "--";

// From docs/TAG_FUNCTIONS.md of the UK Controller Plugin, in the order of ReleaseStep.
const char kController[] = "UK Controller Plugin";
const wchar_t kControllerLibrary[] = L"UKControllerPluginCore.dll";
const int kReleaseFunctions[] = { 9012, 9013, 9014, 9015 };

struct Search
{
	HWND window;
	LONG size;
};

BOOL CALLBACK VisitWindow(HWND window, LPARAM parameter)
{
	char title[64] = "";
	GetWindowTextA(window, title, sizeof(title));
	if (GetWindow(window, GW_OWNER) != NULL || !IsWindowVisible(window) || std::string(title).compare(0, 11, "EuroScope v") != 0)
		return TRUE;
	reinterpret_cast<Search*>(parameter)->window = window;
	return FALSE;
}

HWND FindMainWindow()
{
	Search search = { NULL, 0 };
	EnumThreadWindows(GetCurrentThreadId(), &VisitWindow, reinterpret_cast<LPARAM>(&search));
	return search.window;
}

// The radar view is the largest window of MFC's within the main window.
BOOL CALLBACK VisitView(HWND window, LPARAM parameter)
{
	char name[16] = "";
	GetClassNameA(window, name, sizeof(name));
	RECT area = {};
	GetWindowRect(window, &area);
	Search& search = *reinterpret_cast<Search*>(parameter);
	const LONG size = (area.right - area.left) * (area.bottom - area.top);
	if (std::string(name).compare(0, 6, "AfxWnd") == 0 && size > search.size)
		search = { window, size };
	return TRUE;
}

std::string Variable(int number)
{
	return "Window" + std::to_string(number);
}

// Stays with every display to learn which part of it is the radar, and to reach other plugins.
class CAreaScreen : public EuroScopePlugIn::CRadarScreen
{
public:
	explicit CAreaScreen(CESFlightStripBayPlugin& plugin) : m_Plugin(plugin) {}

	void OnAsrContentToBeClosed(void) override
	{
		m_Plugin.ScreenClosed(*this);
		delete this;
	}

	void OnRefresh(HDC hDC, int Phase) override
	{
		(void)hDC;
		if (Phase != EuroScopePlugIn::REFRESH_PHASE_AFTER_LISTS)
			return;
		RECT area = GetRadarArea();
		const RECT toolbar = GetToolbarArea(), chat = GetChatArea();
		if (toolbar.bottom > area.top && toolbar.bottom < area.bottom / 2)
			area.top = toolbar.bottom;
		if (chat.top > (area.top + area.bottom) / 2 && chat.top < area.bottom)
			area.bottom = chat.top;
		m_Plugin.SetRadarArea(*this, area);
	}

private:
	CESFlightStripBayPlugin& m_Plugin;
};

} // namespace

CESFlightStripBayPlugin::CESFlightStripBayPlugin()
	: EuroScopePlugIn::CPlugIn(
		EuroScopePlugIn::COMPATIBILITY_CODE,
		kName,
		kVersion,
		"George Complin",
		"Copyright (C) 2026 George Complin")
	, m_Desk(*this)
	, m_Airports(LoadValue("Airports"))
{
	m_Desk.SetClearsNotes(LoadValue("ClearNotes") == "1");
	m_Desk.SetReleases(LoadValue("Releases") == "1");
	m_Desk.SetTogglesHeadings(LoadValue("HeadingToggle") == "1");
	RegisterTagItemFunction("Strip - next step", kFunctionNext);
	RegisterTagItemFunction("Strip - menu", kFunctionMenu);
	RegisterTagItemFunction("Strip - note", kFunctionNote);
	RegisterTagItemFunction("Strip - FIS menu", kFunctionService);
	RegisterTagItemType("Strip note", kItemNote);
	RegisterTagItemType("Strip FIS", kItemService);
	RegisterTagItemType("Strip FIS or blank", kItemServiceOrBlank);
}

CESFlightStripBayPlugin::~CESFlightStripBayPlugin()
{
}

// ---- windows ---------------------------------------------------------------------------

// EuroScope loads plugins before its window is up, so the strip bays wait for it.
void CESFlightStripBayPlugin::CreateWindows()
{
	m_Owner = FindMainWindow();
	if (m_Owner == NULL)
		return;
	std::vector<int> numbers;
	std::string number;
	for (const char c : LoadValue("Windows") + ",")
	{
		if (c != ',')
		{
			number += c;
			continue;
		}
		const int value = std::atoi(number.c_str());
		if (value > 0 && value < 100 && numbers.size() < kMostWindows && std::find(numbers.begin(), numbers.end(), value) == numbers.end())
			numbers.push_back(value);
		number.clear();
	}
	if (numbers.empty())
		numbers.push_back(1);
	std::sort(numbers.begin(), numbers.end());
	BayHost& host = *this;
	for (const int each : numbers)
		m_Windows.push_back(std::make_unique<BayWindow>(each, m_Owner, FromText(LoadValue(Variable(each))), host, m_Painter));
	if (LoadValue("Updates") != "off")
		m_Update.Start();
}

void CESFlightStripBayPlugin::NewWindow(BayWindow& beside)
{
	if (m_Windows.size() >= kMostWindows)
	{
		Tell("No more than " + std::to_string(kMostWindows) + " strip windows can be open");
		return;
	}

	// The lowest number that is free. The others keep theirs, because commands use them.
	int number = 1;
	auto place = m_Windows.begin();
	for (; place != m_Windows.end() && (*place)->Number() == number; ++place)
		++number;

	WindowSettings settings = beside.Settings();
	const std::vector<Position>& positions = PositionsIn(settings.look);
	const std::size_t now = std::find(positions.begin(), positions.end(), settings.position) - positions.begin();
	settings.position = positions[(now + 1) % positions.size()];
	settings.automatic = false;		// two windows with the same strips would be no use
	settings.dock = settings.dock == Dock::Apart && !settings.maximized ? Dock::Apart : Dock::Free;		// also outside EuroScope
	settings.collapsed = false;
	settings.shown = true;
	settings.folded.clear();
	OffsetRect(&settings.place, 40, 40);
	if (settings.dock == Dock::Apart)
		OffsetRect(&settings.apart, 40, 40);
	BayHost& host = *this;
	m_Windows.insert(place, std::make_unique<BayWindow>(number, m_Owner, settings, host, m_Painter));
	SettingsChanged();
}

void CESFlightStripBayPlugin::RemoveWindow(BayWindow& window)
{
	const auto found = std::find_if(m_Windows.begin(), m_Windows.end(), [&](const std::unique_ptr<BayWindow>& other) { return other.get() == &window; });
	if (m_Windows.size() < 2 || found == m_Windows.end())
		return;
	m_Removed.push_back(std::move(*found));
	m_Windows.erase(found);
	window.Show(false);
	SettingsChanged();
}

bool CESFlightStripBayPlugin::IsOnly(const BayWindow& window)
{
	(void)window;
	return m_Windows.size() == 1;
}

void CESFlightStripBayPlugin::StripsChanged()
{
	for (const auto& window : m_Windows)
		window->Redraw();
}

EuroScopePlugIn::CRadarScreen* CESFlightStripBayPlugin::OnRadarScreenCreated(const char* sDisplayName, bool NeedRadarContent, bool GeoReferenced, bool CanBeSaved, bool CanBeCreated)
{
	(void)sDisplayName, (void)NeedRadarContent, (void)GeoReferenced, (void)CanBeSaved, (void)CanBeCreated;
	return new CAreaScreen(*this);
}

void CESFlightStripBayPlugin::SetRadarArea(EuroScopePlugIn::CRadarScreen& screen, const RECT& area)
{
	m_Screen = &screen;
	m_RadarArea = area;
}

void CESFlightStripBayPlugin::ScreenClosed(const EuroScopePlugIn::CRadarScreen& screen)
{
	if (m_Screen == &screen)
		m_Screen = nullptr;
}

// Where a window can be docked without covering the tool bar, the chat or the command line.
RECT CESFlightStripBayPlugin::RadarArea()
{
	RECT client = {};
	GetClientRect(m_Owner, &client);
	Search search = { NULL, 0 };
	EnumChildWindows(m_Owner, &VisitView, reinterpret_cast<LPARAM>(&search));
	RECT view = client;
	if (search.window != NULL)
	{
		GetWindowRect(search.window, &view);
		MapWindowPoints(NULL, m_Owner, reinterpret_cast<POINT*>(&view), 2);
	}
	RECT radar = m_RadarArea;
	OffsetRect(&radar, view.left, view.top);
	RECT common;
	return IntersectRect(&common, &radar, &view) && common.right - common.left > 200 && common.bottom - common.top > 150 ? common : view;
}

// ---- traffic ---------------------------------------------------------------------------

std::string CESFlightStripBayPlugin::Login() const
{
	if (GetConnectionType() == EuroScopePlugIn::CONNECTION_TYPE_NO)
		return std::string();
	const EuroScopePlugIn::CController myself = ControllerMyself();
	const char* const callsign = myself.IsValid() ? myself.GetCallsign() : nullptr;
	return callsign == nullptr ? std::string() : std::string(callsign);
}

// Shows the position that goes with the login, and the airport's strips. A radar or area
// controller has the airports that are active in EuroScope.
void CESFlightStripBayPlugin::FollowLogin()
{
	const std::string login = Login();
	const bool changed = !m_LoginKnown || login != m_Login;
	m_Login = login;
	m_LoginKnown = true;
	if (changed)
		m_LeftOut.clear();

	Position position;
	const bool known = PositionFor(login, position);
	if (known)
		for (const auto& window : m_Windows)
			if (window->Settings().automatic)
				window->SetPosition(position, true);
	m_Desk.SetRadar(!known || position == Position::Approach || position == Position::Area);

	if (!changed && !m_RunwaysChanged)
		return;
	const std::vector<ActiveRunway> runways = CollectRunways(*this);
	m_RunwaysChanged = false;
	std::vector<std::string> airports = AirportsIn(m_Airports);
	if (airports.empty())
		airports = AirportsIn(AirportOf(login));
	if (airports.empty())
		airports = CollectActiveAirports(*this);
	m_Desk.SetRunways(runways);
	m_Desk.SetAirports(airports);
}

void CESFlightStripBayPlugin::Refresh()
{
	SYSTEMTIME time = {};
	GetSystemTime(&time);
	Clock now;
	now.hour = time.wHour;
	now.minute = time.wMinute;
	now.second = time.wSecond;
	now.ticks = GetTickCount64();
	m_Desk.SetTransition(GetTransitionAltitude());
	for (const std::string& callsign : m_Desk.Served())
		if (FlightPlanSelect(callsign.c_str()).IsValid())
			m_Desk.StillHere(callsign);
	m_Desk.Update(CollectFlights(*this, m_Desk), now);
	for (const auto& window : m_Windows)
		window->Updated();
}

void CESFlightStripBayPlugin::OnTimer(int Counter)
{
	if (!m_Releasing)
		m_Removed.clear();	// one of them may have opened it
	if (m_Windows.empty())
		CreateWindows();
	if (Counter % 30 == 0)
		m_RunwaysChanged = true;	// a new sector file does not announce itself
	FollowLogin();
	Refresh();
	TellUpdate();

	const RECT area = m_Owner == NULL ? RECT() : RadarArea();
	if (!EqualRect(&area, &m_Docked))
	{
		m_Docked = area;
		for (const auto& window : m_Windows)
			window->Fit();
	}
}

void CESFlightStripBayPlugin::OnAirportRunwayActivityChanged(void)
{
	m_RunwaysChanged = true;
}

void CESFlightStripBayPlugin::OnNewMetarReceived(const char* sStation, const char* sFullMetar)
{
	if (sStation == nullptr || sFullMetar == nullptr)
		return;
	const std::string pressure = PressureIn(sFullMetar);
	if (!pressure.empty())
		m_Desk.SetPressure(sStation, pressure);
}

std::string CESFlightStripBayPlugin::Qnh()
{
	for (const std::string& airport : m_Desk.Airports())
	{
		const std::string pressure = m_Desk.PressureAt(airport);
		if (!pressure.empty())
			return m_Desk.Airports().size() > 1 ? airport + " " + pressure : pressure;
	}
	return std::string();
}

std::string CESFlightStripBayPlugin::Hint()
{
	if (GetConnectionType() == EuroScopePlugIn::CONNECTION_TYPE_NO)
		return "Not connected";
	return m_Desk.Airports().empty() ? "Choose an airport under MENU, AIRPORTS" : std::string();
}

void CESFlightStripBayPlugin::ChooseAirports(const std::string& airports)
{
	m_Airports.clear();
	for (const std::string& airport : AirportsIn(airports))
		m_Airports += (m_Airports.empty() ? "" : " ") + airport;
	SaveValue("Airports", "Airports of the strips", m_Airports);
	m_RunwaysChanged = true;
	FollowLogin();
	Refresh();
}

void CESFlightStripBayPlugin::ChooseClearsNotes(bool clears)
{
	m_Desk.SetClearsNotes(clears);
	SaveValue("ClearNotes", "Clear the scratch pad on take-off and vacating", clears ? "1" : "0");
}

void CESFlightStripBayPlugin::ChooseReleases(bool releases)
{
	m_Desk.SetReleases(releases);
	SaveValue("Releases", "Departures have a box for their release", releases ? "1" : "0");
	StripsChanged();
}

void CESFlightStripBayPlugin::ChooseTogglesHeadings(bool toggles)
{
	m_Desk.SetTogglesHeadings(toggles);
	SaveValue("HeadingToggle", "The heading dialog changes between xx0 and xx5", toggles ? "1" : "0");
}

// The UK Controller Plugin does the rest, in windows and lists of its own as if its function had been
// clicked in a tag. They come up on the radar, where the strips do not cover it.
bool CESFlightStripBayPlugin::OpenRelease(const std::string& callsign, ReleaseStep step, const RECT& window)
{
	if (m_Releasing)
		return false;
	if (GetModuleHandleW(kControllerLibrary) == NULL)
	{
		Tell("Departure releases need the UK Controller Plugin, which is not loaded");
		return false;
	}
	if (m_Screen == nullptr)
	{
		TellNoScreen("The UK Controller Plugin shows the releases");
		return false;
	}
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (!plan.IsValid())
		return false;
	SetASELAircraft(plan);	// it works on the selected one

	Search search = { NULL, 0 };
	EnumChildWindows(m_Owner, &VisitView, reinterpret_cast<LPARAM>(&search));
	RECT free = m_RadarArea, strips = window, common;
	MapWindowPoints(NULL, search.window == NULL ? m_Owner : search.window, reinterpret_cast<POINT*>(&strips), 2);
	if (IntersectRect(&common, &free, &strips))
	{
		const RECT whole = free;
		const RECT beside[] = { { whole.left, whole.top, common.left, whole.bottom }, { common.right, whole.top, whole.right, whole.bottom },
			{ whole.left, whole.top, whole.right, common.top }, { whole.left, common.bottom, whole.right, whole.bottom } };
		const auto size = [](const RECT& area) { return (area.right - area.left) * (area.bottom - area.top); };
		const RECT* const most = std::max_element(std::begin(beside), std::end(beside), [&](const RECT& left, const RECT& right) { return size(left) < size(right); });
		if (size(*most) > 0)
			free = *most;
	}
	const POINT at = { (free.left + free.right) / 2, (free.top + free.bottom) / 2 };
	m_Releasing = true;
	m_Screen->StartTagFunction(callsign.c_str(), NULL, EuroScopePlugIn::TAG_ITEM_TYPE_CALLSIGN, callsign.c_str(), kController,
		kReleaseFunctions[static_cast<int>(step)], at, { at.x, at.y, at.x + 1, at.y + 1 });
	m_Releasing = false;
	return true;
}

std::vector<Unlisted> CESFlightStripBayPlugin::WithoutStrip(Position board)
{
	const auto text = [](const char* value) { return value == nullptr ? std::string() : std::string(value); };
	std::vector<Unlisted> plans;
	for (EuroScopePlugIn::CFlightPlan plan = FlightPlanSelectFirst(); plan.IsValid(); plan = FlightPlanSelectNext(plan))
	{
		const std::string callsign = text(plan.GetCallsign());
		const Strip* const strip = m_Desk.FindStrip(board, callsign);
		if (!callsign.empty() && (strip == nullptr || strip->bay == BayId::Hidden))
			plans.push_back({ callsign, text(plan.GetFlightPlanData().GetOrigin()), text(plan.GetFlightPlanData().GetDestination()) });
	}
	std::sort(plans.begin(), plans.end(), [](const Unlisted& left, const Unlisted& right) { return left.callsign < right.callsign; });
	return plans;
}

// EuroScope only opens its window for a tag, so it needs a radar screen.
void CESFlightStripBayPlugin::OpenPlan(const std::string& callsign)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (!plan.IsValid())
	{
		Tell("EuroScope has no flight plan for " + callsign);
		return;
	}
	if (m_Screen == nullptr)
	{
		TellNoScreen("EuroScope shows the flight plan");
		return;
	}
	SetASELAircraft(plan);
	const POINT at = { (m_RadarArea.left + m_RadarArea.right) / 2, (m_RadarArea.top + m_RadarArea.bottom) / 2 };
	m_Screen->StartTagFunction(callsign.c_str(), NULL, EuroScopePlugIn::TAG_ITEM_TYPE_CALLSIGN, callsign.c_str(), NULL,
		EuroScopePlugIn::TAG_ITEM_FUNCTION_OPEN_FP_DIALOG, at, { at.x, at.y, at.x + 1, at.y + 1 });
}

// ---- what the strips change --------------------------------------------------------------

void CESFlightStripBayPlugin::Check(bool accepted, const std::string& callsign, const char* what)
{
	if (!accepted)
		Tell("EuroScope did not accept the " + std::string(what) + " for " + callsign + ". Another controller may be tracking it, or you are not logged in as a controller");
}

// See GroundCode. The scratch pad gets its own text back at once.
void CESFlightStripBayPlugin::Tag(const std::string& callsign, const std::string& code)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (!plan.IsValid())
		return;
	EuroScopePlugIn::CFlightPlanControllerAssignedData assigned = plan.GetControllerAssignedData();
	const char* const text = assigned.GetScratchPadString();
	const std::string before = text == nullptr ? "" : text;
	Check(assigned.SetScratchPadString(code.c_str()), callsign, "state");
	assigned.SetScratchPadString(before.c_str());
}

void CESFlightStripBayPlugin::SetGroundState(const std::string& callsign, GroundState state)
{
	Tag(callsign, GroundCode(state));
}

void CESFlightStripBayPlugin::SetClearance(const std::string& callsign, bool cleared)
{
	Tag(callsign, ClearanceCode(cleared));
}

void CESFlightStripBayPlugin::SetLevel(const std::string& callsign, int feet)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		Check(plan.GetControllerAssignedData().SetClearedAltitude(feet), callsign, "level");
}

// The final altitude that a controller sets goes over the one of the flight plan, which stays as it was filed.
void CESFlightStripBayPlugin::SetCruise(const std::string& callsign, int feet)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		Check(plan.GetControllerAssignedData().SetFinalAltitude(feet), callsign, "requested level");
}

void CESFlightStripBayPlugin::SetHeading(const std::string& callsign, int degrees)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		Check(plan.GetControllerAssignedData().SetAssignedHeading(degrees), callsign, "heading");
}

void CESFlightStripBayPlugin::SetSpeed(const std::string& callsign, int knots)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		Check(plan.GetControllerAssignedData().SetAssignedSpeed(knots), callsign, "speed");
}

// The header says both "multiplied by 100" and "750 indicates 0.75". The former goes with M75, EuroScope's
// own code for it, and with the other Mach numbers of the interface.
void CESFlightStripBayPlugin::SetMach(const std::string& callsign, int hundredths)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		Check(plan.GetControllerAssignedData().SetAssignedMach(hundredths), callsign, "Mach number");
}

void CESFlightStripBayPlugin::SetSquawk(const std::string& callsign, const std::string& code)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		Check(plan.GetControllerAssignedData().SetSquawk(code.c_str()), callsign, "squawk");
}

void CESFlightStripBayPlugin::SetDirect(const std::string& callsign, const std::string& fix)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		Check(plan.GetControllerAssignedData().SetDirectToPointName(fix.c_str()), callsign, "direct");
}

// What another plugin keeps in the scratch pad is not written over.
void CESFlightStripBayPlugin::SetNote(const std::string& callsign, const std::string& note)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (!plan.IsValid())
		return;
	EuroScopePlugIn::CFlightPlanControllerAssignedData assigned = plan.GetControllerAssignedData();
	const char* const text = assigned.GetScratchPadString();
	const std::string before = text == nullptr ? "" : text;
	if (IsPadCode(before))
	{
		if (!note.empty())
			Tell("The note for " + callsign + " is only on the strip, because another plugin uses the scratch pad: " + before);
	}
	else if (before != PadOf(note))
		Check(assigned.SetScratchPadString(PadOf(note).c_str()), callsign, "note");
}

void CESFlightStripBayPlugin::Assume(const std::string& callsign)
{
	EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (!plan.IsValid())
		return;
	if (plan.GetState() == EuroScopePlugIn::FLIGHT_PLAN_STATE_TRANSFER_TO_ME_INITIATED)
		plan.AcceptHandoff();
	else if (!plan.GetTrackingControllerIsMe())
		Check(plan.StartTracking(), callsign, "tracking");
}

void CESFlightStripBayPlugin::Refuse(const std::string& callsign)
{
	EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		plan.RefuseHandoff();
}

void CESFlightStripBayPlugin::Release(const std::string& callsign)
{
	EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		Check(plan.EndTracking(), callsign, "release");
}

void CESFlightStripBayPlugin::Handoff(const std::string& callsign, const std::string& controller)
{
	EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		Check(plan.InitiateHandoff(controller.c_str()), callsign, "handoff");
}

// ---- radio callsigns and types of aircraft ------------------------------------------------

namespace
{

// Reads the first of the files that has something in it, and says which.
template <typename Names> bool LoadFirst(Names& names, const std::vector<std::filesystem::path>& files, std::string& from)
{
	for (const std::filesystem::path& file : files)
	{
		if (!names.Load(file))
			continue;
		try
		{
			from = file.string();
		}
		catch (const std::exception&)
		{
			from = "a folder with letters that can not be shown here";
		}
		return true;
	}
	return false;
}

} // namespace

// A path has a colon in it, which EuroScope separates its own fields with, so it is saved as a bar.
std::string CESFlightStripBayPlugin::ChosenFile(const std::string& variable)
{
	std::string file = LoadValue(variable);
	std::replace(file.begin(), file.end(), '|', ':');
	return file;
}

// Without a file it is looked for again.
bool CESFlightStripBayPlugin::ChooseFile(const std::string& variable, const std::string& description, const std::string& file, bool good)
{
	if (!file.empty() && !good)
	{
		Tell("There are no " + std::string(variable == "Airlines" ? "airlines" : "types of aircraft") + " in " + file);
		return false;
	}
	std::string saved = file;
	std::replace(saved.begin(), saved.end(), ':', '|');
	SaveValue(variable, description, saved);
	return true;
}

bool CESFlightStripBayPlugin::LoadAirlines()
{
	m_AirlinesLooked = true;
	const std::string chosen = ChosenFile("Airlines");
	return LoadFirst(m_Airlines, chosen.empty() ? PlacesOf(kAirlineFile) : std::vector<std::filesystem::path>{ chosen }, m_AirlineFile);
}

// Where the airlines have been chosen by hand, the types are probably beside them.
bool CESFlightStripBayPlugin::LoadAircraft()
{
	m_AircraftLooked = true;
	const std::string chosen = ChosenFile("Aircraft"), airlines = ChosenFile("Airlines");
	std::vector<std::filesystem::path> files;
	if (!chosen.empty())
		files.push_back(chosen);
	else
	{
		files = PlacesOf(kAircraftFile);
		if (!airlines.empty())
			files.insert(files.begin(), std::filesystem::path(airlines).parent_path() / kAircraftFile.name);
	}
	return LoadFirst(m_Aircraft, files, m_AircraftFile);
}

void CESFlightStripBayPlugin::ChooseAirlines(const std::string& file)
{
	if (!ChooseFile("Airlines", "File with radio callsigns", file, Airlines().Load(file)))
		return;
	m_AircraftLooked = false;
	if (LoadAirlines())
		Tell("Radio callsigns of " + std::to_string(m_Airlines.Count()) + " airlines from " + m_AirlineFile);
	else
		Tell("ICAO_Airlines.txt was not found. Type .strips airlines and its full path");
}

void CESFlightStripBayPlugin::ChooseAircraft(const std::string& file)
{
	if (!ChooseFile("Aircraft", "File with types of aircraft", file, AircraftTypes().Load(file)))
		return;
	if (LoadAircraft())
		Tell("Names of " + std::to_string(m_Aircraft.Count()) + " types of aircraft from " + m_AircraftFile);
	else
		Tell("ICAO_Aircraft.txt was not found. Type .strips aircraft and its full path");
}

// The files are only read once somebody wants to know, when the other plugins are there too.
std::string CESFlightStripBayPlugin::RadioCallsign(const std::string& callsign)
{
	if (!m_AirlinesLooked && !LoadAirlines())
		Tell("Radio callsigns can not be shown, because ICAO_Airlines.txt was not found. Type .strips airlines and its full path");
	return m_Airlines.RadioCallsign(callsign);
}

std::string CESFlightStripBayPlugin::AircraftName(const std::string& type)
{
	if (!m_AircraftLooked && !LoadAircraft())
		Tell("Types of aircraft can not be shown, because ICAO_Aircraft.txt was not found. Type .strips aircraft and its full path");
	return m_Aircraft.NameOf(type);
}

// ---- other controllers and the selected aircraft -----------------------------------------

std::string CESFlightStripBayPlugin::Selected()
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelectASEL();
	const char* const callsign = plan.IsValid() ? plan.GetCallsign() : nullptr;
	return callsign == nullptr ? std::string() : std::string(callsign);
}

void CESFlightStripBayPlugin::Select(const std::string& callsign)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		SetASELAircraft(plan);
	StripsChanged();
}

std::vector<OnlineController> CESFlightStripBayPlugin::Controllers()
{
	std::vector<OnlineController> controllers;
	const std::string myself = Login();
	for (EuroScopePlugIn::CController each = ControllerSelectFirst(); each.IsValid(); each = ControllerSelectNext(each))
	{
		const std::string callsign = each.GetCallsign();
		const bool atis = callsign.size() > 5 && callsign.compare(callsign.size() - 5, 5, "_ATIS") == 0;
		if (!each.IsController() || atis || callsign == myself)
			continue;
		char frequency[16];
		std::snprintf(frequency, sizeof(frequency), "%.3f", each.GetPrimaryFrequency());
		controllers.push_back({ callsign, each.GetPositionId(), frequency });
	}
	std::sort(controllers.begin(), controllers.end(), [](const OnlineController& left, const OnlineController& right) { return left.callsign < right.callsign; });
	return controllers;
}

void CESFlightStripBayPlugin::Pass(const std::string& callsign, const std::string& controller)
{
	EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	if (plan.IsValid())
		plan.PushFlightStrip(controller.c_str());
}

void CESFlightStripBayPlugin::OnFlightPlanFlightStripPushed(EuroScopePlugIn::CFlightPlan FlightPlan, const char* sSenderController, const char* sTargetController)
{
	const std::string myself = Login();
	if (!FlightPlan.IsValid() || sTargetController == nullptr || sSenderController == nullptr || myself != sTargetController || myself == sSenderController)
		return;
	const std::string callsign = FlightPlan.GetCallsign();
	const Flight flight = ReadFlight(*this, FlightPlan);
	Position board = Board();
	std::string where;
	if (!m_Desk.Accepts(board, flight))
	{
		// A radar controller may only have the board of a tower in sight.
		Position own;
		if (!PositionFor(myself, own) || !m_Desk.Accepts(own, flight))
		{
			// Some pass on all of their traffic, so this is said once for each of them.
			if (m_LeftOut.insert(sSenderController).second)
				Tell(std::string(sSenderController) + " passed the strip of " + callsign + ", which is between other airports. Such strips from there are not added. +STRIP and the callsign adds one", false);
			return;
		}
		board = own;
		where = std::string(". It is on the board ") + NameOf(own);
	}
	m_Desk.Passed(board, callsign);
	Refresh();
	Tell(std::string(sSenderController) + " passed the strip of " + callsign + where);
}

// ---- tags --------------------------------------------------------------------------------

void CESFlightStripBayPlugin::OnFunctionCall(int FunctionId, const char* sItemString, POINT Pt, RECT Area)
{
	(void)Area;
	const std::string callsign = Selected();

	// These are also for aircraft without a strip.
	if (FunctionId == kFunctionService)
	{
		OpenServiceMenu(callsign, { Pt.x, Pt.y, Pt.x + 150, Pt.y + 120 });
		return;
	}
	if (FunctionId == kFunctionServiceChosen)
	{
		const std::string code = sItemString == nullptr ? "" : sItemString;
		if (m_Desk.SetService(m_ServiceFor, code == kNoService ? "" : code))
			StripsChanged();
		m_ServiceFor.clear();
		return;
	}
	BayWindow* const window = WindowWith(callsign);
	if (window == nullptr)
	{
		if (!callsign.empty())
			Tell("There is no strip for " + callsign);
		return;
	}
	POINT cursor = {};
	GetCursorPos(&cursor);
	if (FunctionId == kFunctionNext)
		window->Do(callsign, m_Desk.Next(window->Board(), callsign));
	else if (FunctionId == kFunctionMenu)
		window->OpenStripMenu(callsign, cursor);
	else if (FunctionId == kFunctionNote)
		window->AskForNote(callsign, cursor);
}

// At the tag, as those of EuroScope and other plugins. The list may be used after another aircraft
// has been selected, so it is kept whom it is about.
void CESFlightStripBayPlugin::OpenServiceMenu(const std::string& callsign, const RECT& area)
{
	m_ServiceFor = callsign;
	if (callsign.empty())
		return;
	const std::string& current = m_Desk.MarksOf(callsign).service;
	OpenPopupList(area, "FIS", 2);
	for (const Service& service : kServices)
		AddPopupListElement(service.code, service.name, kFunctionServiceChosen, current == service.code);
	AddPopupListElement(kNoService, "None", kFunctionServiceChosen, current.empty());
}

void CESFlightStripBayPlugin::OnGetTagItem(EuroScopePlugIn::CFlightPlan FlightPlan, EuroScopePlugIn::CRadarTarget RadarTarget, int ItemCode, int TagData,
	char sItemString[16], int* pColorCode, COLORREF* pRGB, double* pFontSize)
{
	(void)RadarTarget, (void)TagData, (void)pColorCode, (void)pRGB, (void)pFontSize;
	if (!FlightPlan.IsValid())
		return;
	const Marks& marks = m_Desk.MarksOf(FlightPlan.GetCallsign());
	std::string text;
	if (ItemCode == kItemNote)
		text = marks.note.substr(0, 15);
	else if (ItemCode == kItemService || ItemCode == kItemServiceOrBlank)
		text = marks.service.empty() && ItemCode == kItemService ? "FIS" : marks.service;	// an empty item can not be clicked in a tag
	else
		return;
	std::memcpy(sItemString, text.c_str(), text.size() + 1);
}

// ---- commands ----------------------------------------------------------------------------

// The board for what comes without a place of its own: that of the login if it is on the screen.
Position CESFlightStripBayPlugin::Board()
{
	Position position = Position::Tower;
	const bool known = PositionFor(m_Login, position);
	for (const auto& window : m_Windows)
		if (known && window->Settings().position == position)
			return window->Board();
	return m_Windows.empty() ? position : m_Windows.front()->Board();
}

// A window that has the strip, if possible the one for the login and one that can be seen.
BayWindow* CESFlightStripBayPlugin::WindowWith(const std::string& callsign)
{
	const Position first = Board();
	BayWindow* best = nullptr;
	int most = -1;
	for (const auto& window : m_Windows)
	{
		const WindowSettings& settings = window->Settings();
		const Strip* const strip = m_Desk.FindStrip(window->Board(), callsign);
		const int value = (settings.shown ? 2 : 0) + (window->Board() == first ? 1 : 0);
		if (callsign.empty() || strip == nullptr || strip->bay == BayId::Hidden || value <= most)
			continue;
		best = window.get();
		most = value;
	}
	return best;
}

bool CESFlightStripBayPlugin::OnCompileCommand(const char* sCommandLine)
{
	Command command;
	if (!ParseCommand(sCommandLine == nullptr ? "" : sCommandLine, command))
		return false;
	if (m_Windows.empty())
		CreateWindows();
	if (m_Windows.empty())
	{
		Tell("EuroScope's main window was not found");
		return true;
	}
	if (command.what >= Command::What::StripNext || (command.what == Command::What::Unknown && std::string(sCommandLine).compare(0, 7, ".strips") != 0))
	{
		RunOnStrip(command);
		return true;
	}

	switch (command.what)
	{
	case Command::What::Unknown:
		Tell(WindowUsage());
		return true;
	case Command::What::New:
		NewWindow(*m_Windows.back());
		return true;
	case Command::What::List:
		for (const auto& window : m_Windows)
			Tell(std::to_string(window->Number()) + "   " + NameOf(window->Settings().position) + (window->Settings().shown ? "" : "   (hidden)"));
		return true;
	case Command::What::Airports:
		ChooseAirports(command.text);
		return true;
	case Command::What::Airlines:
		ChooseAirlines(command.text);
		return true;
	case Command::What::Aircraft:
		ChooseAircraft(command.text);
		return true;
	case Command::What::Update:
		RunUpdate(command.text);
		return true;
	default:
		break;
	}

	if (command.window == 0)
	{
		// What a window shows is up to the first one, and the rest is for all of them.
		const bool one = command.what == Command::What::Position || command.what == Command::What::Automatic || command.what == Command::What::Dock
			|| command.what == Command::What::Outside || command.what == Command::What::Remove;
		const bool shown = std::any_of(m_Windows.begin(), m_Windows.end(), [](const std::unique_ptr<BayWindow>& window) { return window->Settings().shown; });
		if (command.what == Command::What::Toggle)
			command.what = shown ? Command::What::Hide : Command::What::Show;
		for (std::size_t i = 0; i < (one ? 1 : m_Windows.size()); ++i)
			Run(command, *m_Windows[i]);
		return true;
	}
	for (const auto& window : m_Windows)
	{
		if (window->Number() == command.window)
		{
			Run(command, *window);
			return true;
		}
	}
	Tell("There is no strip window " + std::to_string(command.window));
	return true;
}

void CESFlightStripBayPlugin::Run(const Command& command, BayWindow& window)
{
	switch (command.what)
	{
	case Command::What::Toggle: window.Show(!window.Settings().shown); break;
	case Command::What::Show: window.Show(true); break;
	case Command::What::Hide: window.Show(false); break;
	case Command::What::Reset: window.Reset(); break;
	case Command::What::Collapse: window.SetCollapsed(!window.Settings().collapsed); break;
	case Command::What::Position: window.SetPosition(static_cast<Position>(command.number), false); break;
	case Command::What::Automatic: window.SetPosition(window.Settings().position, true); break;
	case Command::What::Size: window.SetSize(static_cast<Size>(command.number)); break;
	case Command::What::Columns: window.SetColumns(command.number); break;
	case Command::What::Look: window.SetLook(static_cast<Look>(command.number)); break;
	case Command::What::Dock: window.SetDock(static_cast<Dock>(command.number)); break;
	case Command::What::Outside: window.SetOutside(); break;
	case Command::What::Opacity: window.SetOpacity(command.number); break;
	case Command::What::Top: window.SetTop(!window.Settings().top); break;
	case Command::What::Write: window.SetWriting(!window.Writing()); break;
	case Command::What::Remove:
		if (m_Windows.size() == 1)
			Tell("The last strip window can be hidden but not removed");
		RemoveWindow(window);
		break;
	default: break;
	}
}

void CESFlightStripBayPlugin::RunOnStrip(const Command& command)
{
	if (command.what == Command::What::Unknown)
	{
		Tell(StripUsage());
		return;
	}
	const Position here = Board();
	if (command.what == Command::What::StripRecover)
		m_Desk.Recover(here);
	else if (command.what == Command::What::StripWrite)
		m_Desk.Write(here, command.text);
	else if (command.what == Command::What::StripInfo)
		m_Desk.AddInfo(here, InfoBay(here), command.text, InfoColour::Yellow);
	else
	{
		const std::string callsign = Selected();
		if (callsign.empty())
		{
			Tell("Select an aircraft first");
			return;
		}
		if (command.what == Command::What::StripNote)
			m_Desk.SetNote(callsign, command.text);
		else if (command.what == Command::What::StripService)
			m_Desk.SetService(callsign, command.text);
		else if (BayWindow* const window = WindowWith(callsign))
		{
			const Position position = window->Board();
			if (command.what == Command::What::StripNext)
				window->Do(callsign, m_Desk.Next(position, callsign));
			else if (command.what == Command::What::StripAction)
			{
				const Action action = static_cast<Action>(command.number);
				const std::vector<Action> others = m_Desk.Actions(position, callsign);
				if (action == m_Desk.Next(position, callsign) || std::find(others.begin(), others.end(), action) != others.end())
					window->Do(callsign, action);
				else
					Tell(std::string(MenuText(action)) + " does not go with the strip of " + callsign + " now");
			}
			else if (command.what == Command::What::StripCock)
				m_Desk.Cock(position, callsign);
			else if (command.what == Command::What::StripMenu)
			{
				POINT cursor = {};
				GetCursorPos(&cursor);
				window->OpenStripMenu(callsign, cursor);
			}
		}
		else
			Tell("There is no strip for " + callsign);
	}
	StripsChanged();
}

void CESFlightStripBayPlugin::Tell(const std::string& message, bool unread)
{
	DisplayUserMessage(kName, kName, message.c_str(), true, unread, false, false, false);
}

// EuroScope gives no screen to a plugin that may not draw on its type, although one is open.
void CESFlightStripBayPlugin::TellNoScreen(const std::string& what)
{
	Tell(what + " on a radar screen, and this plugin can not reach one");
	Tell("In Other SET, Plug-ins, select ESFlightStripBay and move Standard ES radar screen to \"Allowed to draw on types\"");
	Tell("Then close the radar screen and open it again");
}

// ---- new versions ------------------------------------------------------------------------

void CESFlightStripBayPlugin::RunUpdate(const std::string& text)
{
	if (text.empty())
	{
		m_UpdateAsked = true;
		m_Update.Start();
		return;
	}
	const bool on = text == "on";
	SaveValue("Updates", "Look for a new version of the strips", on ? "" : "off");
	Tell(on ? "The strips look for a new version when EuroScope starts" : "The strips no longer look for a new version. To do it by hand: .strips update");
}

void CESFlightStripBayPlugin::TellUpdate()
{
	std::string version;
	if (!m_Update.Finished(version))
		return;
	const bool asked = m_UpdateAsked;
	m_UpdateAsked = false;
	const std::string name = kName;
	std::string page;
	for (const wchar_t* c = kReleases; *c != 0; ++c)
		page += static_cast<char>(*c);
	if (UpdateCheck::IsNewer(version, kVersion))
	{
		Tell(name + " " + version + " is available. You have " + kVersion
			+ (asked ? ". Its page opens in your browser: " : ". Type .strips update to open its page: ") + page);
		if (asked)
			ShellExecuteW(m_Owner, L"open", kReleases, NULL, NULL, SW_SHOWNORMAL);
	}
	else if (asked)
		Tell(version.empty() ? "GitHub could not be reached to look for a new version" : name + " " + kVersion + " is the latest version");
}

// ---- settings ----------------------------------------------------------------------------

void CESFlightStripBayPlugin::SettingsChanged()
{
	std::string numbers;
	for (const auto& window : m_Windows)
	{
		numbers += (numbers.empty() ? "" : ",") + std::to_string(window->Number());
		SaveValue(Variable(window->Number()), "Strip window " + std::to_string(window->Number()), ToText(window->Settings()));
	}
	if (!numbers.empty())
		SaveValue("Windows", "Strip windows", numbers);
}

std::string CESFlightStripBayPlugin::LoadValue(const std::string& variable)
{
	const char* const value = GetDataFromSettings(variable.c_str());
	return value == nullptr ? std::string() : std::string(value);
}

// Saving marks EuroScope's settings as changed, so only do it when they are.
void CESFlightStripBayPlugin::SaveValue(const std::string& variable, const std::string& description, const std::string& value)
{
	if (LoadValue(variable) != value)
		SaveDataToSettings(variable.c_str(), description.c_str(), value.c_str());
}
