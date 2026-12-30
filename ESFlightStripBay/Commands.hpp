#pragma once

#include "BayWindow.hpp"

#include <string>

namespace ESFlightStripBay
{

// What is typed in EuroScope's command line. ".strips" is about the windows and ".strip" about
// the strip of the selected aircraft, so that the latter can be used in aliases.
struct Command
{
	enum class What
	{
		Unknown, Toggle, Show, Hide, New, Remove, List, Reset, Collapse,
		Position, Automatic, Airports, Airlines, Aircraft, Size, Columns, Look, Dock, Outside, Opacity, Top, Write, Update,
		StripNext, StripAction, StripNote, StripService, StripCock, StripMenu, StripRecover, StripWrite, StripInfo
	};

	What what = What::Unknown;
	int window = 0;			// 0 when none was named
	int number = 0;			// a Position, Size, Look, Dock or Action, a number of columns or a percentage
	std::string text;
};

// False when the line is not for this plugin.
bool ParseCommand(const std::string& line, Command& command);
const char* WindowUsage();
const char* StripUsage();

// The settings of a window in one line. EuroScope separates its own fields with colons, so
// there are none in it. What is missing or wrong keeps its default.
std::string ToText(const WindowSettings& settings);
WindowSettings FromText(const std::string& text);

} // namespace ESFlightStripBay
