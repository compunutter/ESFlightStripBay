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

const Palette& PaletteOf(bool paper);

// Everything there is to see in a strip bay window.
struct View
{
	const Desk* desk = nullptr;
	Position position = Position::Tower;
	Size size = Size::Medium;
	bool paper = false;
	Frame frame;
	Scene scene;

	std::string selected;	// the aircraft that is selected in EuroScope
	std::string hover;
	BoxId hoverBox = BoxId::None;
	std::string tip;		// what the callsign or the type under the mouse stands for

	std::string dragged;
	POINT offset = { 0, 0 };	// how far it has been dragged
	Target target;

	std::string inking;		// the strip that is being written on
	Stroke stroke;

	std::string hint;		// shown while there is nothing else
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
	enum class Font { Callsign, Text, Tiny, PrintCallsign, PrintText, PenText, Sign };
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

} // namespace ESFlightStripBay
