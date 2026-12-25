#include "Painter.hpp"

#include <algorithm>
#include <cstdio>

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

// White paper in coloured plastic holders on a black board, as at Ronaldsway and Newquay.
const Palette kPaper =
{
	RGB(24, 24, 24), RGB(44, 44, 46), RGB(24, 24, 24), RGB(244, 244, 240), RGB(250, 214, 60),
	RGB(24, 24, 24), RGB(232, 234, 236), RGB(140, 146, 154), RGB(244, 244, 240), RGB(20, 20, 20), RGB(128, 130, 134),
	{ RGB(250, 249, 243), RGB(250, 249, 243), RGB(250, 249, 243), RGB(250, 249, 243) },
	{ RGB(44, 104, 190), RGB(232, 128, 32), RGB(206, 40, 52), RGB(36, 144, 76) },
	RGB(22, 22, 30), RGB(172, 172, 166), RGB(250, 249, 243),
	RGB(226, 226, 218), RGB(22, 22, 30),
	RGB(250, 249, 243), RGB(200, 20, 24), RGB(200, 20, 24), RGB(255, 255, 255),
	RGB(255, 236, 70), true,
};

const COLORREF kGood = RGB(22, 122, 50);
const COLORREF kCaution = RGB(214, 140, 0);
const COLORREF kAlert = RGB(206, 24, 24);
const COLORREF kSelected = RGB(0, 214, 230);
const COLORREF kFresh = RGB(255, 255, 255);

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

std::string Lapse(unsigned long long ms)
{
	char text[16];
	std::snprintf(text, sizeof(text), "%llu:%02llu", ms / 60000, ms / 1000 % 60);
	return text;
}

} // namespace

const Palette& PaletteOf(bool paper)
{
	return paper ? kPaper : kElectronic;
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
	}
	if (m_Gdiplus != 0)
		Gdiplus::GdiplusShutdown(m_Gdiplus);
}

const Painter::Fonts& Painter::FontsOf(Size size, Font font)
{
	Fonts& fonts = m_Fonts[static_cast<int>(size) * 8 + static_cast<int>(font)];
	if (fonts.normal != nullptr)
		return fonts;
	const Metrics& metrics = MetricsOf(size);
	LOGFONTW wanted = {};
	wanted.lfHeight = -(font == Font::Callsign ? metrics.callsign : font == Font::Text ? metrics.text : metrics.tiny);
	wanted.lfWeight = font == Font::Tiny ? FW_NORMAL : FW_BOLD;
	wanted.lfQuality = CLEARTYPE_QUALITY;
	wcscpy_s(wanted.lfFaceName, L"Arial");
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
	return fonts;
}

void Painter::Text(HDC dc, Size size, Font font, const std::string& text, RECT area, UINT format, COLORREF colour)
{
	if (text.empty() || area.right <= area.left)
		return;
	const Fonts& fonts = FontsOf(size, font);
	const HGDIOBJ old = SelectObject(dc, fonts.normal);
	const int length = static_cast<int>(text.size()), width = area.right - area.left;
	SIZE extent = {};
	GetTextExtentPoint32A(dc, text.c_str(), length, &extent);
	if (extent.cx > width)
	{
		SelectObject(dc, fonts.narrow);
		GetTextExtentPoint32A(dc, text.c_str(), length, &extent);
	}
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, colour);
	if (extent.cx <= width)
	{
		// Nearly everything fits, and this takes a fraction of the time of DrawText.
		const int x = (format & DT_RIGHT) != 0 ? area.right - extent.cx : (format & DT_CENTER) != 0 ? area.left + (width - extent.cx) / 2 : area.left;
		ExtTextOutA(dc, x, (area.top + area.bottom - extent.cy) / 2, 0, nullptr, text.c_str(), length, nullptr);
	}
	else
		DrawTextA(dc, text.c_str(), length, &area, format | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
	SelectObject(dc, old);
}

void Painter::PaintBar(HDC dc, const View& view)
{
	const Palette& palette = PaletteOf(view.paper);
	ESFlightStripBay::Fill(dc, view.frame.top, palette.bar);
	ESFlightStripBay::Fill(dc, view.frame.bottom, palette.bar);
	for (const BarItem& item : view.frame.items)
	{
		RECT area = item.area;
		COLORREF colour = palette.barText;
		switch (item.id)
		{
		case BarId::Tab:
			if (item.on)
			{
				ESFlightStripBay::Fill(dc, area, palette.tab);
				colour = palette.tabText;
			}
			break;
		case BarId::BayCount:
			if (!item.on)
				colour = palette.barDim;
			break;
		case BarId::Title:
		case BarId::Runways:
		case BarId::Qnh:
		case BarId::Clock:
			colour = item.id == BarId::Runways ? palette.designatorText : palette.barText;
			if (view.paper && item.id == BarId::Runways)
				colour = RGB(255, 110, 100);	// the red of the designator does not show on black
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

void Painter::PaintGroup(HDC dc, const View& view, const BayArea& bay, const GroupArea& group)
{
	const Palette& palette = PaletteOf(view.paper);
	if (bay.bay->grouping == Grouping::ExitFix)
	{
		// The tan headings of the area control strip displays at Swanwick.
		ESFlightStripBay::Fill(dc, group.area, RGB(186, 164, 124));
		RECT text = group.area;
		InflateRect(&text, -6, 0);
		Text(dc, view.size, Font::Text, group.name, text, DT_LEFT, RGB(16, 16, 16));
		return;
	}

	bool occupied = false;
	for (const StripArea& strip : bay.strips)
		occupied = occupied || (strip.id != view.dragged && view.desk->GroupOf(view.position, bay.bay->id, strip.id) == group.name);
	ESFlightStripBay::Fill(dc, group.area, occupied ? palette.occupied : palette.designator);
	Outline(dc, group.area, occupied ? palette.occupied : palette.designatorText, 1);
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
	Text(dc, view.size, Font::Callsign, group.name.empty() ? "RUNWAY" : (width > 180 && lapse.empty() ? "RUNWAY " : "") + group.name, text, DT_LEFT, colour);
	Text(dc, view.size, Font::Text, lapse, right, DT_RIGHT, colour);
}

void Painter::PaintBox(HDC dc, const View& view, const Flight& flight, const BoxArea& box, Kind kind)
{
	const Palette& palette = PaletteOf(view.paper);
	const BoxText content = ESFlightStripBay::Fill(*view.desk, view.position, flight, box.id);
	const COLORREF face = palette.face[static_cast<int>(kind)];
	RECT area = box.area;

	if (box.id == BoxId::Next)
	{
		if (content.text.empty())
			return;
		InflateRect(&area, -2, -2);
		const bool offered = flight.control == Control::OfferedToMe, waiting = content.tone == Tone::Caution;
		ESFlightStripBay::Fill(dc, area, waiting ? kCaution : offered ? RGB(250, 214, 60) : palette.button);
		if (view.paper)
			Outline(dc, area, RGB(150, 150, 142), 1);
		if (view.hover == flight.callsign && view.hoverBox == BoxId::Next && !waiting)
			Outline(dc, area, kSelected, 1);
		InflateRect(&area, -1, 0);
		Text(dc, view.size, view.size == Size::Small ? Font::Tiny : Font::Text, content.text, area, DT_CENTER, waiting ? RGB(255, 255, 255) : offered ? RGB(16, 16, 16) : palette.buttonText);
		return;
	}

	if (box.id == BoxId::Callsign)
	{
		// White when this controller has the aircraft, for those who track them.
		const Position role = view.desk->RoleFor(view.position, flight.callsign);
		const bool radar = role == Position::Approach || role == Position::Area;
		if (!radar || flight.manual || flight.control == Control::Mine || flight.control == Control::OfferedByMe)
			ESFlightStripBay::Fill(dc, area, palette.callsign);
	}
	else if (view.hover == flight.callsign && view.hoverBox == box.id && IsEditable(box.id))
		ESFlightStripBay::Fill(dc, area, Mix(face, RGB(255, 255, 255), 55));

	const bool leading = box.id == BoxId::Callsign || box.id == BoxId::Note || box.id == BoxId::Route || box.id == BoxId::Type;
	area.left += leading ? 4 : 2;
	area.right -= 2;

	COLORREF colour = palette.text;
	Font font = box.id == BoxId::Callsign ? Font::Callsign : Font::Text;
	switch (content.tone)
	{
	case Tone::Label:
		colour = Mix(face, palette.text, view.paper ? 26 : 38);
		font = Font::Tiny;
		break;
	case Tone::Good:
	case Tone::Caution:
	case Tone::Alert:
	{
		RECT badge = area;
		InflateRect(&badge, 1, -2);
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
			Gdiplus::Pen pen(Plus(palette.text), thick);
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
			area.right -= symbol * 8 / 10 + 1;
		}
	}
	Text(dc, view.size, font, content.text, area, leading ? DT_LEFT : DT_CENTER, colour);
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
	const Palette& palette = PaletteOf(view.paper);
	const Metrics& metrics = MetricsOf(view.size);
	StripArea area = placed;
	OffsetRect(&area.area, offset.x, offset.y);
	RECT inner = area.area;
	InflateRect(&inner, -metrics.holder, -metrics.holder);

	const Flight* const flight = view.desk->Find(strip->id);
	bool light = false;
	if (strip->info || flight == nullptr)
	{
		const COLORREF face = InfoFace(strip->colour);
		light = strip->colour == InfoColour::Red;
		ESFlightStripBay::Fill(dc, area.area, Mix(face, RGB(0, 0, 0), 35));
		ESFlightStripBay::Fill(dc, inner, face);
		RECT text = inner;
		InflateRect(&text, -6, 0);
		Text(dc, view.size, Font::Callsign, strip->text, text, DT_LEFT, light ? RGB(255, 255, 255) : RGB(16, 16, 16));
	}
	else
	{
		const Kind kind = view.desk->KindOf(view.position, *flight);
		const COLORREF face = palette.face[static_cast<int>(kind)];
		const COLORREF line = Mix(face, RGB(0, 0, 0), view.paper ? 30 : 34);
		ESFlightStripBay::Fill(dc, area.area, palette.holder[static_cast<int>(kind)]);
		ESFlightStripBay::Fill(dc, inner, face);
		for (BoxArea& box : area.boxes)
		{
			OffsetRect(&box.area, offset.x, offset.y);
			PaintBox(dc, view, *flight, box, kind);
		}
		for (const BoxArea& box : area.boxes)
		{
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
			ESFlightStripBay::Fill(dc, { inner.left, middle - 1, end, middle + 1 }, kAlert);
		}
	}

	for (const Stroke& stroke : strip->ink)
		PaintInk(dc, view, inner, stroke, light);
	if (view.inking == strip->id)
		PaintInk(dc, view, inner, view.stroke, light);

	if (strip->fresh)
	{
		Outline(dc, area.area, kFresh, 2);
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
		Outline(dc, area.area, kSelected, metrics.holder);
}

void Painter::PaintBay(HDC dc, const View& view, const BayArea& bay)
{
	const Palette& palette = PaletteOf(view.paper);
	ESFlightStripBay::Fill(dc, bay.header, palette.header);
	ESFlightStripBay::Fill(dc, bay.body, palette.body);
	if (view.paper)
	{
		// The rails that the holders lie on.
		ESFlightStripBay::Fill(dc, { bay.body.left, bay.body.top, bay.body.left + 2, bay.body.bottom }, RGB(168, 170, 174));
		ESFlightStripBay::Fill(dc, { bay.body.right - 2, bay.body.top, bay.body.right, bay.body.bottom }, RGB(168, 170, 174));
		ESFlightStripBay::Fill(dc, { bay.header.left, bay.header.bottom - 1, bay.header.right, bay.header.bottom }, RGB(168, 170, 174));
	}
	const std::size_t count = view.desk->At(view.position).In(bay.bay->id).size();
	RECT title = bay.header;
	InflateRect(&title, -6, 0);
	const LONG right = title.right;
	title.right -= 40;
	Text(dc, view.size, Font::Text, (bay.folded ? "+ " : "") + std::string(bay.bay->title), title, DT_LEFT, palette.headerText);
	title.left = title.right;
	title.right = right;
	if (count > 0)
		Text(dc, view.size, Font::Text, std::to_string(count), title, DT_RIGHT, palette.count);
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

void Painter::Paint(HDC dc, const RECT& client, const View& view)
{
	const Palette& palette = PaletteOf(view.paper);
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
	}
	Outline(dc, client, palette.line, 1);
}

} // namespace ESFlightStripBay
