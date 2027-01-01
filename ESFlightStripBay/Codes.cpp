#include "Codes.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <sstream>

namespace ESFlightStripBay
{

GroundState ParseGroundState(const std::string& text)
{
	if (text == "STUP" || text == "ST-UP")
		return GroundState::StartUp;
	if (text == "PUSH")
		return GroundState::Push;
	if (text == "TAXI")
		return GroundState::Taxi;
	if (text == "DEPA")
		return GroundState::Depart;
	if (text == "ARR")
		return GroundState::Arrived;
	if (text == "TAXIIN" || text == "TXIN")
		return GroundState::TaxiIn;
	if (text == "PARK")
		return GroundState::Parked;
	return GroundState::None;
}

const char* GroundCode(GroundState state)
{
	switch (state)
	{
	case GroundState::StartUp: return "STUP";
	case GroundState::Push: return "PUSH";
	case GroundState::Taxi: return "TAXI";
	case GroundState::Depart: return "DEPA";
	case GroundState::Arrived: return "ARR";
	case GroundState::TaxiIn: return "TXIN";
	case GroundState::Parked: return "PARK";
	default: return "NSTS";
	}
}

const char* ClearanceCode(bool cleared)
{
	return cleared ? "CLEA" : "NOTC";
}

// EuroScope separates its own fields with colons.
std::string CleanNote(const std::string& text)
{
	std::string note;
	for (const char c : text)
		note += c == ':' ? '.' : static_cast<unsigned char>(c) < ' ' ? ' ' : c;
	note.erase(0, note.find_first_not_of(' '));
	if (!note.empty() && (note[0] == '.' || note[0] == '/'))
		note.erase(0, 1);
	note.erase(0, note.find_first_not_of(' '));
	note.erase(note.find_last_not_of(' ') + 1);
	return note;
}

std::string PadOf(const std::string& note)
{
	return note.empty() ? note : "." + note;
}

std::string NoteIn(const std::string& pad)
{
	return IsPadCode(pad) ? std::string() : CleanNote(pad);
}

bool IsPadCode(const std::string& pad)
{
	static const char* const kWords[] = { "CLEA", "NOTC", "NSTS", "STUP", "ST-UP", "PUSH", "TAXI", "DEPA", "ARR", "TXIN", "TAXIIN", "PARK",
		"LINEUP", "ONFREQ", "DE-ICE" };
	if (std::find(std::begin(kWords), std::end(kWords), pad) != std::end(kWords))
		return true;

	// Plugins have theirs between slashes, such as "/ASP=/". A stand or holding point has only the first.
	if (pad.compare(0, 4, "GRP/") == 0 || (!pad.empty() && pad[0] == '/' && pad.find('/', 1) != std::string::npos))
		return true;

	// H090, S250, R1500 and M75 are a heading, speed, rate and Mach number.
	return pad.size() >= 3 && pad.size() <= 5 && std::string("HSRM").find(pad[0]) != std::string::npos
		&& std::all_of(pad.begin() + 1, pad.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

std::string PressureIn(const std::string& metar)
{
	std::istringstream words(metar);
	std::string word;
	while (words >> word)
	{
		if (word == "RMK")
			break;
		if (word.size() == 5 && (word[0] == 'Q' || word[0] == 'A')
			&& std::all_of(word.begin() + 1, word.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
			return word;
	}
	return std::string();
}

std::string QnhOf(const std::string& pressure)
{
	std::string digits;
	for (const char c : pressure)
		if (c != ' ')
			digits += c;
	const char first = digits.empty() ? '\0' : digits[0];
	if (first == 'Q' || first == 'q' || first == 'A' || first == 'a')
		digits.erase(0, 1);
	if (digits.size() == 4 && digits[0] == '0')
		digits.erase(0, 1);
	const bool valid = (digits.size() == 3 || digits.size() == 4) && digits[0] != '0'
		&& std::all_of(digits.begin(), digits.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
	return valid ? digits : std::string();
}

std::vector<std::string> RouteBehind(const std::string& sid, const std::string& route)
{
	std::vector<std::string> points;
	std::istringstream words(route);
	for (std::string word; words >> word;)
	{
		if (word != sid)
			points.push_back(word);
		else if (std::all_of(points.begin(), points.end(), [](const std::string& point) { return point == "DCT"; }))
			points.clear();		// the way to it has been written with it
	}
	return points;
}

std::string AirportOf(const std::string& login)
{
	const std::size_t end = login.find('_');
	if (end != 4 || !std::all_of(login.begin(), login.begin() + 4, [](unsigned char c) { return c >= 'A' && c <= 'Z'; }))
		return std::string();
	return login.substr(0, 4);
}

std::vector<std::string> AirportsIn(const std::string& text)
{
	std::vector<std::string> airports;
	std::string word;
	for (const char c : text + " ")
	{
		if (std::isalnum(static_cast<unsigned char>(c)))
			word += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		else if (!word.empty())
		{
			if (word.size() >= 2 && word.size() <= 4 && std::find(airports.begin(), airports.end(), word) == airports.end())
				airports.push_back(word);
			word.clear();
		}
	}
	return airports;
}

} // namespace ESFlightStripBay
