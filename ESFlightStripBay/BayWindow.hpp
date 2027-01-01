#pragma once

#include "Painter.hpp"
#include "Picker.hpp"
#include "ReleaseBook.hpp"
#include "Sounds.hpp"

#include <set>
#include <string>
#include <vector>

namespace ESFlightStripBay
{

// Where the window is. Apart is a window of its own, outside EuroScope's.
enum class Dock { Free, Left, Right, Bottom, Apart };

struct WindowSettings
{
	Position position = Position::Tower;
	bool automatic = true;		// the position follows the login
	Size size = Size::Medium;
	int columns = 0;			// that the bays are always in, or 0 for as many as there is room for
	Look look = Look::Digital;
	Dock dock = Dock::Free;
	bool shown = true;
	bool collapsed = false;
	bool maximized = false;		// only when it is apart
	bool top = false;			// above all other windows, also those of other programs
	bool sounds = false;		// of strips that are moved, when they are paper
	RECT place = { 60, 60, 1160, 660 };		// within EuroScope's window
	RECT apart = { 100, 100, 1300, 860 };	// on the desktop
	int extent = 360;			// when docked
	int opacity = 100;
	std::set<BayId> folded;
};

const int kMostColumns = 4;

struct OnlineController
{
	std::string callsign;
	std::string id;
	std::string frequency;
};

// An aircraft that EuroScope knows and a board does not show.
struct Unlisted
{
	std::string callsign;
	std::string from, to;
};

class BayWindow;
BayId InfoBay(Position position);		// where new information strips go

// What the windows need from the plugin.
class BayHost
{
public:
	virtual Desk& Strips() = 0;
	virtual std::string Qnh() = 0;
	virtual std::string Hint() = 0;			// why there are no strips
	virtual RECT RadarArea() = 0;			// in client coordinates of the main window
	virtual std::string Selected() = 0;
	virtual void Select(const std::string& callsign) = 0;
	virtual std::string RadioCallsign(const std::string& callsign) = 0;	// empty when it is not known
	virtual std::string AircraftName(const std::string& type) = 0;			// the same
	virtual std::vector<OnlineController> Controllers() = 0;
	virtual void Pass(const std::string& callsign, const std::string& controller) = 0;	// the strip, not the aircraft
	virtual std::string AirportChoice() = 0;	// empty when they follow the login
	virtual void ChooseAirports(const std::string& airports) = 0;
	virtual void ChooseClearsNotes(bool clears) = 0;	// see Desk::SetClearsNotes
	virtual void ChooseReleases(bool releases) = 0;		// see Desk::SetReleases
	virtual void ChooseTogglesHeadings(bool toggles) = 0;	// see Desk::SetTogglesHeadings
	virtual ReleaseBook& Releases() = 0;
	virtual std::vector<Unlisted> WithoutStrip(Position board) = 0;
	virtual void OpenPlan(const std::string& callsign) = 0;		// EuroScope's own window
	virtual void Play(Sound sound) = 0;
	virtual void StripsChanged() = 0;
	virtual void SettingsChanged() = 0;
	virtual void NewWindow(BayWindow& beside) = 0;
	virtual void RemoveWindow(BayWindow& window) = 0;	// not before the call returns
	virtual bool IsOnly(const BayWindow& window) = 0;

protected:
	~BayHost() = default;
};

class BayWindow
{
public:
	enum class Source { Mouse, Touch, Pen, Eraser };

	BayWindow(int number, HWND owner, const WindowSettings& settings, BayHost& host, Painter& painter);
	~BayWindow();
	BayWindow(const BayWindow&) = delete;
	BayWindow& operator=(const BayWindow&) = delete;

	int Number() const { return m_Number; }
	HWND Window() const { return m_Window; }
	const WindowSettings& Settings() const { return m_Settings; }
	Position Board() const { return BoardFor(m_Settings.position, m_Settings.look); }	// of the desk
	Picker& Popup() { return m_Picker; }
	ReleaseBook& Releases() { return m_Host.Releases(); }

	void Redraw() const;
	void Show(bool show);
	void Reset();
	void SetPosition(Position position, bool automatic);
	void SetSize(Size size);
	void SetColumns(int columns);
	void SetLook(Look look);
	void SetDock(Dock dock);	// Apart is on the other screen, if there is one
	void SetOutside();			// also Apart, but where it was or where it comes from
	void SetCollapsed(bool collapsed);
	void SetOpacity(int percent);
	void SetTop(bool top);
	void SetSounds(bool sounds);
	void SetWriting(bool writing);
	bool Writing() const { return m_Writing; }
	void Updated();		// the desk has been
	void Fit() { if (m_Settings.dock != Dock::Apart) Place(); }	// EuroScope's own window has changed

	// Does what needs to be asked for first, such as who to hand off to, and then the action.
	void Do(const std::string& id, Action action);
	void OpenStripMenu(const std::string& id, POINT screen);
	void AskForNote(const std::string& id, POINT screen);
	void AskForService(const std::string& id, POINT screen);
	void AskForRelease(const std::string& id, POINT screen);
	void AskForRemarks(int request, bool approve, POINT screen);
	void AskForDelay(int request, POINT screen);
	void AskForValidity(int request, int delay, const std::string& remarks, POINT screen);
	void AskForStrip();
	void AskForPoint(const std::string& id, POINT screen);
	void AskForAtis(const std::string& id, POINT screen);
	void AskForSlot(const std::string& id, POINT screen);
	void AskForClearance(const std::string& id, POINT screen);

	// All input comes together here, in client coordinates.
	void Down(POINT point, Source source, bool menu);
	void Track(POINT point);
	void Up(POINT point);
	void Abort();
	const View& Layout();

private:
	enum class Mode { None, Pressed, Drag, Ink, Erase, Scroll };

	static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
	static void CALLBACK OwnerMoved(HWINEVENTHOOK hook, DWORD event, HWND window, LONG object, LONG child, DWORD thread, DWORD time);
	LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);
	bool HandlePointer(UINT message, WPARAM wParam, LPARAM lParam);
	LRESULT HitTest(POINT point);
	void Create();
	void Place();
	void KeepPlace();
	void Raise();
	RECT AboveTaskBar(RECT area, bool cut) const;
	void Paint(HDC dc);
	void Hover(POINT point);
	void Scroll(BayId bay, int pixels);
	void Erase(POINT point);
	void AddPoint(POINT point);

	void ClickBar(const BarItem& item, POINT point);
	void ClickBox(const std::string& id, BoxId box, POINT point);
	void Ask(POINT screen, const PickerContent& content, const Picker::Chosen& chosen);
	void AskForLevel(const std::string& id, POINT screen);
	void AskForCruise(const std::string& id, POINT screen);
	void AskForHeading(const std::string& id, POINT screen);
	void AskForHeading(const std::string& id, POINT screen, bool fives);	// those that end in 5, where there is a toggle
	void AskForSpeed(const std::string& id, POINT screen);
	void AskForSpeed(const std::string& id, POINT screen, bool mach);
	void AskForSquawk(const std::string& id, POINT screen);
	void AskForQnh(const std::string& id, POINT screen);
	void AskForRunway(const std::string& id, POINT screen);
	void AskForController(const std::string& title, POINT screen, const Picker::Chosen& chosen, bool release);
	void AskForInfo(const std::string& id, POINT screen);
	void OpenWindowMenu(POINT screen);
	void OpenFind(POINT screen);
	void OpenSearch(POINT screen);
	void OpenLetters(const std::string& title, const std::string& now, POINT screen, const Picker::Chosen& chosen);
	void OpenBin(POINT screen);
	void OpenAssign(POINT screen);
	void OpenBrightness(POINT screen);
	void PressTime(const std::string& id);
	bool HasSelected();
	void OpenBayMenu(BayId bay, POINT screen);
	POINT ToScreen(POINT point) const;
	POINT Middle() const;
	void Perform(const std::string& id, Action action, const std::string& controller = std::string());
	void Play(Sound sound);
	void Done();	// something has changed

	BayHost& m_Host;
	Painter& m_Painter;
	Picker m_Picker;
	const int m_Number;
	const HWND m_Owner;
	HWND m_Window = nullptr;
	WindowSettings m_Settings;
	std::map<BayId, int> m_Scroll;
	BayId m_Chosen = BayId::Hidden;		// whose title was clicked, at Jersey
	View m_View;
	bool m_Writing = false;
	int m_Printed = 0;		// strips that the printer has been heard for, on this board
	Position m_PrintedOn;
	bool m_Placing = false;

	Mode m_Mode = Mode::None;
	Source m_Source = Source::Mouse;
	bool m_Menu = false;		// pressed with the right button, or the one on the pen
	bool m_Mouse = false;		// holds the capture
	POINT m_Start = { 0, 0 }, m_Last = { 0, 0 };
	std::string m_Id;			// what was pressed
	BoxId m_Box = BoxId::None;
	RECT m_Button = { 0, 0, 0, 0 };		// where a pen or finger can slide without taking the strip
	BayId m_Bay = BayId::Hidden;
	bool m_Header = false;
	BarItem m_Item = { BarId::None, 0, std::string(), false, { 0, 0, 0, 0 } };
};

} // namespace ESFlightStripBay
