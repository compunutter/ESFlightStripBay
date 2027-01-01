#pragma once

#include "Desk.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "EuroScopePlugIn.h"

#include <vector>

namespace ESFlightStripBay
{

// Copies what EuroScope knows about the aircraft that this controller could have strips for.
std::vector<Flight> CollectFlights(EuroScopePlugIn::CPlugIn& euroscope, const Desk& desk);
Flight ReadFlight(EuroScopePlugIn::CPlugIn& euroscope, const EuroScopePlugIn::CFlightPlan& plan);
// The airports that are active in EuroScope. A runway can be active at one that is not.
std::vector<std::string> CollectActiveAirports(EuroScopePlugIn::CPlugIn& euroscope);

std::vector<ActiveRunway> CollectRunways(EuroScopePlugIn::CPlugIn& euroscope);

} // namespace ESFlightStripBay
