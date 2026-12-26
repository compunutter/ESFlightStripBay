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
// first for those who only pass. CAP 493 has no box for the type of service, but one for local use
// at the end.
const std::vector<Cell> kGroundOut =
{
	{ BoxId::Stand, BoxId::Departure, 42, 0, 3 },
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 4 },
	{ BoxId::Sid, BoxId::Destination, 62, 1, 1 },
	{ BoxId::Runway, BoxId::Cruise, 38, 0, 2 },
	{ BoxId::Cleared, BoxId::Heading, 42, 0, 5 },
	{ BoxId::Note, BoxId::None, 46, 4, 6 },
	{ BoxId::Next, BoxId::None, 50, 0, 0 },
};

const std::vector<Cell> kGroundIn =
{
	{ BoxId::Stand, BoxId::Arrival, 42, 0, 1 },
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 4 },
	{ BoxId::Origin, BoxId::Distance, 48, 1, 3 },
	{ BoxId::Runway, BoxId::StateTime, 38, 0, 2 },
	{ BoxId::Note, BoxId::None, 46, 4, 5 },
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
	{ BoxId::Note, BoxId::None, 46, 4, 6 },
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
	{ BoxId::Note, BoxId::None, 46, 4, 6 },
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
	{ BoxId::Service, BoxId::None, 32, 0, 8 },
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
	{ BoxId::Service, BoxId::None, 32, 0, 7 },
	{ BoxId::Next, BoxId::None, 54, 0, 0 },
};

const std::vector<Cell> kLocal =
{
	{ BoxId::Callsign, BoxId::Type, 88, 2, 0 },
	{ BoxId::Squawk, BoxId::Rules, 42, 0, 3 },
	{ BoxId::Runway, BoxId::Cleared, 42, 0, 2 },
	{ BoxId::State, BoxId::StateTime, 38, 0, 1 },
	{ BoxId::Note, BoxId::None, 70, 6, 5 },
	{ BoxId::Service, BoxId::None, 32, 0, 4 },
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
	{ BoxId::Service, BoxId::None, 32, 0, 4 },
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
	{ BoxId::Service, BoxId::None, 32, 0, 9 },
	{ BoxId::Next, BoxId::None, 54, 0, 0 },
};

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

bool HasBox(const std::vector<Cell>& cells, BoxId box)
{
	return std::any_of(cells.begin(), cells.end(), [&](const Cell& cell) { return cell.top == box || cell.bottom == box; });
}

bool IsEditable(BoxId box)
{
	switch (box)
	{
	case BoxId::Service:
	case BoxId::Squawk:
	case BoxId::Runway:
	case BoxId::Cleared:
	case BoxId::Heading:
	case BoxId::Speed:
	case BoxId::Note:
	case BoxId::NextSector:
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
		if (!flight.squawk.empty() && flight.radar && !flight.squawking.empty())
		{
			text.tick = flight.squawk == flight.squawking;
			if (!text.tick && flight.groundSpeed >= 60)
				text.tone = Tone::Alert;
		}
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
	case BoxId::Speed: return OrLabel(flight.speed > 0 ? Digits(flight.speed, 3) : "", "SPD");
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

} // namespace ESFlightStripBay
