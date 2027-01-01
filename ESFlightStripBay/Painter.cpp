#include "Painter.hpp"

#include "Codes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

#include <objidl.h>
#pragma warning(push)
#pragma warning(disable : 4458)
namespace Gdiplus
{
using std::max;
using std::min;
}
#include <gdiplus.h>
#pragma warning(pop)

namespace ESFlightStripBay
{
namespace
{

// The electronic strips have the look of Manchester and Bristol: grey bays with pale yellow
// titles, and the paper colours of CAP 493 for the strips.
const Palette kElectronic =
{
	RGB(30, 33, 38), RGB(58, 62, 69), RGB(226, 219, 170), RGB(20, 20, 20), RGB(120, 30, 20),
	RGB(24, 27, 32), RGB(232, 234, 236), RGB(140, 146, 154), RGB(226, 219, 170), RGB(20, 20, 20), RGB(78, 84, 92),
	{ RGB(178, 208, 232), RGB(230, 202, 158), RGB(240, 184, 208), RGB(166, 212, 176) },
	{ RGB(36, 108, 196), RGB(212, 88, 36), RGB(204, 56, 132), RGB(28, 138, 70) },
	RGB(16, 18, 22), RGB(132, 134, 136), RGB(252, 252, 250),
	RGB(52, 58, 68), RGB(255, 255, 255),
	RGB(16, 16, 16), RGB(250, 214, 60), RGB(176, 24, 24), RGB(255, 255, 255),
	RGB(255, 236, 70), false,
};

// The strip bay of Newquay Radar: white and green paper in coloured plastic holders, in a pale grey
// tray that is let into a blue desk, with the names of the bays on white labels.
const Palette kPaper =
{
	RGB(34, 62, 108), RGB(204, 204, 196), RGB(34, 62, 108), RGB(20, 20, 22), RGB(250, 214, 60),
	RGB(24, 24, 24), RGB(232, 234, 236), RGB(140, 146, 154), RGB(244, 244, 240), RGB(20, 20, 20), RGB(128, 130, 134),
	{ RGB(249, 249, 251), RGB(249, 249, 251), RGB(249, 249, 251), RGB(172, 236, 200) },
	{ RGB(28, 84, 182), RGB(182, 150, 114), RGB(230, 88, 122), RGB(0, 142, 100) },
	RGB(34, 34, 40), RGB(172, 172, 166), RGB(249, 249, 251),
	RGB(250, 250, 248), RGB(20, 20, 24),
	RGB(249, 249, 251), RGB(24, 24, 28), RGB(222, 66, 28), RGB(255, 255, 255),
	RGB(255, 132, 0), true,
};

// The electronic strips in use at Jersey, from three photographs: a grey desktop of raised buttons,
// light bays for what is pending and dark ones for what is active, and flat strips.
const Palette kJersey =
{
	RGB(222, 218, 210), RGB(60, 63, 66), RGB(158, 154, 146), RGB(255, 255, 255), RGB(255, 232, 92),
	RGB(222, 218, 210), RGB(44, 44, 44), RGB(120, 118, 112), RGB(62, 148, 210), RGB(255, 255, 255), RGB(150, 146, 138),
	{ RGB(166, 218, 244), RGB(250, 234, 122), RGB(246, 182, 204), RGB(158, 220, 150) },
	{ RGB(70, 100, 116), RGB(122, 112, 50), RGB(122, 76, 94), RGB(66, 106, 62) },
	RGB(22, 30, 36), RGB(110, 124, 130), RGB(166, 218, 244),
	RGB(196, 192, 182), RGB(40, 40, 40),
	RGB(206, 202, 193), RGB(48, 48, 48), RGB(176, 24, 24), RGB(255, 255, 255),
	RGB(62, 148, 210), false,
};
const COLORREF kLightBay = RGB(206, 202, 193);
const COLORREF kRedBay = RGB(184, 96, 110);
const COLORREF kOrange = RGB(250, 176, 104);		// something to give to the pilot, or that has changed
const COLORREF kChosen = RGB(255, 238, 0);

const COLORREF kGood = RGB(22, 122, 50);
const COLORREF kCaution = RGB(214, 140, 0);
const COLORREF kAlert = RGB(206, 24, 24);
const COLORREF kSelected = RGB(0, 214, 230);
const COLORREF kFresh = RGB(255, 255, 255);
const COLORREF kSign = RGB(204, 28, 40);		// the holders of designators and notices
const COLORREF kPen = RGB(22, 44, 148);		// blue ballpoint

COLORREF Mix(COLORREF from, COLORREF to, int percent)
{
	const auto part = [&](int a, int b) { return a + (b - a) * percent / 100; };
	return RGB(part(GetRValue(from), GetRValue(to)), part(GetGValue(from), GetGValue(to)), part(GetBValue(from), GetBValue(to)));
}

COLORREF InfoFace(InfoColour colour)
{
	switch (colour)
	{
	case InfoColour::Orange: return RGB(255, 158, 58);
	case InfoColour::Red: return RGB(206, 32, 32);
	case InfoColour::White: return RGB(250, 249, 243);
	default: return RGB(255, 228, 84);
	}
}

Gdiplus::Color Plus(COLORREF colour)
{
	return Gdiplus::Color(255, GetRValue(colour), GetGValue(colour), GetBValue(colour));
}

// A stroke of a highlighter, which what is printed shows through.
void Highlight(HDC dc, const RECT& area, Tone tone)
{
	Gdiplus::Graphics graphics(dc);
	graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	const Gdiplus::Color colour = tone == Tone::Good ? Gdiplus::Color(170, 92, 224, 96) : tone == Tone::Caution ? Gdiplus::Color(190, 255, 164, 30) : Gdiplus::Color(190, 255, 84, 92);
	Gdiplus::SolidBrush brush(colour);
	const float left = static_cast<float>(area.left), top = static_cast<float>(area.top), right = static_cast<float>(area.right), bottom = static_cast<float>(area.bottom);
	const Gdiplus::PointF corners[] = { { left + 1.5f, top + 0.5f }, { right, top - 0.5f }, { right - 1.5f, bottom - 0.5f }, { left, bottom + 0.5f } };
	graphics.FillPolygon(&brush, corners, 4);
}

// From above to below, as the titles and buttons of Jersey are.
void Shade(HDC dc, const RECT& area, COLORREF from, COLORREF to)
{
	const int height = area.bottom - area.top;
	for (int y = 0; y < height; ++y)
		ESFlightStripBay::Fill(dc, { area.left, area.top + y, area.right, area.top + y + 1 }, Mix(from, to, 100 * y / height));
}

// The clock of Jersey has figures of seven bars.
void Segments(HDC dc, const std::string& text, const RECT& area, COLORREF colour)
{
	static const int figures[] = { 0x77, 0x24, 0x5D, 0x6D, 0x2E, 0x6B, 0x7B, 0x25, 0x7F, 0x6F };	// top, left, right, middle, left, right, bottom
	const int height = (area.bottom - area.top) * 40 / 100, half = height / 2, wide = height / 2, step = wide * 3 / 2;
	int width = 0;
	for (const char c : text)
		width += c == ':' ? step * 2 / 3 : step;
	int x = (area.left + area.right - width) / 2;
	const int top = (area.top + area.bottom - height) / 2;
	const int thick = std::max(1, height / 9);
	const auto bar = [&](int left, int above, int right, int below) { ESFlightStripBay::Fill(dc, { left, above, right, below }, colour); };
	for (const char c : text)
	{
		if (c < '0' || c > '9')
		{
			bar(x + thick, top + half / 2, x + 2 * thick + 1, top + half / 2 + thick + 1);
			bar(x + thick, top + half * 3 / 2, x + 2 * thick + 1, top + half * 3 / 2 + thick + 1);
			x += step * 2 / 3;
			continue;
		}
		const int on = figures[c - '0'];
		if (on & 0x01) bar(x, top, x + wide, top + thick);
		if (on & 0x02) bar(x, top, x + thick, top + half);
		if (on & 0x04) bar(x + wide - thick, top, x + wide, top + half);
		if (on & 0x08) bar(x, top + half, x + wide, top + half + thick);
		if (on & 0x10) bar(x, top + half, x + thick, top + height);
		if (on & 0x20) bar(x + wide - thick, top + half, x + wide, top + height);
		if (on & 0x40) bar(x, top + height - thick, x + wide, top + height);
		x += step;
	}
}

std::string Lapse(unsigned long long ms)
{
	char text[16];
	std::snprintf(text, sizeof(text), "%llu:%02llu", ms / 60000, ms / 1000 % 60);
	return text;
}

} // namespace

const Palette& PaletteOf(Look look)
{
	return look == Look::Paper ? kPaper : look == Look::Jersey ? kJersey : kElectronic;
}

Canvas::Canvas(HDC target, int width, int height)
	: m_Target(target)
	, m_DC(CreateCompatibleDC(target))
	, m_Width(width)
	, m_Height(height)
{
	BITMAPINFO info = {};
	info.bmiHeader.biSize = sizeof(info.bmiHeader);
	info.bmiHeader.biWidth = width;
	info.bmiHeader.biHeight = -height;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	void* bits = nullptr;
	m_Bitmap = CreateDIBSection(target, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	m_Old = SelectObject(m_DC, m_Bitmap);
}

Canvas::~Canvas()
{
	SelectObject(m_DC, m_Old);
	DeleteObject(m_Bitmap);
	DeleteDC(m_DC);
}

void Canvas::Show() const
{
	BitBlt(m_Target, 0, 0, m_Width, m_Height, m_DC, 0, 0, SRCCOPY);
}

void Fill(HDC dc, const RECT& area, COLORREF colour)
{
	SetDCBrushColor(dc, colour);
	FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void Outline(HDC dc, RECT area, COLORREF colour, int thickness)
{
	SetDCBrushColor(dc, colour);
	for (int i = 0; i < thickness; ++i)
	{
		FrameRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		InflateRect(&area, -1, -1);
	}
}

void PaintRaised(HDC dc, const RECT& area, COLORREF colour, bool pressed)
{
	const COLORREF light = Mix(colour, RGB(255, 255, 255), 55), dark = Mix(colour, RGB(0, 0, 0), 45);
	Shade(dc, area, Mix(colour, RGB(255, 255, 255), pressed ? 0 : 30), Mix(colour, RGB(0, 0, 0), pressed ? 0 : 8));
	const int edge = area.bottom - area.top > 26 ? 2 : 1;
	const COLORREF above = pressed ? dark : light, below = pressed ? light : dark;
	ESFlightStripBay::Fill(dc, { area.left, area.top, area.right, area.top + edge }, above);
	ESFlightStripBay::Fill(dc, { area.left, area.top, area.left + edge, area.bottom }, above);
	ESFlightStripBay::Fill(dc, { area.left, area.bottom - edge, area.right, area.bottom }, below);
	ESFlightStripBay::Fill(dc, { area.right - edge, area.top, area.right, area.bottom }, below);
}

Painter::Painter()
{
	Gdiplus::GdiplusStartupInput input;
	Gdiplus::GdiplusStartup(&m_Gdiplus, &input, nullptr);
}

Painter::~Painter()
{
	for (const auto& entry : m_Fonts)
	{
		DeleteObject(entry.second.normal);
		DeleteObject(entry.second.narrow);
		DeleteObject(entry.second.tight);
	}
	for (const auto& entry : m_Papers)
		DeleteObject(entry.second);
	if (m_Gdiplus != 0)
		Gdiplus::GdiplusShutdown(m_Gdiplus);
}

// Paper with its grain and fibres, a little darker towards the bottom as it is never quite flat.
// It repeats after some width, and every strip starts at another place of it.
HBRUSH Painter::PaperOf(COLORREF colour, int height)
{
	HBRUSH& brush = m_Papers[{ colour, height }];
	if (brush != nullptr)
		return brush;
	const int width = 512;
	std::vector<float> shade(static_cast<std::size_t>(width) * height, 0.0f);
	unsigned int seed = 2463534242u;
	const auto random = [&](int below)
	{
		seed ^= seed << 13;
		seed ^= seed >> 17;
		seed ^= seed << 5;
		return static_cast<int>(seed % static_cast<unsigned int>(below));
	};
	for (int y = 0; y < height; ++y)
	{
		const float along = (y + 0.5f) / height;
		const float curl = 2.5f - 13.0f * along * along * along;
		for (int x = 0; x < width; ++x)
		{
			const float turn = 6.2831853f / width * x;
			const float clouds = std::sin(turn * 3 + along * 4) * 1.2f + std::sin(turn * 8 - along * 7) * 1.0f;
			shade[static_cast<std::size_t>(y) * width + x] = curl + clouds + (random(9) - 4) * 0.9f;
		}
	}
	for (int fibre = width * height / 90; fibre > 0; --fibre)
	{
		float x = static_cast<float>(random(width)), y = static_cast<float>(random(height));
		const float slope = (random(200) - 100) / 90.0f, tone = random(3) == 0 ? 5.0f : -7.0f;
		for (int length = 3 + random(7); length > 0; --length)
		{
			const int row = static_cast<int>(y);
			if (row >= 0 && row < height)
				shade[static_cast<std::size_t>(row) * width + static_cast<int>(x) % width] += tone;
			x += 1.0f;
			y += slope;
		}
	}

	BITMAPINFO info = {};
	info.bmiHeader.biSize = sizeof(info.bmiHeader);
	info.bmiHeader.biWidth = width;
	info.bmiHeader.biHeight = -height;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	void* bits = nullptr;
	const HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	if (bitmap == nullptr)
		return nullptr;
	unsigned int* pixel = static_cast<unsigned int*>(bits);
	for (const float each : shade)
	{
		const auto part = [&](int value) { return static_cast<unsigned int>(std::max(0, std::min(255, value + static_cast<int>(each * (0.4f + value / 425.0f))))); };
		*pixel++ = part(GetRValue(colour)) << 16 | part(GetGValue(colour)) << 8 | part(GetBValue(colour));
	}
	GdiFlush();
	brush = CreatePatternBrush(bitmap);
	DeleteObject(bitmap);
	return brush;
}

void Painter::PaintPaper(HDC dc, const RECT& area, COLORREF colour, const std::string& id)
{
	if (area.right <= area.left || area.bottom <= area.top)
		return;
	const HBRUSH brush = PaperOf(colour, area.bottom - area.top);
	if (brush == nullptr)
	{
		ESFlightStripBay::Fill(dc, area, colour);
		return;
	}
	POINT origin = {};
	SetBrushOrgEx(dc, area.left - static_cast<int>(std::hash<std::string>()(id) % 512), area.top, &origin);
	FillRect(dc, &area, brush);
	SetBrushOrgEx(dc, origin.x, origin.y, nullptr);

	// The holder keeps some of the light away.
	ESFlightStripBay::Fill(dc, { area.left, area.top, area.right, area.top + 1 }, Mix(colour, RGB(0, 0, 0), 26));
	ESFlightStripBay::Fill(dc, { area.left, area.top + 1, area.left + 1, area.bottom }, Mix(colour, RGB(0, 0, 0), 18));
}

// Plastic, with the light from above.
void Painter::PaintHolder(HDC dc, const RECT& area, COLORREF colour)
{
	ESFlightStripBay::Fill(dc, { area.left + 1, area.bottom, area.right, area.bottom + 1 }, RGB(14, 14, 15));
	ESFlightStripBay::Fill(dc, area, colour);
	const COLORREF bright = Mix(colour, RGB(255, 255, 255), 26), dark = Mix(colour, RGB(0, 0, 0), 30);
	ESFlightStripBay::Fill(dc, { area.left, area.top, area.right, area.top + 1 }, bright);
	ESFlightStripBay::Fill(dc, { area.left, area.top, area.left + 1, area.bottom }, bright);
	ESFlightStripBay::Fill(dc, { area.left, area.bottom - 1, area.right, area.bottom }, dark);
	ESFlightStripBay::Fill(dc, { area.right - 1, area.top, area.right, area.bottom }, dark);
}

// The name of a runway or a notice, in a red holder.
void Painter::PaintSign(HDC dc, const View& view, const RECT& area, COLORREF face, COLORREF holder, const std::string& id)
{
	PaintHolder(dc, area, holder);
	PaintPaper(dc, InnerOf(area, MetricsOf(view.size, Look::Paper)), face, id);
}

const Painter::Fonts& Painter::FontsOf(Size size, Font font)
{
	Fonts& fonts = m_Fonts[static_cast<int>(size) * 16 + static_cast<int>(font)];
	if (fonts.normal != nullptr)
		return fonts;
	const bool pen = font == Font::PenText, sign = font == Font::Sign;
	const bool plain = font == Font::PlainCallsign || font == Font::Plain;
	const Metrics& metrics = MetricsOf(size, plain ? Look::Jersey : pen || sign || font == Font::PrintCallsign || font == Font::PrintText ? Look::Paper : Look::Digital);
	const int height = font == Font::Callsign || font == Font::PrintCallsign || font == Font::PlainCallsign || sign ? metrics.callsign
		: font == Font::Tiny ? metrics.tiny : metrics.text;
	LOGFONTW wanted = {};
	wanted.lfHeight = -(sign ? height * 130 / 100 : pen ? height * 128 / 100 : height);
	wanted.lfWeight = font == Font::Tiny || font == Font::PrintText || font == Font::Plain || sign ? FW_NORMAL : FW_BOLD;
	wanted.lfQuality = CLEARTYPE_QUALITY;
	wanted.lfPitchAndFamily = static_cast<BYTE>(pen ? VARIABLE_PITCH | FF_SCRIPT : VARIABLE_PITCH | FF_SWISS);
	wcscpy_s(wanted.lfFaceName, pen ? L"Segoe Print" : plain ? L"Tahoma" : L"Arial");
	fonts.normal = CreateFontIndirectW(&wanted);

	// Text that is a little too long is squeezed before anything is cut off.
	const HDC screen = GetDC(nullptr);
	const HGDIOBJ old = SelectObject(screen, fonts.normal);
	TEXTMETRICW measured = {};
	GetTextMetricsW(screen, &measured);
	SelectObject(screen, old);
	ReleaseDC(nullptr, screen);
	wanted.lfWidth = std::max(1L, measured.tmAveCharWidth * 76 / 100);
	fonts.narrow = CreateFontIndirectW(&wanted);

	// Handwriting is wide, and a level without its digits would be of no use.
	if (pen)
	{
		wanted.lfHeight = wanted.lfHeight * 88 / 100;
		wanted.lfWidth = std::max(1L, measured.tmAveCharWidth * 52 / 100);
		fonts.tight = CreateFontIndirectW(&wanted);
	}
	return fonts;
}

// The widest of the fonts that the text fits in, or the narrow one if it has to be cut off.
HFONT Painter::FontFor(HDC dc, Size size, Font font, const std::string& text, int width, SIZE& extent)
{
	const Fonts& fonts = FontsOf(size, font);
	const HGDIOBJ old = GetCurrentObject(dc, OBJ_FONT);
	HFONT chosen = fonts.narrow;
	for (const HFONT each : { fonts.normal, fonts.narrow, fonts.tight })
	{
		if (each == nullptr)
			continue;
		SelectObject(dc, each);
		GetTextExtentPoint32A(dc, text.c_str(), static_cast<int>(text.size()), &extent);
		if (extent.cx <= width)
		{
			chosen = each;
			break;
		}
	}
	SelectObject(dc, old);
	return chosen;
}

bool Painter::Fits(HDC dc, Size size, Font font, const std::string& text, int width)
{
	SIZE extent = {};
	FontFor(dc, size, font, text, width, extent);
	return extent.cx <= width;
}

int Painter::WidthOf(HDC dc, Size size, Font font, const std::string& text)
{
	const HGDIOBJ old = SelectObject(dc, FontsOf(size, font).normal);
	SIZE extent = {};
	GetTextExtentPoint32A(dc, text.c_str(), static_cast<int>(text.size()), &extent);
	SelectObject(dc, old);
	return extent.cx;
}

void Painter::Text(HDC dc, Size size, Font font, const std::string& text, RECT area, UINT format, COLORREF colour)
{
	if (text.empty() || area.right <= area.left)
		return;
	const int length = static_cast<int>(text.size()), width = area.right - area.left;
	SIZE extent = {};
	const HGDIOBJ old = SelectObject(dc, FontFor(dc, size, font, text, width, extent));
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, colour);
	if (extent.cx <= width)
	{
		// Nearly everything fits, and this takes a fraction of the time of DrawText.
		const int x = (format & DT_RIGHT) != 0 ? area.right - extent.cx : (format & DT_CENTER) != 0 ? area.left + (width - extent.cx) / 2 : area.left;
		ExtTextOutA(dc, x, (area.top + area.bottom - extent.cy) / 2, 0, nullptr, text.c_str(), length, nullptr);
	}
	else
		DrawTextA(dc, text.c_str(), length, &area, format | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS | (font == Font::PenText ? DT_NOCLIP : 0));
	SelectObject(dc, old);
}

void Painter::PaintBar(HDC dc, const View& view)
{
	const Palette& palette = PaletteOf(view.look);
	ESFlightStripBay::Fill(dc, view.frame.top, palette.bar);
	ESFlightStripBay::Fill(dc, view.frame.bottom, palette.bar);
	for (const BarItem& item : view.frame.items)
	{
		RECT area = item.area;
		if (view.Jersey() && area.top >= view.frame.bottom.top && item.area.bottom > view.frame.top.bottom)
		{
			PaintJerseyBar(dc, view, item);
			continue;
		}
		COLORREF colour = palette.barText;
		switch (item.id)
		{
		case BarId::Tab:
		{
			RECT inner = area;
			InflateRect(&inner, -1, -2);
			ESFlightStripBay::Fill(dc, inner, item.on ? palette.tab : Mix(palette.bar, palette.line, 55));
			Outline(dc, inner, item.on ? palette.tab : palette.line, 1);
			if (item.on)
				colour = palette.tabText;
			break;
		}
		case BarId::BayCount:
			if (!item.on)
				colour = palette.barDim;
			break;
		case BarId::Title:
		case BarId::Runways:
		case BarId::Qnh:
		case BarId::Clock:
			colour = item.id == BarId::Runways ? palette.designatorText : palette.barText;
			if (view.Paper() && item.id == BarId::Runways)
				colour = RGB(255, 110, 100);	// the red of the designator does not show on black
			if (item.id == BarId::Title)
				colour = palette.barDim;	// not one of the tabs
			break;
		case BarId::Write:
			if (item.on)
			{
				ESFlightStripBay::Fill(dc, area, RGB(250, 214, 60));
				colour = RGB(16, 16, 16);
				break;
			}
			// fall through
		default:
		{
			RECT inner = area;
			InflateRect(&inner, -1, -2);
			Outline(dc, inner, palette.line, 1);
			if (item.id == BarId::Recover && !item.on)
				colour = palette.barDim;
			break;
		}
		}
		Text(dc, view.size, Font::Text, item.text, area, DT_CENTER, colour);
	}
}

// One or two lines on something to press.
void Painter::PaintButton(HDC dc, const View& view, const RECT& area, const std::string& text, COLORREF face, COLORREF ink, bool pressed)
{
	PaintRaised(dc, area, face, pressed);
	RECT inner = area;
	InflateRect(&inner, -2, -2);
	const std::size_t line = text.find('\n');
	if (line == std::string::npos)
	{
		Text(dc, view.size, Font::Plain, text, inner, DT_CENTER, ink);
		return;
	}
	const LONG middle = (inner.top + inner.bottom) / 2;
	Text(dc, view.size, Font::Plain, text.substr(0, line), { inner.left, inner.top, inner.right, middle }, DT_CENTER, ink);
	Text(dc, view.size, Font::Plain, text.substr(line + 1), { inner.left, middle, inner.right, inner.bottom }, DT_CENTER, ink);
}

void Painter::PaintJerseyBar(HDC dc, const View& view, const BarItem& item)
{
	const Palette& palette = kJersey;
	RECT area = item.area;
	InflateRect(&area, -1, -2);
	switch (item.id)
	{
	case BarId::Clock:
		Segments(dc, item.text, area, palette.barText);
		return;
	case BarId::Unit:
		Text(dc, view.size, Font::PlainCallsign, item.text, area, DT_CENTER, palette.barText);
		return;
	case BarId::Runways:
	{
		Outline(dc, area, palette.line, 1);
		const std::size_t line = item.text.find('\n');
		const LONG middle = (area.top + area.bottom) / 2;
		if (line == std::string::npos)
			Text(dc, view.size, Font::Plain, item.text, area, DT_CENTER, palette.barText);
		else
		{
			Text(dc, view.size, Font::Plain, item.text.substr(0, line), { area.left, area.top, area.right, middle }, DT_CENTER, palette.barText);
			Text(dc, view.size, Font::PlainCallsign, item.text.substr(line + 1), { area.left, middle, area.right, area.bottom }, DT_CENTER, palette.barText);
		}
		return;
	}
	default:
	{
		const bool pressed = item.id == BarId::Write && item.on;
		const bool grey = item.id != BarId::Write && !item.on;
		const bool target = item.id == BarId::Bin && !view.dragged.empty();		// a strip can be let go here
		if (item.id == BarId::Atis)
		{
			// The current letter is only text, and a button as long as nobody has chosen it.
			if (item.text.size() == 1)
			{
				Text(dc, view.size, Font::PlainCallsign, item.text, area, DT_CENTER, palette.barText);
				return;
			}
		}
		if (item.id == BarId::Qnh && item.value != 0 && view.desk->Now().second % 2 != 0)	// flashes
		{
			PaintButton(dc, view, area, item.text, RGB(255, 60, 150), RGB(20, 20, 20), false);
			return;
		}
		PaintButton(dc, view, area, item.text, target ? RGB(150, 205, 236) : pressed ? RGB(168, 164, 154) : palette.button, grey ? RGB(146, 142, 134) : palette.buttonText, pressed);
		break;
	}
	}
}

// The title is blue once it has been clicked. At its left it says what the box under the mouse is, and
// at its right how many strips there are.
void Painter::PaintJerseyTitle(HDC dc, const View& view, const BayArea& bay)
{
	const auto has = [&](const std::string& id) { return !id.empty() && std::any_of(bay.strips.begin(), bay.strips.end(), [&](const StripArea& strip) { return strip.id == id; }); };
	const bool chosen = view.bay == bay.bay->id;
	const COLORREF colour = chosen ? RGB(62, 148, 210) : kJersey.header;
	Shade(dc, bay.header, Mix(colour, RGB(255, 255, 255), 22), Mix(colour, RGB(0, 0, 0), 14));
	ESFlightStripBay::Fill(dc, { bay.header.left, bay.header.bottom - 1, bay.header.right, bay.header.bottom }, Mix(colour, RGB(0, 0, 0), 40));
	const COLORREF ink = kJersey.headerText;
	RECT title = bay.header;
	InflateRect(&title, -4, 0);
	const LONG buttons = bay.sort.right > 0 ? bay.sort.left : bay.plan.right > 0 ? bay.plan.left : bay.header.right;

	const char* const field = has(view.hover) && view.dragged.empty() ? FieldName(view.hoverBox) : "";
	const std::string name = (bay.folded ? "+ " : "") + std::string(bay.bay->title);
	const LONG width = WidthOf(dc, view.size, Font::Plain, name), middle = (bay.header.left + bay.header.right) / 2;
	const LONG left = std::max<LONG>(title.left, std::min(middle - width / 2, buttons - 4 - width));
	if (*field != '\0')
	{
		// So that it is told from the title, and yellow does not show well on grey.
		const LONG end = title.left + WidthOf(dc, view.size, Font::Plain, field);
		if (end + 8 < left)
		{
			ESFlightStripBay::Fill(dc, { title.left - 3, title.top + 2, end + 3, title.bottom - 3 }, RGB(92, 94, 92));
			Text(dc, view.size, Font::Plain, field, { title.left, title.top, end + 1, title.bottom }, DT_LEFT, RGB(255, 240, 110));
		}
	}
	Text(dc, view.size, Font::Plain, name, { left, title.top, std::min<LONG>(left + width + 1, buttons - 2), title.bottom }, DT_LEFT, ink);

	if (const std::size_t count = view.desk->StripsIn(view.position, *bay.bay).size(); count > 0)
		Text(dc, view.size, Font::Plain, std::to_string(count), { bay.header.right - (bay.header.bottom - bay.header.top), title.top, bay.header.right - 2, title.bottom }, DT_CENTER, kJersey.count);

	if (bay.sort.right > 0)
	{
		PaintRaised(dc, bay.sort, kJersey.button, false);
		// Two arrows that chase each other.
		Gdiplus::Graphics graphics(dc);
		graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		const float size = (bay.sort.bottom - bay.sort.top) * 0.5f, x = (bay.sort.left + bay.sort.right) / 2.0f, y = (bay.sort.top + bay.sort.bottom) / 2.0f;
		Gdiplus::Pen pen(Plus(kJersey.buttonText), view.size == Size::Large ? 2.4f : 1.6f);
		pen.SetEndCap(Gdiplus::LineCapArrowAnchor);
		graphics.DrawArc(&pen, x - size / 2, y - size / 2, size, size, 170.0f, 140.0f);
		graphics.DrawArc(&pen, x - size / 2, y - size / 2, size, size, 350.0f, 140.0f);
	}
	if (bay.plan.right > 0)
	{
		PaintRaised(dc, bay.plan, kJersey.button, false);
		const LONG mark = (bay.plan.bottom - bay.plan.top) / 3;
		RECT word = bay.plan;
		InflateRect(&word, -2, -2);
		word.right -= mark + 2;
		Text(dc, view.size, Font::Plain, "FPL", word, DT_CENTER, kJersey.buttonText);
		// A small arrow, because it opens a list.
		const LONG half = std::max<LONG>(2, mark / 2), centre = word.right + half - 1, top = (word.top + word.bottom - half) / 2;
		for (LONG row = 0; row <= half; ++row)
			ESFlightStripBay::Fill(dc, { centre - half + row, top + row, centre + half - row + 1, top + row + 1 }, kJersey.buttonText);
	}
}

void Painter::PaintGroup(HDC dc, const View& view, const BayArea& bay, const GroupArea& group)
{
	const Palette& palette = PaletteOf(view.look);
	if (bay.bay->grouping == Grouping::ExitFix)
	{
		// The tan headings of the area control strip displays at Swanwick.
		if (view.Paper())
			PaintPaper(dc, group.area, RGB(186, 164, 124), group.name);
		else
			ESFlightStripBay::Fill(dc, group.area, RGB(186, 164, 124));
		RECT text = group.area;
		InflateRect(&text, -6, 0);
		Text(dc, view.size, Font::Text, group.name, text, DT_LEFT, RGB(16, 16, 16));
		return;
	}

	bool occupied = false;
	for (const StripArea& strip : bay.strips)
		occupied = occupied || (strip.id != view.dragged && view.desk->GroupOf(view.position, bay.bay->id, strip.id) == group.name);
	if (view.Paper())
		PaintSign(dc, view, group.area, occupied ? palette.occupied : palette.designator, kSign, group.name);
	else
	{
		ESFlightStripBay::Fill(dc, group.area, occupied ? palette.occupied : palette.designator);
		Outline(dc, group.area, occupied ? palette.occupied : palette.designatorText, 1);
	}
	const COLORREF colour = occupied ? palette.occupiedText : palette.designatorText;
	RECT text = group.area;
	InflateRect(&text, -6, 0);

	// How long ago the last one went and what it was, for whoever works out the separation.
	const LastDeparture* const last = view.desk->LastFrom(group.name);
	const unsigned long long since = last == nullptr ? 0 : view.desk->Now().ticks - last->ticks;
	std::string lapse;
	if (last != nullptr && since < 10 * 60 * 1000)
		lapse = last->callsign + (last->wake == ' ' ? "" : std::string("/") + last->wake) + "  " + Lapse(since);
	const int width = text.right - text.left;
	RECT right = text;
	right.left = text.left + width * 45 / 100;
	if (!lapse.empty())
		text.right = right.left;
	Text(dc, view.size, view.Paper() ? Font::Sign : Font::Callsign, group.name.empty() ? "RUNWAY" : (width > 180 && lapse.empty() ? "RUNWAY " : "") + group.name, text, view.Paper() && lapse.empty() ? DT_CENTER : DT_LEFT, colour);
	Text(dc, view.size, Font::Text, lapse, right, DT_RIGHT, colour);
}

void Painter::PaintBox(HDC dc, const View& view, const Flight& flight, const BoxArea& box, Kind kind, int sequence)
{
	const Palette& palette = PaletteOf(view.look);
	BoxText content = view.Paper() ? FillPaper(*view.desk, view.position, flight, box.id) : view.Jersey() ? FillJersey(*view.desk, view.position, flight, box.id) : ESFlightStripBay::Fill(*view.desk, view.position, flight, box.id);
	if (box.id == BoxId::Sequence && sequence > 0)
		content.text = std::to_string(sequence);
	const COLORREF face = palette.face[static_cast<int>(kind)];
	RECT area = box.area;

	if (view.Jersey() && IsButton(box.id) && (box.id != BoxId::Time || content.tone == Tone::Label))
	{
		if (content.text.empty())
			return;
		InflateRect(&area, -1, -1);
		const bool offered = box.id == BoxId::Next && flight.control == Control::OfferedToMe, waiting = content.tone == Tone::Caution;
		COLORREF colour = waiting ? RGB(236, 178, 84) : offered ? RGB(250, 214, 60) : palette.button, ink = palette.buttonText;
		if (box.id == BoxId::Release && content.pressed)
			colour = waiting ? RGB(255, 232, 40) : content.tone == Tone::Alert ? kAlert : RGB(40, 196, 60);
		else if (content.pressed)
		{
			colour = RGB(52, 54, 56);
			ink = RGB(255, 168, 60);
		}
		PaintButton(dc, view, area, content.text, colour, ink, waiting || content.pressed);
		if (view.hover == flight.callsign && view.hoverBox == box.id && (!waiting || box.id == BoxId::Release))
			Outline(dc, area, palette.tab, 1);
		return;
	}
	if (box.id == BoxId::Next)
	{
		if (content.text.empty())
			return;
		InflateRect(&area, -2, -2);
		const bool offered = flight.control == Control::OfferedToMe, waiting = content.tone == Tone::Caution;
		// On paper it is a label that is stuck on the holder.
		ESFlightStripBay::Fill(dc, area, waiting ? kCaution : offered ? RGB(250, 214, 60) : palette.button);
		if (view.hover == flight.callsign && view.hoverBox == BoxId::Next && !waiting)
			Outline(dc, area, kSelected, 1);
		InflateRect(&area, -1, 0);
		Text(dc, view.size, view.size == Size::Small ? Font::Tiny : Font::Text, content.text, area, DT_CENTER, waiting ? RGB(255, 255, 255) : offered ? RGB(16, 16, 16) : palette.buttonText);
		return;
	}

	const bool hovered = view.hover == flight.callsign && view.hoverBox == box.id && (IsEditable(box.id) || (view.Jersey() && box.id == BoxId::Sid));
	if (view.Paper() || view.Jersey())
	{
		if (view.Jersey() && content.tone == Tone::Caution)
		{
			ESFlightStripBay::Fill(dc, area, kOrange);
			content.tone = Tone::Plain;
		}
		if (hovered)
			ESFlightStripBay::Fill(dc, area, Mix(face, RGB(120, 170, 230), 30));
		else if (content.tone == Tone::Label)
			return;		// nobody prints what belongs in an empty box
	}
	else if (box.id == BoxId::Callsign)
	{
		// White when this controller has the aircraft, for those who track them.
		const Position role = view.desk->RoleFor(view.position, flight.callsign);
		const bool radar = role == Position::Approach || role == Position::Area;
		if (!radar || flight.manual || flight.control == Control::Mine || flight.control == Control::OfferedByMe)
			ESFlightStripBay::Fill(dc, area, palette.callsign);
	}
	else if (hovered)
		ESFlightStripBay::Fill(dc, area, Mix(face, RGB(255, 255, 255), 55));

	if (box.id == BoxId::Release)
	{
		// It has nothing to say, so it looks like something to press.
		RECT edge = area;
		InflateRect(&edge, -2, -2);
		if (content.pressed)
			ESFlightStripBay::Fill(dc, edge, Mix(face, palette.text, 28));
		Outline(dc, edge, Mix(face, palette.text, content.pressed ? 80 : 45), 1);
	}

	const bool usual = box.id == BoxId::Callsign || box.id == BoxId::Note || box.id == BoxId::Route || box.id == BoxId::Type;
	const bool leading = box.place == Place::Usual ? usual : box.place == Place::Left;
	area.left += leading ? 4 : 2;
	area.right -= box.place == Place::Right ? 4 : 2;
	if (view.Paper() && box.id == BoxId::Sid && box.place == Place::Left)
	{
		// The route follows, as far as there is room for whole points of it.
		for (const std::string& point : RouteBehind(content.text, flight.route))
		{
			const std::string longer = content.text + (content.text.empty() ? "" : " ") + point;
			if (WidthOf(dc, view.size, Font::PrintText, longer) > area.right - area.left)
				break;
			content.text = longer;
		}
	}

	const bool written = view.Paper() && IsWritten(box.id);
	COLORREF colour = written ? kPen : palette.text;
	Font font = view.Jersey() ? box.id == BoxId::Callsign || box.id == BoxId::Point ? Font::PlainCallsign : Font::Plain : box.id == BoxId::Callsign ? view.Paper() ? Font::PrintCallsign : Font::Callsign : written ? Font::PenText : view.Paper() ? Font::PrintText : Font::Text;
	switch (content.tone)
	{
	case Tone::Label:
		colour = Mix(face, palette.text, view.Paper() ? 34 : 38);
		font = view.Jersey() ? Font::Plain : Font::Tiny;
		break;
	case Tone::Good:
	case Tone::Caution:
	case Tone::Alert:
	{
		RECT badge = area;
		InflateRect(&badge, 1, -2);
		if (view.Paper())
		{
			if (box.id == BoxId::Qnh && leading)
				badge.right = std::min<LONG>(badge.right, area.left + WidthOf(dc, view.size, font, content.text) + 4);
			Highlight(dc, badge, content.tone);
			break;
		}
		ESFlightStripBay::Fill(dc, badge, content.tone == Tone::Good ? kGood : content.tone == Tone::Caution ? kCaution : kAlert);
		colour = RGB(255, 255, 255);
		break;
	}
	default:
		break;
	}

	const int height = area.bottom - area.top;
	const int symbol = std::min(height, MetricsOf(view.size).text) * 7 / 10;
	if (content.arrow != 0 || content.tick)
	{
		Gdiplus::Graphics graphics(dc);
		graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		const float thick = view.size == Size::Large ? 2.2f : 1.6f;
		const float middle = (area.top + area.bottom) / 2.0f;
		const float half = symbol / 2.0f;
		if (content.arrow != 0)
		{
			Gdiplus::Pen pen(Plus(colour), thick);
			const float x = area.left + half * 0.7f + 1.0f;
			const float tip = middle - half * content.arrow, tail = middle + half * content.arrow;
			const float wing = half * 0.65f;
			graphics.DrawLine(&pen, x, tail, x, tip);
			graphics.DrawLine(&pen, x, tip, x - wing, tip + wing * content.arrow);
			graphics.DrawLine(&pen, x, tip, x + wing, tip + wing * content.arrow);
			area.left += symbol * 7 / 10 + 2;
		}
		if (content.tick)
		{
			Gdiplus::Pen pen(Plus(kGood), thick);
			const float x = static_cast<float>(area.right - symbol * 8 / 10);
			graphics.DrawLine(&pen, x, middle, x + symbol * 0.28f, middle + half * 0.7f);
			graphics.DrawLine(&pen, x + symbol * 0.28f, middle + half * 0.7f, x + symbol * 0.75f, middle - half * 0.8f);
			area.right -= symbol * 8 / 10 + (view.Paper() ? 0 : 1);
			area.left -= view.Paper() ? 1 : 0;	// the print is a little wider
		}
	}
	if (view.Paper() && box.id == BoxId::Note && height >= 2 * MetricsOf(view.size, Look::Paper).text && WidthOf(dc, view.size, font, content.text) > area.right - area.left)
	{
		// There is room for a second line on paper.
		std::size_t split = std::string::npos;
		for (std::size_t at = content.text.find(' '); at != std::string::npos; at = content.text.find(' ', at + 1))
			if (split == std::string::npos || WidthOf(dc, view.size, font, content.text.substr(0, at)) <= area.right - area.left)
				split = at;
		if (split != std::string::npos)
		{
			const LONG middle = (area.top + area.bottom) / 2;
			Text(dc, view.size, font, content.text.substr(0, split), { area.left, area.top, area.right, middle }, DT_LEFT, colour);
			Text(dc, view.size, font, content.text.substr(split + 1), { area.left, middle, area.right, area.bottom }, DT_LEFT, colour);
			return;
		}
	}
	Text(dc, view.size, font, content.text, area, leading ? DT_LEFT : box.place == Place::Right ? DT_RIGHT : DT_CENTER, colour);
}

void Painter::PaintInk(HDC dc, const View& view, const RECT& area, const Stroke& stroke, bool light)
{
	if (stroke.size() < 2)
		return;
	Gdiplus::Graphics graphics(dc);
	graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	Gdiplus::Pen pen(Plus(light ? RGB(255, 255, 255) : RGB(12, 24, 120)), view.size == Size::Large ? 2.4f : 1.7f);
	pen.SetLineJoin(Gdiplus::LineJoinRound);
	pen.SetStartCap(Gdiplus::LineCapRound);
	pen.SetEndCap(Gdiplus::LineCapRound);
	std::vector<Gdiplus::PointF> points;
	for (const InkPoint& point : stroke)
		points.push_back(Gdiplus::PointF(area.left + point.x * (area.right - area.left), area.top + point.y * (area.bottom - area.top)));
	graphics.DrawLines(&pen, points.data(), static_cast<INT>(points.size()));
}

void Painter::PaintStrip(HDC dc, const View& view, const BayArea& bay, const StripArea& placed, POINT offset)
{
	const Strip* const strip = view.desk->FindStrip(view.position, placed.id);
	if (strip == nullptr)
		return;
	const Palette& palette = PaletteOf(view.look);
	const Metrics& metrics = MetricsOf(view.size, view.look);
	StripArea area = placed;
	OffsetRect(&area.area, offset.x, offset.y);
	const RECT inner = InnerOf(area.area, metrics);

	const Flight* const flight = view.desk->Find(strip->id);
	bool light = false;
	if (strip->info || flight == nullptr)
	{
		const COLORREF face = InfoFace(strip->colour);
		light = strip->colour == InfoColour::Red || (view.Paper() && strip->colour == InfoColour::Orange);
		if (view.Paper())
			PaintSign(dc, view, area.area, strip->colour == InfoColour::Orange ? RGB(236, 100, 44) : face,
				strip->colour == InfoColour::Yellow ? Mix(face, RGB(0, 0, 0), 30) : kSign, strip->id);
		else
		{
			ESFlightStripBay::Fill(dc, area.area, Mix(face, RGB(0, 0, 0), 35));
			ESFlightStripBay::Fill(dc, inner, face);
		}
		RECT text = inner;
		InflateRect(&text, -6, 0);
		const LONG wide = inner.right - inner.left, first = inner.left + wide * 42 / 100;
		if (view.Jersey() && metrics.twoLines && WidthOf(dc, view.size, Font::Callsign, strip->text) < first - text.left)
		{
			// Two empty boxes to write in, as on those for the rescue services.
			for (const LONG x : { first, inner.left + wide * 58 / 100 })
				ESFlightStripBay::Fill(dc, { x, inner.top, x + 1, inner.bottom }, Mix(face, RGB(0, 0, 0), 40));
			text.right = first;
		}
		Text(dc, view.size, view.Paper() ? Font::Sign : Font::Callsign, strip->text, text, view.Paper() ? DT_CENTER : DT_LEFT, light ? RGB(255, 255, 255) : RGB(16, 16, 16));
	}
	else
	{
		const Kind kind = view.desk->KindOf(view.position, *flight);
		const COLORREF face = palette.face[static_cast<int>(kind)];
		const COLORREF line = Mix(face, RGB(0, 0, 0), view.Paper() ? 42 : 34);
		if (view.Paper())
		{
			// The paper ends where the button is, and without one it covers all of the holder.
			PaintHolder(dc, area.area, palette.holder[static_cast<int>(kind)]);
			RECT paper = inner;
			if (!area.boxes.empty() && !FillPaper(*view.desk, view.position, *flight, BoxId::Next).text.empty())
				paper.right = area.boxes.back().area.left + offset.x;
			PaintPaper(dc, paper, face, strip->id);
		}
		else
		{
			ESFlightStripBay::Fill(dc, area.area, palette.holder[static_cast<int>(kind)]);
			ESFlightStripBay::Fill(dc, inner, face);
		}

		// A merged bay is one sequence, not one for each of its parts.
		int sequence = 0;
		if (!bay.bay->parts.empty())
			sequence = static_cast<int>(std::find_if(bay.strips.begin(), bay.strips.end(), [&](const StripArea& each) { return each.id == placed.id; }) - bay.strips.begin()) + 1;
		for (BoxArea& box : area.boxes)
		{
			OffsetRect(&box.area, offset.x, offset.y);
			PaintBox(dc, view, *flight, box, kind, sequence);
		}
		for (RECT& printed : area.lines)
		{
			OffsetRect(&printed, offset.x, offset.y);
			ESFlightStripBay::Fill(dc, printed, line);
		}
		for (const BoxArea& box : area.boxes)
		{
			if (metrics.twoLines && view.look != Look::Digital)
				break;		// a form has its own
			if (box.area.right < inner.right)
				ESFlightStripBay::Fill(dc, { box.area.right - 1, box.area.top, box.area.right, box.area.bottom }, line);
			if (box.area.bottom < inner.bottom)
				ESFlightStripBay::Fill(dc, { box.area.left, box.area.bottom - 1, box.area.right - 1, box.area.bottom }, Mix(face, line, 55));
		}

		// Gone to the next sector.
		if (bay.bay->id == BayId::Transferred)
		{
			const int middle = (inner.top + inner.bottom) / 2;
			const LONG end = area.boxes.empty() ? inner.right : area.boxes.back().area.left - 2;
			if (view.Paper())
			{
				// By hand, so not quite straight.
				Gdiplus::Graphics graphics(dc);
				graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
				Gdiplus::Pen pen(Plus(kAlert), view.size == Size::Large ? 2.6f : 1.9f);
				const float left = inner.left + 5.0f, width = end - 8.0f - left, y = static_cast<float>(middle);
				const Gdiplus::PointF points[] = { { left, y + 2.5f }, { left + width * 0.3f, y - 0.5f }, { left + width * 0.7f, y + 1.0f }, { left + width, y - 2.5f } };
				graphics.DrawCurve(&pen, points, 4);
			}
			else
				ESFlightStripBay::Fill(dc, { inner.left, middle - 1, end, middle + 1 }, kAlert);
		}
	}

	for (const Stroke& stroke : strip->ink)
		PaintInk(dc, view, inner, stroke, light);
	if (view.inking == strip->id)
		PaintInk(dc, view, inner, view.stroke, light);

	if (strip->fresh)
	{
		Outline(dc, area.area, view.Paper() ? kAlert : kFresh, 2);
		POINT corner[3] = { { area.area.left, area.area.top }, { area.area.left + 11, area.area.top }, { area.area.left, area.area.top + 11 } };
		SetDCBrushColor(dc, kAlert);
		SetDCPenColor(dc, kAlert);
		const HGDIOBJ brush = SelectObject(dc, GetStockObject(DC_BRUSH));
		const HGDIOBJ pen = SelectObject(dc, GetStockObject(DC_PEN));
		Polygon(dc, corner, 3);
		SelectObject(dc, brush);
		SelectObject(dc, pen);
	}
	if (!strip->info && view.selected == strip->id)
		Outline(dc, area.area, view.Jersey() ? kChosen : kSelected, view.Jersey() ? view.size == Size::Large ? 4 : 3 : metrics.holder);
}

void Painter::PaintBay(HDC dc, const View& view, const BayArea& bay)
{
	const Palette& palette = PaletteOf(view.look);
	if (view.Jersey())
	{
		const unsigned style = StyleOf(*bay.bay);
		ESFlightStripBay::Fill(dc, bay.body, (style & kRed) != 0 ? kRedBay : (style & kLight) != 0 ? kLightBay : palette.body);
		for (int x = bay.rail.left; x < bay.rail.right; ++x)
			ESFlightStripBay::Fill(dc, { x, bay.rail.top, x + 1, bay.rail.bottom }, Mix(RGB(118, 114, 112), RGB(38, 37, 38), 100 * (x - bay.rail.left) / (bay.rail.right - bay.rail.left)));
		PaintJerseyTitle(dc, view, bay);
		if (view.bay == bay.bay->id && bay.body.bottom > bay.body.top)
			Outline(dc, bay.body, kJersey.tab, 2);
	}
	else
	{
		ESFlightStripBay::Fill(dc, bay.header, palette.header);
		ESFlightStripBay::Fill(dc, bay.body, palette.body);
	}
	if (view.Paper())
	{
		// The rim of the tray, and the two rails that the holders lie on.
		if (bay.body.bottom > bay.body.top)
		{
			Outline(dc, bay.body, RGB(228, 228, 220), 2);
			const int width = bay.body.right - bay.body.left, rail = MetricsOf(view.size).text / 2;
			for (const int at : { 20, 80 })
			{
				const LONG x = bay.body.left + width * at / 100 - rail / 2;
				ESFlightStripBay::Fill(dc, { x, bay.body.top + 2, x + rail, bay.body.bottom - 2 }, RGB(222, 222, 214));
				ESFlightStripBay::Fill(dc, { x + rail, bay.body.top + 2, x + rail + 1, bay.body.bottom - 2 }, RGB(160, 160, 152));
			}
		}
	}
	if (!view.Jersey())
	{
		const std::size_t count = view.desk->StripsIn(view.position, *bay.bay).size();
		RECT title = bay.header;
		InflateRect(&title, -6, 0);
		const LONG right = title.right;
		title.right -= 40;
		const std::string name = (bay.folded ? "+ " : "") + std::string(bay.bay->title);
		if (view.Paper())
		{
			const LONG end = std::min<LONG>(title.right, title.left + WidthOf(dc, view.size, Font::Text, name));
			ESFlightStripBay::Fill(dc, { title.left - 4, title.top + 2, end + 4, title.bottom - 2 }, RGB(244, 244, 242));
		}
		Text(dc, view.size, Font::Text, name, title, DT_LEFT, palette.headerText);
		title.left = title.right;
		title.right = right;
		if (count > 0)
			Text(dc, view.size, Font::Text, std::to_string(count), title, DT_RIGHT, palette.count);
	}
	if (bay.folded || bay.body.bottom <= bay.body.top)
		return;

	const int saved = SaveDC(dc);
	IntersectClipRect(dc, bay.body.left, bay.body.top, bay.body.right, bay.body.bottom);
	for (const GroupArea& group : bay.groups)
		PaintGroup(dc, view, bay, group);
	for (const StripArea& strip : bay.strips)
		if (strip.id != view.dragged && strip.area.bottom > bay.body.top && strip.area.top < bay.body.bottom)
			PaintStrip(dc, view, bay, strip, { 0, 0 });

	// Says that there are more than can be seen, and on which side.
	int above = 0, below = 0;
	for (const StripArea& strip : bay.strips)
	{
		above += strip.area.top < bay.body.top - 4;
		below += strip.area.bottom > bay.body.bottom + 4;
	}
	const auto more = [&](int hidden, bool top)
	{
		if (hidden == 0)
			return;
		const std::string text = std::to_string(hidden) + (top ? " MORE ABOVE" : " MORE BELOW");
		const int height = MetricsOf(view.size).tiny + 4;
		RECT note = bay.body;
		(top ? note.bottom : note.top) = top ? bay.body.top + height : bay.body.bottom - height;
		note.left = std::max(note.left, note.right - 110 * MetricsOf(view.size).tiny / 11);
		ESFlightStripBay::Fill(dc, note, RGB(250, 214, 60));
		Text(dc, view.size, Font::Tiny, text, note, DT_CENTER, RGB(16, 16, 16));
	};
	more(above, true);
	more(below, false);
	RestoreDC(dc, saved);
}

// Below the box, so that both can be read, or above it at the lower edge of the window. The type is
// above the callsign on paper, which is not to be covered.
void Painter::PaintTip(HDC dc, const View& view)
{
	for (const BayArea& bay : view.scene.bays)
	{
		for (const StripArea& strip : bay.strips)
		{
			if (strip.id != view.hover)
				continue;
			for (const BoxArea& box : strip.boxes)
			{
				RECT seen;
				if (box.id != view.hoverBox || !IntersectRect(&seen, &box.area, &bay.body))
					continue;
				const RECT& content = view.frame.content;
				const int text = MetricsOf(view.size).text;
				const LONG height = text + 8;
				const LONG width = std::min<LONG>(static_cast<LONG>(view.tip.size()) * text * 70 / 100 + 14, content.right - content.left);
				const LONG left = std::max(content.left, std::min(box.area.left, content.right - width));
				const bool above = seen.bottom + height > content.bottom || (view.Paper() && box.id == BoxId::Type && seen.top - height >= content.top);
				const LONG top = above ? seen.top - height : seen.bottom;
				const RECT area = { left, top, left + width, top + height };
				ESFlightStripBay::Fill(dc, area, RGB(255, 255, 225));
				Outline(dc, area, RGB(16, 16, 16), 1);
				Text(dc, view.size, Font::Text, view.tip, area, DT_CENTER, RGB(16, 16, 16));
				return;
			}
		}
	}
}

void Painter::Paint(HDC dc, const RECT& client, const View& view)
{
	const Palette& palette = PaletteOf(view.look);
	ESFlightStripBay::Fill(dc, client, palette.board);
	if (view.desk == nullptr)
		return;
	PaintBar(dc, view);
	for (const BayArea& bay : view.scene.bays)
		PaintBay(dc, view, bay);
	if (!view.hint.empty() && !view.scene.bays.empty())
	{
		RECT area = view.frame.content;
		area.top = area.bottom - MetricsOf(view.size).header - 8;
		ESFlightStripBay::Fill(dc, area, RGB(250, 214, 60));
		Text(dc, view.size, Font::Text, view.hint, area, DT_CENTER, RGB(16, 16, 16));
	}
	if (!view.dragged.empty())
	{
		if (view.target.valid)
			ESFlightStripBay::Fill(dc, view.target.mark, palette.mark);
		for (const BayArea& bay : view.scene.bays)
			for (const StripArea& strip : bay.strips)
				if (strip.id == view.dragged)
					PaintStrip(dc, view, bay, strip, view.offset);
		if (view.target.valid && *view.target.into != '\0')
		{
			// What the strip will be, as there is no title to tell.
			const std::string into = view.target.into;
			const int height = MetricsOf(view.size).tiny + 6;
			const int width = static_cast<int>(into.size()) * MetricsOf(view.size).tiny * 70 / 100 + 12;
			const int middle = (view.target.mark.top + view.target.mark.bottom) / 2;
			const LONG top = std::max(view.frame.content.top, std::min<LONG>(middle - height / 2, view.frame.content.bottom - height));
			const RECT tag = { std::max<LONG>(view.target.mark.left, view.target.mark.right - width), top, view.target.mark.right, top + height };
			ESFlightStripBay::Fill(dc, tag, palette.mark);
			Text(dc, view.size, Font::Tiny, into, tag, DT_CENTER, RGB(16, 16, 16));
		}
	}
	if (!view.tip.empty() && view.dragged.empty())
		PaintTip(dc, view);
	Outline(dc, client, palette.line, 1);
}

} // namespace ESFlightStripBay
