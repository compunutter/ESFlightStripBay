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

// "Q1013" or "A2992" from a METAR, or nothing.
std::string PressureIn(const std::string& metar);

// "EGCC" from EGCC_S_TWR. Nothing for a login that is not that of an airport.
std::string AirportOf(const std::string& login);

// "egcc, eggp" as { "EGCC", "EGGP" }.
std::vector<std::string> AirportsIn(const std::string& text);

} // namespace ESFlightStripBay
