// Tests of the strip bay windows with the mouse, the keyboard, a finger and a pen. The windows
// are real but hidden, so nothing appears on the screen: window_tests.exe [folder for pictures]

#include "sample.hpp"
#include "../ESFlightStripBay/BayWindow.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <objidl.h>
namespace Gdiplus
{
using std::max;
using std::min;
}
#include <gdiplus.h>

using namespace ESFlightStripBay;

namespace
{

int g_Failures = 0;
int g_Checks = 0;

#define CHECK(condition) \
	do { ++g_Checks; if (!(condition)) { ++g_Failures; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (false)

struct Recorder : Controls
{
	std::vector<std::string> calls;

	void SetGroundState(const std::string& c, GroundState state) override { calls.push_back(c + " ground " + std::to_string(static_cast<int>(state))); }
	void SetClearance(const std::string& c, bool cleared) override { calls.push_back(c + (cleared ? " clear" : " unclear")); }
	void SetLevel(const std::string& c, int feet) override { calls.push_back(c + " level " + std::to_string(feet)); }
	void SetCruise(const std::string& c, int feet) override { calls.push_back(c + " cruise " + std::to_string(feet)); }
	void SetHeading(const std::string& c, int degrees) override { calls.push_back(c + " heading " + std::to_string(degrees)); }
	void SetSpeed(const std::string& c, int knots) override { calls.push_back(c + " speed " + std::to_string(knots)); }
	void SetMach(const std::string& c, int hundredths) override { calls.push_back(c + " mach " + std::to_string(hundredths)); }
	void SetSquawk(const std::string& c, const std::string& code) override { calls.push_back(c + " squawk " + code); }
	void SetDirect(const std::string& c, const std::string& fix) override { calls.push_back(c + " direct " + fix); }
	void SetNote(const std::string& c, const std::string& note) override { calls.push_back(c + " note " + note); }
	void Assume(const std::string& c) override { calls.push_back(c + " assume"); }
	void Refuse(const std::string& c) override { calls.push_back(c + " refuse"); }
	void Release(const std::string& c) override { calls.push_back(c + " release"); }
	void Handoff(const std::string& c, const std::string& to) override { calls.push_back(c + " handoff " + to); }
	bool Last(const std::string& call) const { return !calls.empty() && calls.back() == call; }
};

struct Host : BayHost
{
	Recorder euroscope;
	Desk desk{ euroscope };
	std::string played;
	std::vector<ApiCall> calls;		// to the server of the UK Controller Plugin
	ReleaseBook book{ [this](const ApiCall& call) { calls.push_back(call); } };
	std::string selected, passed, airports, plan;
	std::vector<Unlisted> unlisted;
	std::vector<OnlineController> online = { { "MAN_E_CTR", "MTR", "134.430" }, { "MAN_W_CTR", "MWL", "128.050" }, { "EGCC_ATIS", "ATI", "128.180" } };
	int saved = 0, created = 0, removed = 0;
	RECT radar = { 0, 40, 1400, 860 };

	Desk& Strips() override { return desk; }
	std::string Qnh() override { return "Q1013"; }
	std::string Hint() override { return "Not connected"; }
	RECT RadarArea() override { return radar; }
	std::string Selected() override { return selected; }
	void Select(const std::string& callsign) override { selected = callsign; }
	std::string RadioCallsign(const std::string& callsign) override { return callsign.compare(0, 3, "EZY") == 0 ? "EASY " + callsign.substr(3) : std::string(); }
	std::string AircraftName(const std::string& type) override { return type == "A20N" ? "AIRBUS A320 Neo" : std::string(); }
	std::vector<OnlineController> Controllers() override { return online; }
	void Pass(const std::string& callsign, const std::string& controller) override { passed = callsign + ">" + controller; }
	std::string AirportChoice() override { return airports; }
	void ChooseAirports(const std::string& text) override { airports = text; }
	void ChooseClearsNotes(bool clears) override { desk.SetClearsNotes(clears); }
	void ChooseReleases(bool releases) override { desk.SetReleases(releases); }
	void ChooseTogglesHeadings(bool toggles) override { desk.SetTogglesHeadings(toggles); }
	ReleaseBook& Releases() override { return book; }
	std::vector<Unlisted> WithoutStrip(Position) override { return unlisted; }
	void OpenPlan(const std::string& callsign) override { plan = callsign; }
	void Play(Sound sound) override { played += sound == Sound::Lift ? 'L' : sound == Sound::Drop ? 'D' : 'P'; }
	void StripsChanged() override {}
	void SettingsChanged() override { ++saved; }
	void NewWindow(BayWindow&) override { ++created; }
	void RemoveWindow(BayWindow&) override { ++removed; }
	bool IsOnly(const BayWindow&) override { return false; }
};

bool SavePng(HBITMAP bitmap, const std::string& path)
{
	const CLSID png = { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
	Gdiplus::Bitmap image(bitmap, nullptr);
	return image.Save(std::wstring(path.begin(), path.end()).c_str(), &png, nullptr) == Gdiplus::Ok;
}

std::string g_Folder;

void Picture(HWND window, const char* name)
{
	RECT client;
	GetClientRect(window, &client);
	const HDC screen = GetDC(nullptr);
	const HDC dc = CreateCompatibleDC(screen);
	const HBITMAP bitmap = CreateCompatibleBitmap(screen, client.right, client.bottom);
	const HGDIOBJ old = SelectObject(dc, bitmap);
	SendMessageA(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
	SelectObject(dc, old);
	if (!g_Folder.empty() && name != nullptr)
		CHECK(SavePng(bitmap, g_Folder + "\\" + name));
	DeleteObject(bitmap);
	DeleteDC(dc);
	ReleaseDC(nullptr, screen);
}

struct Stage
{
	Host host;
	Painter painter;
	HWND owner;
	std::unique_ptr<BayWindow> window;

	explicit Stage(Position position, Size size = Size::Medium)
	{
		owner = CreateWindowExA(0, "STATIC", "EuroScope stand-in", WS_POPUP, 0, 0, 1400, 900, nullptr, nullptr, nullptr, nullptr);
		if (position == Position::Area)
			Sample::FillSector(host.desk);
		else
			Sample::Fill(host.desk);
		WindowSettings settings;
		settings.position = position;
		settings.size = size;
		settings.shown = false;
		settings.place = size == Size::Large ? RECT{ 10, 10, 1390, 890 } : RECT{ 20, 60, 1220, 700 };
		window = std::make_unique<BayWindow>(1, owner, settings, host, painter);
		host.saved = 0;
	}

	~Stage()
	{
		window.reset();
		if (IsWindow(owner))
			DestroyWindow(owner);
	}

	Position At() const { return window->Settings().position; }
	const Strip* Get(const std::string& id) const { return host.desk.FindStrip(At(), id); }
	BayId Bay(const std::string& id) const { return Get(id) == nullptr ? BayId::Hidden : Get(id)->bay; }

	POINT Box(const std::string& id, BoxId box)
	{
		const StripArea* const strip = window->Layout().scene.Find(id);
		if (strip != nullptr)
			for (const BoxArea& area : strip->boxes)
				if (area.id == box)
					return { (area.area.left + area.area.right) / 2, (area.area.top + area.area.bottom) / 2 };
		std::printf("no such box on %s\n", id.c_str());
		++g_Failures;
		return { -1, -1 };
	}

	void Mouse(UINT message, POINT point) { SendMessageA(window->Window(), message, 0, MAKELPARAM(point.x, point.y)); }
	void Click(POINT point) { Mouse(WM_LBUTTONDOWN, point); Mouse(WM_LBUTTONUP, point); }
	void Menu(POINT point) { Mouse(WM_RBUTTONDOWN, point); Mouse(WM_RBUTTONUP, point); }
	void Drag(POINT from, POINT to)
	{
		Mouse(WM_LBUTTONDOWN, from);
		for (int i = 1; i <= 5; ++i)
			Mouse(WM_MOUSEMOVE, { from.x + (to.x - from.x) * i / 5, from.y + (to.y - from.y) * i / 5 });
		Mouse(WM_LBUTTONUP, to);
	}

	void Bar(BarId id, int value = 0)
	{
		for (const BarItem& item : std::vector<BarItem>(window->Layout().frame.items))
		{
			if (item.id == id && item.value == value)
			{
				Click({ (item.area.left + item.area.right) / 2, (item.area.top + item.area.bottom) / 2 });
				return;
			}
		}
		std::printf("no such button %d\n", static_cast<int>(id));
		++g_Failures;
	}

	bool Pick(const std::string& value)
	{
		Picker& picker = window->Popup();
		RECT area;
		if (!picker.IsOpen() || !picker.Find(value, area))
			return false;
		SendMessageA(picker.Window(), WM_LBUTTONUP, 0, MAKELPARAM((area.left + area.right) / 2, (area.top + area.bottom) / 2));
		return true;
	}

	// Through a message loop like EuroScope's, which would send letters to its command line.
	int stolen = 0;
	void Type(const std::string& text)
	{
		for (const char c : text)
		{
			const SHORT key = VkKeyScanA(c);
			PostMessageA(window->Popup().Window(), WM_KEYDOWN, c == '\r' ? VK_RETURN : c == '\b' ? VK_BACK : LOBYTE(key), 1);
			MSG message;
			while (PeekMessageA(&message, nullptr, 0, 0, PM_REMOVE))
			{
				if (message.message == WM_KEYDOWN || message.message == WM_CHAR)
				{
					++stolen;
					continue;
				}
				TranslateMessage(&message);
				DispatchMessageA(&message);
			}
		}
	}
};

void TestMouse()
{
	Stage s(Position::Ground);
	s.Click(s.Box("EZY73KM", BoxId::Next));
	CHECK(s.host.euroscope.Last("EZY73KM clear") && s.Bay("EZY73KM") == BayId::Cleared);
	s.Click(s.Box("EZY39PB", BoxId::Callsign));
	CHECK(s.host.selected == "EZY39PB" && !s.window->Popup().IsOpen());

	// A strip goes where it is dropped. A drag that ends outside changes nothing.
	const POINT target = s.Box("LOG5WF", BoxId::Callsign);
	s.Drag(s.Box("RYR6EK", BoxId::Callsign), { target.x, target.y + 15 });
	CHECK(s.Bay("RYR6EK") == BayId::TaxiOut && s.host.desk.At(Position::Ground).In(BayId::TaxiOut).front() == "RYR6EK");
	CHECK(s.host.euroscope.Last("RYR6EK ground 3"));
	const std::size_t calls = s.host.euroscope.calls.size();
	s.Drag(s.Box("RYR6EK", BoxId::Callsign), { 200, -80 });
	CHECK(s.Bay("RYR6EK") == BayId::TaxiOut && s.host.euroscope.calls.size() == calls);
	s.Mouse(WM_LBUTTONDOWN, s.Box("RYR6EK", BoxId::Callsign));
	s.Mouse(WM_MOUSEMOVE, { 300, 100 });
	SendMessageA(s.window->Window(), WM_CAPTURECHANGED, 0, 0);
	s.Mouse(WM_LBUTTONUP, { 300, 100 });
	CHECK(s.Bay("RYR6EK") == BayId::TaxiOut);

	// The menu.
	s.Menu(s.Box("EXS41G", BoxId::Callsign));
	CHECK(s.window->Popup().IsOpen() && s.window->Popup().Content().title.compare(0, 6, "EXS41G") == 0);
	Picture(s.window->Popup().Window(), "menu-strip.png");
	CHECK(s.Pick("cock") && s.Get("EXS41G")->cocked && !s.window->Popup().IsOpen());
	s.Menu(s.Box("EXS41G", BoxId::Callsign));
	CHECK(s.Pick("bay:" + std::to_string(static_cast<int>(BayId::TaxiOut))) && s.Bay("EXS41G") == BayId::TaxiOut);
	s.Menu(s.Box("EXS41G", BoxId::Callsign));
	CHECK(s.Pick("do:" + std::to_string(static_cast<int>(Action::Remove))) && s.Bay("EXS41G") == BayId::Hidden);
	s.Bar(BarId::Recover);
	CHECK(s.Bay("EXS41G") == BayId::TaxiOut || s.Bay("EXS41G") == BayId::Cleared);

	// Pass a strip on, with a name that is typed.
	s.Menu(s.Box("EZY39PB", BoxId::Callsign));
	CHECK(s.Pick("pass") && s.window->Popup().IsOpen());
	s.Type("man-w\r");
	CHECK(s.host.passed == "EZY39PB>MAN_W_CTR" && s.stolen == 0 && !s.window->Popup().IsOpen());

	// A click elsewhere closes a menu and does no more than that click.
	s.Menu(s.Box("EZY39PB", BoxId::Callsign));
	s.Click(s.Box("LOG5WF", BoxId::Callsign));
	CHECK(!s.window->Popup().IsOpen() && s.host.selected == "LOG5WF");
}

void TestRadioCallsign()
{
	Stage s(Position::Ground);
	const auto spoken = [&] { return s.window->Layout().tip; };
	s.Mouse(WM_MOUSEMOVE, s.Box("EZY73KM", BoxId::Callsign));
	CHECK(spoken() == "EASY 73KM");
	Picture(s.window->Window(), "radio-callsign.png");
	s.Mouse(WM_MOUSEMOVE, s.Box("EZY73KM", BoxId::Next));
	CHECK(spoken().empty());
	s.Mouse(WM_MOUSEMOVE, s.Box("RYR6EK", BoxId::Callsign));
	CHECK(spoken().empty());

	// It goes when the mouse leaves and does not cover what a click opens.
	s.Mouse(WM_MOUSEMOVE, s.Box("EZY73KM", BoxId::Callsign));
	s.Mouse(WM_MOUSELEAVE, { 0, 0 });
	CHECK(spoken().empty());
	s.Mouse(WM_MOUSEMOVE, s.Box("EZY73KM", BoxId::Callsign));
	s.Menu(s.Box("EZY73KM", BoxId::Callsign));
	CHECK(s.window->Popup().IsOpen() && spoken().empty());
}

void TestAircraftType()
{
	Stage s(Position::Ground);
	const auto tip = [&] { return s.window->Layout().tip; };
	s.Mouse(WM_MOUSEMOVE, s.Box("EZY73KM", BoxId::Type));
	CHECK(tip() == "AIRBUS A320 Neo");
	Picture(s.window->Window(), "aircraft-type.png");
	s.Mouse(WM_MOUSEMOVE, s.Box("EZY73KM", BoxId::Callsign));
	CHECK(tip() == "EASY 73KM");
	s.Mouse(WM_MOUSEMOVE, s.Box("RYR6EK", BoxId::Type));
	CHECK(tip().empty());
	s.window->SetLook(Look::Paper);
	s.Mouse(WM_MOUSEMOVE, s.Box("EZY73KM", BoxId::Type));
	CHECK(tip() == "AIRBUS A320 Neo");
	Picture(s.window->Window(), "aircraft-type-paper.png");
	s.Mouse(WM_MOUSELEAVE, { 0, 0 });
	CHECK(tip().empty());
}

// Everything that can be asked of the server from a strip, on both sides.
void TestReleases()
{
	const std::string positions = "[{\"id\":1,\"callsign\":\"EGCC_TWR\",\"frequency\":118.625,\"requests_departure_releases\":true,\"receives_departure_releases\":true},"
		"{\"id\":2,\"callsign\":\"MAN_E_CTR\",\"frequency\":134.43,\"requests_departure_releases\":true,\"receives_departure_releases\":true}]";
	Stage s(Position::Tower);
	s.host.desk.SetReleases(true);
	long long now = 1000;
	const auto update = [&] { s.host.book.Update(true, { "EGCC_TWR", 118.625 }, { { "MAN_E_CTR", 134.43 } }, ++now); };
	const auto answer = [&](const std::string& body) { s.host.book.Receive({ s.host.calls.back().ticket, 200, body }); update(); s.host.desk.SetReleaseStates(s.host.book.States()); s.window->Updated(); };
	update();
	answer(positions);
	answer("{\"event_id\":5}");
	const auto event = [&](const char* name, const std::string& data)
	{
		now += 10;
		update();
		answer(std::string("[{\"id\":6,\"event\":{\"event\":\"departure_release.") + name + "\",\"data\":{" + data + "}}}]");
	};
	const auto sent = [&](const char* method, const std::string& path, const std::string& part)
	{
		const ApiCall& call = s.host.calls.back();
		return call.method == method && call.path == path && call.body.find(part) != std::string::npos;
	};

	s.Click(s.Box("LOG5WF", BoxId::Release));
	Picture(s.window->Popup().Window(), "release-request.png");
	CHECK(s.Pick("ask:MAN_E_CTR") && sent("POST", "/departure/release/request", "\"target_controller_id\":2"));
	answer("{\"id\":70}");
	CHECK(s.host.desk.ReleaseOf("LOG5WF") == Released::Asked);
	Picture(s.window->Window(), "release-requested.png");
	event("approved", "\"id\":70,\"released_at\":\"1970-01-01 00:10:00\",\"expires_at\":\"1970-01-01 01:00:00\",\"remarks\":\"Heading 230, climb 6000 feet, then contact 128.055\"");
	CHECK(s.host.desk.ReleaseOf("LOG5WF") == Released::Yes);
	Picture(s.window->Window(), "release-released.png");
	s.Click(s.Box("LOG5WF", BoxId::Release));
	Picture(s.window->Popup().Window(), "release-released-menu.png");
	CHECK(s.Pick("cancel:70") && sent("DELETE", "/departure/release/request/70", ""));
	answer("");
	CHECK(s.host.desk.ReleaseOf("LOG5WF") == Released::No);

	// From the other side.
	const auto wanted = [&](int id) { event("requested", "\"id\":" + std::to_string(id) + ",\"callsign\":\"LOG5WF\",\"requesting_controller\":2,\"target_controller\":1,\"expires_at\":\"1970-01-01 01:00:00\""); };
	wanted(71);
	CHECK(s.host.desk.ReleaseOf("LOG5WF") == Released::Wanted);
	Picture(s.window->Window(), "release-wanted.png");
	s.Click(s.Box("LOG5WF", BoxId::Release));
	Picture(s.window->Popup().Window(), "release-answer.png");
	CHECK(s.Pick("with:71"));
	s.Type("hdg 230\r");
	Picture(s.window->Popup().Window(), "release-valid.png");
	CHECK(s.Pick("300") && sent("PATCH", "/departure/release/request/71/approve", "\"expires_in_seconds\":300,\"remarks\":\"hdg 230\""));
	answer("");
	CHECK(s.host.desk.ReleaseOf("LOG5WF") == Released::Yes);
	wanted(72);
	s.Click(s.Box("LOG5WF", BoxId::Release));
	CHECK(s.Pick("later:72") && s.Pick("120") && s.Pick("0") && sent("PATCH", "/departure/release/request/72/approve", "\"expires_in_seconds\":null"));
	answer("");
	CHECK(s.host.desk.ReleaseOf("LOG5WF") == Released::Later);
	wanted(73);
	s.Click(s.Box("LOG5WF", BoxId::Release));
	CHECK(s.Pick("acknowledge:73") && sent("PATCH", "/departure/release/request/73/acknowledge", "\"controller_position_id\":1"));
	answer("");
	s.Click(s.Box("LOG5WF", BoxId::Release));
	CHECK(s.Pick("reject:73"));
	s.Type("\r");
	CHECK(sent("PATCH", "/departure/release/request/73/reject", "\"remarks\":\"\""));
	answer("");
	CHECK(s.host.desk.ReleaseOf("LOG5WF") == Released::Refused);
	Picture(s.window->Window(), "release-refused.png");
}

// The look of Jersey, with the buttons that only it has.
void TestJersey()
{
	Stage s(Position::Tower);
	Sample::FillJersey(s.host.desk);
	const auto at = [](const RECT& area) { return POINT{ (area.left + area.right) / 2, (area.top + area.bottom) / 2 }; };
	const auto bay = [&](const char* id) { const Strip* const strip = s.host.desk.FindStrip(s.window->Board(), id); return strip == nullptr ? BayId::Hidden : strip->bay; };
	s.Bar(BarId::Menu);
	CHECK(s.Pick("look:2") && s.window->Settings().look == Look::Jersey && s.window->Board() == Position::JerseyTower && s.At() == Position::Tower);
	Picture(s.window->Window(), "jersey.png");

	// The title says what the box under the mouse is.
	s.Mouse(WM_MOUSEMOVE, s.Box("NJU644N", BoxId::Atis));
	Picture(s.window->Window(), "jersey-hover.png");
	s.Click(s.Box("NJU644N", BoxId::Point));
	CHECK(s.window->Popup().IsOpen());
	s.Type("B1\r");
	CHECK(s.host.desk.MarksOf("NJU644N").point == "B1");

	// One click for the letter that is on the air, and the list to choose another.
	s.Bar(BarId::Atis);
	CHECK(s.Pick("J") && s.host.desk.Information() == "J");
	s.Click(s.Box("NJU644N", BoxId::Atis));
	CHECK(!s.window->Popup().IsOpen() && s.host.desk.MarksOf("NJU644N").atis == "J");
	s.Click(s.Box("NJU644N", BoxId::Atis));
	CHECK(s.Pick("K") && s.host.desk.MarksOf("NJU644N").atis == "K");
	s.Click(s.Box("NJU644N", BoxId::Release));
	Picture(s.window->Popup().Window(), "jersey-release.png");
	CHECK(s.Pick("show:1") && s.host.desk.ReleaseOf("NJU644N") == Released::Asked && s.host.calls.empty());
	s.Click(s.Box("NJU644N", BoxId::Release));
	CHECK(s.Pick("show:2") && s.host.desk.MarksOf("NJU644N").release == Released::Yes);
	s.Click(s.Box("NJU644N", BoxId::Sid));
	s.Type("r360\r");
	CHECK(s.host.desk.MarksOf("NJU644N").instead == "R360");
	s.Click(s.Box("NJU644N", BoxId::Slot));
	s.Type("1270\r");
	CHECK(s.host.desk.MarksOf("NJU644N").slot.empty());
	s.Click(s.Box("NJU644N", BoxId::Slot));
	s.Type("1245\r");
	CHECK(s.host.desk.MarksOf("NJU644N").slot == "1245");
	s.Click(s.Box("NJU644N", BoxId::Slot));
	CHECK(s.Pick("due") && s.host.desk.MarksOf("NJU644N").slot == "1245" && s.host.desk.MarksOf("NJU644N").slotDue);

	// The QNH at the bottom is a new one until it is clicked.
	s.host.desk.SetPressure("EGJJ", "Q1004");
	CHECK(s.host.desk.HasNewQnh("EGJJ"));
	Picture(s.window->Window(), "jersey-new-qnh.png");
	s.Bar(BarId::Qnh, 1);
	CHECK(!s.host.desk.HasNewQnh("EGJJ"));

	// Each button of a strip does its own step, and T/O takes itself back.
	s.Click(s.Box("LOG41CJ", BoxId::DoPush));
	CHECK(s.host.euroscope.Last("LOG41CJ ground 2") && bay("LOG41CJ") == BayId::Cleared);
	s.Click(s.Box("LOG41CJ", BoxId::DoTaxi));
	CHECK(bay("LOG41CJ") == BayId::TaxiOut);
	s.Click(s.Box("BAW2773", BoxId::DoTouchAndGo));
	CHECK(s.host.desk.MarksOf("BAW2773").touches == 1 && bay("BAW2773") == BayId::Runway);
	s.Click(s.Box("BAW2773", BoxId::DoVacated));
	CHECK(bay("BAW2773") == BayId::TaxiIn);
	s.Click(s.Box("NJU644N", BoxId::DoTakeOff));
	s.Click(s.Box("NJU644N", BoxId::DoTakeOff));
	CHECK(!s.host.desk.MarksOf("NJU644N").takeOff && bay("NJU644N") == BayId::Runway);

	// ATD does nothing away from the runway.
	s.Click(s.Box("EZY38DB", BoxId::Time));
	CHECK(bay("EZY38DB") == BayId::TaxiOut);
	s.Click(s.Box("NJU644N", BoxId::DoTakeOff));
	CHECK(s.host.desk.MarksOf("NJU644N").takeOff);
	s.Click(s.Box("NJU644N", BoxId::Time));
	CHECK(bay("NJU644N") == BayId::Airborne && s.host.desk.MarksOf("NJU644N").airborneAt == "1210");

	// The bin, by dragging and with the selected strip, and back out of it.
	RECT bin = {};
	for (const BarItem& item : s.window->Layout().frame.items)
		if (item.id == BarId::Bin)
			bin = item.area;
	s.Drag(s.Box("EZY38DB", BoxId::Callsign), at(bin));
	CHECK(bay("EZY38DB") == BayId::Hidden);
	s.host.selected = "BAW9TK";
	s.Bar(BarId::Bin);
	CHECK(bay("BAW9TK") == BayId::Hidden);
	s.Bar(BarId::ShowBin);
	CHECK(s.Pick("EZY38DB") && bay("EZY38DB") == BayId::TaxiOut && bay("BAW9TK") == BayId::Hidden);
	s.Bar(BarId::Bin);		// nothing on this board is selected now
	CHECK(s.host.desk.At(Position::JerseyTower).bin.size() == 1);

	s.Bar(BarId::Find);
	s.Type("ezy38\r");
	CHECK(s.host.selected == "EZY38DB");
	s.Bar(BarId::Edit);
	CHECK(s.window->Popup().IsOpen() && s.window->Popup().Content().title.compare(0, 7, "EZY38DB") == 0);
	Picture(s.window->Popup().Window(), "jersey-menu.png");
	s.window->Popup().Close();
	s.host.euroscope.calls.clear();
	s.Bar(BarId::Force);
	CHECK(s.host.euroscope.Last("EZY38DB assume"));

	// FPL is about the selected strip, or writes a new one.
	s.Bar(BarId::NewStrip);
	CHECK(s.host.plan == "EZY38DB" && !s.window->Popup().IsOpen());

	// The arrows find flight plans without a strip. The rest of the title chooses the bay, and the menu folds it.
	const BayArea taxi = *s.window->Layout().scene.FindBay(BayId::TaxiOut);
	s.Click(at(taxi.sort));
	CHECK(s.window->Settings().folded.empty() && s.window->Popup().Content().title == "FIND A FLIGHT PLAN");
	s.window->Popup().Close();
	s.host.unlisted = { { "EZY61PV", "EGJJ", "EGGP" }, { "SHT9X", "EGLL", "EGPH" } };
	s.host.desk.Perform(Position::JerseyTower, "EZY61PV", Action::Remove);
	CHECK(bay("EZY61PV") == BayId::Hidden);
	s.Click(at(taxi.sort));
	Picture(s.window->Popup().Window(), "jersey-search.png");
	s.Type("eggp\r");
	CHECK(bay("EZY61PV") == BayId::Pending && s.host.selected == "EZY61PV");
	s.Click(at(taxi.plan));
	CHECK(s.window->Settings().folded.empty() && s.Pick("strip"));
	s.window->Popup().Close();
	s.Click({ taxi.header.left + 5, taxi.header.top + 5 });
	CHECK(s.window->Settings().folded.empty() && s.window->Layout().bay == BayId::TaxiOut);
	s.Bar(BarId::Info);
	s.Type("RESCUE9\r");
	CHECK(s.host.desk.At(Position::JerseyTower).In(BayId::TaxiOut).back()[0] == '#');
	Picture(s.window->Window(), "jersey-chosen-bay.png");
	s.Click(at(s.window->Layout().scene.FindBay(BayId::TaxiOut)->plan));
	CHECK(s.Pick("fold") && s.window->Settings().folded.count(BayId::TaxiOut) == 1);
	const RECT folded = s.window->Layout().scene.FindBay(BayId::TaxiOut)->header;
	s.Click({ folded.left + 5, folded.top + 5 });
	CHECK(s.window->Settings().folded.empty());

	s.Bar(BarId::Write);
	CHECK(s.window->Writing());
	s.Bar(BarId::Brightness);
	CHECK(s.Pick("80") && s.window->Settings().opacity == 80);
	s.Bar(BarId::Assign);
	Picture(s.window->Popup().Window(), "jersey-assign.png");
	CHECK(s.Pick("2") && s.At() == Position::Approach && s.window->Board() == Position::JerseyApproach);
	s.Bar(BarId::Assign);
	CHECK(s.Pick("8") && s.At() == Position::JerseyZone && s.window->Board() == Position::JerseyZone);
	Picture(s.window->Window(), "jersey-zone.png");

	// The dark edge scrolls, where there is more than fits.
	for (int i = 0; i < 30; ++i)
		s.host.desk.AddInfo(Position::JerseyZone, BayId::North, "NOTE", InfoColour::White);
	const auto north = [&] { return *s.window->Layout().scene.FindBay(BayId::North); };
	s.Click({ north().rail.left + 2, north().body.top + 30 });
	CHECK(north().scroll > 0);
	s.Click({ north().rail.left + 2, north().body.bottom - 30 });
	CHECK(north().scroll == 0);

	// There is no Zone in the other looks.
	s.window->SetLook(Look::Digital);
	CHECK(s.window->Board() == Position::Approach && s.At() == Position::Approach);
	s.window->SetPosition(Position::JerseyZone, false);
	CHECK(s.At() == Position::Approach);
}

void TestValues()
{
	Stage s(Position::Approach);
	s.Click(s.Box("QTR27", BoxId::Cleared));
	Picture(s.window->Popup().Window(), "picker-level.png");
	CHECK(s.Pick("A40") && s.host.euroscope.Last("QTR27 level 4000"));
	s.Click(s.Box("QTR27", BoxId::Cleared));
	s.Type("fl75\r");
	CHECK(s.host.euroscope.Last("QTR27 level 7500") && s.stolen == 0);
	s.Click(s.Box("QTR27", BoxId::Cleared));
	s.Type("xyz\r");
	CHECK(s.host.euroscope.Last("QTR27 level 7500") && !s.window->Popup().IsOpen());
	s.Click(s.Box("QTR27", BoxId::Heading));
	Picture(s.window->Popup().Window(), "picker-heading.png");
	CHECK(s.Pick("215") && s.host.euroscope.Last("QTR27 heading 215"));
	s.Click(s.Box("QTR27", BoxId::Heading));
	s.Type("2455\b\r");
	CHECK(s.host.euroscope.Last("QTR27 heading 245"));
	s.Click(s.Box("QTR27", BoxId::Heading));
	s.Type("mirsi\r");
	CHECK(s.host.euroscope.Last("QTR27 direct MIRSI"));
	s.Click(s.Box("QTR27", BoxId::Heading));
	s.Type("400\r");
	CHECK(s.host.euroscope.Last("QTR27 direct MIRSI"));
	s.Click(s.Box("QTR27", BoxId::Speed));
	CHECK(s.Pick("210") && s.host.euroscope.Last("QTR27 speed 210"));
	s.Menu(s.Box("QTR27", BoxId::Callsign));
	CHECK(s.Pick("squawk"));
	s.Type("4688\r");
	CHECK(s.host.euroscope.Last("QTR27 speed 210"));
	s.Menu(s.Box("QTR27", BoxId::Callsign));
	CHECK(s.Pick("squawk"));
	s.Type("4677\r");
	CHECK(s.host.euroscope.Last("QTR27 squawk 4677"));
	s.Click(s.Box("QTR27", BoxId::Runway));
	CHECK(s.Pick("23L") && s.host.desk.MarksOf("QTR27").runway == "23L");
	s.Click(s.Box("QTR27", BoxId::Runway));
	CHECK(s.Pick("-") && s.host.desk.MarksOf("QTR27").runway.empty());
	s.Menu(s.Box("QTR27", BoxId::Callsign));
	CHECK(s.Pick("note"));
	s.Type("speed 160 to 4\r");
	CHECK(s.host.desk.MarksOf("QTR27").note == "speed 160 to 4" && s.host.euroscope.Last("QTR27 note speed 160 to 4"));

	// Escape changes nothing.
	s.Click(s.Box("QTR27", BoxId::Cleared));
	const std::size_t calls = s.host.euroscope.calls.size();
	SendMessageA(s.window->Popup().Window(), WM_KEYDOWN, VK_ESCAPE, 1);
	CHECK(!s.window->Popup().IsOpen() && s.host.euroscope.calls.size() == calls);
}

// The requested level has a box of its own, and the menu where that does not fit.
void TestCruise()
{
	Stage s(Position::Tower);
	const Flight* flight = nullptr;
	std::string with;
	for (const BayArea& bay : s.window->Layout().scene.bays)
	for (const StripArea& strip : bay.strips)
		for (const BoxArea& box : strip.boxes)
			if (box.id == BoxId::Cruise && with.empty())
				with = strip.id;
	CHECK(!with.empty());
	flight = s.host.desk.Find(with);
	s.Click(s.Box(with, BoxId::Cruise));
	Picture(s.window->Popup().Window(), "picker-cruise.png");
	CHECK(s.Pick("330") && s.host.euroscope.Last(with + " cruise 33000") && flight->cruise == 33000);
	s.Click(s.Box(with, BoxId::Cruise));
	s.Type("fl285\r");
	CHECK(s.host.euroscope.Last(with + " cruise 28500") && flight->cruise == 28500);
	const std::size_t calls = s.host.euroscope.calls.size();
	s.Click(s.Box(with, BoxId::Cruise));
	s.Type("ils\r");
	CHECK(s.host.euroscope.calls.size() == calls && flight->cruise == 28500);
	s.Menu(s.Box(with, BoxId::Callsign));
	Picture(s.window->Popup().Window(), "picker-menu.png");
	const int filed = flight->filedCruise;
	CHECK(filed > 0 && filed != 28500 && s.Pick("cruise") && s.Pick("0"));
	CHECK(s.host.euroscope.Last(with + " cruise " + std::to_string(filed)) && flight->cruise == filed);
	s.Click(s.Box(with, BoxId::Cruise));
	CHECK(s.Pick("600") && s.host.euroscope.Last(with + " cruise 60000"));
}

// Area goes down to the levels and speeds of an approach.
void TestAreaValues()
{
	Stage s(Position::Area);
	std::string id;
	for (const BayArea& bay : s.window->Layout().scene.bays)
	for (const StripArea& strip : bay.strips)
		for (const BoxArea& box : strip.boxes)
			if (box.id == BoxId::Speed && id.empty())
				id = strip.id;
	CHECK(!id.empty());
	RECT area;
	s.Click(s.Box(id, BoxId::Cleared));
	Picture(s.window->Popup().Window(), "picker-area-level.png");
	for (const int feet : { 2000, 2500, 3000, 3500, 4000, 5000, 6000, 7000, 8000, 41000, 45000, 47000, 49000, 51000, 60000 })
		CHECK(s.window->Popup().Find(LevelText(feet, s.host.desk.Transition()), area));
	CHECK(s.Pick(LevelText(2500, s.host.desk.Transition())) && s.host.euroscope.Last(id + " level 2500"));
	s.Click(s.Box(id, BoxId::Speed));
	Picture(s.window->Popup().Window(), "picker-area-speed.png");
	CHECK(s.window->Popup().Find("350", area) && s.Pick("160") && s.host.euroscope.Last(id + " speed 160"));

	// Knots or a Mach number, and the one takes the place of the other.
	const Flight* const flight = s.host.desk.Find(id);
	const auto& calls = s.host.euroscope.calls;
	s.Click(s.Box(id, BoxId::Speed));
	CHECK(s.Pick("toggle:mach") && !s.window->Popup().Find("160", area));
	Picture(s.window->Popup().Window(), "picker-area-mach.png");
	CHECK(s.Pick("M78") && s.host.euroscope.Last(id + " mach 78") && calls[calls.size() - 2] == id + " speed 0");
	CHECK(flight->mach == 78 && flight->speed == 0);
	Picture(s.window->Window(), "area-mach.png");
	s.Click(s.Box(id, BoxId::Speed));
	CHECK(s.window->Popup().Find("M80", area));		// begins with what it has
	s.Type("82\r");
	CHECK(s.host.euroscope.Last(id + " mach 82"));
	s.Click(s.Box(id, BoxId::Speed));
	s.Type("250\r");
	CHECK(s.host.euroscope.Last(id + " mach 250"));
	s.Click(s.Box(id, BoxId::Speed));
	CHECK(s.Pick("toggle:knots") && s.Pick("250") && s.host.euroscope.Last(id + " speed 250") && calls[calls.size() - 2] == id + " mach 0");
	CHECK(flight->mach == 0 && flight->speed == 250);
	s.Click(s.Box(id, BoxId::Speed));
	s.Type("m.8\r");
	CHECK(s.host.euroscope.Last(id + " mach 80"));
	s.Click(s.Box(id, BoxId::Speed));
	CHECK(s.Pick("0") && flight->mach == 0 && flight->speed == 0 && s.host.euroscope.Last(id + " speed 0"));
}

// Strips of paper can be heard when they are moved, if the user wants that.
void TestSounds()
{
	Stage s(Position::Tower);
	RECT area;
	const auto drag = [&]
	{
		const POINT from = s.Box("EZY39PB", BoxId::Callsign);
		s.Mouse(WM_LBUTTONDOWN, from);
		s.Mouse(WM_MOUSEMOVE, { from.x, from.y - 30 });
		s.Mouse(WM_LBUTTONUP, { from.x, from.y - 30 });
	};
	s.Bar(BarId::Menu);
	CHECK(!s.window->Popup().Find("sounds", area));
	s.window->Popup().Close();
	s.window->SetLook(Look::Paper);
	drag();
	CHECK(s.host.played.empty());
	s.Bar(BarId::Menu);
	CHECK(s.Pick("sounds") && s.window->Settings().sounds && s.host.played == "D");
	s.Bar(BarId::Menu);
	Picture(s.window->Popup().Window(), "menu-sound.png");
	s.window->Popup().Close();
	drag();
	CHECK(s.host.played == "DLD");
	s.Click(s.Box("EZY39PB", BoxId::Callsign));
	CHECK(s.host.played == "DLD");		// it stays where it is
	s.window->Do("EZY39PB", Action::Remove);
	CHECK(s.host.played == "DLDD");
	s.window->SetLook(Look::Digital);
	s.window->Do("RYR9ZT", Action::Remove);
	CHECK(s.host.played == "DLDD");

	// The printer is heard for a new aircraft, by a window that shows its strip.
	s.host.played.clear();
	Clock clock = Sample::At(12, 0, 0);
	clock.ticks += 1000000;
	std::vector<Flight> flights;
	for (const auto& entry : s.host.desk.At(Position::Tower).strips)
		if (const Flight* const flight = s.host.desk.Find(entry.first))
			flights.push_back(*flight);
	Flight fresh = *s.host.desk.Find("EZY39PB");
	const auto print = [&](const char* callsign)
	{
		fresh.callsign = callsign;
		flights.push_back(fresh);
		clock.ticks += 1000;
		s.host.desk.Update(flights, clock);
		s.window->Updated();
	};
	s.window->SetLook(Look::Paper);
	print("EZY1");
	CHECK(s.Bay("EZY1") != BayId::Hidden && s.host.played.empty());		// the window is not there
	s.window->Show(true);
	s.window->Updated();
	CHECK(s.host.played.empty());
	print("EZY2");
	CHECK(s.host.played == "P");
	s.window->Updated();
	CHECK(s.host.played == "P");
	s.window->SetPosition(Position::Ground, false);
	s.window->Updated();
	s.window->SetPosition(Position::Tower, false);
	s.window->Updated();
	CHECK(s.host.played == "P");
	s.window->SetLook(Look::Digital);
	print("EZY3");
	s.window->SetLook(Look::Paper);
	s.window->Updated();
	CHECK(s.host.played == "P");

	for (const Sound sound : { Sound::Lift, Sound::Drop, Sound::Print })
		for (int variant = 0; variant < kVariants; ++variant)
		{
			const std::vector<unsigned char> file = MakeSound(sound, variant);
			int loudest = 0;
			for (std::size_t i = 44; i + 1 < file.size(); i += 2)
				loudest = std::max(loudest, std::abs(static_cast<int>(static_cast<short>(file[i] | file[i + 1] << 8))));
			CHECK(file.size() > 4000 && file.size() < (sound == Sound::Print ? 250000u : 20000u) && loudest > 4000 && loudest < 16000);
			CHECK(MakeSound(sound, (variant + 1) % kVariants) != file);
			if (g_Folder.empty())
				continue;
			const std::string name = g_Folder + (sound == Sound::Lift ? "\\lift" : sound == Sound::Drop ? "\\drop" : "\\print") + std::to_string(variant) + ".wav";
			if (std::FILE* const out = std::fopen(name.c_str(), "wb"))
			{
				std::fwrite(file.data(), 1, file.size(), out);
				std::fclose(out);
			}
		}
}

void TestService()
{
	Stage s(Position::Tower);
	const auto service = [&](const char* callsign) { return s.host.desk.MarksOf(callsign).service; };
	CHECK(service("GBZNN") == "BS");
	s.Click(s.Box("GBZNN", BoxId::Service));
	Picture(s.window->Popup().Window(), "picker-service.png");
	CHECK(s.host.selected == "GBZNN" && s.Pick("DS") && service("GBZNN") == "DS");
	s.Click(s.Box("GBZNN", BoxId::Service));
	CHECK(s.Pick("") && service("GBZNN").empty());

	// From the menu of the strip, where the strip has the box.
	s.Menu(s.Box("GBZNN", BoxId::Callsign));
	CHECK(s.Pick("service") && s.Pick("TS") && service("GBZNN") == "TS");
	RECT area;
	s.Menu(s.Box("RYR9ZT", BoxId::Callsign));
	CHECK(s.window->Popup().IsOpen() && !s.window->Popup().Find("service", area) && s.window->Popup().Find("note", area));
	s.window->Popup().Close();
}

void TestQnh()
{
	Stage s(Position::Ground);
	const auto qnh = [&](const char* callsign) { return s.host.desk.MarksOf(callsign).qnh; };
	const std::size_t calls = s.host.euroscope.calls.size();
	s.window->SetColumns(1);
	CHECK(qnh("EZY73KM").empty());
	s.Click(s.Box("EZY73KM", BoxId::Qnh));
	CHECK(qnh("EZY73KM") == "1013" && !s.window->Popup().IsOpen() && s.host.selected == "EZY73KM");
	s.host.desk.SetPressure("EGCC", "Q0998");
	s.Click(s.Box("EZY73KM", BoxId::Qnh));
	CHECK(qnh("EZY73KM") == "998" && !s.window->Popup().IsOpen());

	// Another click is to correct it.
	s.Click(s.Box("EZY73KM", BoxId::Qnh));
	Picture(s.window->Popup().Window(), "picker-qnh.png");
	s.Type("1002\r");
	CHECK(qnh("EZY73KM") == "1002");
	s.Menu(s.Box("EZY73KM", BoxId::Callsign));
	CHECK(s.Pick("qnh"));
	s.Type("12\r");
	CHECK(qnh("EZY73KM") == "1002");
	s.Menu(s.Box("EZY73KM", BoxId::Callsign));
	CHECK(s.Pick("qnh") && s.Pick("") && qnh("EZY73KM").empty());

	// The same on paper, and typed when there is no METAR yet.
	s.window->SetLook(Look::Paper);
	s.Click(s.Box("EZY73KM", BoxId::Qnh));
	CHECK(qnh("EZY73KM") == "998");
	s.host.desk.SetPressure("EGCC", "");
	s.Click(s.Box("TOM2TR", BoxId::Qnh));
	CHECK(s.window->Popup().IsOpen() && qnh("TOM2TR").empty());
	s.Type("q1021\r");
	CHECK(qnh("TOM2TR") == "1021" && s.host.euroscope.calls.size() == calls);
}

void TestHandoff()
{
	Stage s(Position::Approach);
	s.Click(s.Box("WUK4PD", BoxId::Next));		// EuroScope knows who is next, and they are there
	CHECK(s.host.euroscope.Last("WUK4PD handoff MAN_E_CTR") && !s.window->Popup().IsOpen());
	s.host.online.erase(s.host.online.begin());
	s.Click(s.Box("WUK4PD", BoxId::Next));
	CHECK(s.window->Popup().IsOpen());
	Picture(s.window->Popup().Window(), "picker-handoff.png");
	CHECK(s.Pick("MAN_W_CTR") && s.host.euroscope.Last("WUK4PD handoff MAN_W_CTR"));
	s.Click(s.Box("WUK4PD", BoxId::Next));
	CHECK(s.Pick("release") && s.host.euroscope.Last("WUK4PD release"));
	s.Click(s.Box("WUK4PD", BoxId::Next));
	s.Type("nobody\r");
	CHECK(s.host.euroscope.Last("WUK4PD release"));		// only to somebody who is there
	s.Click(s.Box("EIN2AH", BoxId::Next));
	CHECK(s.host.euroscope.Last("EIN2AH assume"));

	Stage area(Position::Area);
	area.Click(area.Box("RYR40XC", BoxId::NextSector));
	CHECK(area.Pick("MAN_W_CTR") && area.host.euroscope.Last("RYR40XC handoff MAN_W_CTR"));
	area.Click(area.Box("VIR3N", BoxId::Next));
	CHECK(area.host.euroscope.Last("VIR3N assume"));
}

void TestPen()
{
	Stage s(Position::Tower, Size::Large);
	POINT middle = s.Box("RYR9ZT", BoxId::Distance);

	// The pen takes hold of a strip anywhere, as the mouse does, until WRITE is on.
	const POINT above = s.Box("EIN20P", BoxId::Callsign);
	s.window->Down(middle, BayWindow::Source::Pen, false);
	s.window->Track({ middle.x + 10, middle.y + 20 });
	CHECK(s.window->Layout().dragged == "RYR9ZT" && s.window->Layout().stroke.empty());
	s.window->Track(above);
	s.window->Up(above);
	CHECK(s.Bay("RYR9ZT") == BayId::Holding && s.Get("RYR9ZT")->ink.empty());
	s.host.desk.Move(Position::Tower, "RYR9ZT", BayId::Final, std::string());
	const POINT box = s.Box("RYR9ZT", BoxId::Runway);
	s.window->Down(box, BayWindow::Source::Pen, false);
	s.window->Up({ box.x + 3, box.y - 2 });
	CHECK(s.window->Popup().IsOpen() && s.Get("RYR9ZT")->ink.empty());
	s.window->Popup().Close();

	// Writing leaves the strip where it is.
	s.Bar(BarId::Write);
	CHECK(s.window->Writing());
	middle = s.Box("RYR9ZT", BoxId::Distance);
	s.window->Down(middle, BayWindow::Source::Pen, false);
	for (int i = 1; i < 12; ++i)
		s.window->Track({ middle.x + i * 4, middle.y + (i % 2) * 6 });
	s.window->Up({ middle.x + 48, middle.y });
	CHECK(s.Get("RYR9ZT")->ink.size() == 1 && s.Bay("RYR9ZT") == BayId::Final && !s.window->Popup().IsOpen());
	const Stroke& stroke = s.Get("RYR9ZT")->ink.front();
	CHECK(stroke.size() >= 12 && std::all_of(stroke.begin(), stroke.end(), [](const InkPoint& point) { return point.x >= 0 && point.x <= 1 && point.y >= 0 && point.y <= 1; }));

	// A tap works like a click, and by its callsign the pen moves the strip.
	const POINT runway = s.Box("RYR9ZT", BoxId::Runway);
	s.window->Down(runway, BayWindow::Source::Pen, false);
	s.window->Up(runway);
	CHECK(s.window->Popup().IsOpen() && s.Get("RYR9ZT")->ink.size() == 1);
	s.window->Popup().Close();
	const POINT callsign = s.Box("KLM60N", BoxId::Callsign), designator = s.Box("DAL65", BoxId::Callsign);
	s.window->Down(callsign, BayWindow::Source::Pen, false);
	s.window->Track({ callsign.x, callsign.y - 40 });
	s.window->Track({ designator.x, designator.y + 20 });
	s.window->Up({ designator.x, designator.y + 20 });
	CHECK(s.Bay("KLM60N") == BayId::Runway && s.Get("KLM60N")->ink.empty());
	const POINT next = s.Box("DAL65", BoxId::Next);
	s.window->Down(next, BayWindow::Source::Pen, false);
	s.window->Up({ next.x + 2, next.y + 1 });
	CHECK(s.host.desk.MarksOf("DAL65").takeOff);

	// The other end erases, and the button on the pen opens the menu.
	const POINT again = s.Box("RYR9ZT", BoxId::Distance);
	s.window->Down({ again.x + 200, again.y }, BayWindow::Source::Eraser, false);
	s.window->Up({ again.x + 200, again.y });
	CHECK(s.Get("RYR9ZT")->ink.size() == 1);
	s.window->Down({ again.x + 60, again.y }, BayWindow::Source::Eraser, false);
	s.window->Track({ again.x + 20, again.y + 3 });
	s.window->Up({ again.x, again.y });
	CHECK(s.Get("RYR9ZT")->ink.empty());
	s.window->Down(again, BayWindow::Source::Pen, true);
	s.window->Up(again);
	CHECK(s.window->Popup().IsOpen() && s.window->Popup().Content().title.compare(0, 6, "RYR9ZT") == 0);
	s.window->Popup().Close();

	// The mouse does the same, and a finger still moves the strip.
	s.Drag(again, { again.x + 70, again.y + 4 });
	CHECK(s.Get("RYR9ZT")->ink.size() == 1 && s.Bay("RYR9ZT") == BayId::Final);
	s.Menu(s.Box("RYR9ZT", BoxId::Callsign));
	CHECK(s.Pick("erase") && s.Get("RYR9ZT")->ink.empty());
	s.window->Down(again, BayWindow::Source::Touch, false);
	s.window->Track({ again.x + 30, again.y + 4 });
	CHECK(s.window->Layout().dragged == "RYR9ZT");
	s.window->Abort();
	s.Bar(BarId::Write);
	s.Drag(again, { again.x + 70, again.y + 4 });
	CHECK(s.Get("RYR9ZT")->ink.empty());
}

// Issue 37: a tap on a button took the strip.
void TestTapOnButton()
{
	for (const Look look : { Look::Digital, Look::Paper, Look::Jersey })
	{
		for (const BayWindow::Source source : { BayWindow::Source::Pen, BayWindow::Source::Touch })
		{
			Stage s(Position::Ground, Size::Large);
			s.window->SetLook(look);
			std::string id;
			RECT button = {};
			for (const BayArea& bay : s.window->Layout().scene.bays)
				for (const StripArea& strip : bay.strips)
					for (const BoxArea& box : strip.boxes)
						if (id.empty() && bay.bay->id != BayId::Hidden && PtInRect(&bay.body, { box.area.left, box.area.bottom })
							&& (box.id == BoxId::DoTaxi || (look != Look::Jersey && box.id == BoxId::Next && s.host.desk.Next(s.At(), strip.id) == Action::Taxi)))
						{
							id = strip.id;
							button = box.area;
						}
			CHECK(!id.empty());
			if (id.empty())
				continue;
			const POINT from = { button.left + 3, (button.top + button.bottom) / 2 }, to = { button.right - 3, from.y };
			const auto lifted = [&] { return !s.window->Layout().dragged.empty(); };
			const BayId before = s.Bay(id);

			// The mouse lies still somewhere else, and its button is not down.
			s.window->Down(from, source, false);
			s.Mouse(WM_MOUSEMOVE, { button.left - 200, from.y + 90 });
			CHECK(!lifted());
			s.Mouse(WM_LBUTTONUP, { button.left - 200, from.y + 90 });
			CHECK(!lifted() && s.Bay(id) == before);

			// Sliding stays a tap on the button, and leaving it takes the strip.
			s.window->Track(to);
			CHECK(!lifted());
			s.window->Track({ button.left - 30, from.y });
			CHECK(lifted());
			s.Mouse(WM_MOUSEMOVE, { 5, 5 });
			CHECK(s.window->Layout().offset.x == button.left - 30 - from.x);
			s.window->Abort();
			CHECK(s.Bay(id) == before);
			s.window->Down(from, source, false);
			s.window->Track(to);
			s.window->Up(to);
			CHECK(s.Bay(id) != before);
		}
	}

	// The mouse is as it was.
	Stage s(Position::Ground);
	const BayArea* bay = nullptr;
	for (const BayArea& each : s.window->Layout().scene.bays)
		if (bay == nullptr && !each.strips.empty())
			bay = &each;
	const POINT at = s.Box(bay->strips.front().id, BoxId::Next);
	s.Mouse(WM_LBUTTONDOWN, at);
	s.Mouse(WM_MOUSEMOVE, { at.x + 6, at.y });
	CHECK(!s.window->Layout().dragged.empty());
	s.window->Abort();
}

void TestTouch()
{
	Stage s(Position::Tower, Size::Large);
	const POINT strip = s.Box("RYR9ZT", BoxId::Distance);
	s.window->Down(strip, BayWindow::Source::Touch, false);
	s.window->Track({ strip.x + 6, strip.y - 5 });		// a finger is never quite still
	SendMessageA(s.window->Window(), WM_TIMER, 1, 0);
	CHECK(s.window->Popup().IsOpen());
	s.window->Up(strip);
	CHECK(s.window->Popup().IsOpen() && s.Bay("RYR9ZT") == BayId::Final);
	s.window->Popup().Close();
	s.window->Down(strip, BayWindow::Source::Touch, false);
	s.window->Track({ strip.x, strip.y + 60 });
	SendMessageA(s.window->Window(), WM_TIMER, 1, 0);	// too late, it is being moved
	CHECK(!s.window->Popup().IsOpen());
	const POINT hold = s.Box("EIN20P", BoxId::Callsign);
	s.window->Up(hold);
	CHECK(s.Bay("RYR9ZT") == BayId::Holding);

	// A pen that is held does the same, unless it writes there. The callsign is never written on.
	const POINT pen = s.Box("EIN20P", BoxId::Type), callsign = s.Box("EIN20P", BoxId::Callsign);
	const auto held = [&](POINT point, BayWindow::Source source)
	{
		s.window->Down(point, source, false);
		s.window->Track({ point.x + 3, point.y - 3 });
		MSG message;
		const ULONGLONG until = GetTickCount64() + 900;
		while (GetTickCount64() < until && !s.window->Popup().IsOpen())
			if (PeekMessageA(&message, s.window->Window(), WM_TIMER, WM_TIMER, PM_REMOVE))
				DispatchMessageA(&message);
		const std::string title = s.window->Popup().IsOpen() ? s.window->Popup().Content().title : std::string();
		s.window->Up(point);
		s.window->Popup().Close();
		return title;
	};
	CHECK(held(pen, BayWindow::Source::Pen).compare(0, 6, "EIN20P") == 0);
	CHECK(held(pen, BayWindow::Source::Mouse).empty());
	s.Bar(BarId::Write);
	CHECK(held(pen, BayWindow::Source::Pen).empty() && held(callsign, BayWindow::Source::Pen).compare(0, 6, "EIN20P") == 0);
	s.Bar(BarId::Write);

	// The title of a bay has its menu too, and is not folded by that.
	const BayArea bay = *s.window->Layout().scene.FindBay(BayId::Final);
	const POINT title = { bay.header.left + 40, (bay.header.top + bay.header.bottom) / 2 };
	CHECK(held(title, BayWindow::Source::Touch) == bay.bay->title && held(title, BayWindow::Source::Pen) == bay.bay->title);
	CHECK(s.window->Settings().folded.empty());

	// Text without a keyboard.
	s.Bar(BarId::NewStrip);
	Picture(s.window->Popup().Window(), "picker-new-strip.png");
	for (const char* key : { "G", "A", "B", "C", "D", " ", "P", "A", "2", "9", "\b", "8" })
		CHECK(s.Pick(std::string("key:") + key));
	CHECK(s.window->Popup().Typed() == "GABCD PA28");
	CHECK(s.Pick("key:\r") && s.Bay("GABCD") == BayId::Circuit && s.host.desk.Find("GABCD")->type == "PA28");
}

void TestInformation()
{
	Stage s(Position::Tower);
	s.Bar(BarId::Info);
	Picture(s.window->Popup().Window(), "picker-information.png");
	CHECK(s.Pick("preset:0"));
	const std::vector<std::string> runway = s.host.desk.At(Position::Tower).In(BayId::Runway);
	const Strip* const strip = s.Get(runway.back());
	CHECK(strip->info && strip->text == "RUNWAY BLOCKED" && strip->colour == InfoColour::Red);
	const RECT area = s.window->Layout().scene.Find(strip->id)->area;
	s.Click({ area.left + 30, area.top + 10 });
	s.Type("birds\r");
	CHECK(s.Get(runway.back())->text == "birds" && s.Get(runway.back())->colour == InfoColour::Red);
	s.Click({ area.left + 30, area.top + 10 });
	CHECK(s.Pick("colour:1") && s.Get(runway.back())->text == "birds" && s.Get(runway.back())->colour == InfoColour::Orange);
	s.Click({ area.left + 30, area.top + 10 });
	CHECK(s.Pick("remove") && s.Get(runway.back()) == nullptr);
}

void TestWindow()
{
	Stage s(Position::Tower);
	const HWND window = s.window->Window();
	const auto area = [&] { RECT r; GetWindowRect(s.window->Window(), &r); MapWindowPoints(nullptr, s.owner, reinterpret_cast<POINT*>(&r), 2); return r; };
	const auto is = [&](LONG left, LONG top, LONG right, LONG bottom) { const RECT r = area(); return r.left == left && r.top == top && r.right == right && r.bottom == bottom; };
	CHECK(is(20, 60, 1220, 700) && GetWindow(window, GW_OWNER) == s.owner && !IsWindowVisible(window));

	s.Bar(BarId::Tab, static_cast<int>(Position::Ground));
	CHECK(s.At() == Position::Ground && !s.window->Settings().automatic && s.host.saved > 0);
	s.Bar(BarId::Collapse);
	CHECK(s.window->Settings().collapsed && area().bottom - area().top == BarHeight(Size::Medium) && s.window->Layout().scene.bays.empty());
	s.Bar(BarId::Tab, static_cast<int>(Position::Ground));
	CHECK(!s.window->Settings().collapsed && is(20, 60, 1220, 700));

	// Docked, it keeps to the radar and leaves the tool bar and the command line alone.
	s.window->SetDock(Dock::Left);
	CHECK(is(0, 40, 360, 860));
	s.window->SetDock(Dock::Right);
	CHECK(is(1040, 40, 1400, 860));
	s.window->SetDock(Dock::Bottom);
	CHECK(is(0, 500, 1400, 860));
	s.window->SetCollapsed(true);
	CHECK(is(0, 860 - BarHeight(Size::Medium), 1400, 860));
	s.window->SetCollapsed(false);
	SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOZORDER | SWP_NOSIZE | SWP_NOACTIVATE);
	MoveWindow(window, 0, 600, 1400, 260, FALSE);		// pulled at its edge
	SendMessageA(window, WM_EXITSIZEMOVE, 0, 0);
	CHECK(s.window->Settings().dock == Dock::Bottom && s.window->Settings().extent == 260 && is(0, 600, 1400, 860));
	MoveWindow(window, 100, 300, 900, 260, FALSE);		// pulled away from the edge
	SendMessageA(window, WM_EXITSIZEMOVE, 0, 0);
	CHECK(s.window->Settings().dock == Dock::Free && is(100, 300, 1000, 560));

	// EuroScope's window gets smaller and larger again.
	s.host.radar = { 0, 40, 700, 460 };
	MoveWindow(s.owner, 0, 0, 700, 500, FALSE);
	s.window->SetSize(Size::Medium);
	CHECK(area().right <= 700 && area().bottom <= 500);
	s.host.radar = { 0, 40, 1400, 860 };
	MoveWindow(s.owner, 0, 0, 1400, 900, FALSE);
	s.window->SetSize(Size::Medium);
	CHECK(is(100, 300, 1000, 560));

	// What is grabbed where.
	const auto hit = [&](LONG x, LONG y) { POINT p = { x, y }; ClientToScreen(s.window->Window(), &p); return SendMessageA(s.window->Window(), WM_NCHITTEST, 0, MAKELPARAM(p.x, p.y)); };
	CHECK(hit(1, 1) == HTTOPLEFT && hit(898, 100) == HTRIGHT && hit(400, 258) == HTBOTTOM && hit(700, 12) == HTCAPTION && hit(400, 120) == HTCLIENT && hit(20, 12) == HTCLIENT);

	// Folding and scrolling.
	s.window->Reset();
	s.window->Show(false);
	const auto bay = [&](BayId id) { for (const BayArea& each : s.window->Layout().scene.bays) if (each.bay->id == id) return each; return BayArea(); };
	s.window->SetPosition(Position::Tower, false);
	RECT header = bay(BayId::Final).header;
	s.Click({ header.left + 60, header.top + 5 });
	CHECK(bay(BayId::Final).folded && s.window->Settings().folded.count(BayId::Final) == 1);
	header = bay(BayId::Final).header;
	s.Click({ header.left + 60, header.top + 5 });
	CHECK(!bay(BayId::Final).folded);

	// One column at any width, chosen in the menu, and back to as many as there is room for.
	CHECK(s.window->Layout().scene.columns == 3);
	s.Bar(BarId::Menu);
	CHECK(s.Pick("columns:1") && s.window->Settings().columns == 1 && s.window->Layout().scene.columns == 1);
	s.window->SetDock(Dock::Bottom);
	CHECK(s.window->Layout().scene.columns == 1);
	s.window->SetDock(Dock::Free);
	s.window->SetPosition(Position::TowerGround, false);
	CHECK(s.window->Layout().scene.columns == 1 && s.window->Layout().scene.bays.size() == 5);
	Picture(s.window->Window(), "one-column.png");
	header = bay(BayId::MergedDepartures).header;
	s.Click({ header.left + 60, header.top + 5 });
	CHECK(bay(BayId::MergedDepartures).folded && s.window->Settings().folded.count(BayId::MergedDepartures) == 1);
	header = bay(BayId::MergedDepartures).header;
	s.Click({ header.left + 60, header.top + 5 });
	CHECK(!bay(BayId::MergedDepartures).folded);
	s.Menu({ header.left + 60, bay(BayId::MergedDepartures).header.top + 5 });
	CHECK(s.Pick("fold") && bay(BayId::MergedDepartures).folded);
	s.Menu({ header.left + 60, bay(BayId::MergedDepartures).header.top + 5 });
	CHECK(s.Pick("fold") && !bay(BayId::MergedDepartures).folded);
	s.Bar(BarId::Menu);
	CHECK(s.Pick("columns:0") && s.window->Layout().scene.columns == 3);
	s.Bar(BarId::Tab, static_cast<int>(Position::TowerGroundApproach));
	CHECK(s.At() == Position::TowerGroundApproach && s.window->Layout().scene.columns == 3);
	s.window->SetPosition(Position::Tower, false);

	// Outside EuroScope. The first time it comes out where it was, and later where it was left.
	const RECT inside = s.window->Settings().place;
	const auto screen = [&] { RECT r; GetWindowRect(s.window->Window(), &r); return r; };
	s.Bar(BarId::Menu);
	CHECK(s.Pick("outside") && s.window->Settings().dock == Dock::Apart && !s.window->Settings().maximized);
	CHECK(GetWindow(s.window->Window(), GW_OWNER) == nullptr && (GetWindowLongA(s.window->Window(), GWL_STYLE) & WS_CAPTION) == WS_CAPTION);
	CHECK(screen().right - screen().left == inside.right - inside.left && screen().bottom - screen().top == inside.bottom - inside.top);
	RECT work = {};
	SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
	if (work.left == 0 && work.top == 0 && work.right >= inside.right && work.bottom >= inside.bottom)
		CHECK(screen().left == inside.left && screen().top == inside.top);
	MoveWindow(s.window->Window(), 200, 150, 900, 500, FALSE);
	SendMessageA(s.window->Window(), WM_EXITSIZEMOVE, 0, 0);
	s.window->SetDock(Dock::Left);
	CHECK(GetWindow(s.window->Window(), GW_OWNER) == s.owner);
	s.window->SetOutside();
	CHECK(GetWindow(s.window->Window(), GW_OWNER) == nullptr && screen().left == 200 && screen().top == 150 && screen().right == 1100 && screen().bottom == 650);
	const HWND same = s.window->Window();
	s.window->SetOutside();
	CHECK(s.window->Window() == same);
	s.window->SetDock(Dock::Apart);		// fills the other screen, and does nothing without one
	CHECK(s.window->Settings().maximized == (GetSystemMetrics(SM_CMONITORS) > 1));
	s.window->SetOutside();
	CHECK(s.window->Settings().dock == Dock::Apart && !s.window->Settings().maximized);

	// Its buttons are never behind the task bar: dropped too low it goes up, and pulled down or
	// too large for the screen it is cut off. At the sides it may be off the screen.
	const auto frame = [&] { RECT c; GetClientRect(s.window->Window(), &c); POINT p = { 0, c.bottom }; ClientToScreen(s.window->Window(), &p); return screen().bottom - p.y; };
	const auto put = [&](LONG left, LONG top, LONG right, LONG bottom)
	{
		MoveWindow(s.window->Window(), left, top, right - left, bottom - top, FALSE);
		SendMessageA(s.window->Window(), WM_EXITSIZEMOVE, 0, 0);
	};
	const auto at = [&](LONG left, LONG top, LONG right, LONG bottom) { const RECT r = screen(); return r.left == left && r.top == top && r.right == right && r.bottom == bottom; };
	const LONG lowest = work.bottom + frame();
	put(work.left + 50, work.bottom - 200, work.left + 650, work.bottom + 200);
	CHECK(at(work.left + 50, lowest - 400, work.left + 650, lowest) && s.window->Settings().apart.bottom == lowest);
	put(work.left + 50, lowest - 400, work.left + 650, lowest + 30);
	CHECK(at(work.left + 50, lowest - 400, work.left + 650, lowest));
	put(work.left + 50, work.top + 20, work.left + 650, lowest);
	CHECK(at(work.left + 50, work.top + 20, work.left + 650, lowest));
	put(work.left + 50, work.top + 40, work.left + 650, work.bottom + 60);
	CHECK(screen().top >= work.top && screen().bottom == lowest);
	put(work.left - 100, work.top + 40, work.left + 500, work.top + 440);
	CHECK(at(work.left - 100, work.top + 40, work.left + 500, work.top + 440));
	{
		// Also when it was left there by an earlier version, or on a larger screen.
		WindowSettings low = s.window->Settings();
		low.apart = { work.left + 50, work.top + 100, work.left + 650, work.bottom + 90 };
		BayWindow another(2, s.owner, low, s.host, s.painter);
		RECT r;
		GetWindowRect(another.Window(), &r);
		CHECK(r.bottom == lowest && r.top >= work.top && r.left == work.left + 50 && EqualRect(&another.Settings().apart, &low.apart));
	}
	s.window->SetDock(Dock::Free);
	CHECK(GetWindow(s.window->Window(), GW_OWNER) == s.owner && EqualRect(&s.window->Settings().place, &inside));

	// Of its own, for a second screen.
	s.window->SetDock(Dock::Apart);
	CHECK(s.window->Window() != nullptr && GetWindow(s.window->Window(), GW_OWNER) == nullptr && !IsWindowVisible(s.window->Window()));
	CHECK((GetWindowLongA(s.window->Window(), GWL_STYLE) & WS_CAPTION) == WS_CAPTION);
	s.Bar(BarId::Menu);
	Picture(s.window->Popup().Window(), "menu-window.png");
	CHECK(s.Pick("size:2") && s.window->Settings().size == Size::Large);
	s.Bar(BarId::Menu);
	CHECK(s.Pick("look:1") && s.window->Settings().look == Look::Paper);
	s.Bar(BarId::Menu);
	CHECK(s.Pick("airports"));
	s.window->Popup().Close();
	s.Bar(BarId::Menu);
	CHECK(s.Pick("new") && s.host.created == 1);
	s.Bar(BarId::Menu);
	CHECK(s.Pick("remove") && s.host.removed == 1);
	s.window->SetDock(Dock::Free);
	CHECK(GetWindow(s.window->Window(), GW_OWNER) == s.owner);
}

void TestTop()
{
	Stage s(Position::Tower);
	const auto topmost = [&] { return (GetWindowLongA(s.window->Window(), GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; };
	const auto above = [](HWND upper, HWND lower)
	{
		for (HWND window = GetWindow(upper, GW_HWNDNEXT); window != nullptr; window = GetWindow(window, GW_HWNDNEXT))
			if (window == lower)
				return true;
		return false;
	};
	const auto press = [&] { SendMessageA(s.window->Window(), WM_MOUSEACTIVATE, reinterpret_cast<WPARAM>(s.window->Window()), MAKELPARAM(HTCLIENT, WM_LBUTTONDOWN)); };
	const HWND dialog = CreateWindowExA(0, "STATIC", "EuroScope's dialog", WS_POPUP, 50, 50, 300, 200, s.owner, nullptr, nullptr, nullptr);
	const HWND program = CreateWindowExA(0, "STATIC", "Another program", WS_POPUP, 50, 50, 300, 200, nullptr, nullptr, nullptr, nullptr);
	ShowWindow(s.owner, SW_SHOWNOACTIVATE);
	ShowWindow(dialog, SW_SHOWNOACTIVATE);
	ShowWindow(program, SW_SHOWNOACTIVATE);

	// Without it, the strips are above the radar only, also after they have been clicked.
	s.window->Show(true);
	press();
	CHECK(!topmost() && above(dialog, s.window->Window()) && above(s.window->Window(), s.owner));
	{
		// The one that was clicked last is above other strips, but not above the dialog.
		BayWindow another(2, s.owner, s.window->Settings(), s.host, s.painter);
		CHECK(above(another.Window(), s.window->Window()) && above(dialog, another.Window()));
		press();
		CHECK(above(s.window->Window(), another.Window()) && above(dialog, s.window->Window()));
	}

	const int saved = s.host.saved;
	s.Bar(BarId::Menu);
	Picture(s.window->Popup().Window(), "menu-top-off.png");
	CHECK(s.Pick("top") && s.window->Settings().top && topmost() && s.host.saved > saved);
	SetWindowPos(program, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	SetWindowPos(dialog, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	CHECK(above(s.window->Window(), dialog) && above(s.window->Window(), program));

	// It stays that way when the window is clicked, hidden, docked, or made again outside EuroScope.
	press();
	s.window->Show(false);
	s.window->Show(true);
	CHECK(topmost());
	s.window->SetDock(Dock::Left);
	CHECK(topmost());
	s.window->SetOutside();
	CHECK(topmost() && above(s.window->Window(), dialog));
	s.window->SetDock(Dock::Free);
	CHECK(topmost());

	s.Bar(BarId::Menu);
	Picture(s.window->Popup().Window(), "menu-top-on.png");
	CHECK(s.Pick("top") && !s.window->Settings().top && !topmost());
	CHECK(above(dialog, s.window->Window()) && above(s.window->Window(), s.owner));

	// Outside EuroScope it is a window like any other, which comes to the front with a click.
	s.window->SetOutside();
	SetWindowPos(program, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	CHECK(!topmost() && above(program, s.window->Window()));
	press();
	CHECK(!topmost() && above(s.window->Window(), program));
	DestroyWindow(program);
	DestroyWindow(dialog);
}

void TestClearScratchpad()
{
	Stage s(Position::Tower);
	for (const bool on : { true, false })
	{
		s.Bar(BarId::Menu);
		CHECK(s.Pick("clearpad") && s.host.desk.ClearsNotes() == on);
		s.Bar(BarId::Menu);
		Picture(s.window->Popup().Window(), on ? "menu-clear-on.png" : "menu-clear-off.png");
		s.window->Popup().Close();
	}
}

// All headings at once, or half of them with buttons for the other half.
void TestHeadingToggle()
{
	Stage s(Position::Approach);
	RECT area;
	const auto open = [&] { s.Click(s.Box("QTR27", BoxId::Heading)); };
	const auto has = [&](const char* value) { return s.window->Popup().IsOpen() && s.window->Popup().Find(value, area); };
	open();
	CHECK(has("210") && has("215") && !has("toggle:5"));
	Picture(s.window->Popup().Window(), "heading-all.png");
	s.window->Popup().Close();

	s.Bar(BarId::Menu);
	CHECK(s.Pick("headings") && s.host.desk.TogglesHeadings());
	s.Bar(BarId::Menu);
	Picture(s.window->Popup().Window(), "menu-heading-toggle.png");
	s.window->Popup().Close();
	open();
	Picture(s.window->Popup().Window(), "heading-xx0.png");
	CHECK(has("010") && has("360") && !has("215") && !has("005"));
	RECT before, after;
	GetWindowRect(s.window->Popup().Window(), &before);
	CHECK(s.Pick("toggle:5") && has("005") && has("355") && !has("210"));
	GetWindowRect(s.window->Popup().Window(), &after);
	CHECK(EqualRect(&before, &after));		// the buttons stay where they are
	Picture(s.window->Popup().Window(), "heading-xx5.png");
	CHECK(s.Pick("toggle:0") && has("210") && s.Pick("toggle:5"));
	CHECK(s.Pick("215") && s.host.euroscope.Last("QTR27 heading 215") && !s.window->Popup().IsOpen());
	open();
	CHECK(has("215") && !has("210"));		// begins with those of the present one
	s.Type("210\r");
	CHECK(s.host.euroscope.Last("QTR27 heading 210"));
	open();
	CHECK(has("210") && !has("215"));
	s.window->Popup().Close();
	s.Bar(BarId::Menu);
	CHECK(s.Pick("headings") && !s.host.desk.TogglesHeadings());

	Stage touch(Position::Approach, Size::Large);
	touch.Bar(BarId::Menu);
	RECT popup;
	GetWindowRect(touch.window->Popup().Window(), &popup);
	std::printf("menu for touch is %ld high\n", popup.bottom - popup.top);
	CHECK(touch.window->Popup().Find("hide", area) && area.bottom <= popup.bottom - popup.top);
	Picture(touch.window->Popup().Window(), "menu-touch.png");
}

void TestRelease()
{
	Stage s(Position::Tower);
	s.Bar(BarId::Menu);
	CHECK(s.Pick("releases") && s.host.desk.Releases());
	Picture(s.window->Window(), "tower-release.png");
	s.Bar(BarId::Menu);
	Picture(s.window->Popup().Window(), "menu-release.png");
	s.window->Popup().Close();
	RECT area;
	s.Menu(s.Box("EZY39PB", BoxId::Callsign));
	CHECK(s.Pick("release") && s.window->Popup().IsOpen() && s.window->Popup().Content().choices.back().style == Choice::Style::Heading);	// nobody to ask
	s.window->Popup().Close();
	s.window->SetLook(Look::Paper);
	s.Menu(s.Box("EZY39PB", BoxId::Callsign));
	CHECK(s.window->Popup().IsOpen() && !s.window->Popup().Find("release", area));
	s.window->Popup().Close();

	Stage radar(Position::Approach);
	radar.host.desk.SetReleases(true);
	Picture(radar.window->Window(), "approach-release.png");
	radar.Click(radar.Box("EZY39PB", BoxId::Release));
	CHECK(radar.window->Popup().IsOpen());
}

void TestScroll()
{
	Stage s(Position::Tower);
	s.window->SetDock(Dock::Bottom);
	SendMessageA(s.window->Window(), WM_EXITSIZEMOVE, 0, 0);
	std::vector<Flight> many;
	for (int i = 0; i < 20; ++i)
		many.push_back(Sample::Out(("EZY" + std::to_string(100 + i)).c_str(), "A320", 'M', "LFPG", "LISTO2S", "8", "7634", "1220", 33000, GroundState::Taxi, true));
	s.host.desk.Update(many, Sample::At(12, 31, 0));
	const auto bay = [&] { for (const BayArea& each : s.window->Layout().scene.bays) if (each.bay->id == BayId::TowerTaxi) return each; return BayArea(); };
	const BayArea before = bay();
	CHECK(before.content > before.body.bottom - before.body.top && before.scroll == 0);
	Picture(s.window->Window(), "tower-docked.png");
	POINT inside = { before.body.left + 50, (before.body.top + before.body.bottom) / 2 };
	ClientToScreen(s.window->Window(), &inside);
	const auto wheel = [&](int notches) { SendMessageA(s.window->Window(), WM_MOUSEWHEEL, MAKEWPARAM(0, notches * WHEEL_DELTA), MAKELPARAM(inside.x, inside.y)); };
	wheel(-1);
	CHECK(bay().scroll == 0);		// the first is at the bottom, and there is nothing below it
	wheel(2);
	CHECK(bay().scroll > 0);
	wheel(100);
	const int most = bay().scroll;
	CHECK(bay().strips.back().area.top >= bay().body.top && most < bay().content);
	wheel(-100);
	CHECK(bay().scroll == 0);

	// Held at the edge while it is dragged, the bay scrolls by itself.
	const POINT first = s.Box("EZY100", BoxId::Callsign);
	s.Mouse(WM_LBUTTONDOWN, first);
	s.Mouse(WM_MOUSEMOVE, { first.x, first.y - 30 });
	s.Mouse(WM_MOUSEMOVE, { first.x, before.body.top + 5 });
	for (int i = 0; i < 400; ++i)
		SendMessageA(s.window->Window(), WM_TIMER, 2, 0);
	CHECK(bay().scroll == most);
	s.Mouse(WM_LBUTTONUP, { first.x, before.body.top + 5 });
	const std::vector<std::string>& order = s.host.desk.At(Position::Tower).In(BayId::TowerTaxi);
	CHECK(order.size() == 20 && (order[18] == "EZY100" || order[19] == "EZY100"));
}

void TestEnd()
{
	// EuroScope's window goes first, with everything in it.
	Stage s(Position::Tower);
	s.Menu(s.Box("RYR9ZT", BoxId::Callsign));
	CHECK(s.window->Popup().IsOpen());
	DestroyWindow(s.owner);
	CHECK(s.window->Window() == nullptr && !s.window->Popup().IsOpen());
	s.window->Redraw();
	s.window->Show(true);
	s.window->SetSize(Size::Large);
	s.window.reset();
	WNDCLASSEXA info = { sizeof(info) };
	CHECK(!GetClassInfoExA(GetModuleHandleA(nullptr), "ESFlightStripBayWindow", &info) && !GetClassInfoExA(GetModuleHandleA(nullptr), "ESFlightStripBayPicker", &info));
}

void TestLeaks()
{
	Stage s(Position::Tower);
	const auto time = [&](const char* what, const std::function<void()>& work)
	{
		LARGE_INTEGER from, to, frequency;
		QueryPerformanceFrequency(&frequency);
		QueryPerformanceCounter(&from);
		for (int i = 0; i < 100; ++i)
			work();
		QueryPerformanceCounter(&to);
		std::printf("%-22s %6.2f ms\n", what, static_cast<double>(to.QuadPart - from.QuadPart) * 10.0 / frequency.QuadPart);
	};
	time("arrange", [&] { s.window->Layout(); });
	time("draw", [&] { Picture(s.window->Window(), nullptr); });
	s.window->SetLook(Look::Paper);
	Picture(s.window->Window(), "paper.png");
	time("draw on paper", [&] { Picture(s.window->Window(), nullptr); });
	s.window->SetLook(Look::Digital);
	time("open and close a menu", [&] { s.window->OpenStripMenu("RYR9ZT", { 100, 100 }); s.window->Popup().Close(); });
	const auto round = [&]
	{
		Picture(s.window->Window(), nullptr);
		s.Menu(s.Box("RYR9ZT", BoxId::Callsign));
		Picture(s.window->Popup().Window(), nullptr);
		s.window->Popup().Close();
	};
	round();
	const DWORD gdi = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), user = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
	for (int i = 0; i < 200; ++i)
		round();
	CHECK(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) <= gdi + 2 && GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS) <= user + 2);

	// The paper is made once, and not for every strip or every time. The mouse goes over every box.
	s.window->SetLook(Look::Paper);
	const auto over = [&]
	{
		for (int x = 5; x < 1000; x += 12)
			for (int y = 30; y < 560; y += 40)
				s.Mouse(WM_MOUSEMOVE, { x, y });
		round();
	};
	over();
	const DWORD paper = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
	for (int i = 0; i < 20; ++i)
		over();
	CHECK(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) <= paper + 2 && paper <= gdi + 40);
}

} // namespace

int main(int argc, char** argv)
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	if (argc > 1)
		g_Folder = argv[1];
	TestMouse();
	TestRadioCallsign();
	TestAircraftType();
	TestReleases();
	TestJersey();
	TestValues();
	TestCruise();
	TestAreaValues();
	TestSounds();
	TestHandoff();
	TestService();
	TestQnh();
	TestPen();
	TestTapOnButton();
	TestTouch();
	TestInformation();
	TestWindow();
	TestTop();
	TestClearScratchpad();
	TestRelease();
	TestHeadingToggle();
	TestScroll();
	TestEnd();
	TestLeaks();
	std::printf("%d checks, %d failed\n", g_Checks, g_Failures);
	return g_Failures == 0 ? 0 : 1;
}
