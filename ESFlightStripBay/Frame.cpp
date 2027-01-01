#include "Frame.hpp"

#include "Codes.hpp"

#include <algorithm>
#include <cstdio>

namespace ESFlightStripBay
{
namespace
{

struct Wish
{
	BarItem item;
	int rank;	// the highest go first when there is no room
	bool right;
	int group = 0;	// there is a wider gap between two of these
};

// Of the text alone, in bold Arial.
int WidthOf(const std::string& text, Size size)
{
	static const int capitals[] = { 72, 72, 72, 72, 67, 61, 78, 72, 28, 56, 72, 61, 83, 72, 78, 67, 78, 72, 67, 61, 72, 67, 94, 67, 67, 61 };
	const std::size_t line = text.find('\n');
	if (line != std::string::npos)
		return std::max(WidthOf(text.substr(0, line), size), WidthOf(text.substr(line + 1), size));
	int width = 0;
	for (const char letter : text)
		width += letter >= 'A' && letter <= 'Z' ? capitals[letter - 'A'] : letter == ' ' || letter == ':' || letter == '-' ? 33 : 58;
	return (width * MetricsOf(size).text + 99) / 100;
}

std::string RunwayText(const Desk& desk, Position position)
{
	if (position == Position::Area)
		return std::string();
	std::string text;
	for (const std::string& name : desk.RunwayNames())
		text += (text.empty() ? "RWY " : " ") + name;
	return text;
}

void Lay(const RECT& bar, Size size, std::vector<Wish> wishes, std::vector<BarItem>& items)
{
	// What is around the text gives way first, and then whole items do.
	const int room = bar.right - bar.left;
	const int text = MetricsOf(size).text;
	const int least = text * 3 / 4, most = text * 3 / 2, apart = text * 2 / 3;
	int around = most;
	const auto gapBefore = [&](std::size_t at) { return at > 0 && wishes[at].group != wishes[at - 1].group ? apart : 0; };
	const auto total = [&]
	{
		int sum = 0;
		for (std::size_t i = 0; i < wishes.size(); ++i)
			sum += WidthOf(wishes[i].item.text, size) + around + 1 + (wishes[i].right ? 0 : gapBefore(i));
		return sum;
	};
	while (!wishes.empty() && total() > room)
	{
		if (around > least)
		{
			--around;
			continue;
		}
		const auto worst = std::max_element(wishes.begin(), wishes.end(), [](const Wish& left, const Wish& right) { return left.rank < right.rank; });
		if (worst->rank == 0)
			break;
		wishes.erase(worst);
		around = most;
	}
	int left = bar.left, right = bar.right;
	for (std::size_t i = 0; i < wishes.size(); ++i)
	{
		Wish& wish = wishes[i];
		if (wish.right)
			continue;
		const int width = WidthOf(wish.item.text, size) + around;
		left += gapBefore(i);
		wish.item.area = { left, bar.top, std::min<LONG>(left + width, bar.right), bar.bottom };
		left += width + 1;
		items.push_back(wish.item);
	}
	for (auto wish = wishes.rbegin(); wish != wishes.rend(); ++wish)
	{
		if (!wish->right)
			continue;
		const int width = WidthOf(wish->item.text, size) + around;
		wish->item.area = { std::max<LONG>(right - width, bar.left), bar.top, right, bar.bottom };
		right -= width + 1;
		items.push_back(wish->item);
	}
}

// The buttons of Jersey for which there is something in EuroScope, and the two that a window needs.
std::vector<Wish> JerseyBar(const Desk& desk, Position board, const FrameState& state)
{
	const RECT none = { 0, 0, 0, 0 };
	const Clock& now = desk.Now();
	char clock[16];
	std::snprintf(clock, sizeof(clock), "%02d:%02d:%02d", now.hour, now.minute, now.second);
	std::string qnh = state.qnh;
	if (!desk.Airports().empty())
	{
		const std::string home = desk.Airports().front(), pressure = QnhOf(desk.PressureAt(home));
		if (!pressure.empty())
			qnh = home + ": " + pressure;
	}
	std::string runways;
	for (const std::string& name : desk.RunwayNames())
		runways += (runways.empty() ? "" : "  ") + name;
	if (!runways.empty() && runways.find(' ') == std::string::npos && !desk.Airports().empty())
		runways = desk.Airports().front() + "\n" + runways;

	std::vector<Wish> bar;
	bar.push_back({ { BarId::Brightness, 0, "Bright\nness", true, none }, 9, false });
	bar.push_back({ { BarId::Edit, 0, "Edit\nStrip", state.selected, none }, 6, false });
	bar.push_back({ { BarId::Find, 0, "Find", true, none }, 5, false });
	bar.push_back({ { BarId::NewStrip, 0, "FPL", true, none }, 0, false });
	bar.push_back({ { BarId::Force, 0, "Forced\nAssume", state.selected, none }, 8, false });
	bar.push_back({ { BarId::Assign, 0, "Assign\nCJS", true, none }, 10, false });
	bar.push_back({ { BarId::Write, 0, "Draw", state.writing, none }, 1, false });
	bar.push_back({ { BarId::Bin, 0, "BIN", true, none }, 1, false });
	bar.push_back({ { BarId::ShowBin, 0, "Show\nBIN", !desk.At(board).bin.empty(), none }, 3, false });
	bar.push_back({ { BarId::Info, 0, "INFO", true, none }, 4, false });
	bar.push_back({ { BarId::Menu, 0, "MENU", true, none }, 0, false });
	bar.push_back({ { BarId::Unit, 0, TabOf(board), true, none }, 11, true });
	if (!qnh.empty())
		bar.push_back({ { BarId::Qnh, desk.Airports().empty() ? 0 : desk.HasNewQnh(desk.Airports().front()), qnh, true, none }, 2, true });
	bar.push_back({ { BarId::Atis, 0, desk.Information().empty() ? "ATIS" : desk.Information(), true, none }, 4, true });
	if (!runways.empty() && state.position != Position::Area)
		bar.push_back({ { BarId::Runways, 0, runways, true, none }, 7, true });
	bar.push_back({ { BarId::Clock, 0, clock, true, none }, 5, true });
	return bar;
}

} // namespace

int LowerBarHeight(Size size, Look look)
{
	return look == Look::Jersey ? size == Size::Large ? 52 : size == Size::Medium ? 34 : 30 : BarHeight(size);
}

int BarHeight(Size size)
{
	return size == Size::Large ? 38 : size == Size::Medium ? 24 : 20;
}

const BarItem* Frame::ItemAt(POINT point) const
{
	for (const BarItem& item : items)
		if (PtInRect(&item.area, point))
			return &item;
	return nullptr;
}

Frame Surround(const Desk& desk, const RECT& client, const FrameState& state)
{
	Frame frame;
	const int height = BarHeight(state.size);
	const Position board = BoardFor(state.position, state.look);
	frame.top = { client.left, client.top, client.right, std::min<LONG>(client.top + height, client.bottom) };
	const RECT none = { 0, 0, 0, 0 };

	std::vector<Wish> above;
	if (state.collapsed)
	{
		above.push_back({ { BarId::Tab, static_cast<int>(state.position), TabOf(state.position), true, none }, 0, false });
		int rank = 2;
		std::vector<const Bay*> bays = desk.Shown(board);
		if (state.merged)
		{
			bays.clear();
			for (const Bay& bay : MergedBaysOf(board))
				bays.push_back(&bay);
		}
		for (const Bay* const bay : bays)
		{
			const std::size_t count = desk.StripsIn(board, *bay).size();
			above.push_back({ { BarId::BayCount, static_cast<int>(bay->id), std::string(bay->brief) + " " + std::to_string(count), count > 0, none },
				rank++ + (count == 0 ? 50 : 0), false, 1 });
		}
	}
	else
	{
		// In a narrow window the menu still has the other positions. The long names go first.
		for (const Position position : PositionsIn(state.look))
		{
			const bool chosen = position == state.position;
			const int rank = position == Position::TowerGroundApproach ? 3 : position == Position::TowerGround ? 2 : 1;
			above.push_back({ { BarId::Tab, static_cast<int>(position), TabOf(position), chosen, none }, chosen ? 0 : rank, false, IsCombined(position) ? 1 : 0 });
		}
		std::string airports;
		for (const std::string& airport : desk.Airports())
			airports += (airports.empty() ? "" : " ") + airport;
		if (!airports.empty())
			above.push_back({ { BarId::Title, 0, airports, false, none }, 4, false, 2 });
	}
	if (state.floating)
	{
		above.push_back({ { BarId::Collapse, 0, state.collapsed ? "+" : "-", false, none }, 0, true });
		above.push_back({ { BarId::Close, 0, "x", false, none }, 0, true });
	}
	Lay(frame.top, state.size, above, frame.items);
	if (state.collapsed)
	{
		frame.content = frame.bottom = { client.left, frame.top.bottom, client.right, frame.top.bottom };
		return frame;
	}

	frame.bottom = { client.left, std::max<LONG>(client.bottom - LowerBarHeight(state.size, state.look), frame.top.bottom), client.right, client.bottom };
	frame.content = { client.left, frame.top.bottom, client.right, frame.bottom.top };
	if (state.look == Look::Jersey)
	{
		Lay(frame.bottom, state.size, JerseyBar(desk, board, state), frame.items);
		return frame;
	}
	const Clock& now = desk.Now();
	char clock[16];
	std::snprintf(clock, sizeof(clock), "%02d:%02d:%02d", now.hour, now.minute, now.second);
	std::vector<Wish> below;
	below.push_back({ { BarId::Clock, 0, clock, false, none }, 2, false });
	const std::string runways = RunwayText(desk, state.position);
	if (!runways.empty())
		below.push_back({ { BarId::Runways, 0, runways, false, none }, 5, false });
	if (!state.qnh.empty())
		below.push_back({ { BarId::Qnh, 0, state.qnh, false, none }, 4, false });
	below.push_back({ { BarId::NewStrip, 0, "+STRIP", false, none }, 0, true });
	below.push_back({ { BarId::Info, 0, "+INFO", false, none }, 1, true });
	below.push_back({ { BarId::Recover, 0, "UNDO", !desk.At(state.position).bin.empty(), none }, 3, true });
	below.push_back({ { BarId::Write, 0, "WRITE", state.writing, none }, 1, true });
	below.push_back({ { BarId::Menu, 0, "MENU", false, none }, 0, true });
	Lay(frame.bottom, state.size, below, frame.items);
	return frame;
}

} // namespace ESFlightStripBay
