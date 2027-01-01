#include "BayWindow.hpp"
#include "Codes.hpp"

#include <windowsx.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ESFlightStripBay
{
namespace
{

const char kClassName[] = "ESFlightStripBayWindow";
const char kTitle[] = "Flight strips";

const int kEdge = 5;			// what is grabbed to resize
const int kMinWidth = 200;
const int kMinHeight = 120;
const UINT_PTR kTimerHold = 1;	// a finger or pen that stays opens the menu
const UINT kHoldTime = 600;
const UINT_PTR kTimerDrag = 2;	// scrolls while a strip is held at the edge of a bay

std::vector<BayWindow*> s_Windows;
HWINEVENTHOOK s_Hook = nullptr;

struct Preset
{
	const char* text;
	InfoColour colour;
};

// The extra information strips that CAP 493 Appendix D names, and those in the photographs.
const Preset kPresets[] =
{
	{ "RUNWAY BLOCKED", InfoColour::Red },
	{ "RUNWAY CLOSED", InfoColour::Red },
	{ "RUNWAY INSPECTION", InfoColour::Red },
	{ "VEHICLE ON RUNWAY", InfoColour::Red },
	{ "WORK IN PROGRESS", InfoColour::Yellow },
	{ "LVP IN FORCE", InfoColour::Orange },
	{ "DANGER AREA ACTIVE", InfoColour::Orange },
	{ "AIRSPACE DELEGATED", InfoColour::Orange },
	{ "RADAR OPEN", InfoColour::Yellow },
	{ "RADAR CLOSED", InfoColour::Yellow },
	{ "NO DEPARTURES", InfoColour::Red },
	{ "CHECK WHEELS", InfoColour::White },
};

// Above FL410 levels are 2,000 feet apart. The last one is for Concorde.
const int kHighest[] = { 43000, 45000, 47000, 49000, 51000, 60000 };

const char* const kColours[] = { "yellow", "orange", "red", "white" };

// Of a remark, as far as the heading of a menu has room for it.
std::vector<std::string> LinesOf(const std::string& text)
{
	const std::size_t most = 32;
	std::vector<std::string> lines;
	for (std::size_t at = text.find_first_not_of(' '); at != std::string::npos; )
	{
		std::size_t end = text.size();
		if (end - at > most)
		{
			end = text.rfind(' ', at + most);
			if (end == std::string::npos || end <= at)
				end = at + most;
		}
		lines.push_back(text.substr(at, end - at));
		at = text.find_first_not_of(' ', end);
	}
	return lines;
}

void Add(PickerContent& content, const std::string& text, const std::string& value, bool on = false)
{
	Choice choice;
	choice.text = text;
	choice.value = value;
	choice.on = on;
	content.choices.push_back(choice);
}

void AddHeading(PickerContent& content, const std::string& text)
{
	Choice choice;
	choice.text = text;
	choice.style = Choice::Style::Heading;
	content.choices.push_back(choice);
}

bool StartsWith(const std::string& text, const char* start)
{
	return text.compare(0, std::string(start).size(), start) == 0;
}

bool IsNumber(const std::string& text)
{
	return !text.empty() && std::all_of(text.begin(), text.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
}

} // namespace

BayId InfoBay(Position position)
{
	switch (position)
	{
	case Position::Ground: return BayId::TaxiOut;
	case Position::Tower:
	case Position::JerseyTower:
	case Position::TowerGround: return BayId::Runway;
	case Position::JerseyZone: return BayId::North;
	case Position::JerseyApproach: return BayId::ActiveBay;
	case Position::Approach:
	case Position::TowerGroundApproach: return BayId::Transits;
	default: return BayId::AreaPending;
	}
}

// ---- life ------------------------------------------------------------------------------

BayWindow::BayWindow(int number, HWND owner, const WindowSettings& settings, BayHost& host, Painter& painter)
	: m_Host(host)
	, m_Painter(painter)
	, m_Picker(painter)
	, m_Number(number)
	, m_Owner(owner)
	, m_Settings(settings)
	, m_PrintedOn(Board())
{
	m_Printed = m_Host.Strips().At(m_PrintedOn).printed;
	// The first window registers the class and the hook and the last one takes them away. A
	// class that is left behind would point into a DLL that EuroScope has unloaded.
	if (s_Windows.empty())
	{
		WNDCLASSEXA info = {};
		info.cbSize = sizeof(info);
		info.lpfnWndProc = &BayWindow::Procedure;
		info.hInstance = ModuleHandle();
		info.hCursor = LoadCursorA(nullptr, reinterpret_cast<LPCSTR>(IDC_ARROW));
		info.lpszClassName = kClassName;
		RegisterClassExA(&info);
		s_Hook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr,
			&BayWindow::OwnerMoved, GetCurrentProcessId(), GetCurrentThreadId(), WINEVENT_OUTOFCONTEXT);
	}
	s_Windows.push_back(this);
	Create();
}

BayWindow::~BayWindow()
{
	m_Picker.Close();
	if (m_Window != nullptr)
		DestroyWindow(m_Window);
	s_Windows.erase(std::remove(s_Windows.begin(), s_Windows.end(), this), s_Windows.end());
	if (!s_Windows.empty())
		return;
	if (s_Hook != nullptr)
		UnhookWinEvent(s_Hook);
	s_Hook = nullptr;
	UnregisterClassA(kClassName, ModuleHandle());
}

// A window that is apart belongs to nobody, so that it can lie on another screen, has a place
// in the task bar and is not minimised with EuroScope. The others are part of EuroScope's.
void BayWindow::Create()
{
	if (m_Window != nullptr)
		DestroyWindow(m_Window);
	const bool apart = m_Settings.dock == Dock::Apart;
	const DWORD style = apart ? WS_OVERLAPPEDWINDOW : WS_POPUP;
	const DWORD extended = WS_EX_NOACTIVATE | WS_EX_LAYERED | (apart ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW) | (m_Settings.top ? WS_EX_TOPMOST : 0);
	CreateWindowExA(extended, kClassName, kTitle, style, 0, 0, kMinWidth, kMinHeight, apart ? nullptr : m_Owner, nullptr, ModuleHandle(), this);
	if (m_Window == nullptr)
		return;
	SetLayeredWindowAttributes(m_Window, 0, static_cast<BYTE>(255 * std::max(30, std::min(100, m_Settings.opacity)) / 100), LWA_ALPHA);

	// Holding a finger or the pen still is for the strips and not for the right mouse button.
	SetPropA(m_Window, "MicrosoftTabletPenServiceProperty", reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(0x00000001 | 0x00010000)));
	Raise();
	Place();
}

// ---- place -----------------------------------------------------------------------------

// Puts the window where the user left it, or as near as EuroScope's window allows now. The
// wish itself is kept, so making EuroScope smaller and larger again changes nothing.
void BayWindow::Place()
{
	if (m_Window == nullptr || m_Placing)
		return;
	m_Placing = true;
	if (m_Settings.dock == Dock::Apart)
	{
		RECT area = m_Settings.apart;
		const bool there = MonitorFromRect(&area, MONITOR_DEFAULTTONULL) != nullptr;
		if (!there)
		{
			// The second screen is not there today.
			const int width = area.right - area.left, height = area.bottom - area.top;
			area = { 80, 80, 80 + width, 80 + height };
		}

		// One that fills its screen has its size from Windows.
		if (!there || !m_Settings.maximized || !IsZoomed(m_Window))
		{
			area = AboveTaskBar(area, false);
			SetWindowPos(m_Window, nullptr, area.left, area.top, area.right - area.left, area.bottom - area.top, SWP_NOACTIVATE | SWP_NOZORDER);
		}
		if (!m_Settings.shown)
			ShowWindow(m_Window, SW_HIDE);
		else if (!IsWindowVisible(m_Window) || (m_Settings.maximized != (IsZoomed(m_Window) != FALSE)))
			ShowWindow(m_Window, m_Settings.maximized ? SW_SHOWMAXIMIZED : SW_SHOWNOACTIVATE);
		m_Placing = false;
		return;
	}
	if (IsIconic(m_Owner))
	{
		m_Placing = false;
		return;
	}

	RECT client = {};
	GetClientRect(m_Owner, &client);
	const RECT radar = m_Host.RadarArea();
	const int bar = BarHeight(m_Settings.size);
	const int across = radar.right - radar.left, down = radar.bottom - radar.top;
	RECT area = m_Settings.place;
	const auto within = [](int value, int least, int most) { return std::max(least, std::min(value, std::max(least, most))); };
	switch (m_Settings.dock)
	{
	case Dock::Left:
	case Dock::Right:
	{
		const int width = within(m_Settings.extent, kMinWidth, across);
		area = radar;
		if (m_Settings.dock == Dock::Left)
			area.right = area.left + width;
		else
			area.left = area.right - width;
		if (m_Settings.collapsed)
			area.bottom = area.top + bar;
		break;
	}
	case Dock::Bottom:
		area = radar;
		area.top = area.bottom - (m_Settings.collapsed ? bar : within(m_Settings.extent, kMinHeight, down));
		break;
	default:
	{
		const int width = within(area.right - area.left, kMinWidth, client.right);
		const int height = m_Settings.collapsed ? bar : within(area.bottom - area.top, kMinHeight, client.bottom);
		area.left = within(area.left, 0, client.right - width);
		area.top = within(area.top, 0, client.bottom - height);
		area.right = area.left + width;
		area.bottom = area.top + height;
		break;
	}
	}
	POINT corner = { area.left, area.top };
	ClientToScreen(m_Owner, &corner);
	SetWindowPos(m_Window, nullptr, corner.x, corner.y, area.right - area.left, area.bottom - area.top,
		SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER | (m_Settings.shown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
	m_Placing = false;
}

// The buttons are at the bottom of the window, and Windows lets that go behind the task bar. This
// moves a window that is apart up, or cuts it off when its lower edge was pulled down. It may be
// partly off the screen at the sides, or lie on two screens.
RECT BayWindow::AboveTaskBar(RECT area, bool cut) const
{
	if (IsIconic(m_Window))
		return area;

	// Around what is seen of the window there is a frame that may be off the screen.
	RECT outer, client;
	GetWindowRect(m_Window, &outer);
	GetClientRect(m_Window, &client);
	POINT corner = { client.right, client.bottom };
	ClientToScreen(m_Window, &corner);
	const LONG frame = outer.bottom - corner.y;

	// How much of the bar with the buttons can be seen on all screens together.
	struct Search { RECT bar; LONG seen; } search = { { area.left, area.bottom - frame - BarHeight(m_Settings.size), area.right, area.bottom - frame }, 0 };
	EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, RECT*, LPARAM parameter) -> BOOL
	{
		Search& search = *reinterpret_cast<Search*>(parameter);
		MONITORINFO info = {};
		info.cbSize = sizeof(info);
		RECT part;
		if (GetMonitorInfoA(monitor, &info) && IntersectRect(&part, &info.rcWork, &search.bar))
			search.seen += (part.right - part.left) * (part.bottom - part.top);
		return TRUE;
	}, reinterpret_cast<LPARAM>(&search));
	if (search.seen >= (search.bar.right - search.bar.left) * (search.bar.bottom - search.bar.top))
		return area;

	MONITORINFO info = {};
	info.cbSize = sizeof(info);
	if (!GetMonitorInfoA(MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST), &info))
		return area;
	const LONG over = area.bottom - frame - info.rcWork.bottom;
	if (over <= 0)
		return area;
	area.bottom -= over;
	if (!cut)
		area.top = std::max(std::min(area.top, info.rcWork.top), area.top - over);
	area.top = std::min(area.top, area.bottom - kMinHeight);
	return area;
}

// To the front, as far as it may go. Always on top is above everything. Otherwise one that is
// apart is like any other window, and one within EuroScope is above the radar and other strip
// windows, but below the lists and dialogs that EuroScope has as windows of their own.
void BayWindow::Raise()
{
	if (m_Window == nullptr)
		return;
	const UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
	const auto topmost = [](HWND window) { return (GetWindowLongA(window, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; };
	if (m_Settings.top)
	{
		SetWindowPos(m_Window, HWND_TOPMOST, 0, 0, 0, 0, flags);
		return;
	}
	if (topmost(m_Window))
		SetWindowPos(m_Window, HWND_NOTOPMOST, 0, 0, 0, 0, flags);

	// What a window owns is always above it, so the first one found from there is the lowest.
	HWND after = HWND_TOP;
	if (m_Settings.dock != Dock::Apart)
	{
		for (HWND other = GetWindow(m_Owner, GW_HWNDPREV); other != nullptr && after == HWND_TOP; other = GetWindow(other, GW_HWNDPREV))
		{
			const bool ours = std::any_of(s_Windows.begin(), s_Windows.end(), [&](const BayWindow* bay) { return bay->m_Window == other; });
			if (!ours && GetWindow(other, GW_OWNER) == m_Owner && !topmost(other))
				after = other;
		}
	}
	SetWindowPos(m_Window, after, 0, 0, 0, 0, flags);
}

// After the user has moved or resized the window.
void BayWindow::KeepPlace()
{
	if (m_Window == nullptr || m_Placing || IsIconic(m_Window))
		return;
	if (m_Settings.dock == Dock::Apart)
	{
		m_Settings.maximized = IsZoomed(m_Window) != FALSE;
		if (!m_Settings.maximized)
		{
			const RECT before = m_Settings.apart;
			RECT area;
			GetWindowRect(m_Window, &area);
			m_Settings.apart = AboveTaskBar(area, area.top == before.top && area.bottom != before.bottom);
			if (!EqualRect(&m_Settings.apart, &area))
				Place();
		}
		m_Host.SettingsChanged();
		return;
	}
	RECT area;
	GetWindowRect(m_Window, &area);
	MapWindowPoints(nullptr, m_Owner, reinterpret_cast<POINT*>(&area), 2);
	const RECT radar = m_Host.RadarArea();
	const bool attached = m_Settings.dock == Dock::Left ? area.left == radar.left && area.top == radar.top
		: m_Settings.dock == Dock::Right ? area.right == radar.right && area.top == radar.top
		: m_Settings.dock == Dock::Bottom ? area.left == radar.left && area.bottom == radar.bottom : false;
	if (attached)
	{
		if (!m_Settings.collapsed || m_Settings.dock != Dock::Bottom)
			m_Settings.extent = m_Settings.dock == Dock::Bottom ? area.bottom - area.top : area.right - area.left;
	}
	else
	{
		// Taken away from its edge, or it never had one.
		const RECT before = m_Settings.place;
		m_Settings.dock = Dock::Free;
		m_Settings.place = area;
		if (m_Settings.collapsed)
			m_Settings.place.bottom = area.top + (before.bottom - before.top);
	}
	Place();
	m_Host.SettingsChanged();
	Redraw();
}

void CALLBACK BayWindow::OwnerMoved(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD)
{
	if (object != OBJID_WINDOW || window == nullptr)
		return;
	for (BayWindow* bay : s_Windows)
		if (bay->m_Owner == window && bay->m_Settings.dock != Dock::Apart)
			bay->Place();
}

LRESULT BayWindow::HitTest(POINT point)
{
	RECT client;
	GetClientRect(m_Window, &client);
	const bool left = point.x < kEdge, right = point.x >= client.right - kEdge;
	const bool top = point.y < kEdge, bottom = point.y >= client.bottom - kEdge;
	switch (m_Settings.dock)
	{
	case Dock::Apart: return HTCLIENT;
	case Dock::Left: if (right) return HTRIGHT; break;
	case Dock::Right: if (left) return HTLEFT; break;
	case Dock::Bottom: if (top && !m_Settings.collapsed) return HTTOP; break;
	default:
		if (m_Settings.collapsed)
		{
			if (left || right)
				return left ? HTLEFT : HTRIGHT;
			break;
		}
		if (top && left) return HTTOPLEFT;
		if (top && right) return HTTOPRIGHT;
		if (bottom && left) return HTBOTTOMLEFT;
		if (bottom && right) return HTBOTTOMRIGHT;
		if (left) return HTLEFT;
		if (right) return HTRIGHT;
		if (top) return HTTOP;
		if (bottom) return HTBOTTOM;
		break;
	}

	// The window is moved by whatever is free in the bar at the top.
	const View& view = Layout();
	const BarItem* const item = view.frame.ItemAt(point);
	if (PtInRect(&view.frame.top, point) && (item == nullptr || item->id == BarId::Title))
		return HTCAPTION;
	return HTCLIENT;
}

// ---- settings --------------------------------------------------------------------------

void BayWindow::Redraw() const
{
	if (m_Window != nullptr)
		InvalidateRect(m_Window, nullptr, FALSE);
}

void BayWindow::Show(bool show)
{
	if (show == m_Settings.shown)
		return;
	m_Settings.shown = show;
	if (!show)
		m_Picker.Close();
	Place();
	if (show)
		Raise();
	Redraw();
	m_Host.SettingsChanged();
}

void BayWindow::Reset()
{
	WindowSettings fresh;
	fresh.position = m_Settings.position;
	fresh.automatic = m_Settings.automatic;
	fresh.look = m_Settings.look;
	m_Settings = fresh;
	m_Scroll.clear();
	Create();
	Redraw();
	m_Host.SettingsChanged();
}

void BayWindow::SetPosition(Position position, bool automatic)
{
	position = PositionIn(m_Settings.look, position);
	if (position == m_Settings.position && automatic == m_Settings.automatic)
		return;
	Abort();
	if (position != m_Settings.position)
		m_Scroll.clear();
	m_Settings.position = position;
	m_Settings.automatic = automatic;
	Redraw();
	m_Host.SettingsChanged();
}

void BayWindow::SetSize(Size size)
{
	m_Settings.size = size;
	m_Scroll.clear();
	Place();
	Redraw();
	m_Host.SettingsChanged();
}

void BayWindow::SetColumns(int columns)
{
	m_Settings.columns = std::max(0, std::min(kMostColumns, columns));
	m_Scroll.clear();
	Redraw();
	m_Host.SettingsChanged();
}

void BayWindow::SetLook(Look look)
{
	if (look == m_Settings.look)
		return;
	Abort();
	m_Picker.Close();	// what it is about may not be on the other board
	m_Scroll.clear();
	m_Settings.look = look;
	m_Settings.position = PositionIn(look, m_Settings.position);
	Redraw();
	m_Host.SettingsChanged();
}

// The screen that EuroScope is on, without the task bar.
static RECT WorkArea(HWND owner)
{
	MONITORINFO info = {};
	info.cbSize = sizeof(info);
	GetMonitorInfoA(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &info);
	return info.rcWork;
}

void BayWindow::SetOutside()
{
	if (m_Settings.dock == Dock::Apart && !m_Settings.maximized)
		return;
	const RECT never = WindowSettings().apart;
	if (m_Settings.dock != Dock::Apart && EqualRect(&m_Settings.apart, &never) && !IsIconic(m_Owner))
	{
		// The first time it comes out where it is within EuroScope.
		RECT area = m_Settings.place;
		MapWindowPoints(m_Owner, nullptr, reinterpret_cast<POINT*>(&area), 2);
		const RECT work = WorkArea(m_Owner);
		const LONG width = std::min(area.right - area.left, work.right - work.left), height = std::min(area.bottom - area.top, work.bottom - work.top);
		const LONG left = std::max(work.left, std::min(area.left, work.right - width)), top = std::max(work.top, std::min(area.top, work.bottom - height));
		m_Settings.apart = { left, top, left + width, top + height };
	}
	m_Settings.dock = Dock::Apart;
	m_Settings.collapsed = false;
	m_Settings.maximized = false;
	Create();
	Redraw();
	m_Host.SettingsChanged();
}

void BayWindow::SetDock(Dock dock)
{
	if (dock == m_Settings.dock && (dock != Dock::Apart || m_Settings.maximized))
		return;
	const bool again = dock == Dock::Apart || m_Settings.dock == Dock::Apart;
	const bool sideways = m_Settings.dock == Dock::Left || m_Settings.dock == Dock::Right;
	const bool turned = (dock == Dock::Bottom) == sideways || m_Settings.dock == Dock::Free || m_Settings.dock == Dock::Apart;
	if (turned && (dock == Dock::Left || dock == Dock::Right || dock == Dock::Bottom))
		m_Settings.extent = 360;
	if (dock == Dock::Apart)
	{
		m_Settings.collapsed = false;

		// Onto the other screen, if there is one.
		struct Search { HMONITOR own; RECT found; bool any; } search = { MonitorFromWindow(m_Owner, MONITOR_DEFAULTTONEAREST), {}, false };
		EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, RECT*, LPARAM parameter) -> BOOL
		{
			Search& search = *reinterpret_cast<Search*>(parameter);
			MONITORINFO info = {};
			info.cbSize = sizeof(info);
			if (monitor == search.own || !GetMonitorInfoA(monitor, &info))
				return TRUE;
			search.found = info.rcWork;
			search.any = true;
			return FALSE;
		}, reinterpret_cast<LPARAM>(&search));
		const HMONITOR now = MonitorFromRect(&m_Settings.apart, MONITOR_DEFAULTTONULL);
		const bool there = now != nullptr && now != search.own;
		if (search.any && !there)
		{
			m_Settings.apart = search.found;
			InflateRect(&m_Settings.apart, -40, -40);
			m_Settings.maximized = true;
		}
		else if (search.any && m_Settings.dock == Dock::Apart)
			m_Settings.maximized = true;	// it was there already, but not over all of it
		else if (m_Settings.dock == Dock::Apart)
			return;		// there is no other screen
	}
	m_Settings.dock = dock;
	if (again)
		Create();
	else
		Place();
	Redraw();
	m_Host.SettingsChanged();
}

void BayWindow::SetCollapsed(bool collapsed)
{
	if (m_Settings.dock == Dock::Apart || collapsed == m_Settings.collapsed)
		return;
	m_Settings.collapsed = collapsed;
	Place();
	Redraw();
	m_Host.SettingsChanged();
}

void BayWindow::SetOpacity(int percent)
{
	m_Settings.opacity = std::max(30, std::min(100, percent));
	if (m_Window != nullptr)
		SetLayeredWindowAttributes(m_Window, 0, static_cast<BYTE>(255 * m_Settings.opacity / 100), LWA_ALPHA);
	m_Host.SettingsChanged();
}

void BayWindow::SetTop(bool top)
{
	if (top == m_Settings.top)
		return;
	m_Settings.top = top;
	Raise();
	m_Host.SettingsChanged();
}

void BayWindow::SetSounds(bool sounds)
{
	if (sounds == m_Settings.sounds)
		return;
	m_Settings.sounds = sounds;
	Play(Sound::Drop);		// this is what it is like
	m_Host.SettingsChanged();
}

// Only strips of paper in their holders make any.
void BayWindow::Play(Sound sound)
{
	if (m_Settings.sounds && m_Settings.look == Look::Paper)
		m_Host.Play(sound);
}

// The printer is heard once, also for several strips.
void BayWindow::Updated()
{
	const int printed = m_Host.Strips().At(Board()).printed;
	if (m_PrintedOn == Board() && printed != m_Printed && m_Settings.shown)
		Play(Sound::Print);
	m_PrintedOn = Board();
	m_Printed = printed;
	Redraw();
}

void BayWindow::SetWriting(bool writing)
{
	m_Writing = writing;
	Redraw();
}

// ---- drawing ---------------------------------------------------------------------------

const View& BayWindow::Layout()
{
	RECT client = {};
	if (m_Window != nullptr)
		GetClientRect(m_Window, &client);
	const Desk& desk = m_Host.Strips();
	FrameState state;
	state.position = m_Settings.position;
	state.size = m_Settings.size;
	state.look = m_Settings.look;
	state.selected = HasSelected();
	state.collapsed = m_Settings.collapsed;
	state.merged = IsMerged(Board(), client.right, m_Settings.size, m_Settings.columns);
	state.floating = m_Settings.dock != Dock::Apart;
	state.writing = m_Writing;
	state.qnh = m_Host.Qnh();
	m_View.desk = &desk;
	m_View.position = Board();
	m_View.size = m_Settings.size;
	m_View.look = m_Settings.look;
	m_View.frame = Surround(desk, client, state);
	m_View.scene = m_Settings.collapsed ? Scene() : Arrange(desk, Board(), m_View.frame.content, m_Settings.size, m_Scroll, m_Settings.folded, m_Settings.columns, m_Settings.look);
	m_View.selected = m_Host.Selected();
	m_View.bay = m_Settings.look == Look::Jersey ? m_Chosen : BayId::Hidden;
	m_View.hint = desk.At(Board()).strips.empty() ? m_Host.Hint() : std::string();
	return m_View;
}

void BayWindow::Paint(HDC target)
{
	RECT client;
	GetClientRect(m_Window, &client);
	if (client.right <= 0 || client.bottom <= 0)
		return;
	const Canvas canvas(target, client.right, client.bottom);
	m_Painter.Paint(canvas.DC(), client, Layout());
	canvas.Show();
}

void BayWindow::Done()
{
	Redraw();
	m_Host.StripsChanged();
}

// ---- input -----------------------------------------------------------------------------

POINT BayWindow::ToScreen(POINT point) const
{
	ClientToScreen(m_Window, &point);
	return point;
}

POINT BayWindow::Middle() const
{
	RECT area = {};
	GetWindowRect(m_Window, &area);
	return { (area.left + area.right) / 2 - 150, (area.top + area.bottom) / 2 - 150 };
}

void BayWindow::Hover(POINT point)
{
	const View& view = Layout();
	const StripArea* const strip = view.scene.StripAt(point);
	const std::string id = strip == nullptr ? std::string() : strip->id;
	const BoxId box = strip == nullptr ? BoxId::None : BoxAt(*strip, point);
	if (id == view.hover && box == view.hoverBox)
		return;
	m_View.hover = id;
	m_View.hoverBox = box;
	const Flight* const flight = box == BoxId::Type ? m_Host.Strips().Find(id) : nullptr;
	m_View.tip = box == BoxId::Callsign ? m_Host.RadioCallsign(id) : flight != nullptr ? m_Host.AircraftName(flight->type) : std::string();
	Redraw();
}

void BayWindow::AddPoint(POINT point)
{
	const StripArea* const strip = m_View.scene.Find(m_Id);
	if (strip == nullptr)
		return;
	const RECT inner = InnerOf(strip->area, MetricsOf(m_Settings.size, m_Settings.look));
	const float width = static_cast<float>(std::max(1L, inner.right - inner.left)), height = static_cast<float>(std::max(1L, inner.bottom - inner.top));
	const auto part = [](float value) { return std::max(0.0f, std::min(1.0f, value)); };
	m_View.stroke.push_back({ part((point.x - inner.left) / width), part((point.y - inner.top) / height) });
}

void BayWindow::Erase(POINT point)
{
	const StripArea* const strip = Layout().scene.StripAt(point);
	if (strip == nullptr)
		return;
	const float width = static_cast<float>(std::max(1L, strip->area.right - strip->area.left)), height = static_cast<float>(std::max(1L, strip->area.bottom - strip->area.top));
	const InkPoint at = { (point.x - strip->area.left) / width, (point.y - strip->area.top) / height };
	if (m_Host.Strips().EraseInk(Board(), strip->id, at, 9.0f / width, 11.0f / height))
		Redraw();
}

void BayWindow::Down(POINT point, Source source, bool menu)
{
	Abort();
	m_Picker.Close();
	m_View.tip.clear();
	const View& view = Layout();
	m_Source = source;
	m_Menu = menu;
	m_Start = m_Last = point;
	m_Mode = Mode::Pressed;
	m_Id.clear();
	m_Box = BoxId::None;
	m_Button = { 0, 0, 0, 0 };
	m_Bay = BayId::Hidden;
	m_Header = false;
	m_Item.id = BarId::None;

	if (const BarItem* const item = view.frame.ItemAt(point))
	{
		m_Item = *item;
		return;
	}
	const BayArea* const bay = view.scene.BayAt(point);
	if (bay == nullptr)
		return;
	m_Bay = bay->bay->id;
	m_Header = PtInRect(&bay->header, point) != FALSE;
	const StripArea* const strip = view.scene.StripAt(point);
	if (source == Source::Eraser)
	{
		m_Mode = Mode::Erase;
		Erase(point);
		return;
	}
	const bool holds = !menu && (source == Source::Touch || source == Source::Pen) && m_Window != nullptr;
	if (strip == nullptr)
	{
		if (holds)
			SetTimer(m_Window, kTimerHold, kHoldTime, nullptr);
		return;
	}
	m_Id = strip->id;
	m_Box = BoxAt(*strip, point);
	if (source != Source::Mouse && IsButton(m_Box))
		for (const BoxArea& box : strip->boxes)
			if (box.id == m_Box && PtInRect(&box.area, point))
				m_Button = box.area;
	m_Host.Strips().Look(Board(), m_Id);

	// With WRITE on, the pen and the mouse write, except where they take hold of the strip or press the button.
	const bool writes = m_Writing && (source == Source::Pen || source == Source::Mouse);
	if (writes && !menu && m_Box != BoxId::Callsign && m_Box != BoxId::Next)
	{
		m_Mode = Mode::Ink;
		m_View.inking = m_Id;
		m_View.stroke.clear();
		AddPoint(point);
	}
	else if (holds)
		SetTimer(m_Window, kTimerHold, kHoldTime, nullptr);
	Redraw();
}

void BayWindow::Track(POINT point)
{
	if (m_Mode == Mode::None)
	{
		Hover(point);
		return;
	}
	if (point.x == m_Last.x && point.y == m_Last.y)
		return;
	const POINT step = { point.x - m_Last.x, point.y - m_Last.y };
	m_Last = point;

	if (m_Mode == Mode::Pressed && !m_Menu)
	{
		const int slack = m_Source == Source::Mouse ? 4 : m_Source == Source::Pen ? 8 : 12;
		if (std::abs(point.x - m_Start.x) <= slack && std::abs(point.y - m_Start.y) <= slack)
			return;
		if (PtInRect(&m_Button, point))
			return;		// a tap that slid on a fine screen
		if (m_Window != nullptr)
			KillTimer(m_Window, kTimerHold);
		if (!m_Id.empty())
		{
			m_Mode = Mode::Drag;
			Play(Sound::Lift);
			m_View.dragged = m_Id;
			if (m_Window != nullptr)
				SetTimer(m_Window, kTimerDrag, 60, nullptr);
		}
		else if (m_Bay != BayId::Hidden)
			m_Mode = Mode::Scroll;
	}
	switch (m_Mode)
	{
	case Mode::Drag:
		m_View.offset = { point.x - m_Start.x, point.y - m_Start.y };
		m_View.target = TargetAt(Layout().scene, m_Host.Strips(), Board(), point, m_Id);
		Redraw();
		break;
	case Mode::Ink:
		AddPoint(point);
		Redraw();
		break;
	case Mode::Erase:
		Erase(point);
		break;
	case Mode::Scroll:
	{
		const BayArea* const bay = Layout().scene.FindBay(m_Bay);
		Scroll(m_Bay, bay != nullptr && bay->bay->fromBottom ? step.y : -step.y);
		break;
	}
	default:
		break;
	}
}

void BayWindow::Up(POINT point)
{
	Track(point);
	const Mode mode = m_Mode;
	const Target target = m_View.target;
	const Stroke stroke = m_View.stroke;
	const std::string id = m_Id;
	Abort();

	switch (mode)
	{
	case Mode::Drag:
		if (const BarItem* const item = Layout().frame.ItemAt(point))
		{
			if (item->id == BarId::Bin)
				m_Host.Strips().Perform(Board(), id, Action::Remove);
		}
		else if (target.valid)
			m_Host.Strips().Move(Board(), id, target.bay, target.before, target.group);
		Play(Sound::Drop);		// also when it goes back to where it was
		Done();
		return;
	case Mode::Ink:
	{
		// A dot is a tap, so the pen can press what a finger can.
		if (std::abs(point.x - m_Start.x) > 3 || std::abs(point.y - m_Start.y) > 3 || stroke.size() > 6)
		{
			m_Host.Strips().AddInk(Board(), id, stroke);
			Done();
		}
		else
			ClickBox(id, m_Box, point);
		return;
	}
	case Mode::Pressed:
		break;
	default:
		return;
	}

	if (m_Item.id != BarId::None)
	{
		const BarItem* const item = Layout().frame.ItemAt(point);
		if (item != nullptr && item->id == m_Item.id && item->value == m_Item.value)
		{
			if (m_Menu)
				OpenWindowMenu(ToScreen(point));
			else
				ClickBar(m_Item, point);
		}
	}
	else if (!id.empty())
	{
		if (m_Menu)
			OpenStripMenu(id, ToScreen(point));
		else
			ClickBox(id, m_Box, point);
	}
	else if (m_Bay != BayId::Hidden)
	{
		if (m_Menu)
			OpenBayMenu(m_Bay, ToScreen(point));
		else if (const BayArea* const pressed = m_Header ? Layout().scene.BayAt(point) : nullptr; pressed != nullptr && pressed->bay->id == m_Bay && PtInRect(&pressed->sort, point))
		{
			OpenSearch(ToScreen(point));
		}
		else if (pressed != nullptr && pressed->bay->id == m_Bay && PtInRect(&pressed->plan, point))
			OpenBayMenu(m_Bay, ToScreen(point));
		else if (m_Header && m_Settings.look == Look::Jersey && m_Settings.folded.count(m_Bay) == 0)
		{
			m_Chosen = m_Chosen == m_Bay ? BayId::Hidden : m_Bay;		// where new strips with information go
			Redraw();
		}
		else if (m_Header)
		{
			if (m_Settings.folded.erase(m_Bay) == 0)
				m_Settings.folded.insert(m_Bay);
			Redraw();
			m_Host.SettingsChanged();
		}
		else
		{
			// "3 MORE ABOVE"
			const BayArea* const bay = Layout().scene.BayAt(point);
			const int room = bay == nullptr ? 0 : bay->body.bottom - bay->body.top;
			if (bay != nullptr && bay->content > room && PtInRect(&bay->rail, point))
			{
				// The dark edge, towards the half that was clicked.
				Scroll(m_Bay, ((point.y < (bay->body.top + bay->body.bottom) / 2) == bay->bay->fromBottom ? 1 : -1) * room * 3 / 4);
				return;
			}
			if (bay != nullptr && bay->content > room && (point.y < bay->body.top + 24 || point.y > bay->body.bottom - 24))
				Scroll(m_Bay, ((point.y < bay->body.top + 24) == bay->bay->fromBottom ? 1 : -1) * room * 3 / 4);
		}
	}
}

void BayWindow::Abort()
{
	if (m_Window != nullptr)
	{
		KillTimer(m_Window, kTimerHold);
		KillTimer(m_Window, kTimerDrag);
	}
	const bool active = m_Mode != Mode::None;
	m_Mode = Mode::None;
	m_View.dragged.clear();
	m_View.offset = { 0, 0 };
	m_View.target = Target();
	m_View.inking.clear();
	m_View.stroke.clear();
	if (m_Mouse)
	{
		m_Mouse = false;
		ReleaseCapture();
	}
	if (active)
		Redraw();
}

// Towards the end of the bay for positive values.
void BayWindow::Scroll(BayId id, int pixels)
{
	for (const BayArea& bay : Layout().scene.bays)
	{
		if (bay.bay->id != id || bay.folded)
			continue;
		const int most = std::max<int>(0, bay.content + 8 - (bay.body.bottom - bay.body.top));
		const int scroll = std::max(0, std::min(most, bay.scroll + pixels));
		if (scroll == bay.scroll && m_Scroll[id] == scroll)
			return;
		m_Scroll[id] = scroll;
		Redraw();
		return;
	}
}

// ---- what a click does -----------------------------------------------------------------

void BayWindow::ClickBar(const BarItem& item, POINT point)
{
	const POINT screen = ToScreen({ point.x, m_View.frame.content.top });
	const POINT low = ToScreen({ point.x - 40, std::max(m_View.frame.content.top, m_View.frame.content.bottom - 260) });	// above the buttons of Jersey
	switch (item.id)
	{
	case BarId::Tab:
		if (m_Settings.collapsed)
			SetCollapsed(false);
		else
			SetPosition(static_cast<Position>(item.value), false);
		break;
	case BarId::BayCount:
		SetCollapsed(false);
		break;
	case BarId::Collapse:
		SetCollapsed(!m_Settings.collapsed);
		break;
	case BarId::Close:
		Show(false);
		break;
	case BarId::NewStrip:
		if (m_Settings.look == Look::Jersey && HasSelected())
			m_Host.OpenPlan(m_Host.Selected());
		else
			AskForStrip();
		break;
	case BarId::Qnh:
		for (const std::string& airport : m_Host.Strips().Airports())
			m_Host.Strips().NoteQnh(airport);
		Done();
		break;
	case BarId::Atis:
		OpenLetters("CURRENT ATIS", m_Host.Strips().Information(), low, [this](const std::string& letter)
		{
			m_Host.Strips().SetInformation(letter);
			Done();
		});
		break;
	case BarId::Info:
		AskForInfo(std::string(), Middle());
		break;
	case BarId::Recover:
		if (m_Host.Strips().Recover(Board()))
			Done();
		break;
	case BarId::Write:
		SetWriting(!m_Writing);
		break;
	case BarId::Menu:
	{
		RECT area;
		GetWindowRect(m_Window, &area);
		OpenWindowMenu({ area.right - 330, area.bottom - 420 });
		break;
	}
	case BarId::Title:
		OpenWindowMenu(screen);
		break;
	case BarId::Brightness:
		OpenBrightness(low);
		break;
	case BarId::Edit:
		if (HasSelected())
			OpenStripMenu(m_Host.Selected(), Middle());
		break;
	case BarId::Find:
		OpenFind(low);
		break;
	case BarId::Force:
		if (HasSelected())
			Do(m_Host.Selected(), Action::Assume);
		break;
	case BarId::Assign:
		OpenAssign(low);
		break;
	case BarId::Bin:
		if (HasSelected())
			Do(m_Host.Selected(), Action::Remove);
		break;
	case BarId::ShowBin:
		OpenBin(low);
		break;
	default:
		break;
	}
}

void BayWindow::ClickBox(const std::string& id, BoxId box, POINT point)
{
	Desk& desk = m_Host.Strips();
	const Strip* const strip = desk.FindStrip(Board(), id);
	if (strip == nullptr)
		return;
	const POINT screen = ToScreen({ point.x + 8, point.y + 12 });
	if (strip->info)
	{
		AskForInfo(id, screen);
		return;
	}
	if (box != BoxId::Next)
		m_Host.Select(id);
	if (const Action step = StepOf(desk, id, box); step != Action::None)
	{
		Do(id, step);
		return;
	}
	switch (box)
	{
	case BoxId::Next: Do(id, desk.Next(Board(), id)); break;
	case BoxId::Cleared: AskForLevel(id, screen); break;
	case BoxId::Cruise: AskForCruise(id, screen); break;
	case BoxId::Heading: AskForHeading(id, screen); break;
	case BoxId::Speed: AskForSpeed(id, screen); break;
	case BoxId::Squawk: AskForSquawk(id, screen); break;
	case BoxId::Runway: AskForRunway(id, screen); break;
	case BoxId::Note:
	case BoxId::Remarks: AskForNote(id, screen); break;
	case BoxId::Slot: AskForSlot(id, screen); break;
	case BoxId::Sid:
		if (m_Settings.look == Look::Jersey)
			AskForClearance(id, screen);
		break;
	case BoxId::Service: AskForService(id, screen); break;
	case BoxId::Release:
		if (const Flight* const flight = desk.Find(id); m_Settings.look != Look::Jersey || (flight != nullptr && !FillJersey(desk, Board(), *flight, box).text.empty()))
			AskForRelease(id, screen);
		break;
	case BoxId::Point: AskForPoint(id, screen); break;
	case BoxId::Atis:
	{
		// As for the QNH, one click once the pilot has the current one.
		const std::string now = desk.Information();
		if (now.empty() || now == desk.MarksOf(id).atis)
			AskForAtis(id, screen);
		else
		{
			desk.SetAtis(id, now);
			Done();
		}
		break;
	}
	case BoxId::Time: PressTime(id); break;
	case BoxId::Qnh:
	{
		// One click when it has been read back. Another one, to change it or take it away.
		const Flight* const flight = desk.Find(id);
		const std::string now = flight == nullptr ? std::string() : desk.QnhFor(Board(), *flight);
		if (now.empty() || now == desk.MarksOf(id).qnh)
			AskForQnh(id, screen);
		else
		{
			desk.SetQnh(id, now);
			Done();
		}
		break;
	}
	case BoxId::NextSector:
	case BoxId::Frequency:
		AskForController("HANDOFF " + id, screen, [this, id](const std::string& callsign)
		{
			Perform(id, Action::Handoff, callsign);
			Done();
		}, false);
		break;
	default: break;
	}
	Redraw();
}

// An action may put the strip into another bay, as a hand would.
void BayWindow::Perform(const std::string& id, Action action, const std::string& controller)
{
	Desk& desk = m_Host.Strips();
	const auto bay = [&] { const Strip* const strip = desk.FindStrip(Board(), id); return strip == nullptr ? BayId::Hidden : strip->bay; };
	const BayId before = bay();
	desk.Perform(Board(), id, action, controller);
	if (bay() != before)
		Play(Sound::Drop);
}

void BayWindow::Do(const std::string& id, Action action)
{
	Desk& desk = m_Host.Strips();
	const Flight* const flight = desk.Find(id);
	if (action == Action::None)
		return;
	if (flight == nullptr || (action != Action::Handoff && action != Action::ToRadar))
	{
		Perform(id, action);
		Done();
		return;
	}

	const std::vector<OnlineController> controllers = m_Host.Controllers();
	const bool online = std::any_of(controllers.begin(), controllers.end(), [&](const OnlineController& controller) { return controller.callsign == flight->nextController; });
	if (online || action == Action::ToRadar)
	{
		Perform(id, action, online ? flight->nextController : std::string());
		Done();
		return;
	}
	AskForController("HANDOFF " + id, Middle(), [this, id](const std::string& callsign)
	{
		if (callsign == "release")
			Perform(id, Action::Release);
		else
			Perform(id, Action::Handoff, callsign);
		Done();
	}, true);
}

void BayWindow::Ask(POINT screen, const PickerContent& content, const Picker::Chosen& chosen)
{
	m_Picker.Open(m_Window, screen, m_Settings.size == Size::Small ? Size::Medium : m_Settings.size, m_Settings.look, content, chosen);
}

void BayWindow::AskForLevel(const std::string& id, POINT screen)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	if (flight == nullptr)
		return;
	const Position role = m_Host.Strips().RoleFor(Board(), id);
	const int most = Board() == Position::All ? 40000 : 28000;	// all the way up
	const int transition = m_Host.Strips().Transition();
	PickerContent content;
	content.title = "LEVEL " + id;
	content.typed = true;
	content.label = "80, A40, ILS";
	content.columns = 6;
	if (role != Position::Area)
	{
		AddHeading(content, "APPROACH");
		Add(content, "ILS", "ILS", flight->cleared == kClearedIls);
		Add(content, "RNP", "RNP", flight->cleared == kClearedRnp);
		Add(content, "VOR", "VOR", flight->cleared == kClearedVor);
		Add(content, "NDB", "NDB", flight->cleared == kClearedNdb);
		Add(content, "VIS", "VIS", flight->cleared == kClearedVisual);
	}
	else
		AddHeading(content, "");
	Add(content, "NONE", "0", flight->cleared == 0);
	const auto add = [&](int feet) { Add(content, LevelText(feet, transition), LevelText(feet, transition), flight->cleared == feet); };
	if (role != Position::Area)
	{
		AddHeading(content, "ALTITUDE");
		for (int feet = 1500; feet <= transition; feet += feet < 4000 ? 500 : 1000)
			add(feet);
		AddHeading(content, "FLIGHT LEVEL");
		for (int feet = (transition / 1000 + 1) * 1000; feet <= 20000; feet += 1000)
			add(feet);
		for (int feet = 22000; feet <= most; feet += 2000)
			add(feet);
	}
	else
	{
		// From where an approach begins, for who works that as well.
		AddHeading(content, "ALTITUDE");
		bool altitudes = true;
		for (int feet = 2000; feet <= 41000; feet += feet < 4000 ? 500 : 1000)
		{
			if (altitudes && feet > transition)
			{
				AddHeading(content, "FLIGHT LEVEL");
				altitudes = false;
			}
			add(feet);
		}
		for (const int feet : kHighest)
			add(feet);
	}
	Ask(screen, content, [this, id, transition](const std::string& value)
	{
		int feet = 0;
		if (!ParseLevel(value, transition, feet))
			return;
		m_Host.Strips().SetLevel(id, feet);
		Done();
	});
}

void BayWindow::AskForCruise(const std::string& id, POINT screen)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	if (flight == nullptr)
		return;
	PickerContent content;
	content.title = "REQUESTED LEVEL " + id;
	content.typed = true;
	content.label = "350";
	content.columns = 6;
	const auto add = [&](int feet)
	{
		char text[8];
		std::snprintf(text, sizeof(text), "%03d", feet / 100);
		Add(content, text, text, flight->cruise == feet);
	};
	for (int feet = 4000; feet <= 41000; feet += 1000)
		add(feet);
	for (const int feet : kHighest)
		add(feet);
	Add(content, "AS FILED", "0");
	const int transition = m_Host.Strips().Transition();
	Ask(screen, content, [this, id, transition](const std::string& value)
	{
		int feet = 0;
		if (!ParseLevel(value, transition, feet) || IsApproach(feet))
			return;
		m_Host.Strips().SetCruise(id, feet);
		Done();
	});
}

void BayWindow::AskForHeading(const std::string& id, POINT screen)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	AskForHeading(id, screen, flight != nullptr && flight->heading % 10 == 5);
}

void BayWindow::AskForHeading(const std::string& id, POINT screen, bool fives)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	if (flight == nullptr)
		return;
	PickerContent content;
	content.title = "HEADING " + id;
	content.typed = true;
	content.label = "250, or a point";
	const bool toggles = m_Host.Strips().TogglesHeadings();
	content.columns = toggles ? 9 : 12;
	if (toggles)
	{
		Add(content, "xx0", "toggle:0", !fives);
		Add(content, "xx5", "toggle:5", fives);
		AddHeading(content, "");
	}
	for (int degrees = toggles && !fives ? 10 : 5; degrees <= 360; degrees += toggles ? 10 : 5)
	{
		char text[8];
		std::snprintf(text, sizeof(text), "%03d", degrees);
		Add(content, text, text, flight->heading == degrees);
	}
	AddHeading(content, "DIRECT TO");
	for (std::size_t i = 0; i < flight->fixes.size() && i < 27; ++i)
		Add(content, flight->fixes[i], flight->fixes[i], flight->direct == flight->fixes[i]);
	Add(content, "NONE", "0", flight->heading == 0 && flight->direct.empty());
	Ask(screen, content, [this, id, screen](const std::string& value)
	{
		if (StartsWith(value, "toggle:"))
		{
			AskForHeading(id, screen, value == "toggle:5");
			return;
		}
		std::string text;
		for (const char c : value)
			if (c != ' ')
				text += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		const int degrees = IsNumber(text) && text.size() <= 3 ? std::atoi(text.c_str()) : -1;
		if (text.empty() || degrees > 360 || (degrees < 0 && (text.size() < 2 || text.size() > 5)))
			return;
		Desk& desk = m_Host.Strips();
		if (degrees < 0)
			desk.SetDirect(id, text);
		else
		{
			desk.SetHeading(id, degrees);
			if (degrees == 0)
				desk.SetDirect(id, std::string());
		}
		Done();
	});
}

void BayWindow::AskForSpeed(const std::string& id, POINT screen)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	AskForSpeed(id, screen, flight != nullptr && flight->mach > 0);
}

void BayWindow::AskForSpeed(const std::string& id, POINT screen, bool mach)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	if (flight == nullptr)
		return;
	PickerContent content;
	content.title = "SPEED " + id;
	content.typed = true;
	content.label = mach ? "78" : "220, or M78";
	content.columns = 6;
	Add(content, "KNOTS", "toggle:knots", !mach);
	Add(content, "MACH", "toggle:mach", mach);
	AddHeading(content, "");
	const bool area = m_Host.Strips().RoleFor(Board(), id) == Position::Area;
	const int from = area ? 160 : 150, to = area || Board() == Position::All ? 350 : 300;
	for (int knots = from; !mach && knots <= to; knots += 10)
		Add(content, std::to_string(knots), std::to_string(knots), flight->speed == knots);
	for (int hundredths = 70; mach && hundredths <= 92; ++hundredths)
		Add(content, MachText(hundredths), MachText(hundredths), flight->mach == hundredths);
	Add(content, "NONE", "0", flight->speed == 0 && flight->mach == 0);
	Ask(screen, content, [this, id, screen, mach](const std::string& value)
	{
		if (StartsWith(value, "toggle:"))
		{
			AskForSpeed(id, screen, value == "toggle:mach");
			return;
		}
		int hundredths = 0;
		if (ParseMach(value, mach, hundredths))
		{
			m_Host.Strips().SetMach(id, hundredths);
			Done();
			return;
		}
		if (mach && value != "0")
			return;
		if (!IsNumber(value) || value.size() > 3)
			return;
		m_Host.Strips().SetSpeed(id, std::atoi(value.c_str()));
		Done();
	});
}

void BayWindow::AskForSquawk(const std::string& id, POINT screen)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	if (flight == nullptr)
		return;
	PickerContent content;
	content.title = "SQUAWK " + id;
	content.typed = true;
	content.keys = m_Settings.size == Size::Large;
	content.text = flight->squawk;
	content.label = "4601";
	content.columns = 2;
	for (const char* code : { "7000", "2000", "2200", "7010" })
		Add(content, code, code, flight->squawk == code);
	Ask(screen, content, [this, id](const std::string& value)
	{
		if (value.size() != 4 || value.find_first_not_of("01234567") != std::string::npos)
			return;
		m_Host.Strips().SetSquawk(id, value);
		Done();
	});
}

void BayWindow::AskForQnh(const std::string& id, POINT screen)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	if (flight == nullptr)
		return;
	const std::string given = m_Host.Strips().MarksOf(id).qnh, now = m_Host.Strips().QnhFor(Board(), *flight);
	PickerContent content;
	content.title = "QNH " + id;
	content.typed = true;
	content.keys = m_Settings.size == Size::Large;
	content.label = "1013";
	content.columns = 2;
	if (!now.empty())
		Add(content, now, now, given == now);
	Add(content, "CLEAR", "");
	Ask(screen, content, [this, id](const std::string& value)
	{
		const std::string qnh = QnhOf(value);
		if (qnh.empty() && !value.empty())
			return;
		m_Host.Strips().SetQnh(id, qnh);
		Done();
	});
}

void BayWindow::AskForRunway(const std::string& id, POINT screen)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	if (flight == nullptr)
		return;
	PickerContent content;
	content.title = "RUNWAY " + id;
	content.columns = 2;
	content.typed = true;
	content.label = "23R";
	const std::string now = m_Host.Strips().RunwayOf(Board(), *flight);
	for (const std::string& name : m_Host.Strips().RunwayNames())
		Add(content, name, name, name == now);
	Add(content, "AS FILED", "-");
	Ask(screen, content, [this, id](const std::string& value)
	{
		std::string text;
		for (const char c : value)
			text += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		if (text.empty() || text.size() > 8)
			return;
		m_Host.Strips().SetRunway(id, text == "-" ? std::string() : text);
		Done();
	});
}

void BayWindow::AskForNote(const std::string& id, POINT screen)
{
	PickerContent content;
	content.title = "NOTE " + id;
	content.typed = true;
	content.keys = m_Settings.size == Size::Large;
	content.text = m_Host.Strips().MarksOf(id).note;
	content.label = "Note";
	content.columns = 3;
	Add(content, "CLEAR", "");
	Ask(screen, content, [this, id](const std::string& value)
	{
		m_Host.Strips().SetNote(id, value);
		Done();
	});
}

void BayWindow::AskForService(const std::string& id, POINT screen)
{
	const std::string& now = m_Host.Strips().MarksOf(id).service;
	PickerContent content;
	content.title = "FIS " + id;
	content.columns = 1;
	for (const Service& service : kServices)
		Add(content, std::string(service.code) + "  " + service.name, service.code, now == service.code);
	Add(content, "None", "", now.empty());
	Ask(screen, content, [this, id](const std::string& value)
	{
		m_Host.Strips().SetService(id, value);
		Done();
	});
}

// The releases that there are, with what can be done about each, and whom another can be requested from.
void BayWindow::AskForRelease(const std::string& id, POINT screen)
{
	if (m_Host.Strips().FindStrip(Board(), id) == nullptr)
		return;
	ReleaseBook& book = m_Host.Releases();
	PickerContent content;
	content.title = "RELEASE " + id;
	content.columns = 2;
	const std::string problem = book.Problem();
	if (!problem.empty())
		AddHeading(content, problem);
	for (const ReleaseRequest& request : book.Of(id))
	{
		typedef ReleaseRequest::State State;
		const bool approved = request.state == State::Approved;
		const std::string number = std::to_string(request.id);
		AddHeading(content, (book.IsMine(request.to) ? "FOR " + book.NameOf(request.from) : book.NameOf(request.to)) + "  "
			+ (request.state == State::Rejected ? "REJECTED" : book.HasEnded(request) ? "ENDED" : request.state == State::Acknowledged ? "ACKNOWLEDGED" : !approved ? "REQUESTED"
				: std::string("RELEASED") + (book.IsLater(request) ? " FROM " + ReleaseBook::Shortly(request.validFrom) : "") + (request.validUntil == 0 ? "" : " UNTIL " + ReleaseBook::Shortly(request.validUntil))));
		for (const std::string& line : LinesOf(request.remarks))
			AddHeading(content, line);
		const bool open = request.state == State::Asked || request.state == State::Acknowledged;
		if (book.IsMine(request.to) && open)
		{
			Add(content, "Approve", "approve:" + number);
			content.choices.back().style = Choice::Style::Accent;
			Add(content, "With remarks", "with:" + number);
			Add(content, "From a time", "later:" + number);
			Add(content, "Reject", "reject:" + number);
			if (request.state == State::Asked)
				Add(content, "Acknowledge", "acknowledge:" + number);
		}
		if (book.IsMine(request.from) && request.state != State::Rejected)
			Add(content, open ? "Cancel request" : "Cancel release", "cancel:" + number);
	}
	const std::vector<Station> targets = book.Targets(id);
	if (!targets.empty())
		AddHeading(content, "REQUEST FROM");
	for (const Station& target : targets)
		Add(content, target.callsign, "ask:" + target.callsign);
	if (m_Settings.look == Look::Jersey)
	{
		// For a release by voice. One through the UK Controller Plugin goes before it.
		const Released now = m_Host.Strips().MarksOf(id).release;
		AddHeading(content, "SHOW AS");
		Add(content, "Not asked", "show:0", now == Released::No);
		Add(content, "Requested", "show:1", now == Released::Asked);
		Add(content, "Released", "show:2", now == Released::Yes);
	}
	if (content.choices.empty())
		AddHeading(content, "Nobody online to ask");
	Ask(screen, content, [this, id, screen](const std::string& value)
	{
		const std::size_t colon = value.find(':');
		if (colon == std::string::npos)
			return;
		const std::string what = value.substr(0, colon), rest = value.substr(colon + 1);
		const int number = std::atoi(rest.c_str());
		if (what == "approve")
			AskForValidity(number, 0, std::string(), screen);
		else if (what == "with" || what == "reject")
			AskForRemarks(number, what == "with", screen);
		else if (what == "later")
			AskForDelay(number, screen);
		else
		{
			if (what == "show")
				m_Host.Strips().SetReleased(id, static_cast<Released>(number));
			else if (what == "ask")
				m_Host.Releases().Request(id, rest);
			else if (what == "cancel")
				m_Host.Releases().Cancel(number);
			else if (what == "acknowledge")
				m_Host.Releases().Acknowledge(number);
			Done();
		}
	});
}

void BayWindow::AskForRemarks(int request, bool approve, POINT screen)
{
	PickerContent content;
	content.title = approve ? "RELEASE WITH" : "REJECT";
	content.typed = true;
	content.keys = m_Settings.size == Size::Large;
	content.label = approve ? "HDG 230 A060" : "Why, or nothing";
	content.columns = 1;
	Ask(screen, content, [this, request, approve, screen](const std::string& value)
	{
		if (approve)
		{
			AskForValidity(request, 0, value, screen);
			return;
		}
		m_Host.Releases().Reject(request, value);
		Done();
	});
}

// The UK Controller Plugin takes up to ten minutes as well.
void BayWindow::AskForDelay(int request, POINT screen)
{
	PickerContent content;
	content.title = "RELEASED IN";
	content.columns = 5;
	for (int minutes = 1; minutes <= 10; ++minutes)
		Add(content, std::to_string(minutes) + " min", std::to_string(minutes * 60));
	Ask(screen, content, [this, request, screen](const std::string& value) { AskForValidity(request, std::atoi(value.c_str()), std::string(), screen); });
}

void BayWindow::AskForValidity(int request, int delay, const std::string& remarks, POINT screen)
{
	PickerContent content;
	content.title = "VALID FOR";
	content.columns = 4;
	for (const int seconds : { 60, 90, 120, 180, 240, 300, 600 })
		Add(content, seconds == 90 ? "90 sec" : std::to_string(seconds / 60) + " min", std::to_string(seconds));
	Add(content, "No limit", "0");
	Ask(screen, content, [this, request, delay, remarks](const std::string& value)
	{
		m_Host.Releases().Approve(request, delay, std::atoi(value.c_str()), remarks);
		Done();
	});
}

void BayWindow::AskForStrip()
{
	PickerContent content;
	content.title = std::string("NEW STRIP - ") + NameOf(Board());
	content.typed = true;
	content.keys = m_Settings.size == Size::Large;
	content.label = "GABCD PA28 circuits";
	content.columns = 1;
	AddHeading(content, "Callsign, type and what you like to add. Enter to finish");
	Ask(Middle(), content, [this](const std::string& value)
	{
		if (m_Host.Strips().Write(Board(), value))
			Done();
	});
}

void BayWindow::AskForInfo(const std::string& id, POINT screen)
{
	const Strip* const strip = id.empty() ? nullptr : m_Host.Strips().FindStrip(Board(), id);
	PickerContent content;
	content.title = strip == nullptr ? "INFORMATION STRIP" : "CHANGE STRIP";
	content.typed = true;
	content.keys = m_Settings.size == Size::Large;
	content.text = strip == nullptr ? std::string() : strip->text;
	content.label = "WIP TWY J";
	content.columns = 2;
	if (strip != nullptr)
	{
		AddHeading(content, "COLOUR");
		for (int i = 0; i < 4; ++i)
			Add(content, kColours[i], std::string("colour:") + std::to_string(i), static_cast<int>(strip->colour) == i);
		AddHeading(content, "TEXT");
	}
	for (int i = 0; i < static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0])); ++i)
		Add(content, kPresets[i].text, "preset:" + std::to_string(i));
	if (strip != nullptr)
	{
		AddHeading(content, "");
		Add(content, "REMOVE", "remove");
	}
	Ask(screen, content, [this, id](const std::string& value)
	{
		Desk& desk = m_Host.Strips();
		const Strip* const old = id.empty() ? nullptr : desk.FindStrip(Board(), id);
		std::string text = value;
		InfoColour colour = old == nullptr ? InfoColour::Yellow : old->colour;
		if (StartsWith(value, "preset:"))
		{
			const Preset& preset = kPresets[std::atoi(value.c_str() + 7)];
			text = preset.text;
			colour = preset.colour;
		}
		else if (StartsWith(value, "colour:") && old != nullptr)
		{
			text = old->text;
			colour = static_cast<InfoColour>(std::atoi(value.c_str() + 7));
		}
		else if (value == "remove" && old != nullptr)
		{
			desk.Perform(Board(), id, Action::Remove);
			Done();
			return;
		}
		if (old != nullptr)
			desk.SetInfo(Board(), id, text, colour);
		else
			desk.AddInfo(Board(), m_Settings.look == Look::Jersey && FindBay(Board(), m_Chosen) != nullptr ? m_Chosen : InfoBay(Board()), text, colour);
		Done();
	});
}

void BayWindow::AskForController(const std::string& title, POINT screen, const Picker::Chosen& chosen, bool release)
{
	PickerContent content;
	content.title = title;
	content.typed = true;
	content.filter = true;
	content.label = "Who";
	content.columns = 2;
	for (const OnlineController& controller : m_Host.Controllers())
		Add(content, controller.callsign + "  " + controller.frequency, controller.callsign);
	if (content.choices.empty())
		AddHeading(content, "Nobody else is online");
	if (release)
	{
		AddHeading(content, "");
		Add(content, "RELEASE", "release");
	}
	Ask(screen, content, [this, chosen](const std::string& value)
	{
		// Only who is there, not any text that was typed.
		const std::vector<OnlineController> online = m_Host.Controllers();
		if (value == "release" || std::any_of(online.begin(), online.end(), [&](const OnlineController& controller) { return controller.callsign == value; }))
			chosen(value);
	});
}

void BayWindow::AskForPoint(const std::string& id, POINT screen)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	if (flight == nullptr)
		return;
	PickerContent content;
	content.title = "HOLDING POINT " + id;
	content.typed = true;
	content.keys = m_Settings.size == Size::Large;
	content.text = m_Host.Strips().MarksOf(id).point;
	content.label = "A1";
	content.columns = 2;
	Add(content, "CLEAR", "");
	Ask(screen, content, [this, id](const std::string& value)
	{
		if (value.size() > 8)
			return;
		m_Host.Strips().SetPoint(id, value);
		Done();
	});
}

void BayWindow::AskForAtis(const std::string& id, POINT screen)
{
	OpenLetters("ATIS " + id, m_Host.Strips().MarksOf(id).atis, screen, [this, id](const std::string& value)
	{
		m_Host.Strips().SetAtis(id, value);
		Done();
	});
}

void BayWindow::OpenLetters(const std::string& title, const std::string& now, POINT screen, const Picker::Chosen& chosen)
{
	PickerContent content;
	content.title = title;
	content.columns = 7;
	for (char letter = 'A'; letter <= 'Z'; ++letter)
		Add(content, std::string(1, letter), std::string(1, letter), now == std::string(1, letter));
	Add(content, "-", "");
	Ask(screen, content, chosen);
}

// EuroScope does not know the slots, so they are typed.
void BayWindow::AskForSlot(const std::string& id, POINT screen)
{
	const std::string now = m_Host.Strips().MarksOf(id).slot;
	PickerContent content;
	content.title = "CTOT " + id;
	content.typed = true;
	content.keys = m_Settings.size == Size::Large;
	content.text = now;
	content.label = "1235";
	content.columns = 2;
	Add(content, "TO COME", "due", m_Host.Strips().MarksOf(id).slotDue);
	Add(content, "CLEAR", "");
	Ask(screen, content, [this, id, now](const std::string& value)
	{
		if (value == "due" || value.empty())
			m_Host.Strips().SetSlot(id, value.empty() ? value : now, !value.empty());
		else if (value.size() == 4 && IsNumber(value) && value < "2400" && value[2] < '6')
			m_Host.Strips().SetSlot(id, value, false);
		else
			return;
		Done();
	});
}

// When the release calls for something other than the SID, such as the runway heading or a left turn onto 180.
void BayWindow::AskForClearance(const std::string& id, POINT screen)
{
	const Flight* const flight = m_Host.Strips().Find(id);
	if (flight == nullptr)
		return;
	const std::string& now = m_Host.Strips().MarksOf(id).instead;
	PickerContent content;
	content.title = "CLEARANCE " + id;
	content.typed = true;
	content.keys = m_Settings.size == Size::Large;
	content.text = now;
	content.label = "RH, L180, R360";
	content.columns = 2;
	Add(content, flight->sid.empty() ? "NONE" : "SID " + flight->sid, "", now.empty());
	for (const char* const turn : { "RH", "L180", "R360" })
		Add(content, turn, turn, now == turn);
	Ask(screen, content, [this, id](const std::string& value)
	{
		if (value.size() > 8)
			return;
		m_Host.Strips().SetInstead(id, value);
		Done();
	});
}

// ATD or ATA. Only near the runway, where it cannot be a slip that takes a strip off the ground.
void BayWindow::PressTime(const std::string& id)
{
	Desk& desk = m_Host.Strips();
	const Position board = Board();
	const Flight* const flight = desk.Find(id);
	const Strip* const strip = desk.FindStrip(board, id);
	if (flight == nullptr || strip == nullptr)
		return;
	const Marks& marks = desk.MarksOf(id);
	const Kind kind = desk.KindOf(board, *flight);
	const bool back = kind == Kind::Arrival || marks.flown;
	if (back && marks.landedAt.empty() && kind != Kind::Departure && (strip->bay == BayId::Runway || strip->bay == BayId::TaxiIn || strip->bay == BayId::Vacated))
		desk.SetLanded(id);
	else if (!back && marks.airborneAt.empty() && strip->bay == BayId::Runway)
		desk.Perform(board, id, Action::Airborne);
	else
		return;
	Done();
}

bool BayWindow::HasSelected()
{
	const std::string id = m_Host.Selected();
	const Strip* const strip = id.empty() ? nullptr : m_Host.Strips().FindStrip(Board(), id);
	return strip != nullptr && strip->bay != BayId::Hidden;
}

// ---- menus -----------------------------------------------------------------------------

void BayWindow::OpenStripMenu(const std::string& id, POINT screen)
{
	Desk& desk = m_Host.Strips();
	const Position position = Board();
	const Strip* const strip = desk.FindStrip(position, id);
	if (strip == nullptr)
		return;
	const Flight* const flight = desk.Find(id);
	PickerContent content;
	content.columns = 3;
	content.title = strip->info ? strip->text : id;
	if (flight != nullptr)
	{
		content.title += "  " + flight->type;
		const Action next = desk.Next(position, id);
		if (next != Action::None)
		{
			Add(content, MenuText(next), "do:" + std::to_string(static_cast<int>(next)));
			content.choices.back().style = Choice::Style::Accent;
		}
		for (const Action action : desk.Actions(position, id))
			Add(content, MenuText(action), "do:" + std::to_string(static_cast<int>(action)));
		AddHeading(content, flight->origin + " " + flight->route + " " + flight->destination);
		Add(content, "Level", "level");
		Add(content, "Requested level", "cruise");
		Add(content, "Heading / direct", "heading");
		Add(content, "Speed", "speed");
		Add(content, "Squawk", "squawk");
		Add(content, "Runway", "runway");
		Add(content, "Note", "note");
		if (m_Settings.look == Look::Jersey)
		{
			Add(content, "Holding point", "point");
			Add(content, "ATIS", "atis");
			Add(content, "Instead of SID", "instead");
			Add(content, "CTOT", "slot");
			Add(content, "Flight plan", "plan");
		}
		if (HasBox(CellsOf(desk.RoleFor(position, id), desk.KindOf(position, *flight)), BoxId::Service))
			Add(content, "FIS", "service");
		if (HasBox(CellsOf(desk.RoleFor(position, id), desk.KindOf(position, *flight)), BoxId::Qnh))
			Add(content, "QNH", "qnh");
		if (m_Settings.look == Look::Jersey ? desk.MayRelease(position, id) : m_Settings.look == Look::Digital && desk.HasReleaseBox(position, id))
			Add(content, "Release", "release");
		Add(content, "Pass strip to", "pass");
		AddHeading(content, "STRIP");
	}
	else
	{
		Add(content, "Change", "info");
		Add(content, "Remove", "do:" + std::to_string(static_cast<int>(Action::Remove)));
	}
	Add(content, strip->cocked ? "Straighten" : "Cock out", "cock");
	if (!strip->ink.empty())
		Add(content, "Erase writing", "erase");
	AddHeading(content, "MOVE TO");
	for (const Bay& bay : BaysOf(position))
		Add(content, bay.title, "bay:" + std::to_string(static_cast<int>(bay.id)), strip->bay == bay.id);

	Ask(screen, content, [this, id, position, screen](const std::string& value)
	{
		Desk& strips = m_Host.Strips();
		if (StartsWith(value, "do:"))
		{
			Do(id, static_cast<Action>(std::atoi(value.c_str() + 3)));
			return;
		}
		if (StartsWith(value, "bay:"))
		{
			strips.Move(position, id, static_cast<BayId>(std::atoi(value.c_str() + 4)), std::string());
			Play(Sound::Drop);
		}
		else if (value == "cock")
			strips.Cock(position, id);
		else if (value == "erase")
			strips.ClearInk(position, id);
		else if (value == "level")
			AskForLevel(id, screen);
		else if (value == "cruise")
			AskForCruise(id, screen);
		else if (value == "heading")
			AskForHeading(id, screen);
		else if (value == "speed")
			AskForSpeed(id, screen);
		else if (value == "squawk")
			AskForSquawk(id, screen);
		else if (value == "runway")
			AskForRunway(id, screen);
		else if (value == "note")
			AskForNote(id, screen);
		else if (value == "point")
			AskForPoint(id, screen);
		else if (value == "atis")
			AskForAtis(id, screen);
		else if (value == "instead")
			AskForClearance(id, screen);
		else if (value == "slot")
			AskForSlot(id, screen);
		else if (value == "plan")
			m_Host.OpenPlan(id);
		else if (value == "service")
			AskForService(id, screen);
		else if (value == "release")
			AskForRelease(id, screen);
		else if (value == "info")
			AskForInfo(id, screen);
		else if (value == "qnh")
			AskForQnh(id, screen);
		else if (value == "pass")
			AskForController("PASS STRIP " + id, screen, [this, id](const std::string& callsign) { m_Host.Pass(id, callsign); }, false);
		Done();
	});
}

void BayWindow::OpenBayMenu(BayId id, POINT screen)
{
	const BayArea* const bay = Layout().scene.FindBay(id);
	if (bay == nullptr)
		return;
	PickerContent content;
	content.title = bay->bay->title;
	content.columns = 2;
	const bool jersey = m_Settings.look == Look::Jersey;
	if (jersey && HasSelected())
		Add(content, "Plan of " + m_Host.Selected(), "plan");
	if (jersey)
	{
		Add(content, "Find a plan", "search");
		Add(content, "Sort again", "sort");
	}
	Add(content, "New strip", "strip");
	Add(content, "Information strip", "info");
	Add(content, m_Settings.folded.count(id) != 0 ? "Unfold bay" : "Fold bay", "fold");
	Add(content, "Window menu", "menu");
	Ask(screen, content, [this, id, screen](const std::string& value)
	{
		if (value == "strip")
			AskForStrip();
		else if (value == "plan")
			m_Host.OpenPlan(m_Host.Selected());
		else if (value == "search")
			OpenSearch(screen);
		else if (value == "sort")
		{
			if (const BayArea* const area = Layout().scene.FindBay(id))
				m_Host.Strips().Resort(Board(), *area->bay);
			Done();
		}
		else if (value == "info")
			AskForInfo(std::string(), screen);
		else if (value == "menu")
			OpenWindowMenu(screen);
		else if (value == "fold")
		{
			if (m_Settings.folded.erase(id) == 0)
				m_Settings.folded.insert(id);
			Redraw();
			m_Host.SettingsChanged();
		}
	});
}

void BayWindow::OpenFind(POINT screen)
{
	PickerContent content;
	content.title = "FIND";
	content.typed = true;
	content.filter = true;
	content.keys = m_Settings.size == Size::Large;
	content.label = "Callsign";
	content.columns = 4;
	for (const auto& entry : m_Host.Strips().At(Board()).strips)
		if (!entry.second.info && entry.second.bay != BayId::Hidden)
			Add(content, entry.first, entry.first);
	Ask(screen, content, [this](const std::string& id)
	{
		const Strip* const strip = m_Host.Strips().FindStrip(Board(), id);
		if (strip == nullptr || strip->bay == BayId::Hidden)
			return;
		m_Host.Select(id);
		for (const BayArea& bay : Layout().scene.bays)
		{
			if (bay.bay->id != strip->bay && std::find(bay.bay->parts.begin(), bay.bay->parts.end(), strip->bay) == bay.bay->parts.end())
				continue;
			const BayId found = bay.bay->id;
			const std::vector<std::string> strips = m_Host.Strips().StripsIn(Board(), *bay.bay);
			const Metrics& metrics = MetricsOf(m_Settings.size, m_Settings.look);
			if (m_Settings.folded.erase(found) != 0)
				m_Host.SettingsChanged();
			// Arrange does not let it go further than there are strips.
			m_Scroll[found] = static_cast<int>(std::find(strips.begin(), strips.end(), id) - strips.begin()) * (metrics.strip + metrics.gap);
			break;
		}
		Done();
	});
}

// The two arrows: a flight plan for which there is no strip here yet. 
void BayWindow::OpenSearch(POINT screen)
{
	PickerContent content;
	content.title = "FIND A FLIGHT PLAN";
	content.typed = true;
	content.filter = true;
	content.keys = m_Settings.size == Size::Large;
	content.label = "Callsign or airport";
	content.columns = 2;
	for (const Unlisted& plan : m_Host.WithoutStrip(Board()))
		Add(content, plan.callsign + "  " + plan.from + "-" + plan.to, plan.callsign);
	if (content.choices.empty())
		AddHeading(content, "Every flight plan has a strip here");
	Ask(screen, content, [this](const std::string& typed)
	{
		std::string id = typed;
		std::transform(id.begin(), id.end(), id.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
		const std::vector<Unlisted> plans = m_Host.WithoutStrip(Board());
		if (std::none_of(plans.begin(), plans.end(), [&](const Unlisted& plan) { return plan.callsign == id; }))
			return;
		m_Host.Strips().Bring(Board(), id);
		m_Host.Select(id);
		Done();
	});
}

void BayWindow::OpenBin(POINT screen)
{
	PickerContent content;
	content.title = "BIN";
	content.columns = 3;
	const std::vector<std::string>& bin = m_Host.Strips().At(Board()).bin;
	for (auto id = bin.rbegin(); id != bin.rend(); ++id)
		Add(content, *id, *id);
	if (bin.empty())
		AddHeading(content, "There are no strips in it");
	Ask(screen, content, [this](const std::string& id)
	{
		if (m_Host.Strips().Recover(Board(), id))
			Done();
	});
}

void BayWindow::OpenAssign(POINT screen)
{
	PickerContent content;
	content.title = "Assign CJS";
	content.columns = 4;
	for (const Position position : PositionsIn(m_Settings.look))
		Add(content, TabOf(BoardFor(position, m_Settings.look)), std::to_string(static_cast<int>(position)), !m_Settings.automatic && m_Settings.position == position);
	Add(content, "AS LOGIN", "login", m_Settings.automatic);
	Ask(screen, content, [this](const std::string& value)
	{
		if (value == "login")
			SetPosition(m_Settings.position, true);
		else
			SetPosition(static_cast<Position>(std::atoi(value.c_str())), false);
	});
}

// The nearest there is to it here.
void BayWindow::OpenBrightness(POINT screen)
{
	PickerContent content;
	content.title = "OPACITY";
	content.columns = 4;
	for (const int percent : { 100, 90, 80, 65 })
		Add(content, std::to_string(percent) + "%", std::to_string(percent), m_Settings.opacity == percent);
	Ask(screen, content, [this](const std::string& value) { SetOpacity(std::atoi(value.c_str())); });
}

void BayWindow::OpenWindowMenu(POINT screen)
{
	PickerContent content;
	content.title = "STRIP BAYS";
	content.columns = 4;
	AddHeading(content, "POSITION");
	for (const Position position : PositionsIn(m_Settings.look))
		Add(content, TabOf(position), "position:" + std::to_string(static_cast<int>(position)), !m_Settings.automatic && m_Settings.position == position);
	Add(content, "AS LOGIN", "automatic", m_Settings.automatic);
	AddHeading(content, "SIZE");
	static const char* const sizes[] = { "SMALL", "MEDIUM", "TOUCH" };
	for (int size = 0; size < 3; ++size)
		Add(content, sizes[size], "size:" + std::to_string(size), static_cast<int>(m_Settings.size) == size);
	AddHeading(content, "LOOK");
	static const char* const looks[] = { "DIGITAL", "PAPER", "DIGITAL JERSEY" };
	for (const Look look : { Look::Digital, Look::Jersey, Look::Paper })
		Add(content, looks[static_cast<int>(look)], "look:" + std::to_string(static_cast<int>(look)), m_Settings.look == look);
	AddHeading(content, "COLUMNS");
	const int most = ColumnsOf(Board());
	Add(content, "AUTO", "columns:0", m_Settings.columns == 0);
	for (int columns = 1; columns <= most; ++columns)
		Add(content, std::to_string(columns), "columns:" + std::to_string(columns), std::min(m_Settings.columns, most) == columns);
	AddHeading(content, "WINDOW");
	static const char* const docks[] = { "FLOATING", "LEFT", "RIGHT", "BOTTOM" };
	for (int dock = 0; dock < 4; ++dock)
		Add(content, docks[dock], "dock:" + std::to_string(dock), static_cast<int>(m_Settings.dock) == dock);
	const bool apart = m_Settings.dock == Dock::Apart;
	Add(content, "OUTSIDE", "outside", apart && !m_Settings.maximized);
	Add(content, "2ND SCREEN", "dock:" + std::to_string(static_cast<int>(Dock::Apart)), apart && m_Settings.maximized);
	Add(content, "ALWAYS ON TOP", "top", m_Settings.top);
	content.choices.back().style = Choice::Style::Tick;
	if (m_Settings.look == Look::Paper)
	{
		Add(content, "SOUND", "sounds", m_Settings.sounds);
		content.choices.back().style = Choice::Style::Tick;
	}
	AddHeading(content, "OPACITY");
	for (const int percent : { 100, 90, 80, 65 })
		Add(content, std::to_string(percent) + "%", "opacity:" + std::to_string(percent), m_Settings.opacity == percent);
	AddHeading(content, "CLEAR SCRATCHPAD");
	Add(content, "ON T/O, VAC", "clearpad", m_Host.Strips().ClearsNotes());
	content.choices.back().style = Choice::Style::Tick;
	AddHeading(content, "DEPARTURE RELEASES");
	Add(content, "REL BOX", "releases", m_Host.Strips().Releases());
	content.choices.back().style = Choice::Style::Tick;
	AddHeading(content, "HEADING DIALOG");
	Add(content, "xx0 / xx5 TOGGLE", "headings", m_Host.Strips().TogglesHeadings());
	content.choices.back().style = Choice::Style::Tick;
	AddHeading(content, "");
	Add(content, "AIRPORTS", "airports", !m_Host.AirportChoice().empty());
	Add(content, "NEW WINDOW", "new");
	if (!m_Host.IsOnly(*this))
		Add(content, "REMOVE", "remove");
	Add(content, "HIDE", "hide");
	Ask(screen, content, [this, screen](const std::string& value)
	{
		const std::size_t colon = value.find(':');
		const std::string what = value.substr(0, colon);
		const int number = colon == std::string::npos ? 0 : std::atoi(value.c_str() + colon + 1);
		if (what == "position")
			SetPosition(static_cast<Position>(number), false);
		else if (what == "automatic")
			SetPosition(m_Settings.position, true);
		else if (what == "size")
			SetSize(static_cast<Size>(number));
		else if (what == "columns")
			SetColumns(number);
		else if (what == "look")
			SetLook(static_cast<Look>(number));
		else if (what == "dock")
			SetDock(static_cast<Dock>(number));
		else if (what == "outside")
			SetOutside();
		else if (what == "opacity")
			SetOpacity(number);
		else if (what == "top")
			SetTop(!m_Settings.top);
		else if (what == "sounds")
			SetSounds(!m_Settings.sounds);
		else if (what == "clearpad")
			m_Host.ChooseClearsNotes(!m_Host.Strips().ClearsNotes());
		else if (what == "releases")
			m_Host.ChooseReleases(!m_Host.Strips().Releases());
		else if (what == "headings")
			m_Host.ChooseTogglesHeadings(!m_Host.Strips().TogglesHeadings());
		else if (what == "new")
			m_Host.NewWindow(*this);
		else if (what == "remove")
			m_Host.RemoveWindow(*this);
		else if (what == "hide")
			Show(false);
		else if (what == "airports")
		{
			PickerContent airports;
			airports.title = "AIRPORTS";
			airports.typed = true;
			airports.keys = m_Settings.size == Size::Large;
			airports.text = m_Host.AirportChoice();
			airports.label = "EGCC EGGP";
			airports.columns = 2;
			Add(airports, "AS LOGIN", "", m_Host.AirportChoice().empty());
			Ask(screen, airports, [this](const std::string& text)
			{
				m_Host.ChooseAirports(text);
				Done();
			});
		}
	});
}

// ---- messages --------------------------------------------------------------------------

LRESULT CALLBACK BayWindow::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	BayWindow* self = reinterpret_cast<BayWindow*>(GetWindowLongPtrA(window, GWLP_USERDATA));
	if (message == WM_NCCREATE)
	{
		self = static_cast<BayWindow*>(reinterpret_cast<CREATESTRUCTA*>(lParam)->lpCreateParams);
		self->m_Window = window;
		SetWindowLongPtrA(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
	}
	if (self == nullptr)
		return DefWindowProcA(window, message, wParam, lParam);
	if (message == WM_NCDESTROY)
	{
		// EuroScope's own window takes this one with it, possibly before the plugin goes.
		RemovePropA(window, "MicrosoftTabletPenServiceProperty");
		SetWindowLongPtrA(window, GWLP_USERDATA, 0);
		self->m_Window = nullptr;
		return DefWindowProcA(window, message, wParam, lParam);
	}
	return self->Handle(message, wParam, lParam);
}

// Pens and fingers, the first one only. What is not handled here comes again as a mouse
// message, so everything that begins in the client area has to be.
bool BayWindow::HandlePointer(UINT message, WPARAM wParam, LPARAM lParam)
{
	const UINT32 id = GET_POINTERID_WPARAM(wParam);
	POINTER_INPUT_TYPE type = PT_POINTER;
	if (!GetPointerType(id, &type) || (type != PT_PEN && type != PT_TOUCH))
		return false;
	if (!IS_POINTER_PRIMARY_WPARAM(wParam))
		return true;
	POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	ScreenToClient(m_Window, &point);
	if (message == WM_POINTERUPDATE && !IS_POINTER_INCONTACT_WPARAM(wParam))
	{
		Hover(point);
		return true;
	}
	if (message == WM_POINTERUPDATE)
	{
		Track(point);
		return true;
	}
	if (message == WM_POINTERUP)
	{
		if (m_Mode != Mode::None)
			Up(point);
		return true;
	}
	Source source = Source::Touch;
	bool menu = false;
	POINTER_PEN_INFO pen = {};
	if (type == PT_PEN && GetPointerPenInfo(id, &pen))
	{
		source = (pen.penFlags & (PEN_FLAG_ERASER | PEN_FLAG_INVERTED)) != 0 ? Source::Eraser : Source::Pen;
		menu = source == Source::Pen && (pen.penFlags & PEN_FLAG_BARREL) != 0;
	}
	Down(point, source, menu);
	return true;
}

LRESULT BayWindow::Handle(UINT message, WPARAM wParam, LPARAM lParam)
{
	const HWND window = m_Window;
	const POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	switch (message)
	{
	case WM_PAINT:
	{
		PAINTSTRUCT paint;
		const HDC dc = BeginPaint(window, &paint);
		Paint(dc);
		EndPaint(window, &paint);
		return 0;
	}
	case WM_PRINTCLIENT:
		Paint(reinterpret_cast<HDC>(wParam));
		return 0;
	case WM_ERASEBKGND:
		return 1;
	case WM_SIZE:
		Redraw();
		if (m_Settings.dock == Dock::Apart && !m_Placing && (wParam == SIZE_MAXIMIZED || wParam == SIZE_RESTORED) && IsWindowVisible(window)
			&& m_Settings.maximized != (wParam == SIZE_MAXIMIZED))
			KeepPlace();
		return 0;
	case WM_MOVING:
	case WM_SIZING:
	{
		// Windows only does this by itself for a window that is active.
		const RECT& area = *reinterpret_cast<const RECT*>(lParam);
		if (m_Settings.dock != Dock::Apart)
			SetWindowPos(window, nullptr, area.left, area.top, area.right - area.left, area.bottom - area.top, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER);
		return TRUE;
	}
	case WM_EXITSIZEMOVE:
		KeepPlace();
		return 0;
	case WM_SETTINGCHANGE:
		if (wParam == SPI_SETWORKAREA && m_Settings.dock == Dock::Apart && !IsIconic(window))
			Place();	// the task bar has changed
		break;
	case WM_GETMINMAXINFO:
	{
		MINMAXINFO* const info = reinterpret_cast<MINMAXINFO*>(lParam);
		info->ptMinTrackSize.x = kMinWidth;
		info->ptMinTrackSize.y = m_Settings.collapsed ? 10 : kMinHeight;
		return 0;
	}
	case WM_NCHITTEST:
	{
		if (m_Settings.dock == Dock::Apart)
			break;
		POINT at = point;
		ScreenToClient(window, &at);
		return HitTest(at);
	}
	case WM_NCLBUTTONDBLCLK:
		if (m_Settings.dock != Dock::Apart)
		{
			SetCollapsed(!m_Settings.collapsed);
			return 0;
		}
		break;
	case WM_NCRBUTTONUP:
		if (m_Settings.dock != Dock::Apart)
		{
			OpenWindowMenu(point);
			return 0;
		}
		break;

	case WM_MOUSEACTIVATE:
	case WM_POINTERACTIVATE:
	{
		// The keyboard stays with EuroScope's command line. A click on a window within
		// EuroScope brings that to the front like a click anywhere else in it.
		DWORD process = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &process);
		if (m_Settings.dock != Dock::Apart && process != GetCurrentProcessId())
			SetForegroundWindow(m_Owner);
		Raise();
		if (m_Settings.dock == Dock::Apart && HIWORD(wParam) == 0 && LOWORD(lParam) != HTCLIENT)
			break;	// its title bar works like any other
		return message == WM_MOUSEACTIVATE ? MA_NOACTIVATE : PA_NOACTIVATE;
	}
	case WM_POINTERDOWN:
	case WM_POINTERUPDATE:
	case WM_POINTERUP:
		if (HandlePointer(message, wParam, lParam))
			return 0;
		break;
	case WM_POINTERCAPTURECHANGED:
		Abort();
		return 0;

	case WM_LBUTTONDOWN:
	case WM_RBUTTONDOWN:
		Down(point, Source::Mouse, message == WM_RBUTTONDOWN);
		m_Mouse = true;
		SetCapture(window);
		return 0;
	case WM_MOUSEMOVE:
	{
		TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, window, 0 };
		TrackMouseEvent(&track);

		// Windows also sends this when the mouse is still, and then it would pull at what a pen or finger holds.
		if (m_Mode == Mode::None || m_Mouse)
			Track(point);
		return 0;
	}
	case WM_LBUTTONUP:
	case WM_RBUTTONUP:
		if (m_Mouse && m_Mode != Mode::None && m_Menu == (message == WM_RBUTTONUP))
			Up(point);
		return 0;
	case WM_CAPTURECHANGED:
		if (m_Mouse && reinterpret_cast<HWND>(lParam) != window)
		{
			m_Mouse = false;
			Abort();
		}
		return 0;
	case WM_MOUSELEAVE:
	case WM_POINTERLEAVE:
		if (m_Mode == Mode::None)
		{
			m_View.hover.clear();
			m_View.hoverBox = BoxId::None;
			m_View.tip.clear();
			Redraw();
		}
		return 0;
	case WM_MOUSEWHEEL:
	{
		POINT at = point;
		ScreenToClient(window, &at);
		const BayArea* const bay = Layout().scene.BayAt(at);
		if (bay != nullptr)
		{
			// Up shows what is further up, whichever end that is.
			const int step = GET_WHEEL_DELTA_WPARAM(wParam) * (MetricsOf(m_Settings.size, m_Settings.look).strip + 2) / WHEEL_DELTA;
			Scroll(bay->bay->id, bay->bay->fromBottom ? step : -step);
		}
		return 0;
	}
	case WM_TIMER:
		if (wParam == kTimerHold)
		{
			KillTimer(window, kTimerHold);
			if (m_Mode == Mode::Pressed)
			{
				const std::string id = m_Id;
				const BayId bay = m_Bay;
				const POINT at = ToScreen(m_Last);
				Abort();
				if (id.empty())
					OpenBayMenu(bay, at);
				else
					OpenStripMenu(id, at);
			}
			return 0;
		}
		if (wParam == kTimerDrag)
		{
			const BayArea* const bay = m_Mode == Mode::Drag ? Layout().scene.BayAt(m_Last) : nullptr;
			if (bay != nullptr && !bay->folded)
			{
				const int zone = MetricsOf(m_Settings.size, m_Settings.look).strip / 2;
				const int step = m_Last.y < bay->body.top + zone ? -8 : m_Last.y > bay->body.bottom - zone ? 8 : 0;
				if (step != 0)
				{
					Scroll(bay->bay->id, bay->bay->fromBottom ? -step : step);
					m_View.target = TargetAt(Layout().scene, m_Host.Strips(), Board(), m_Last, m_Id);
				}
			}
			return 0;
		}
		break;
	case WM_CLOSE:
		Show(false);
		return 0;
	default:
		break;
	}
	return DefWindowProcA(window, message, wParam, lParam);
}

} // namespace ESFlightStripBay
