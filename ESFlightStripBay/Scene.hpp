#pragma once

#include "Boxes.hpp"
#include "Desk.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace ESFlightStripBay
{

// Small shows one line, for a strip bay that shares the screen with the radar. Large is for
// fingers and pens.
enum class Size { Small, Medium, Large };

struct Metrics
{
	int strip;		// height with its holder
	int holder;		// the coloured edge above and below
	int side;		// and on the left and right
	int gap;
	int header;		// of a bay
	int group;		// a designator strip
	int column;		// least width of a column
	int percent;	// widths of the boxes
	bool twoLines;
	int callsign, text, tiny;	// heights of the fonts
};

// A strip of paper is as high as the lines that are printed on it need.
const Metrics& MetricsOf(Size size, Look look = Look::Digital);

// What the holder leaves free of a strip.
RECT InnerOf(const RECT& strip, const Metrics& metrics);

struct BoxArea
{
	BoxId id;
	RECT area;
	Place place = Place::Usual;
};

struct StripArea
{
	std::string id;
	RECT area;
	std::vector<BoxArea> boxes;	// none on an information strip
	std::vector<RECT> lines;	// printed on paper
};

struct GroupArea
{
	std::string name;
	RECT area;
};

struct BayArea
{
	const Bay* bay;
	RECT area, header, body;
	RECT rail = { 0, 0, 0, 0 };		// the dark edge beside the strips at Jersey
	RECT sort = { 0, 0, 0, 0 }, plan = { 0, 0, 0, 0 };	// and the buttons in its title
	bool folded = false;
	int content = 0;	// height that all strips need
	int scroll = 0;		// how far they are scrolled away from the front
	std::vector<StripArea> strips;	// from the front, as on the board
	std::vector<GroupArea> groups;
};

struct Scene
{
	std::vector<BayArea> bays;
	int columns = 0;

	const BayArea* BayAt(POINT point) const;
	const BayArea* FindBay(BayId id) const;
	const StripArea* StripAt(POINT point) const;	// only what is not scrolled out of sight
	const StripArea* Find(const std::string& id) const;
};

BoxId BoxAt(const StripArea& strip, POINT point);

// Whether a board that is this wide has its bays merged into a few. That is for combined boards
// in a single column.
bool IsMerged(Position position, int width, Size size, int columns);

// With no number of columns there are as many as the area has room for. A number is kept
// whatever the area is like, up to what the board can be divided into.
Scene Arrange(const Desk& desk, Position position, const RECT& area, Size size,
	const std::map<BayId, int>& scroll, const std::set<BayId>& folded, int columns = 0, Look look = Look::Digital);

// Divides a height. Everybody gets what they need if that is possible, and the shares are by
// weight as far as it leaves a choice.
std::vector<int> Share(int total, const std::vector<int>& weights, const std::vector<int>& needs);

// Where a strip goes when it is let go at a point.
struct Target
{
	bool valid = false;
	BayId bay = BayId::Hidden;
	std::string before;
	std::string group;
	const char* into = "";		// the name of the bay, when a merged one does not tell that it changes
	RECT mark = { 0, 0, 0, 0 };	// the line that shows it
};

Target TargetAt(const Scene& scene, const Desk& desk, Position position, POINT point, const std::string& dragged);

} // namespace ESFlightStripBay
