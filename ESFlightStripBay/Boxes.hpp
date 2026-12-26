#pragma once

#include "Desk.hpp"

#include <string>
#include <vector>

namespace ESFlightStripBay
{

enum class BoxId
{
	None,
	Callsign, Type, Squawk, Rules, Stand, Departure, Arrival, Origin, Destination, Route,
	Runway, Sid, Star, Cleared, Level, Cruise, Heading, Speed, Sequence, Distance, State, StateTime,
	EntryLevel, EntryTime, ExitFix, ExitTime, ExitLevel, NextSector, Note, Next, Service
};

// Two boxes above each other, or one of the full height. A strip is a row of these.
struct Cell
{
	BoxId top;
	BoxId bottom;
	int width;		// at the normal size, in pixels
	int stretch;	// share of the width that is left over
	int rank;		// the highest go first when the strip is too narrow, 0 always stays
};

const std::vector<Cell>& CellsOf(Position role, Kind kind);	// see Desk::RoleIn
bool HasBox(const std::vector<Cell>& cells, BoxId box);

enum class Tone { Plain, Label, Good, Caution, Alert };

struct BoxText
{
	std::string text;
	Tone tone = Tone::Plain;
	bool tick = false;	// passed and acknowledged
	int arrow = 0;		// 1 climb, -1 descend
};

BoxText Fill(const Desk& desk, Position position, const Flight& flight, BoxId box);
bool IsEditable(BoxId box);

// Altitudes are written as A40 and flight levels as 070.
std::string LevelText(int feet, int transition);
bool ParseLevel(const std::string& text, int transition, int& feet);

} // namespace ESFlightStripBay
