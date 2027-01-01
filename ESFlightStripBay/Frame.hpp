#pragma once

#include "Scene.hpp"

#include <string>
#include <vector>

namespace ESFlightStripBay
{

// What is around the bays: the tabs above and, as at Manchester and Bristol, the runways, the
// QNH and the clock below.
enum class BarId
{
	None, Tab, Title, Collapse, Close, BayCount,
	Runways, Qnh, Clock, NewStrip, Info, Write, Recover, Menu,
	Brightness, Edit, Find, Force, Assign, Bin, ShowBin, Unit, Atis	// only at Jersey
};

struct BarItem
{
	BarId id;
	int value;		// a Position or a BayId
	std::string text;
	bool on;
	RECT area;
};

struct FrameState
{
	Position position = Position::Tower;
	Size size = Size::Medium;
	Look look = Look::Digital;
	bool selected = false;	// a strip on this board
	bool collapsed = false;
	bool merged = false;	// has the merged bays when it is not collapsed
	bool floating = true;	// has no title bar of Windows
	bool writing = false;
	std::string qnh;
};

struct Frame
{
	RECT top = { 0, 0, 0, 0 };
	RECT bottom = { 0, 0, 0, 0 };
	RECT content = { 0, 0, 0, 0 };
	std::vector<BarItem> items;

	const BarItem* ItemAt(POINT point) const;
};

int BarHeight(Size size);			// of the one above
int LowerBarHeight(Size size, Look look);
Frame Surround(const Desk& desk, const RECT& client, const FrameState& state);

} // namespace ESFlightStripBay
