#include "Frame.hpp"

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
};

int WidthOf(const std::string& text, Size size)
{
	const int height = MetricsOf(size).text;
	return static_cast<int>(text.size()) * height * 62 / 100 + height;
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
	const int room = bar.right - bar.left;
	const auto total = [&]
	{
		int sum = 0;
		for (const Wish& wish : wishes)
			sum += WidthOf(wish.item.text, size) + 1;
		return sum;
	};
	while (!wishes.empty() && total() > room)
	{
		const auto worst = std::max_element(wishes.begin(), wishes.end(), [](const Wish& left, const Wish& right) { return left.rank < right.rank; });
		if (worst->rank == 0)
			break;
		wishes.erase(worst);
	}
	int left = bar.left, right = bar.right;
	for (Wish& wish : wishes)
	{
		if (wish.right)
			continue;
		const int width = WidthOf(wish.item.text, size);
		wish.item.area = { left, bar.top, std::min<LONG>(left + width, bar.right), bar.bottom };
		left += width + 1;
		items.push_back(wish.item);
	}
	for (auto wish = wishes.rbegin(); wish != wishes.rend(); ++wish)
	{
		if (!wish->right)
			continue;
		const int width = WidthOf(wish->item.text, size);
		wish->item.area = { std::max<LONG>(right - width, bar.left), bar.top, right, bar.bottom };
		right -= width + 1;
		items.push_back(wish->item);
	}
}

} // namespace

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
	frame.top = { client.left, client.top, client.right, std::min<LONG>(client.top + height, client.bottom) };
	const RECT none = { 0, 0, 0, 0 };

	std::vector<Wish> above;
	if (state.collapsed)
	{
		above.push_back({ { BarId::Tab, static_cast<int>(state.position), TabOf(state.position), true, none }, 0, false });
		int rank = 2;
		for (const Bay* const bay : desk.Shown(state.position))
		{
			const std::size_t count = desk.At(state.position).In(bay->id).size();
			above.push_back({ { BarId::BayCount, static_cast<int>(bay->id), std::string(bay->brief) + " " + std::to_string(count), count > 0, none },
				rank++ + (count == 0 ? 50 : 0), false });
		}
	}
	else
	{
		// In a narrow window the menu still has the other positions. The long names go first.
		for (const Position position : kPositionOrder)
		{
			const bool chosen = position == state.position;
			const int rank = position == Position::TowerGroundApproach ? 3 : position == Position::TowerGround ? 2 : 1;
			above.push_back({ { BarId::Tab, static_cast<int>(position), TabOf(position), chosen, none }, chosen ? 0 : rank, false });
		}
		std::string airports;
		for (const std::string& airport : desk.Airports())
			airports += (airports.empty() ? "" : " ") + airport;
		if (!airports.empty())
			above.push_back({ { BarId::Title, 0, airports, false, none }, 4, false });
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

	frame.bottom = { client.left, std::max<LONG>(client.bottom - height, frame.top.bottom), client.right, client.bottom };
	frame.content = { client.left, frame.top.bottom, client.right, frame.bottom.top };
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
