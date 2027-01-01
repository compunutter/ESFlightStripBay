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
	EntryLevel, EntryTime, ExitFix, ExitTime, ExitLevel, NextSector, Note, Next, Service, Qnh,
	Release,				// instead of the heading, see Desk::HasReleaseBox
	Airspeed, Enroute,	// not on the digital strips
	Time, Unit, Point, Atis, Frequency,	// only at Jersey, as the rest
	Slot, Remarks, Touches,
	DoStart, DoPush, DoTaxi, DoTakeOff, DoTouchAndGo, DoGoAround, DoVacated	// see StepOf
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

// Strips of paper are printed as at Newquay. A form is a row of panels, and what is in one of them
// goes by hundredths of it. Boxes that the controller fills in are left out where the electronic
// strip of the same role does not have them, and then it is an empty box as on the real ones.
enum class Place { Usual, Left, Centre, Right };

struct Slot
{
	BoxId box;
	int left, top, right, bottom;
	Place place;
	BoxId otherwise = BoxId::None;	// for a role that does not use the box
};

struct Line
{
	int left, top, right, bottom;
};

struct Panel
{
	int width, stretch, rank;		// as those of a cell
	std::vector<Slot> slots;
	std::vector<Line> lines;		// besides the one on its right
};

const std::vector<Panel>& FormOf(Position role, Kind kind);
// The strips of Jersey are forms as well, of three lines, and every box of them is always there.
// Which ones and which buttons depends on the bay. The role is that of the bay, see Desk::RoleIn, and a
// local flight is an arrival once it has flown.
const std::vector<Panel>& JerseyFormOf(Position role, BayId bay, Kind kind, bool flown);
bool IsButton(BoxId box);				// at Jersey
Action StepOf(const Desk& desk, const std::string& callsign, BoxId box);	// what such a button does, which may be to take it back
std::string RemarksIn(const std::string& filed);	// what a person has written in field 18
const char* FieldName(BoxId box);		// "CALLSIGN", as in the title of a bay at Jersey
BoxId BoxIn(const Slot& slot, const std::vector<Cell>& cells);	// None if it stays empty
bool IsWritten(BoxId box);		// with a pen, where the rest comes out of the printer

enum class Tone { Plain, Label, Good, Caution, Alert };

struct BoxText
{
	std::string text;
	Tone tone = Tone::Plain;
	bool tick = false;	// passed and acknowledged
	int arrow = 0;		// 1 climb, -1 descend
	bool pressed = false;	// a button of Jersey
};

BoxText Fill(const Desk& desk, Position position, const Flight& flight, BoxId box);
BoxText FillPaper(const Desk& desk, Position position, const Flight& flight, BoxId box);	// as it is printed
BoxText FillJersey(const Desk& desk, Position position, const Flight& flight, BoxId box);
bool IsEditable(BoxId box);

// Altitudes are written as A40 and flight levels as 070.
std::string LevelText(int feet, int transition);
// As it is said, M78 for Mach 0.78. Takes that, .78 and 0.78, and 78 where a Mach number is asked for.
std::string MachText(int hundredths);
bool ParseMach(const std::string& typed, bool plain, int& hundredths);
bool ParseLevel(const std::string& text, int transition, int& feet);

} // namespace ESFlightStripBay
