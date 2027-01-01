#pragma once

#include "Flight.hpp"

#include <string>
#include <vector>

namespace ESFlightStripBay
{

// How EuroScope writes things. Kept apart from the plugin so that it can be tested without it.

GroundState ParseGroundState(const std::string& text);

// The plugin interface can read the ground state and the clearance but not set them. EuroScope
// itself sets them when one of these is put in the scratch pad, on every controller's screen.
const char* GroundCode(GroundState state);
const char* ClearanceCode(bool cleared);

// A note and the text in the scratch pad that goes with it. EuroScope takes some words there for a
// clearance, a heading or a direct, so a note has a full stop in front, as VATSIM UK asks for.
std::string CleanNote(const std::string& text);
std::string PadOf(const std::string& note);
std::string NoteIn(const std::string& pad);

// Whether it is not a text but something that EuroScope or a plugin keeps there or passes on.
bool IsPadCode(const std::string& pad);

// "Q1013" or "A2992" from a METAR, or nothing.
std::string PressureIn(const std::string& metar);

// As it is said and written on a strip: 1013 of Q1013, and 998 of Q0998. Empty if it is not a pressure.
std::string QnhOf(const std::string& pressure);

// What is left to write of a route behind its SID. EuroScope gives the first point for the SID at
// airports such as Newquay: then it is DCT ELRIP of "DCT DAWLY DCT ELRIP" behind DAWLY.
std::vector<std::string> RouteBehind(const std::string& sid, const std::string& route);

// "EGCC" from EGCC_S_TWR. Nothing for a login that is not that of an airport.
std::string AirportOf(const std::string& login);

// "egcc, eggp" as { "EGCC", "EGGP" }.
std::vector<std::string> AirportsIn(const std::string& text);

} // namespace ESFlightStripBay
