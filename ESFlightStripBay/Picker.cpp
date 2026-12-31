#include "Picker.hpp"

#include <windowsx.h>

#include <algorithm>
#include <cctype>

namespace ESFlightStripBay
{
namespace
{

const char kClassName[] = "ESFlightStripBayPicker";
const UINT kMessageClose = WM_APP + 1;
const std::string kBack = "\b", kEnter = "\r";

int s_Users = 0;			// of the window class
Picker* s_Open = nullptr;	// there is one at a time

std::string Upper(std::string text)
{
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
	return text;
}

// For finding a choice. An underscore is hard to type, so a space or a dash will do.
std::string Plain(const std::string& text)
{
	std::string plain = Upper(text);
	std::replace(plain.begin(), plain.end(), '_', ' ');
	std::replace(plain.begin(), plain.end(), '-', ' ');
	return plain;
}

std::string Clipboard(HWND window)
{
	std::string text;
	if (!OpenClipboard(window))
		return text;
	const HANDLE data = GetClipboardData(CF_TEXT);
	if (data != nullptr)
	{
		if (const char* const content = static_cast<const char*>(GlobalLock(data)))
		{
			for (std::size_t i = 0; i < 200 && content[i] >= ' '; ++i)
				text += content[i];
			GlobalUnlock(data);
		}
	}
	CloseClipboard();
	return text;
}

} // namespace

HINSTANCE ModuleHandle()
{
	HMODULE module = nullptr;
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCSTR>(&ModuleHandle), &module);
	return module;
}

// A class that is left behind would point into a DLL that EuroScope has unloaded.
Picker::Picker(Painter& painter)
	: m_Painter(painter)
{
	if (s_Users++ > 0)
		return;
	WNDCLASSEXA info = {};
	info.cbSize = sizeof(info);
	info.style = CS_DROPSHADOW;
	info.lpfnWndProc = &Picker::Procedure;
	info.hInstance = ModuleHandle();
	info.hCursor = LoadCursorA(nullptr, reinterpret_cast<LPCSTR>(IDC_ARROW));
	info.lpszClassName = kClassName;
	RegisterClassExA(&info);
}

Picker::~Picker()
{
	Close();
	if (--s_Users == 0)
		UnregisterClassA(kClassName, ModuleHandle());
}

void Picker::Open(HWND owner, POINT at, Size size, Look look, const PickerContent& content, const Chosen& chosen)
{
	if (s_Open != nullptr)
		s_Open->Close();
	m_Size = size;
	m_Look = look;
	m_Content = content;
	m_Chosen = chosen;
	m_Text = content.text;
	m_Fresh = !content.text.empty();
	m_Scroll = 0;
	m_Hover = { -1, -1 };

	MONITORINFO monitor = {};
	monitor.cbSize = sizeof(monitor);
	GetMonitorInfoA(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &monitor);
	const RECT& work = monitor.rcWork;
	m_Most = (work.bottom - work.top) * 92 / 100;	// the window menu for fingers fits on 1080 lines above the task bar
	Lay();
	const LONG x = std::max(work.left, std::min(at.x, work.right - m_Width));
	const LONG y = std::max(work.top, std::min(at.y, work.bottom - m_Height));

	const HWND before = GetForegroundWindow();
	DWORD process = 0;
	GetWindowThreadProcessId(before, &process);
	m_Before = process == GetCurrentProcessId() ? before : nullptr;
	CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClassName, "Strips", WS_POPUP, x, y, m_Width, m_Height, owner, nullptr, ModuleHandle(), this);
	if (m_Window == nullptr)
		return;
	s_Open = this;

	// EuroScope looks at every key before its windows do and sends letters to its command line.
	// The hook comes before that, and only takes what is meant for the picker.
	m_Hook = SetWindowsHookExA(WH_GETMESSAGE, &Picker::KeyHook, nullptr, GetCurrentThreadId());
	if (owner == nullptr || IsWindowVisible(owner))
	{
		ShowWindow(m_Window, SW_SHOW);
		SetForegroundWindow(m_Window);
		SetFocus(m_Window);
	}
}

void Picker::Close()
{
	if (m_Window == nullptr)
		return;
	const HWND window = m_Window;
	const HWND before = m_Before;
	m_Window = nullptr;
	m_Before = nullptr;
	if (s_Open == this)
		s_Open = nullptr;
	if (m_Hook != nullptr)
		UnhookWindowsHookEx(m_Hook);
	m_Hook = nullptr;

	// Only when the picker still has the keyboard. The user may have gone somewhere else.
	const bool active = GetForegroundWindow() == window;
	SetWindowLongPtrA(window, GWLP_USERDATA, 0);
	DestroyWindow(window);
	if (active && before != nullptr && IsWindow(before))
		SetForegroundWindow(before);
}

LRESULT CALLBACK Picker::KeyHook(int code, WPARAM wParam, LPARAM lParam)
{
	MSG* const message = reinterpret_cast<MSG*>(lParam);
	if (code == HC_ACTION && wParam == PM_REMOVE && s_Open != nullptr && message->hwnd == s_Open->m_Window
		&& message->message >= WM_KEYFIRST && message->message <= WM_KEYLAST)
	{
		const MSG copy = *message;
		message->message = WM_NULL;
		message->wParam = 0;
		message->lParam = 0;
		TranslateMessage(&copy);
		DispatchMessageA(&copy);
		return 0;
	}
	return CallNextHookEx(nullptr, code, wParam, lParam);
}

// ---- layout ----------------------------------------------------------------------------

void Picker::Lay()
{
	const Metrics& metrics = MetricsOf(m_Size);
	const bool touch = m_Size == Size::Large;
	m_Row = touch ? 48 : 28;
	const int heading = metrics.tiny + 8;
	const int pad = touch ? 8 : 5;
	const int letter = metrics.text * 62 / 100;

	int cell = touch ? 74 : 46;
	for (const Choice& choice : m_Content.choices)
		if (choice.style != Choice::Style::Heading)
			cell = std::max(cell, static_cast<int>(choice.text.size()) * letter + 18 + (choice.style == Choice::Style::Tick ? metrics.text + 6 : 0));
	int columns = std::max(1, m_Content.columns);
	const int keys = m_Content.keys ? 10 * (touch ? 52 : 30) : 0;
	const int least = std::max({ keys, static_cast<int>(m_Content.title.size()) * letter + 60, touch ? 300 : 190 });
	cell = std::max(cell, (least + columns - 1) / columns);
	m_Width = std::max(columns * cell, least) + 2 * pad;

	const int top = m_Row + pad + (m_Content.typed ? m_Row + pad : 0);
	const std::string wanted = m_Content.filter && !m_Fresh ? Plain(m_Text) : std::string();
	m_Buttons.clear();
	int x = 0, y = top;
	const auto finish = [&] { if (x > 0) { x = 0; y += m_Row + 2; } };
	for (const Choice& choice : m_Content.choices)
	{
		if (choice.style == Choice::Style::Heading)
		{
			finish();
			m_Buttons.push_back({ choice, { pad, y, m_Width - pad, y + heading } });
			y += heading + 2;
			continue;
		}
		if (!wanted.empty() && Plain(choice.text).find(wanted) == std::string::npos)
			continue;
		m_Buttons.push_back({ choice, { pad + x * cell, y, pad + (x + 1) * cell - 2, y + m_Row } });
		if (++x == columns)
			finish();
	}
	finish();

	if (m_Content.keys)
	{
		const int wide = (m_Width - 2 * pad) / 10;
		y += pad;
		for (const std::string& row : { std::string("1234567890"), std::string("QWERTYUIOP"), std::string("ASDFGHJKL/"), std::string("ZXCVBNM,.-") })
		{
			for (std::size_t i = 0; i < row.size(); ++i)
			{
				Choice key;
				key.text = std::string(1, row[i]);
				key.value = "key:" + key.text;
				const LONG left = pad + static_cast<int>(i) * wide;
				m_Buttons.push_back({ key, { left, y, left + wide - 2, y + m_Row } });
			}
			y += m_Row + 2;
		}
		const auto add = [&](const char* text, const std::string& value, int from, int to, Choice::Style style)
		{
			Choice key;
			key.text = text;
			key.value = "key:" + value;
			key.style = style;
			m_Buttons.push_back({ key, { pad + from * wide, y, pad + to * wide - 2, y + m_Row } });
		};
		add("SPACE", " ", 0, 5, Choice::Style::Normal);
		add("DEL", kBack, 5, 7, Choice::Style::Normal);
		add("OK", kEnter, 7, 10, Choice::Style::Accent);
		y += m_Row + 2;
	}
	y += pad;

	m_Longest = std::max(0, y - m_Most);
	const int height = std::min(y, m_Most);
	m_Height = m_Window == nullptr ? height : m_Height;		// does not jump about while typing
	m_Scroll = std::max(0, std::min(m_Scroll, m_Longest));
	for (Button& button : m_Buttons)
		OffsetRect(&button.area, 0, -m_Scroll);
}

bool Picker::Find(const std::string& value, RECT& area) const
{
	for (const Button& button : m_Buttons)
	{
		if (button.choice.value == value && button.choice.style != Choice::Style::Heading)
		{
			area = button.area;
			return true;
		}
	}
	return false;
}

const Picker::Button* Picker::ButtonAt(POINT point) const
{
	if (point.y < m_Row + (m_Content.typed ? m_Row : 0))
		return nullptr;		// behind the title
	for (const Button& button : m_Buttons)
		if (button.choice.style != Choice::Style::Heading && PtInRect(&button.area, point))
			return &button;
	return nullptr;
}

void Picker::Paint(HDC target)
{
	const Palette& palette = PaletteOf(m_Look);
	const RECT client = { 0, 0, m_Width, m_Height };
	const Canvas canvas(target, m_Width, m_Height);
	const HDC dc = canvas.DC();
	const int pad = m_Size == Size::Large ? 8 : 5;

	ESFlightStripBay::Fill(dc, client, palette.bar);
	const Button* const hover = ButtonAt(m_Hover);
	for (const Button& button : m_Buttons)
	{
		if (button.choice.style == Choice::Style::Heading)
		{
			m_Painter.Text(dc, m_Size, Painter::Font::Tiny, button.choice.text, button.area, DT_LEFT, palette.barDim);
			continue;
		}
		const bool accent = button.choice.style == Choice::Style::Accent;
		const bool raised = m_Look == Look::Jersey;
		const COLORREF ink = accent || raised ? RGB(20, 20, 20) : RGB(244, 245, 246);
		if (raised)
			PaintRaised(dc, button.area, accent ? RGB(150, 205, 236) : button.choice.on ? RGB(168, 164, 154) : palette.button, button.choice.on);
		else
			ESFlightStripBay::Fill(dc, button.area, accent ? palette.header == palette.bar ? palette.tab : palette.header : button.choice.on ? RGB(0, 110, 124) : RGB(52, 58, 68));
		if (&button == hover)
			Outline(dc, button.area, RGB(0, 214, 230), 1);
		RECT text = button.area;
		if (button.choice.style == Choice::Style::Tick)
		{
			const int size = MetricsOf(m_Size).text;
			const LONG left = text.left + 6, top = (text.top + text.bottom - size) / 2;
			const RECT box = { left, top, left + size, top + size };
			Outline(dc, box, ink, 1);
			if (button.choice.on)
			{
				const HPEN pen = CreatePen(PS_SOLID, 2, ink);
				const HGDIOBJ old = SelectObject(dc, pen);
				const POINT tick[] = { { left + size / 5, top + size / 2 }, { left + size * 2 / 5, top + size * 3 / 4 }, { left + size * 4 / 5, top + size / 4 } };
				Polyline(dc, tick, 3);
				SelectObject(dc, old);
				DeleteObject(pen);
			}
			text.left = box.right;
		}
		m_Painter.Text(dc, m_Size, Painter::Font::Text, button.choice.text, text, DT_CENTER, ink);
	}

	// Title and text lie over whatever is scrolled.
	RECT title = { 0, 0, m_Width, m_Row };
	ESFlightStripBay::Fill(dc, title, palette.tab);
	title.left = pad + 2;
	title.right -= m_Row;
	m_Painter.Text(dc, m_Size, Painter::Font::Text, m_Content.title, title, DT_LEFT, palette.tabText);
	m_Painter.Text(dc, m_Size, Painter::Font::Text, "x", { m_Width - m_Row, 0, m_Width, m_Row }, DT_CENTER, palette.tabText);
	if (m_Content.typed)
	{
		ESFlightStripBay::Fill(dc, { 0, m_Row, m_Width, 2 * m_Row + pad }, palette.bar);
		RECT field = { pad, m_Row + pad, m_Width - pad - 2, 2 * m_Row + pad - 2 };
		ESFlightStripBay::Fill(dc, field, RGB(252, 252, 250));
		RECT text = field;
		InflateRect(&text, -6, 0);
		if (m_Text.empty())
			m_Painter.Text(dc, m_Size, Painter::Font::Text, m_Content.label, text, DT_LEFT, RGB(150, 150, 146));
		else
		{
			if (m_Fresh)
				ESFlightStripBay::Fill(dc, { text.left - 2, text.top + 4, text.left + static_cast<LONG>(m_Text.size()) * MetricsOf(m_Size).text * 62 / 100, text.bottom - 4 }, RGB(176, 214, 250));
			m_Painter.Text(dc, m_Size, Painter::Font::Text, m_Text + (m_Fresh ? "" : "|"), text, DT_LEFT, RGB(16, 16, 16));
		}
	}
	if (m_Longest > 0)
	{
		const int top = m_Row + (m_Content.typed ? m_Row + pad : 0);
		const int room = m_Height - top;
		const int size = room * room / (room + m_Longest);
		const int at = top + (room - size) * m_Scroll / m_Longest;
		ESFlightStripBay::Fill(dc, { m_Width - 4, at, m_Width - 1, at + size }, palette.barDim);
	}
	Outline(dc, client, palette.line, 1);
	canvas.Show();
}

// ---- input -----------------------------------------------------------------------------

void Picker::Type(const std::string& text)
{
	if (!m_Content.typed)
		return;
	if (text == kBack)
	{
		if (m_Fresh)
			m_Text.clear();
		else if (!m_Text.empty())
			m_Text.pop_back();
	}
	else
	{
		if (m_Fresh)
			m_Text.clear();
		if (m_Text.size() < 120)
			m_Text += text;
	}
	m_Fresh = false;
	m_Scroll = 0;
	Lay();
	InvalidateRect(m_Window, nullptr, FALSE);
}

// Text that finds exactly one choice, or is one, means that choice.
void Picker::Submit()
{
	if (!m_Content.typed)
		return;
	if (m_Content.filter)
	{
		const Button* only = nullptr;
		int count = 0;
		for (const Button& button : m_Buttons)
		{
			if (button.choice.style == Choice::Style::Heading || button.choice.value.compare(0, 4, "key:") == 0)
				continue;
			++count;
			if (only == nullptr || Plain(button.choice.text) == Plain(m_Text))
				only = &button;
		}
		if (only != nullptr && (count == 1 || Plain(only->choice.text) == Plain(m_Text)))
		{
			Choose(only->choice.value);
			return;
		}
	}
	Choose(m_Text);
}

void Picker::Choose(const std::string& value)
{
	const std::string chosen = value;	// both go with the window
	const Chosen call = m_Chosen;
	Close();
	if (call)
		call(chosen);
}

void Picker::Press(POINT point)
{
	if (point.y < m_Row)
	{
		if (point.x >= m_Width - m_Row)
			Close();
		return;
	}
	const Button* const button = ButtonAt(point);
	if (button == nullptr)
		return;
	const std::string value = button->choice.value;
	if (value.compare(0, 4, "key:") != 0)
		Choose(value);
	else if (value.substr(4) == kEnter)
		Submit();
	else
		Type(value.substr(4));
}

LRESULT CALLBACK Picker::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	Picker* self = reinterpret_cast<Picker*>(GetWindowLongPtrA(window, GWLP_USERDATA));
	if (message == WM_NCCREATE)
	{
		self = static_cast<Picker*>(reinterpret_cast<CREATESTRUCTA*>(lParam)->lpCreateParams);
		self->m_Window = window;
		SetWindowLongPtrA(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
	}
	if (self == nullptr)
		return DefWindowProcA(window, message, wParam, lParam);
	if (message == WM_NCDESTROY)
	{
		// The owner has gone and took this window along.
		SetWindowLongPtrA(window, GWLP_USERDATA, 0);
		self->m_Window = nullptr;
		if (self->m_Hook != nullptr)
			UnhookWindowsHookEx(self->m_Hook);
		self->m_Hook = nullptr;
		if (s_Open == self)
			s_Open = nullptr;
		return DefWindowProcA(window, message, wParam, lParam);
	}
	return self->Handle(message, wParam, lParam);
}

LRESULT Picker::Handle(UINT message, WPARAM wParam, LPARAM lParam)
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
	case WM_ACTIVATE:
		if (LOWORD(wParam) == WA_INACTIVE)
			PostMessageA(window, kMessageClose, 0, 0);	// the user has gone on with something else
		break;
	case kMessageClose:
		Close();
		return 0;

	case WM_LBUTTONUP:
		Press(point);
		return 0;
	case WM_RBUTTONUP:
		Close();
		return 0;
	case WM_MOUSEMOVE:
	{
		if (ButtonAt(m_Hover) != ButtonAt(point))
			InvalidateRect(window, nullptr, FALSE);
		m_Hover = point;
		TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, window, 0 };
		TrackMouseEvent(&track);
		return 0;
	}
	case WM_MOUSELEAVE:
		m_Hover = { -1, -1 };
		InvalidateRect(window, nullptr, FALSE);
		return 0;
	case WM_MOUSEWHEEL:
		m_Scroll -= GET_WHEEL_DELTA_WPARAM(wParam) * 2 * m_Row / WHEEL_DELTA;
		Lay();
		InvalidateRect(window, nullptr, FALSE);
		return 0;

	case WM_KEYDOWN:
		if (wParam == VK_ESCAPE)
			Close();
		else if (wParam == 'V' && GetKeyState(VK_CONTROL) < 0)
			Type(Clipboard(window));
		return 0;
	case WM_CHAR:
		if (wParam == '\r')
			Submit();
		else if (wParam == '\b')
			Type(kBack);
		else if (wParam >= ' ' && wParam < 256)
			Type(std::string(1, static_cast<char>(wParam)));
		return 0;
	default:
		break;
	}
	return DefWindowProcA(window, message, wParam, lParam);
}

} // namespace ESFlightStripBay
