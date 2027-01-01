#pragma once

#include "Frame.hpp"
#include "Scene.hpp"

#include <map>
#include <string>

namespace ESFlightStripBay
{

struct Palette
{
	COLORREF board, body, header, headerText, count;		// the bays
	COLORREF bar, barText, barDim, tab, tabText, line;		// what is around them
	COLORREF face[4], holder[4];							// by Kind
	COLORREF text, label, callsign;							// on a strip
	COLORREF button, buttonText;
	COLORREF designator, designatorText, occupied, occupiedText;
	COLORREF mark;											// where a dragged strip would go
	bool paper;
};

const Palette& PaletteOf(Look look);

// Everything there is to see in a strip bay window.
struct View
{
	const Desk* desk = nullptr;
	Position position = Position::Tower;
	Size size = Size::Medium;
	Look look = Look::Digital;
	Frame frame;
	Scene scene;

	std::string selected;	// the aircraft that is selected in EuroScope
	std::string hover;
	BoxId hoverBox = BoxId::None;
	std::string tip;		// what the callsign or the type under the mouse stands for

	BayId bay = BayId::Hidden;	// whose title was clicked, at Jersey

	std::string dragged;
	POINT offset = { 0, 0 };	// how far it has been dragged
	Target target;

	std::string inking;		// the strip that is being written on
	Stroke stroke;

	std::string hint;		// shown while there is nothing else

	bool Paper() const { return look == Look::Paper; }
	bool Jersey() const { return look == Look::Jersey; }
};

class Painter
{
public:
	Painter();
	~Painter();
	Painter(const Painter&) = delete;
	Painter& operator=(const Painter&) = delete;

	void Paint(HDC dc, const RECT& client, const View& view);

	// Strips of paper are printed, and what the controller decides is written on them.
	enum class Font { Callsign, Text, Tiny, PrintCallsign, PrintText, PenText, Sign, PlainCallsign, Plain };	// the last two are those of Jersey
	void Text(HDC dc, Size size, Font font, const std::string& text, RECT area, UINT format, COLORREF colour);
	bool Fits(HDC dc, Size size, Font font, const std::string& text, int width);	// without cutting anything off

private:
	struct Fonts
	{
		HFONT normal = nullptr;
		HFONT narrow = nullptr;
		HFONT tight = nullptr;	// only of what is written
	};

	const Fonts& FontsOf(Size size, Font font);
	int WidthOf(HDC dc, Size size, Font font, const std::string& text);
	HFONT FontFor(HDC dc, Size size, Font font, const std::string& text, int width, SIZE& extent);
	void PaintSign(HDC dc, const View& view, const RECT& area, COLORREF face, COLORREF holder, const std::string& id);
	HBRUSH PaperOf(COLORREF colour, int height);
	void PaintPaper(HDC dc, const RECT& area, COLORREF colour, const std::string& id);
	void PaintHolder(HDC dc, const RECT& area, COLORREF colour);
	void PaintBar(HDC dc, const View& view);
	void PaintBay(HDC dc, const View& view, const BayArea& bay);
	void PaintGroup(HDC dc, const View& view, const BayArea& bay, const GroupArea& group);
	void PaintStrip(HDC dc, const View& view, const BayArea& bay, const StripArea& strip, POINT offset);
	void PaintBox(HDC dc, const View& view, const Flight& flight, const BoxArea& box, Kind kind, int sequence);
	void PaintTip(HDC dc, const View& view);
	void PaintJerseyBar(HDC dc, const View& view, const BarItem& item);
	void PaintJerseyTitle(HDC dc, const View& view, const BayArea& bay);
	void PaintButton(HDC dc, const View& view, const RECT& area, const std::string& text, COLORREF face, COLORREF ink, bool pressed);
	void PaintInk(HDC dc, const View& view, const RECT& area, const Stroke& stroke, bool light);

	std::map<int, Fonts> m_Fonts;
	std::map<std::pair<COLORREF, int>, HBRUSH> m_Papers;
	ULONG_PTR m_Gdiplus = 0;
};

// A picture in memory that goes to the window in one piece. Drawing into plain memory is quicker
// than into a bitmap of the display.
class Canvas
{
public:
	Canvas(HDC target, int width, int height);
	~Canvas();
	Canvas(const Canvas&) = delete;
	Canvas& operator=(const Canvas&) = delete;

	HDC DC() const { return m_DC; }
	void Show() const;

private:
	HDC m_Target, m_DC;
	HBITMAP m_Bitmap;
	HGDIOBJ m_Old;
	int m_Width, m_Height;
};

void Fill(HDC dc, const RECT& area, COLORREF colour);
void Outline(HDC dc, RECT area, COLORREF colour, int thickness);
void PaintRaised(HDC dc, const RECT& area, COLORREF colour, bool pressed);	// a button of Jersey

} // namespace ESFlightStripBay
