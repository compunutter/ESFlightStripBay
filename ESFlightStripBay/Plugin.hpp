#pragma once

#include "Airlines.hpp"
#include "BayWindow.hpp"
#include "Commands.hpp"
#include "Desk.hpp"
#include "Painter.hpp"
#include "ReleaseBook.hpp"
#include "Updates.hpp"

#include "EuroScopePlugIn.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

class CESFlightStripBayPlugin : public EuroScopePlugIn::CPlugIn, private ESFlightStripBay::Controls, private ESFlightStripBay::BayHost
{
public:
	CESFlightStripBayPlugin();
	virtual ~CESFlightStripBayPlugin();

	void OnTimer(int Counter) override;
	bool OnCompileCommand(const char* sCommandLine) override;
	void OnAirportRunwayActivityChanged(void) override;
	void OnNewMetarReceived(const char* sStation, const char* sFullMetar) override;
	void OnFlightPlanFlightStripPushed(EuroScopePlugIn::CFlightPlan FlightPlan, const char* sSenderController, const char* sTargetController) override;
	void OnFunctionCall(int FunctionId, const char* sItemString, POINT Pt, RECT Area) override;
	void OnGetTagItem(EuroScopePlugIn::CFlightPlan FlightPlan, EuroScopePlugIn::CRadarTarget RadarTarget, int ItemCode, int TagData,
		char sItemString[16], int* pColorCode, COLORREF* pRGB, double* pFontSize) override;
	EuroScopePlugIn::CRadarScreen* OnRadarScreenCreated(const char* sDisplayName, bool NeedRadarContent, bool GeoReferenced, bool CanBeSaved, bool CanBeCreated) override;

	void SetRadarArea(EuroScopePlugIn::CRadarScreen& screen, const RECT& area);	// within the radar view
	void ScreenClosed(const EuroScopePlugIn::CRadarScreen& screen);

private:
	void OpenServiceMenu(const std::string& callsign, const RECT& area);

	// Controls
	void SetGroundState(const std::string& callsign, ESFlightStripBay::GroundState state) override;
	void SetClearance(const std::string& callsign, bool cleared) override;
	void SetLevel(const std::string& callsign, int feet) override;
	void SetCruise(const std::string& callsign, int feet) override;
	void SetHeading(const std::string& callsign, int degrees) override;
	void SetSpeed(const std::string& callsign, int knots) override;
	void SetMach(const std::string& callsign, int hundredths) override;
	void SetSquawk(const std::string& callsign, const std::string& code) override;
	void SetDirect(const std::string& callsign, const std::string& fix) override;
	void SetNote(const std::string& callsign, const std::string& note) override;
	void Assume(const std::string& callsign) override;
	void Refuse(const std::string& callsign) override;
	void Release(const std::string& callsign) override;
	void Handoff(const std::string& callsign, const std::string& controller) override;

	// BayHost
	ESFlightStripBay::Desk& Strips() override { return m_Desk; }
	std::string Qnh() override;
	std::string Hint() override;
	RECT RadarArea() override;
	std::string Selected() override;
	void Select(const std::string& callsign) override;
	std::string RadioCallsign(const std::string& callsign) override;
	std::string AircraftName(const std::string& type) override;
	std::vector<ESFlightStripBay::OnlineController> Controllers() override;
	void Pass(const std::string& callsign, const std::string& controller) override;
	std::string AirportChoice() override { return m_Airports; }
	void ChooseAirports(const std::string& airports) override;
	void ChooseClearsNotes(bool clears) override;
	void ChooseReleases(bool releases) override;
	void ChooseTogglesHeadings(bool toggles) override;
	ESFlightStripBay::ReleaseBook& Releases() override { return m_Releases; }
	std::vector<ESFlightStripBay::Unlisted> WithoutStrip(ESFlightStripBay::Position board) override;
	void OpenPlan(const std::string& callsign) override;
	void Play(ESFlightStripBay::Sound sound) override { m_Sounds.Play(sound); }
	void StripsChanged() override;
	void SettingsChanged() override;
	void NewWindow(ESFlightStripBay::BayWindow& beside) override;
	void RemoveWindow(ESFlightStripBay::BayWindow& window) override;
	bool IsOnly(const ESFlightStripBay::BayWindow& window) override;

	void CreateWindows();
	std::string ChosenFile(const std::string& variable);
	bool ChooseFile(const std::string& variable, const std::string& description, const std::string& file, bool good);
	bool LoadAirlines();
	bool LoadAircraft();
	void ChooseAirlines(const std::string& file);
	void ChooseAircraft(const std::string& file);
	std::string Login() const;
	void FollowLogin();
	void FollowReleases();
	void Refresh();
	void Tag(const std::string& callsign, const std::string& code);
	void Check(bool accepted, const std::string& callsign, const char* what);
	ESFlightStripBay::BayWindow* WindowWith(const std::string& callsign);
	ESFlightStripBay::Position Board();
	void Run(const ESFlightStripBay::Command& command, ESFlightStripBay::BayWindow& window);
	void RunOnStrip(const ESFlightStripBay::Command& command);
	void RunUpdate(const std::string& text);
	void TellUpdate();
	void Tell(const std::string& message, bool unread = true);	// whether EuroScope marks the tab
	void TellNoScreen(const std::string& what);
	std::string LoadValue(const std::string& variable);
	void SaveValue(const std::string& variable, const std::string& description, const std::string& value);

	ESFlightStripBay::Desk m_Desk;
	ESFlightStripBay::Painter m_Painter;
	ESFlightStripBay::SoundPlayer m_Sounds;
	HWND m_Owner = nullptr;
	std::vector<std::unique_ptr<ESFlightStripBay::BayWindow>> m_Windows;
	std::vector<std::unique_ptr<ESFlightStripBay::BayWindow>> m_Removed;	// until nothing is running in them
	std::string m_Airports;		// chosen by hand
	std::string m_Login;
	std::set<std::string> m_LeftOut;	// controllers that passed strips which are nothing to this one, since the login
	ESFlightStripBay::Airlines m_Airlines;
	std::string m_AirlineFile;	// that they are from
	bool m_AirlinesLooked = false;
	ESFlightStripBay::AircraftTypes m_Aircraft;
	std::string m_AircraftFile;
	bool m_AircraftLooked = false;
	ESFlightStripBay::ApiLink m_Api;
	ESFlightStripBay::ReleaseBook m_Releases{ [this](const ESFlightStripBay::ApiCall& call) { m_Api.Send(call); } };
	ESFlightStripBay::UpdateCheck m_Update;
	bool m_UpdateAsked = false;	// the user wants to know, whatever the answer is
	std::string m_ServiceFor;	// whom the open list of services is about
	bool m_LoginKnown = false;
	EuroScopePlugIn::CRadarScreen* m_Screen = nullptr;	// that was drawn last
	RECT m_RadarArea = { 0, 0, 0, 0 };
	RECT m_Docked = { 0, 0, 0, 0 };		// where the windows were docked last
	bool m_RunwaysChanged = true;
};
