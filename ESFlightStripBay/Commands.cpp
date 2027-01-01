#include "Commands.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <type_traits>

namespace ESFlightStripBay
{
namespace
{

struct Word
{
	const char* word;
	Command::What what;
	int number;
};

const Word kWindowWords[] =
{
	{ "on", Command::What::Show, 0 }, { "show", Command::What::Show, 0 },
	{ "off", Command::What::Hide, 0 }, { "hide", Command::What::Hide, 0 },
	{ "new", Command::What::New, 0 }, { "remove", Command::What::Remove, 0 },
	{ "list", Command::What::List, 0 }, { "reset", Command::What::Reset, 0 }, { "collapse", Command::What::Collapse, 0 },
	{ "gnd", Command::What::Position, static_cast<int>(Position::Ground) }, { "ground", Command::What::Position, static_cast<int>(Position::Ground) },
	{ "twr", Command::What::Position, static_cast<int>(Position::Tower) }, { "tower", Command::What::Position, static_cast<int>(Position::Tower) },
	{ "app", Command::What::Position, static_cast<int>(Position::Approach) }, { "approach", Command::What::Position, static_cast<int>(Position::Approach) },
	{ "radar", Command::What::Position, static_cast<int>(Position::Approach) },
	{ "zone", Command::What::Position, static_cast<int>(Position::JerseyZone) },
	{ "area", Command::What::Position, static_cast<int>(Position::Area) }, { "ctr", Command::What::Position, static_cast<int>(Position::Area) },
	{ "all", Command::What::Position, static_cast<int>(Position::All) }, { "topdown", Command::What::Position, static_cast<int>(Position::All) },
	{ "twr+gnd", Command::What::Position, static_cast<int>(Position::TowerGround) }, { "gnd+twr", Command::What::Position, static_cast<int>(Position::TowerGround) },
	{ "twr+gnd+app", Command::What::Position, static_cast<int>(Position::TowerGroundApproach) },
	{ "gnd+twr+app", Command::What::Position, static_cast<int>(Position::TowerGroundApproach) },
	{ "auto", Command::What::Automatic, 0 },
	{ "small", Command::What::Size, static_cast<int>(Size::Small) }, { "medium", Command::What::Size, static_cast<int>(Size::Medium) },
	{ "touch", Command::What::Size, static_cast<int>(Size::Large) }, { "large", Command::What::Size, static_cast<int>(Size::Large) },
	{ "paper", Command::What::Look, static_cast<int>(Look::Paper) }, { "electronic", Command::What::Look, static_cast<int>(Look::Digital) },
	{ "digital", Command::What::Look, static_cast<int>(Look::Digital) }, { "jersey", Command::What::Look, static_cast<int>(Look::Jersey) },
	{ "float", Command::What::Dock, static_cast<int>(Dock::Free) }, { "left", Command::What::Dock, static_cast<int>(Dock::Left) },
	{ "right", Command::What::Dock, static_cast<int>(Dock::Right) }, { "bottom", Command::What::Dock, static_cast<int>(Dock::Bottom) },
	{ "detach", Command::What::Dock, static_cast<int>(Dock::Apart) }, { "attach", Command::What::Dock, static_cast<int>(Dock::Free) },
	{ "outside", Command::What::Outside, 0 },
	{ "top", Command::What::Top, 0 },
	{ "write", Command::What::Write, 0 },
};

const Word kStripWords[] =
{
	{ "next", Command::What::StripNext, 0 }, { "cock", Command::What::StripCock, 0 },
	{ "menu", Command::What::StripMenu, 0 }, { "undo", Command::What::StripRecover, 0 },
	{ "clear", Command::What::StripAction, static_cast<int>(Action::Clear) }, { "start", Command::What::StripAction, static_cast<int>(Action::Start) },
	{ "push", Command::What::StripAction, static_cast<int>(Action::Push) }, { "taxi", Command::What::StripAction, static_cast<int>(Action::Taxi) },
	{ "taxiin", Command::What::StripAction, static_cast<int>(Action::TaxiIn) }, { "park", Command::What::StripAction, static_cast<int>(Action::Park) },
	{ "hp", Command::What::StripAction, static_cast<int>(Action::HoldingPoint) }, { "lineup", Command::What::StripAction, static_cast<int>(Action::LineUp) },
	{ "takeoff", Command::What::StripAction, static_cast<int>(Action::TakeOff) }, { "land", Command::What::StripAction, static_cast<int>(Action::Land) },
	{ "touchandgo", Command::What::StripAction, static_cast<int>(Action::TouchAndGo) }, { "goaround", Command::What::StripAction, static_cast<int>(Action::GoAround) },
	{ "vacated", Command::What::StripAction, static_cast<int>(Action::Vacated) },
	{ "assume", Command::What::StripAction, static_cast<int>(Action::Assume) }, { "refuse", Command::What::StripAction, static_cast<int>(Action::Refuse) },
	{ "handoff", Command::What::StripAction, static_cast<int>(Action::Handoff) }, { "release", Command::What::StripAction, static_cast<int>(Action::Release) },
	{ "approach", Command::What::StripAction, static_cast<int>(Action::ClearedApproach) },
	{ "hold", Command::What::StripAction, static_cast<int>(Action::Hold) }, { "leave", Command::What::StripAction, static_cast<int>(Action::LeaveHold) },
	{ "remove", Command::What::StripAction, static_cast<int>(Action::Remove) },
};

std::string Lower(std::string text)
{
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return text;
}

std::string Rest(std::istringstream& words)
{
	std::string rest;
	std::getline(words, rest);
	rest.erase(0, rest.find_first_not_of(' '));
	rest.erase(rest.find_last_not_of(' ') + 1);
	return rest;
}

bool IsNumber(const std::string& text)
{
	return !text.empty() && text.size() < 4 && std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

template <std::size_t kCount>
bool Find(const Word (&words)[kCount], const std::string& word, Command& command)
{
	for (const Word& each : words)
	{
		if (word != each.word)
			continue;
		command.what = each.what;
		command.number = each.number;
		return true;
	}
	return false;
}

} // namespace

bool ParseCommand(const std::string& line, Command& command)
{
	command = Command();
	std::istringstream words(line);
	std::string name, word;
	words >> name >> word;
	name = Lower(name);
	word = Lower(word);

	if (name == ".strip")
	{
		if (word.empty())
			command.what = Command::What::StripNext;
		else if (word == "note" || word == "new" || word == "info")
		{
			command.text = Rest(words);
			command.what = word == "note" ? Command::What::StripNote : command.text.empty() ? Command::What::Unknown
				: word == "new" ? Command::What::StripWrite : Command::What::StripInfo;
		}
		else if (word == "fis")
		{
			// Without a service, take it away.
			const std::string code = Lower(Rest(words));
			for (const Service& service : kServices)
				if (code == Lower(service.code) || code == Lower(service.name))
					command.text = service.code;
			if (!command.text.empty() || code.empty() || code == "none")
				command.what = Command::What::StripService;
		}
		else if (!Find(kStripWords, word, command) || !Rest(words).empty())
			command = Command();
		return true;
	}
	if (name != ".strips")
		return false;

	if (IsNumber(word))
	{
		command.window = std::atoi(word.c_str());
		word.clear();
		words >> word;
		word = Lower(word);
	}
	if (word.empty())
		command.what = Command::What::Toggle;
	else if (word == "airport" || word == "airports")
	{
		command.what = Command::What::Airports;
		command.text = Rest(words);
	}
	else if (word == "airlines" || word == "aircraft")
	{
		command.what = word == "airlines" ? Command::What::Airlines : Command::What::Aircraft;
		command.text = Rest(words);
		command.text.erase(std::remove(command.text.begin(), command.text.end(), '"'), command.text.end());
	}
	else if (word == "update")
	{
		command.text = Lower(Rest(words));
		if (command.text.empty() || command.text == "on" || command.text == "off")
			command.what = Command::What::Update;
	}
	else if (word == "columns")
	{
		const std::string count = Lower(Rest(words));
		if (count == "auto" || (count.size() == 1 && count[0] >= '1' && count[0] <= '0' + kMostColumns))
		{
			command.what = Command::What::Columns;
			command.number = std::atoi(count.c_str());
		}
	}
	else if (word == "opacity")
	{
		const std::string percent = Rest(words);
		if (IsNumber(percent))
		{
			command.what = Command::What::Opacity;
			command.number = std::atoi(percent.c_str());
		}
	}
	else if (!Find(kWindowWords, word, command) || !Rest(words).empty())
		command = Command();
	return true;
}

const char* WindowUsage()
{
	return "Usage: .strips, or with on, off, gnd, twr, app, zone, area, twr+gnd, twr+gnd+app, all, auto, airports EGCC, airlines FILE, aircraft FILE, small, medium, touch, columns 1, columns auto, "
		"digital, jersey, paper, left, right, bottom, float, outside, detach, opacity 80, top, write, collapse, reset, new, list, update. For one window .strips 2, or with any of these or remove";
}

const char* StripUsage()
{
	return "Usage: .strip for the next step of the selected aircraft, or with clear, start, push, taxi, hp, lineup, takeoff, land, touchandgo, goaround, "
		"vacated, taxiin, park, assume, refuse, handoff, release, approach, hold, leave, cock, menu, remove, note TEXT, fis BS/TS/DS/PS. Also .strip new GABCD PA28 circuits, .strip info TEXT, .strip undo";
}

std::string ToText(const WindowSettings& settings)
{
	std::ostringstream text;
	text << "position=" << static_cast<int>(settings.position) << " auto=" << settings.automatic << " size=" << static_cast<int>(settings.size)
		<< " paper=" << (settings.look == Look::Paper) << " look=" << static_cast<int>(settings.look) << " dock=" << static_cast<int>(settings.dock) << " shown=" << settings.shown << " collapsed=" << settings.collapsed
		<< " max=" << settings.maximized << " columns=" << settings.columns << " top=" << settings.top << " sounds=" << settings.sounds;
	const auto place = [&](const char* name, const RECT& area)
		{ text << ' ' << name << '=' << area.left << ',' << area.top << ',' << area.right - area.left << ',' << area.bottom - area.top; };
	place("place", settings.place);
	place("apart", settings.apart);
	text << " extent=" << settings.extent << " opacity=" << settings.opacity << " folded=";
	bool first = true;
	for (const BayId bay : settings.folded)
	{
		text << (first ? "" : ",") << static_cast<int>(bay);
		first = false;
	}
	return text.str();
}

WindowSettings FromText(const std::string& text)
{
	WindowSettings settings;
	std::istringstream fields(text);
	std::string field;
	while (fields >> field)
	{
		const std::size_t equals = field.find('=');
		if (equals == std::string::npos)
			continue;
		const std::string name = field.substr(0, equals);
		std::vector<int> values;
		std::istringstream list(field.substr(equals + 1));
		std::string value;
		while (std::getline(list, value, ','))
			values.push_back(std::atoi(value.c_str()));
		if (values.empty())
			continue;
		const int number = values.front();
		const auto choose = [&](auto& setting, int count) { if (number >= 0 && number < count) setting = static_cast<std::remove_reference_t<decltype(setting)>>(number); };
		const auto place = [&](RECT& area)
		{
			if (values.size() == 4 && values[2] > 0 && values[3] > 0)
				area = { values[0], values[1], values[0] + values[2], values[1] + values[3] };
		};
		if (name == "position")
		{
			choose(settings.position, kChoices);
			if (number == static_cast<int>(Position::JerseyZone))
				settings.position = Position::JerseyZone;
		}
		else if (name == "auto")
			settings.automatic = number != 0;
		else if (name == "size")
			choose(settings.size, 3);
		else if (name == "columns")
			choose(settings.columns, kMostColumns + 1);
		else if (name == "paper")		// all that versions before 1.10 have
			settings.look = number != 0 ? Look::Paper : Look::Digital;
		else if (name == "look")
			choose(settings.look, kLooks);
		else if (name == "dock")
			choose(settings.dock, 5);
		else if (name == "shown")
			settings.shown = number != 0;
		else if (name == "collapsed")
			settings.collapsed = number != 0;
		else if (name == "max")
			settings.maximized = number != 0;
		else if (name == "top")
			settings.top = number != 0;
		else if (name == "sounds")
			settings.sounds = number != 0;
		else if (name == "place")
			place(settings.place);
		else if (name == "apart")
			place(settings.apart);
		else if (name == "extent" && number > 0)
			settings.extent = number;
		else if (name == "opacity" && number >= 30 && number <= 100)
			settings.opacity = number;
		else if (name == "folded")
			for (const int bay : values)
				if (bay > static_cast<int>(BayId::Hidden) && bay <= static_cast<int>(kLastBay))
					settings.folded.insert(static_cast<BayId>(bay));
	}
	settings.position = PositionIn(settings.look, settings.position);
	return settings;
}

} // namespace ESFlightStripBay
