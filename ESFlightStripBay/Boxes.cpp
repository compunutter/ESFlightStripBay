#include "Boxes.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ESFlightStripBay
{
namespace
{

// The order of the boxes is that of CAP 493 Appendix D and of the strips in use at Bristol and
// Manchester: time, then level, then callsign for departures and arrivals, and the callsign
// first for those who only pass. CAP 493 has no box for the type of service or the QNH, but one for
// local use at the end, and that is where the strips of Newquay have the QNH as well.
const std::vector<Cell> kGroundOut =
{
	{ BoxId::Stand, BoxId::Departure, 42, 0, 3 },
	{ BoxId::Callsign, BoxId::Type, 84, 2, 0 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 4 },
	{ BoxId::Sid, BoxId::Destination, 56, 1, 1 },
	{ BoxId::Runway, BoxId::Cruise, 36, 0, 2 },
	{ BoxId::Cleared, BoxId::Heading, 42, 0, 6 },
	{ BoxId::Note, BoxId::None, 46, 4, 7 },
	{ BoxId::Qnh, BoxId::None, 32, 0, 5 },
	{ BoxId::Next, BoxId::None, 50, 0, 0 },
};

const std::vector<Cell> kGroundIn =
{
	{ BoxId::Stand, BoxId::Arrival, 42, 0, 1 },
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 4 },
	{ BoxId::Origin, BoxId::Distance, 48, 1, 3 },
	{ BoxId::Runway, BoxId::StateTime, 38, 0, 2 },
	{ BoxId::Note, BoxId::None, 46, 4, 6 },
	{ BoxId::Qnh, BoxId::None, 36, 0, 5 },
	{ BoxId::Next, BoxId::None, 50, 0, 0 },
};

const std::vector<Cell> kTowerOut =
{
	{ BoxId::Departure, BoxId::Stand, 42, 0, 4 },
	{ BoxId::Cleared, BoxId::Cruise, 42, 0, 3 },
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 5 },
	{ BoxId::Sid, BoxId::Destination, 62, 1, 1 },
	{ BoxId::Runway, BoxId::Heading, 38, 0, 2 },
	{ BoxId::State, BoxId::StateTime, 38, 0, 1 },
	{ BoxId::Note, BoxId::None, 46, 4, 7 },
	{ BoxId::Qnh, BoxId::None, 36, 0, 6 },
	{ BoxId::Next, BoxId::None, 50, 0, 0 },
};

const std::vector<Cell> kTowerIn =
{
	{ BoxId::Sequence, BoxId::Arrival, 38, 0, 4 },
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 5 },
	{ BoxId::Distance, BoxId::Origin, 48, 1, 2 },
	{ BoxId::Runway, BoxId::Stand, 38, 0, 3 },
	{ BoxId::State, BoxId::StateTime, 38, 0, 1 },
	{ BoxId::Note, BoxId::None, 46, 4, 7 },
	{ BoxId::Qnh, BoxId::None, 36, 0, 6 },
	{ BoxId::Next, BoxId::None, 50, 0, 0 },
};

const std::vector<Cell> kRadarOut =
{
	{ BoxId::Departure, BoxId::Stand, 42, 0, 5 },
	{ BoxId::Heading, BoxId::Speed, 40, 0, 3 },
	{ BoxId::Cleared, BoxId::Level, 48, 0, 0 },
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 4 },
	{ BoxId::Sid, BoxId::Destination, 62, 1, 1 },
	{ BoxId::Runway, BoxId::Cruise, 38, 0, 6 },
	{ BoxId::Note, BoxId::None, 46, 4, 7 },
	{ BoxId::Service, BoxId::Qnh, 36, 0, 8 },
	{ BoxId::Next, BoxId::None, 54, 0, 0 },
};

const std::vector<Cell> kRadarIn =
{
	{ BoxId::Arrival, BoxId::Sequence, 42, 0, 4 },
	{ BoxId::Heading, BoxId::Speed, 40, 0, 2 },
	{ BoxId::Cleared, BoxId::Level, 48, 0, 0 },
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 5 },
	{ BoxId::Star, BoxId::Origin, 62, 1, 3 },
	{ BoxId::Runway, BoxId::Distance, 46, 0, 1 },
	{ BoxId::Note, BoxId::None, 46, 4, 6 },
	{ BoxId::Service, BoxId::Qnh, 36, 0, 7 },
	{ BoxId::Next, BoxId::None, 54, 0, 0 },
};

const std::vector<Cell> kLocal =
{
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 3 },
	{ BoxId::Runway, BoxId::Cleared, 42, 0, 2 },
	{ BoxId::State, BoxId::StateTime, 38, 0, 1 },
	{ BoxId::Note, BoxId::None, 70, 6, 5 },
	{ BoxId::Service, BoxId::Qnh, 36, 0, 4 },
	{ BoxId::Next, BoxId::None, 54, 0, 0 },
};

const std::vector<Cell> kTransit =
{
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::Origin, BoxId::Destination, 44, 0, 3 },
	{ BoxId::Cleared, BoxId::Level, 48, 0, 0 },
	{ BoxId::Heading, BoxId::Speed, 40, 0, 2 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 1 },
	{ BoxId::Note, BoxId::None, 70, 6, 5 },
	{ BoxId::Service, BoxId::Qnh, 36, 0, 4 },
	{ BoxId::Next, BoxId::None, 54, 0, 0 },
};

const std::vector<Cell> kSector =
{
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::EntryLevel, BoxId::EntryTime, 42, 0, 5 },
	{ BoxId::Cleared, BoxId::Level, 48, 0, 0 },
	{ BoxId::ExitFix, BoxId::ExitTime, 54, 1, 2 },
	{ BoxId::ExitLevel, BoxId::NextSector, 42, 0, 1 },
	{ BoxId::Heading, BoxId::Speed, 40, 0, 3 },
	{ BoxId::Origin, BoxId::Destination, 44, 0, 4 },
	{ BoxId::Squawk, BoxId::Cruise, 42, 0, 7 },
	{ BoxId::Route, BoxId::None, 80, 6, 8 },
	{ BoxId::Note, BoxId::None, 46, 4, 6 },
	{ BoxId::Service, BoxId::Qnh, 36, 0, 9 },
	{ BoxId::Next, BoxId::None, 54, 0, 0 },
};

// The forms of Newquay Radar. Blue is a departure, buff an arrival, and those who only pass are green.
// The numbers are those of the photographs, with the button on the bare end of the holder.
const std::vector<Panel> kPaperOut =
{
	{ 58, 0, 5, {
		{ BoxId::Stand, 0, 0, 100, 50, Place::Centre },
		{ BoxId::Departure, 0, 50, 50, 100, Place::Centre },
		{ BoxId::Runway, 50, 50, 100, 100, Place::Centre } },
		{ { 0, 50, 100, 50 }, { 50, 50, 50, 100 } } },
	{ 38, 0, 3, {
		{ BoxId::Rules, 0, 0, 100, 27, Place::Left },
		{ BoxId::Cruise, 0, 25, 100, 52, Place::Left },
		{ BoxId::Cleared, 0, 50, 100, 100, Place::Centre } },
		{ { 0, 50, 100, 50 } } },
	{ 94, 1, 0, {
		{ BoxId::Type, 25, 0, 100, 29, Place::Right },
		{ BoxId::Callsign, 0, 28, 100, 70, Place::Left },
		{ BoxId::Squawk, 0, 69, 52, 100, Place::Left },
		{ BoxId::Airspeed, 52, 69, 100, 100, Place::Right } },
		{} },
	{ 92, 2, 1, {
		{ BoxId::State, 0, 0, 34, 50, Place::Centre, BoxId::Level },
		{ BoxId::Service, 34, 0, 67, 50, Place::Centre },
		{ BoxId::Sid, 0, 51, 100, 78, Place::Left },
		{ BoxId::Destination, 40, 75, 100, 101, Place::Right } },
		{ { 0, 50, 100, 50 }, { 34, 0, 34, 50 }, { 67, 0, 67, 50 } } },
	{ 44, 1, 4, {
		{ BoxId::Heading, 0, 0, 100, 50, Place::Centre },
		{ BoxId::Speed, 0, 50, 100, 100, Place::Centre } },
		{} },
	{ 46, 3, 7, { { BoxId::Note, 0, 0, 100, 100, Place::Left } }, {} },
	{ 38, 0, 6, {
		{ BoxId::Enroute, 0, 20, 100, 58, Place::Centre },
		{ BoxId::Qnh, 0, 58, 100, 100, Place::Centre } },
		{} },
	{ 50, 0, 0, { { BoxId::Next, 0, 0, 100, 100, Place::Centre } }, {} },
};

const std::vector<Panel> kPaperIn =
{
	{ 63, 0, 4, {
		{ BoxId::Stand, 0, 0, 100, 29, Place::Centre },
		{ BoxId::Rules, 0, 27, 100, 55, Place::Centre },
		{ BoxId::Runway, 0, 55, 62, 100, Place::Centre },
		{ BoxId::Sequence, 62, 55, 100, 100, Place::Centre } },
		{ { 62, 55, 100, 55 }, { 62, 55, 62, 100 } } },
	{ 76, 1, 3, {
		{ BoxId::Cruise, 0, 0, 48, 29, Place::Left },
		{ BoxId::Cleared, 0, 32, 48, 90, Place::Centre },
		{ BoxId::Heading, 48, 4, 100, 52, Place::Centre },
		{ BoxId::Speed, 48, 52, 100, 100, Place::Centre } },
		{} },
	{ 96, 1, 0, {
		{ BoxId::Origin, 0, 0, 42, 29, Place::Left },
		{ BoxId::Type, 42, 0, 100, 29, Place::Right },
		{ BoxId::Callsign, 0, 28, 100, 70, Place::Left },
		{ BoxId::Squawk, 0, 69, 52, 100, Place::Left },
		{ BoxId::Airspeed, 52, 69, 100, 100, Place::Right } },
		{} },
	{ 126, 1, 1, {
		{ BoxId::Arrival, 0, 0, 31, 50, Place::Centre },
		{ BoxId::Star, 0, 50, 31, 100, Place::Centre },
		{ BoxId::Distance, 31, 0, 54, 50, Place::Centre },
		{ BoxId::State, 54, 0, 77, 50, Place::Centre, BoxId::Level },
		{ BoxId::Service, 77, 0, 100, 50, Place::Centre } },
		{ { 0, 50, 100, 50 }, { 31, 0, 31, 100 }, { 54, 0, 54, 100 }, { 77, 0, 77, 100 } } },
	{ 50, 3, 5, {
		{ BoxId::Qnh, 0, 0, 70, 48, Place::Left },
		{ BoxId::Enroute, 70, 16, 100, 48, Place::Right },
		{ BoxId::Note, 0, 48, 100, 100, Place::Left } },
		{} },
	{ 50, 0, 0, { { BoxId::Next, 0, 0, 100, 100, Place::Centre } }, {} },
};

const std::vector<Panel> kPaperThrough =
{
	{ 58, 0, 5, {
		{ BoxId::Rules, 0, 0, 48, 29, Place::Left },
		{ BoxId::Cruise, 48, 0, 100, 29, Place::Right },
		{ BoxId::Runway, 40, 50, 100, 100, Place::Centre } },
		{} },
	{ 42, 0, 2, {
		{ BoxId::Cleared, 0, 0, 100, 62, Place::Centre },
		{ BoxId::Level, 0, 62, 100, 100, Place::Centre } },
		{} },
	{ 40, 0, 3, {
		{ BoxId::Heading, 0, 0, 100, 50, Place::Centre },
		{ BoxId::Speed, 0, 50, 100, 100, Place::Centre } },
		{} },
	{ 94, 1, 0, {
		{ BoxId::Type, 25, 0, 100, 29, Place::Right },
		{ BoxId::Callsign, 0, 28, 100, 70, Place::Centre },
		{ BoxId::Squawk, 20, 69, 80, 100, Place::Centre } },
		{} },
	{ 122, 1, 1, {
		{ BoxId::Origin, 0, 0, 28, 50, Place::Centre },
		{ BoxId::Destination, 0, 50, 28, 100, Place::Centre },
		{ BoxId::State, 28, 0, 52, 50, Place::Centre },
		{ BoxId::Service, 76, 0, 100, 50, Place::Centre } },
		{ { 0, 50, 100, 50 }, { 28, 0, 28, 100 }, { 52, 0, 52, 100 }, { 76, 0, 76, 100 } } },
	{ 50, 4, 6, {
		{ BoxId::Qnh, 0, 0, 100, 42, Place::Left },
		{ BoxId::Note, 0, 42, 100, 100, Place::Left } },
		{} },
	{ 50, 0, 0, { { BoxId::Next, 0, 0, 100, 100, Place::Centre } }, {} },
};

// Newquay has none for a sector. This is the last one, with the entry and the exit in its boxes.
const std::vector<Panel> kPaperSector =
{
	{ 66, 0, 5, {
		{ BoxId::Rules, 0, 0, 48, 29, Place::Left },
		{ BoxId::Cruise, 48, 0, 100, 29, Place::Right },
		{ BoxId::Origin, 0, 69, 50, 100, Place::Left },
		{ BoxId::Destination, 50, 69, 100, 100, Place::Right } },
		{} },
	{ 42, 0, 2, {
		{ BoxId::Cleared, 0, 0, 100, 62, Place::Centre },
		{ BoxId::Level, 0, 62, 100, 100, Place::Centre } },
		{} },
	{ 40, 0, 3, {
		{ BoxId::Heading, 0, 0, 100, 50, Place::Centre },
		{ BoxId::Speed, 0, 50, 100, 100, Place::Centre } },
		{} },
	{ 94, 1, 0, {
		{ BoxId::Type, 25, 0, 100, 29, Place::Right },
		{ BoxId::Callsign, 0, 28, 100, 70, Place::Centre },
		{ BoxId::Squawk, 20, 69, 80, 100, Place::Centre } },
		{} },
	{ 142, 1, 1, {
		{ BoxId::EntryLevel, 0, 0, 24, 50, Place::Centre },
		{ BoxId::EntryTime, 0, 50, 24, 100, Place::Centre },
		{ BoxId::ExitFix, 24, 0, 53, 50, Place::Centre },
		{ BoxId::ExitTime, 24, 50, 53, 100, Place::Centre },
		{ BoxId::ExitLevel, 53, 0, 76, 50, Place::Centre },
		{ BoxId::NextSector, 53, 50, 76, 100, Place::Centre },
		{ BoxId::Service, 76, 0, 100, 50, Place::Centre },
		{ BoxId::Qnh, 76, 50, 100, 100, Place::Centre } },
		{ { 0, 50, 100, 50 }, { 24, 0, 24, 100 }, { 53, 0, 53, 100 }, { 76, 0, 76, 100 } } },
	{ 50, 6, 6, {
		{ BoxId::Route, 0, 0, 100, 40, Place::Left },
		{ BoxId::Note, 0, 40, 100, 100, Place::Left } },
		{} },
	{ 50, 0, 0, { { BoxId::Next, 0, 0, 100, 100, Place::Centre } }, {} },
};

// The strip of Jersey, from the photograph of a departure: the time and who has it, then the callsign
// with speed, rules, type and squawk around it, where it goes, a large box for the holding point, the
// levels, the next controller above the release, and at the end what the pilot is told, with the
// button. Those of arrivals and transits are worked out from it. The line below the button is the note.
const std::vector<Line> kThirds = { { 0, 34, 100, 34 }, { 0, 67, 100, 67 } };

const Panel kJerseyFlight = { 80, 2, 0, {
	{ BoxId::Airspeed, 0, 0, 62, 30, Place::Centre },
	{ BoxId::Rules, 62, 0, 100, 30, Place::Centre },
	{ BoxId::Callsign, 0, 30, 100, 70, Place::Centre },
	{ BoxId::Type, 0, 70, 56, 100, Place::Centre },
	{ BoxId::Squawk, 56, 70, 100, 100, Place::Centre } },
	{ { 0, 30, 100, 30 }, { 0, 70, 100, 70 }, { 62, 0, 62, 30 }, { 56, 70, 56, 100 } } };

const Panel kJerseyEnd = { 98, 1, 0, {
	{ BoxId::Atis, 0, 0, 20, 34, Place::Centre },
	{ BoxId::Qnh, 20, 0, 59, 34, Place::Centre },
	{ BoxId::Frequency, 0, 34, 59, 67, Place::Centre },
	{ BoxId::Next, 59, 0, 100, 67, Place::Centre },
	{ BoxId::Note, 0, 67, 100, 100, Place::Left } },
	{ { 0, 34, 59, 34 }, { 0, 67, 100, 67 }, { 20, 0, 20, 34 }, { 59, 0, 59, 67 } } };

Panel Three(int width, int stretch, int rank, BoxId top, BoxId middle, BoxId bottom)
{
	return { width, stretch, rank, { { top, 0, 0, 100, 34, Place::Centre }, { middle, 0, 34, 100, 67, Place::Centre }, { bottom, 0, 67, 100, 100, Place::Centre } }, kThirds };
}

Panel Two(int width, int stretch, int rank, BoxId top, BoxId bottom)
{
	return { width, stretch, rank, { { top, 0, 0, 100, 50, Place::Centre }, { bottom, 0, 50, 100, 100, Place::Centre } }, { { 0, 50, 100, 50 } } };
}

const Panel kJerseyPoint = { 40, 4, 4, { { BoxId::Point, 0, 0, 100, 100, Place::Centre } }, {} };

const std::vector<Panel> kJerseyOut = { Three(36, 0, 3, BoxId::Time, BoxId::State, BoxId::Unit), kJerseyFlight,
	Three(46, 1, 1, BoxId::Destination, BoxId::Sid, BoxId::Runway), kJerseyPoint,
	Three(38, 0, 2, BoxId::Cleared, BoxId::Heading, BoxId::Cruise), Two(38, 0, 5, BoxId::NextSector, BoxId::Release), kJerseyEnd };

const std::vector<Panel> kJerseyIn = { Three(36, 0, 3, BoxId::Time, BoxId::State, BoxId::Unit), kJerseyFlight,
	Three(46, 1, 1, BoxId::Origin, BoxId::Star, BoxId::Runway), kJerseyPoint,
	Three(38, 0, 2, BoxId::Cleared, BoxId::Speed, BoxId::Distance), Two(38, 0, 5, BoxId::NextSector, BoxId::Arrival), kJerseyEnd };

const std::vector<Panel> kJerseyThrough = { Three(36, 0, 3, BoxId::State, BoxId::Service, BoxId::Unit), kJerseyFlight,
	Three(46, 1, 1, BoxId::Origin, BoxId::Destination, BoxId::Runway), kJerseyPoint,
	Three(38, 0, 2, BoxId::Cleared, BoxId::Level, BoxId::Cruise), Two(38, 0, 5, BoxId::NextSector, BoxId::Heading), kJerseyEnd };

const std::vector<Panel> kJerseyRadarOut = { Three(36, 0, 4, BoxId::Departure, BoxId::Service, BoxId::Unit), kJerseyFlight,
	Three(46, 1, 1, BoxId::Destination, BoxId::Sid, BoxId::Runway), Two(38, 3, 3, BoxId::Heading, BoxId::Speed),
	Three(38, 0, 2, BoxId::Cleared, BoxId::Level, BoxId::Cruise), Two(38, 0, 5, BoxId::NextSector, BoxId::Release), kJerseyEnd };

const std::vector<Panel> kJerseyRadarIn = { Three(36, 0, 4, BoxId::Arrival, BoxId::Service, BoxId::Unit), kJerseyFlight,
	Three(46, 1, 1, BoxId::Origin, BoxId::Star, BoxId::Runway), Two(38, 3, 3, BoxId::Heading, BoxId::Speed),
	Three(38, 0, 2, BoxId::Cleared, BoxId::Level, BoxId::Cruise), Two(38, 0, 5, BoxId::NextSector, BoxId::Distance), kJerseyEnd };

const std::vector<Panel> kJerseyRadarThrough = { Three(36, 0, 4, BoxId::EntryTime, BoxId::Service, BoxId::Unit), kJerseyFlight,
	Three(46, 1, 1, BoxId::Origin, BoxId::Destination, BoxId::ExitFix), Two(38, 3, 3, BoxId::Heading, BoxId::Speed),
	Three(38, 0, 2, BoxId::Cleared, BoxId::Level, BoxId::Cruise), Two(38, 0, 5, BoxId::NextSector, BoxId::ExitTime), kJerseyEnd };

std::string NextName(const Flight& flight)
{
	return flight.nextId.empty() ? flight.nextController.substr(0, flight.nextController.rfind('_')) : flight.nextId;
}

BoxText Plain(const std::string& text)
{
	BoxText box;
	box.text = text;
	return box;
}

// Boxes that can be filled in say what belongs there while they are empty.
BoxText OrLabel(const std::string& text, const char* label)
{
	BoxText box;
	box.text = text.empty() ? label : text;
	box.tone = text.empty() ? Tone::Label : Tone::Plain;
	return box;
}

BoxText Toned(const std::string& text, Tone tone)
{
	BoxText box;
	box.text = text;
	box.tone = tone;
	return box;
}

std::string Digits(int value, int width)
{
	char text[16];
	std::snprintf(text, sizeof(text), "%0*d", width, value);
	return text;
}

} // namespace

const std::vector<Cell>& CellsOf(Position role, Kind kind)
{
	if (role == Position::Area)
		return kSector;
	if (kind == Kind::Transit)
		return kTransit;
	if (kind == Kind::Local && role != Position::Ground)
		return kLocal;
	const bool in = kind == Kind::Arrival;
	switch (role)
	{
	case Position::Ground: return in ? kGroundIn : kGroundOut;
	case Position::Tower: return in ? kTowerIn : kTowerOut;
	default: return in ? kRadarIn : kRadarOut;
	}
}

const std::vector<Panel>& FormOf(Position role, Kind kind)
{
	if (role == Position::Area)
		return kPaperSector;
	if (kind == Kind::Transit || (kind == Kind::Local && role != Position::Ground))
		return kPaperThrough;
	return kind == Kind::Arrival ? kPaperIn : kPaperOut;
}

const std::vector<Panel>& JerseyFormOf(Position role, Kind kind)
{
	const bool radar = role == Position::Approach || role == Position::Area;
	if (kind == Kind::Transit || role == Position::Area || (kind == Kind::Local && role != Position::Ground))
		return radar ? kJerseyRadarThrough : kJerseyThrough;
	if (kind == Kind::Arrival)
		return radar ? kJerseyRadarIn : kJerseyIn;
	return radar ? kJerseyRadarOut : kJerseyOut;
}

bool IsButton(BoxId box)
{
	return box == BoxId::Next || box == BoxId::Release || box == BoxId::Time;
}

const char* FieldName(BoxId box)
{
	switch (box)
	{
	case BoxId::Callsign: return "CALLSIGN";
	case BoxId::Type: return "TYPE / WAKE";
	case BoxId::Squawk: return "SSR";
	case BoxId::Rules: return "FLIGHT RULES";
	case BoxId::Airspeed: return "TAS";
	case BoxId::Departure: return "ETD / ATD";
	case BoxId::Arrival: return "ETA";
	case BoxId::Origin: return "ADEP";
	case BoxId::Destination: return "ADES";
	case BoxId::Runway: return "RUNWAY";
	case BoxId::Sid: return "SID";
	case BoxId::Star: return "STAR";
	case BoxId::Cleared: return "CLEARED LEVEL";
	case BoxId::Level: return "LEVEL";
	case BoxId::Cruise: return "RFL";
	case BoxId::Heading: return "HEADING";
	case BoxId::Speed: return "SPEED";
	case BoxId::Distance: return "DISTANCE";
	case BoxId::State: return "STATE";
	case BoxId::EntryTime: return "ENTRY TIME";
	case BoxId::ExitFix: return "EXIT POINT";
	case BoxId::ExitTime: return "EXIT TIME";
	case BoxId::NextSector: return "NEXT UNIT";
	case BoxId::Note: return "REMARKS";
	case BoxId::Service: return "SERVICE";
	case BoxId::Qnh: return "QNH";
	case BoxId::Release: return "RELEASE";
	case BoxId::Time: return "TIME";
	case BoxId::Unit: return "CJS";
	case BoxId::Point: return "STAND / HOLD";
	case BoxId::Atis: return "ATIS";
	case BoxId::Frequency: return "FREQUENCY";
	default: return "";
	}
}

BoxId BoxIn(const Slot& slot, const std::vector<Cell>& cells)
{
	switch (slot.box)
	{
	// These come out of the printer with every strip.
	case BoxId::Callsign:
	case BoxId::Type:
	case BoxId::Squawk:
	case BoxId::Rules:
	case BoxId::Cruise:
	case BoxId::Origin:
	case BoxId::Destination:
	case BoxId::Star:
	case BoxId::Airspeed:
	case BoxId::Enroute:
		return slot.box;
	default:
		return HasBox(cells, slot.box) ? slot.box : HasBox(cells, slot.otherwise) ? slot.otherwise : BoxId::None;
	}
}

bool IsWritten(BoxId box)
{
	switch (box)
	{
	case BoxId::Cleared:
	case BoxId::Heading:
	case BoxId::Speed:
	case BoxId::Sequence:
	case BoxId::State:
	case BoxId::StateTime:
	case BoxId::Note:
	case BoxId::Service:
	case BoxId::Qnh:
		return true;
	default:
		return false;
	}
}

bool HasBox(const std::vector<Cell>& cells, BoxId box)
{
	return box != BoxId::None && std::any_of(cells.begin(), cells.end(), [&](const Cell& cell) { return cell.top == box || cell.bottom == box; });
}

bool IsEditable(BoxId box)
{
	switch (box)
	{
	case BoxId::Service:
	case BoxId::Qnh:
	case BoxId::Release:
	case BoxId::Squawk:
	case BoxId::Runway:
	case BoxId::Cleared:
	case BoxId::Cruise:
	case BoxId::Heading:
	case BoxId::Speed:
	case BoxId::Note:
	case BoxId::NextSector:
	case BoxId::Point:
	case BoxId::Atis:
		return true;
	default:
		return false;
	}
}

std::string LevelText(int feet, int transition)
{
	if (feet == kClearedIls)
		return "ILS";
	if (feet == kClearedVisual)
		return "VIS";
	if (feet <= 0)
		return std::string();
	const int hundreds = (feet + 50) / 100;
	return feet <= transition ? "A" + Digits(hundreds, 2) : Digits(hundreds, 3);
}

// Takes what a controller would type: 80 or FL80 for a flight level, A40 or A4 for 4,000 feet,
// 4000 for feet. Zero takes the clearance away.
bool ParseLevel(const std::string& typed, int transition, int& feet)
{
	std::string text;
	for (const char c : typed)
		if (!std::isspace(static_cast<unsigned char>(c)))
			text += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
	if (text == "ILS" || text == "VIS")
	{
		feet = text == "ILS" ? kClearedIls : kClearedVisual;
		return true;
	}
	const bool altitude = !text.empty() && text[0] == 'A';
	text.erase(0, text.compare(0, 2, "FL") == 0 ? 2 : altitude || (!text.empty() && text[0] == 'F') ? 1 : 0);
	if (text.empty() || text.size() > 5 || !std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
		return false;
	const int value = std::atoi(text.c_str());
	feet = text.size() >= 4 ? value : altitude && text.size() == 1 ? value * 1000 : value * 100;
	(void)transition;
	return feet <= 66000;
}

std::string MachText(int hundredths)
{
	return hundredths <= 0 ? std::string() : "M" + Digits(hundredths, 2);
}

bool ParseMach(const std::string& typed, bool plain, int& hundredths)
{
	std::string text;
	for (const char c : typed)
		if (!std::isspace(static_cast<unsigned char>(c)))
			text += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
	if (!text.empty() && text[0] == 'M')
	{
		text.erase(0, 1);
		plain = true;
	}
	const std::size_t point = text.find_first_of(".,");
	if (point != std::string::npos)
	{
		// .8 is 80 hundredths and 1.02 is 102.
		const std::size_t after = text.size() - point - 1;
		if (after < 1 || after > 2 || point > 1)
			return false;
		text.erase(point, 1);
		text.append(2 - after, '0');
	}
	else if (!plain)
		return false;
	if (text.size() < 2 || text.size() > 3 || !std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
		return false;
	hundredths = std::atoi(text.c_str());
	return hundredths >= 30 && hundredths <= 250;
}

BoxText Fill(const Desk& desk, Position position, const Flight& flight, BoxId box)
{
	const Marks& marks = desk.MarksOf(flight.callsign);
	const int transition = desk.Transition();
	switch (box)
	{
	case BoxId::Callsign: return Plain(flight.callsign);
	case BoxId::Type:
		return Plain(flight.wake == ' ' || flight.wake == '\0' || flight.wake == '?' ? flight.type : flight.type + "/" + flight.wake);
	case BoxId::Squawk:
	{
		if (flight.squawking == "7500" || flight.squawking == "7600" || flight.squawking == "7700")
			return Toned(flight.squawking, Tone::Alert);
		BoxText text = OrLabel(flight.squawk, "SSR");
		if (flight.squawk.empty())
			return text;
		const bool received = flight.radar && !flight.squawking.empty();
		if (received && flight.squawk != flight.squawking && flight.groundSpeed >= 60)
		{
			text.tone = Tone::Alert;
			return text;
		}
		// The code of a departure is a part of its clearance, and ticked when that has been read back.
		// The others have none here, so theirs says that the code is being received.
		const Kind kind = desk.KindOf(position, flight);
		const bool leaving = position != Position::Area && (kind == Kind::Departure || kind == Kind::Local);
		text.tick = leaving ? flight.clearance : received && flight.squawk == flight.squawking;
		return text;
	}
	case BoxId::Rules: return Plain(std::string(1, flight.rules));
	case BoxId::Stand: return Plain(flight.stand);
	case BoxId::Departure: return Plain(marks.airborneAt.empty() ? flight.departureTime : marks.airborneAt);
	case BoxId::Arrival:
	{
		if (!marks.landedAt.empty())
			return Plain(marks.landedAt);
		if (!flight.radar || flight.groundSpeed < 60 || flight.toDestination <= 0.0)
			return BoxText();
		return Plain(desk.Now().Text(static_cast<int>(std::lround(flight.toDestination / flight.groundSpeed * 60.0))));
	}
	case BoxId::Origin: return Plain(flight.origin);
	case BoxId::Destination: return Plain(flight.destination);
	case BoxId::Route: return Plain(flight.route);
	case BoxId::Runway: return OrLabel(desk.RunwayOf(position, flight), "RWY");
	case BoxId::Sid: return Plain(flight.sid);
	case BoxId::Star: return Plain(flight.star);
	case BoxId::Cleared:
	{
		BoxText text = OrLabel(LevelText(flight.cleared, transition), "LVL");
		if (flight.cleared > kClearedVisual && flight.radar)
			text.arrow = flight.cleared > flight.altitude + 200 ? 1 : flight.cleared < flight.altitude - 200 ? -1 : 0;
		if (flight.cleared == kClearedIls || flight.cleared == kClearedVisual)
			text.tone = Tone::Good;
		return text;
	}
	case BoxId::Level: return flight.radar ? Plain(LevelText(flight.altitude, transition)) : BoxText();
	case BoxId::Cruise: return Plain(flight.cruise > 0 ? Digits((flight.cruise + 50) / 100, 3) : flight.rules == 'V' ? "VFR" : "");
	case BoxId::Heading:
		if (flight.heading == 0 && !flight.direct.empty())
			return Plain(flight.direct);
		return OrLabel(flight.heading > 0 ? Digits(flight.heading, 3) : "", "HDG");
	case BoxId::Speed:
		if (flight.mach > 0)
			return Plain(MachText(flight.mach));
		return OrLabel(flight.speed > 0 ? Digits(flight.speed, 3) : "", "SPD");
	case BoxId::Sequence:
	{
		const Strip* const strip = desk.FindStrip(position, flight.callsign);
		if (strip == nullptr || strip->bay == BayId::Runway || strip->bay == BayId::Vacated || strip->bay == BayId::Airborne)
			return BoxText();	// no longer in a sequence
		const std::vector<std::string>& bay = desk.At(position).In(strip->bay);
		return Plain(std::to_string(std::find(bay.begin(), bay.end(), flight.callsign) - bay.begin() + 1));
	}
	case BoxId::Distance:
	{
		if (!flight.radar || flight.groundSpeed < 50)
			return BoxText();
		char text[16];
		std::snprintf(text, sizeof(text), flight.toDestination < 9.95 ? "%.1f NM" : "%.0f NM", flight.toDestination);
		return Plain(text);
	}
	case BoxId::State:
		if (marks.goAround)
			return Toned("GA", Tone::Alert);
		if (marks.takeOff)
			return Toned("T/O", Tone::Good);
		if (marks.touchAndGo)
			return Toned("T&G", Tone::Good);
		if (marks.land)
			return Toned("L", Tone::Good);
		if (marks.linedUp)
			return Toned("LU", Tone::Caution);
		return BoxText();
	case BoxId::StateTime: return Plain(!marks.landedAt.empty() ? marks.landedAt : marks.airborneAt);
	case BoxId::EntryLevel: return Plain(LevelText(flight.entryLevel, transition));
	case BoxId::EntryTime: return Plain(flight.entryMinutes > 0 ? desk.Now().Text(flight.entryMinutes) : "");
	case BoxId::ExitFix: return Plain(flight.exitFix);
	case BoxId::ExitTime: return Plain(flight.exitMinutes >= 0 ? desk.Now().Text(flight.exitMinutes) : "");
	case BoxId::ExitLevel: return Plain(LevelText(flight.exitLevel, transition));
	case BoxId::NextSector: return OrLabel(NextName(flight), "NEXT");
	case BoxId::Note: return Plain(marks.note);
	case BoxId::Service: return OrLabel(marks.service, "FIS");
	case BoxId::Qnh:
	{
		BoxText text = OrLabel(marks.qnh, "QNH");
		if (desk.HasOldQnh(position, flight))
			text.tone = Tone::Caution;
		return text;
	}
	case BoxId::Release: return Plain("REL");
	case BoxId::Next:
		if (desk.IsWaiting(position, flight.callsign))
		{
			BoxText to = Plain("> " + NextName(flight));	// not a button until there is an answer
			to.tone = Tone::Caution;
			return to;
		}
		return Plain(ButtonText(desk.Next(position, flight.callsign)));
	default: return BoxText();
	}
}

BoxText FillPaper(const Desk& desk, Position position, const Flight& flight, BoxId box)
{
	BoxText text = Fill(desk, position, flight, box);
	switch (box)
	{
	case BoxId::Type:
		if (text.text.size() > 2 && text.text[text.text.size() - 2] == '/')
			text.text.insert(text.text.size() - 2, 1, ' ');
		break;
	case BoxId::Rules:
		text.text = flight.rules == 'V' ? "VFR" : "IFR";
		break;
	case BoxId::Cruise:
		text.text = flight.cruise > 0 ? "F" + text.text : "";
		break;
	case BoxId::Star:
		// The fix that it is named after.
		while (text.text.size() > 5 || (!text.text.empty() && std::isdigit(static_cast<unsigned char>(text.text.back()))))
			text.text.pop_back();
		break;
	case BoxId::Distance:
		if (text.text.size() > 3)
			text.text.replace(text.text.size() - 3, 3, "nm");
		break;
	case BoxId::Airspeed:
		text.text = flight.trueAirspeed > 0 ? "N" + Digits(flight.trueAirspeed, 4) : "";
		break;
	case BoxId::Enroute:
		text.text = flight.enroute > 0 ? Digits(flight.enroute / 60, 2) + Digits(flight.enroute % 60, 2) : "";
		break;
	default:
		break;
	}
	return text;
}

BoxText FillJersey(const Desk& desk, Position position, const Flight& flight, BoxId box)
{
	const Marks& marks = desk.MarksOf(flight.callsign);
	const Kind kind = desk.KindOf(position, flight);
	switch (box)
	{
	case BoxId::Type:
	case BoxId::Star:
	case BoxId::Rules: return Fill(desk, position, flight, box);
	case BoxId::Time:
	{
		// It is a button until there is a time.
		const bool back = kind == Kind::Arrival || (kind == Kind::Local && marks.flown);
		const std::string& at = back ? marks.landedAt : marks.airborneAt;
		return Toned(at.empty() ? back ? "ATA" : "ATD" : at, at.empty() ? Tone::Label : Tone::Plain);
	}
	case BoxId::Unit:
	{
		if (!flight.tracker.empty() && flight.control != Control::Mine && flight.control != Control::OfferedByMe)
			return Plain(flight.tracker);
		if (position == Position::JerseyZone)
			return Plain("ZONE");
		const Position role = desk.RoleFor(position, flight.callsign);
		return Plain(position == Position::JerseyTower || role == Position::Tower ? "TWR" : role == Position::Ground ? "GMC" : role == Position::Approach ? "APP" : "CTL");
	}
	case BoxId::Point: return Plain(marks.point.empty() ? flight.stand : marks.point);
	case BoxId::Atis: return Plain(marks.atis);
	case BoxId::Frequency: return Plain(flight.nextFrequency);
	case BoxId::Release: return Plain(desk.MayRelease(position, flight.callsign) ? "REL" : "");
	default: return FillPaper(desk, position, flight, box);
	}
}

} // namespace ESFlightStripBay
