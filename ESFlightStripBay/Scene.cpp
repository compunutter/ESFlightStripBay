#include "Scene.hpp"

#include <algorithm>

namespace ESFlightStripBay
{
namespace
{

const int kMargin = 4;		// between a bay and its strips
const int kDivider = 2;		// between bays
const int kCocked = 14;		// how far a cocked strip sticks out

const Metrics kMetrics[] =
{
	//strip hold side gap head group col  %   two    call text small
	{ 24, 2, 2, 2, 18, 20, 270, 88, false, 14, 12, 10 },
	{ 42, 3, 3, 2, 20, 26, 320, 100, true, 17, 13, 11 },
	{ 62, 4, 4, 3, 28, 36, 430, 140, true, 24, 18, 15 },
};

// The holders are open at their ends and lie against each other.
const Metrics kPaperMetrics[] =
{
	{ 24, 3, 1, 1, 18, 22, 270, 88, false, 13, 11, 10 },
	{ 50, 4, 1, 1, 20, 32, 320, 100, true, 16, 11, 11 },
	{ 74, 5, 1, 1, 28, 44, 430, 140, true, 23, 16, 15 },
};

// Those of Jersey have no holders.
const Metrics kJerseyMetrics[] =
{
	{ 24, 1, 1, 1, 18, 20, 270, 88, false, 13, 11, 10 },
	{ 48, 1, 1, 1, 21, 24, 320, 100, true, 14, 11, 10 },
	{ 80, 1, 1, 2, 32, 38, 470, 150, true, 22, 16, 14 },
};

// The release has the place of the heading, and is not among the first to go.
std::vector<Cell> WithRelease(std::vector<Cell> cells)
{
	for (Cell& cell : cells)
	{
		if (cell.top != BoxId::Heading && cell.bottom != BoxId::Heading)
			continue;
		(cell.top == BoxId::Heading ? cell.top : cell.bottom) = BoxId::Release;
		cell.rank = std::min(cell.rank, 2);
	}
	return cells;
}

const int kSqueeze = 82;	// percent that a form may be narrowed before a panel is left out

std::vector<BoxArea> BoxesIn(const RECT& area, const std::vector<Cell>& cells, const Metrics& metrics, std::size_t note, bool written)
{
	const int width = area.right - area.left;
	std::vector<Cell> fitting = cells;
	for (Cell& cell : fitting)
	{
		// What somebody has written has to be seen.
		if ((cell.top == BoxId::Service || cell.top == BoxId::Qnh) && written)
			cell.rank = 1;
		if (cell.top != BoxId::Note || note == 0)
			continue;
		cell.rank = 1;
		cell.width = std::max(cell.width, std::min(92, static_cast<int>(note) * 6 + 8));
	}
	int most = 0;		// what there is for all of them, when even the least does not fit
	int needed = 1;
	const auto wide = [&](const Cell& cell)
	{
		const int usual = cell.width * metrics.percent / 100;
		return most > 0 ? usual * most / needed : usual;
	};
	const auto total = [&]
	{
		int sum = 0;
		for (const Cell& cell : fitting)
			sum += wide(cell);
		return sum;
	};
	while (total() > width)
	{
		const auto worst = std::max_element(fitting.begin(), fitting.end(),
			[](const Cell& left, const Cell& right) { return left.rank < right.rank; });
		if (worst == fitting.end() || worst->rank == 0)
			break;
		fitting.erase(worst);
	}
	if (total() > width)
	{
		needed = total();
		most = std::max(1, width);
	}

	int stretch = 0;
	for (const Cell& cell : fitting)
		stretch += cell.stretch;
	int spare = width - total();
	std::vector<BoxArea> boxes;
	int x = area.left;
	for (std::size_t i = 0; i < fitting.size(); ++i)
	{
		const Cell& cell = fitting[i];
		int right = x + wide(cell);
		if (stretch > 0 && cell.stretch > 0)
		{
			const int more = spare * cell.stretch / stretch;
			right += more;
			spare -= more;
			stretch -= cell.stretch;
		}
		if (i + 1 == fitting.size())
			right = area.right;
		right = std::min<int>(right, area.right);
		if (cell.bottom == BoxId::None || !metrics.twoLines)
			boxes.push_back({ cell.top, { x, area.top, right, area.bottom } });
		else
		{
			// The callsign is what is read from a distance.
			const int height = area.bottom - area.top;
			const int middle = area.top + (cell.top == BoxId::Callsign ? height * 58 / 100 : height / 2);
			boxes.push_back({ cell.top, { x, area.top, right, middle } });
			boxes.push_back({ cell.bottom, { x, middle, right, area.bottom } });
		}
		x = right;
	}
	return boxes;
}

// The same for the printed form of a strip of paper.
void FillForm(StripArea& strip, const RECT& area, const std::vector<Panel>& form, const std::vector<Cell>& cells, const Metrics& metrics, std::size_t note, bool oldQnh, bool all)
{
	struct Fitting
	{
		const Panel* panel;
		int width, rank;
	};
	std::vector<Fitting> fitting;
	for (const Panel& panel : form)
	{
		Fitting entry = { &panel, panel.width, panel.rank };
		bool used = all;
		for (const Slot& slot : panel.slots)
		{
			if (all)
				break;
			const BoxId box = BoxIn(slot, cells);
			const auto cell = std::find_if(cells.begin(), cells.end(), [&](const Cell& each) { return box != BoxId::None && (each.top == box || each.bottom == box); });
			used = used || cell != cells.end();
			if (cell != cells.end() && cell->rank == 0 && cell->top == box)
				entry.rank = 0;		// a level that has to be there stays there
			if (box == BoxId::Qnh && oldQnh)
				entry.rank = std::min(entry.rank, 1);
			if (box == BoxId::Note && note > 0)
			{
				entry.rank = std::min(entry.rank, 1);
				entry.width = std::max(entry.width, std::min(92, static_cast<int>(note) * 6 + 8));
			}
		}
		if (!used)
			entry.rank = 9;
		entry.width = entry.width * metrics.percent / 100;
		fitting.push_back(entry);
	}

	// The button keeps its width as long as the rest can give way.
	const int width = area.right - area.left;
	int button = fitting.back().width, others = 0;
	for (;;)
	{
		others = 0;
		for (std::size_t i = 0; i + 1 < fitting.size(); ++i)
			others += fitting[i].width;
		if (others * kSqueeze / 100 + button <= width)
			break;
		const auto worst = std::max_element(fitting.begin(), fitting.end(), [](const Fitting& left, const Fitting& right) { return left.rank < right.rank; });
		if (worst->rank == 0)
		{
			button = button * width / (others + button);
			break;
		}
		fitting.erase(worst);
	}

	const int room = width - button;
	int spare = std::max(0, room - others), stretch = 0;
	for (const Fitting& entry : fitting)
		stretch += entry.panel->stretch;
	int x = area.left;
	for (std::size_t i = 0; i < fitting.size(); ++i)
	{
		const Panel& panel = *fitting[i].panel;
		const bool last = i + 1 == fitting.size();
		int right = last ? area.right : x + (others > room ? fitting[i].width * room / others : fitting[i].width);
		if (!last && panel.stretch > 0)
		{
			const int more = spare * panel.stretch / stretch;
			right += more;
			spare -= more;
			stretch -= panel.stretch;
		}
		if (i + 2 == fitting.size())
			right = area.right - button;
		const auto part = [&](int left, int top, int until, int bottom)
		{
			const int wide = right - x, high = area.bottom - area.top;
			return RECT{ x + wide * left / 100, area.top + high * top / 100, x + wide * until / 100, area.top + high * bottom / 100 };
		};
		for (const Slot& slot : panel.slots)
		{
			const BoxId box = all ? slot.box : BoxIn(slot, cells);
			const RECT place = part(slot.left, slot.top, slot.right, slot.bottom);
			if (box == BoxId::Enroute && place.right - place.left < 5 * metrics.text / 2)
				continue;		// the least important of what shares its panel
			if (box != BoxId::None && place.right > place.left)
				strip.boxes.push_back({ box, place, slot.place });
		}
		for (const Line& line : panel.lines)
		{
			RECT drawn = part(line.left, line.top, line.right, line.bottom);
			drawn.right = std::max(drawn.right, drawn.left + 1);
			drawn.bottom = std::max(drawn.bottom, drawn.top + 1);
			strip.lines.push_back(drawn);
		}
		if (i + (all ? 1 : 2) < fitting.size())
			strip.lines.push_back({ right - 1, area.top, right, area.bottom });
		x = right;
	}
}

} // namespace

const Metrics& MetricsOf(Size size, Look look)
{
	return (look == Look::Paper ? kPaperMetrics : look == Look::Jersey ? kJerseyMetrics : kMetrics)[static_cast<int>(size)];
}

RECT InnerOf(const RECT& strip, const Metrics& metrics)
{
	RECT inner = strip;
	InflateRect(&inner, -metrics.side, -metrics.holder);
	return inner;
}

const BayArea* Scene::BayAt(POINT point) const
{
	for (const BayArea& bay : bays)
		if (PtInRect(&bay.area, point))
			return &bay;
	return nullptr;
}

const BayArea* Scene::FindBay(BayId id) const
{
	for (const BayArea& bay : bays)
		if (bay.bay->id == id)
			return &bay;
	return nullptr;
}

const StripArea* Scene::StripAt(POINT point) const
{
	const BayArea* const bay = BayAt(point);
	if (bay == nullptr || !PtInRect(&bay->body, point))
		return nullptr;
	for (const StripArea& strip : bay->strips)
		if (PtInRect(&strip.area, point))
			return &strip;
	return nullptr;
}

const StripArea* Scene::Find(const std::string& id) const
{
	for (const BayArea& bay : bays)
		for (const StripArea& strip : bay.strips)
			if (strip.id == id)
				return &strip;
	return nullptr;
}

BoxId BoxAt(const StripArea& strip, POINT point)
{
	for (const BoxArea& box : strip.boxes)
		if (PtInRect(&box.area, point))
			return box.id;
	return BoxId::None;
}

std::vector<int> Share(int total, const std::vector<int>& weights, const std::vector<int>& needs)
{
	const std::size_t count = weights.size();
	std::vector<int> sizes(count, 0);
	std::vector<bool> fixed(count, false);
	int wanted = 0;
	for (const int need : needs)
		wanted += need;
	const bool enough = wanted <= total;

	// With enough room those that need more than their share are served first, and otherwise
	// those that need less. What remains is shared again, until it comes out even.
	int left = total;
	for (bool again = true; again;)
	{
		again = false;
		int weight = 0;
		for (std::size_t i = 0; i < count; ++i)
			if (!fixed[i])
				weight += weights[i];
		const int pool = left;
		for (std::size_t i = 0; i < count; ++i)
		{
			if (fixed[i])
				continue;
			sizes[i] = weight > 0 ? static_cast<int>(static_cast<long long>(pool) * weights[i] / weight) : 0;
			if (enough ? needs[i] > sizes[i] : needs[i] < sizes[i])
			{
				sizes[i] = needs[i];
				fixed[i] = true;
				left -= needs[i];
				again = true;
			}
		}
	}

	// Rounding leaves a few pixels, which go to the last that can use them.
	int used = 0;
	for (const int size : sizes)
		used += size;
	for (std::size_t i = count; i-- > 0;)
	{
		if (weights[i] > 0)
		{
			sizes[i] += total - used;
			break;
		}
	}
	return sizes;
}

bool IsMerged(Position position, int width, Size size, int columns)
{
	return IsCombined(position) && (columns == 1 || (columns == 0 && width < 2 * MetricsOf(size).column));
}

// Which bays go into which column, from the top. A low and wide window, such as one along the
// bottom of the radar, has room beside each other for what is above each other otherwise.
static std::vector<std::vector<const Bay*>> Columns(const Desk& desk, Position position, int width, int height, int least, int chosen)
{
	const int room = std::max(1, width / least);
	const std::vector<const Bay*> bays = desk.Shown(position);
	const int limit = ColumnsOf(position);
	const bool whole = bays.size() == BaysOf(position).size();	// without the bays for radar three are enough
	const int count = chosen > 0 ? std::min(chosen, limit) : std::min(whole ? limit : 3, room);
	std::vector<std::vector<const Bay*>> columns(count);
	if (count == 1 && IsCombined(position))
	{
		for (const Bay& bay : MergedBaysOf(position))
			columns.front().push_back(&bay);
		return columns;
	}
	for (const Bay* const bay : bays)
	{
		// With two columns the middle one, where most happens, keeps a side to itself. On a
		// combined board one is for the airport and the other for the air, or without radar one
		// for Ground and the other for Tower.
		const int half = position == Position::TowerGround ? std::min(bay->column, 1) : IsCombined(position) ? bay->column / 2 : bay->column == 1 ? 1 : 0;
		columns[count == 1 ? 0 : count == 2 ? half : std::min(bay->column, count - 1)].push_back(bay);
	}
	while (chosen == 0 && height * 3 < width && static_cast<int>(columns.size()) < room)
	{
		const auto most = std::max_element(columns.begin(), columns.end(), [](const auto& left, const auto& right) { return left.size() < right.size(); });
		if (most->size() < 2)
			break;
		const std::size_t half = (most->size() + 1) / 2;
		const std::vector<const Bay*> rest(most->begin() + half, most->end());
		most->resize(half);
		columns.insert(most + 1, rest);
	}
	return columns;
}

// At Jersey the runway of Tower has no strips for the runways themselves, and so that of Tower and Ground.
static bool HasGroups(Position position, const Bay& bay, Look look)
{
	return bay.grouping != Grouping::None && !(look == Look::Jersey && position == Position::TowerGround && bay.grouping == Grouping::Runway);
}

Scene Arrange(const Desk& desk, Position position, const RECT& area, Size size,
	const std::map<BayId, int>& scroll, const std::set<BayId>& folded, int chosen, Look look)
{
	Scene scene;
	const Metrics& metrics = MetricsOf(size, look);
	const bool jersey = look == Look::Jersey;
	const int rail = jersey ? metrics.text * 3 / 4 : 0;
	const int width = area.right - area.left;
	const int height = area.bottom - area.top;
	if (width <= 0 || height <= 0)
		return scene;
	const std::vector<std::vector<const Bay*>> columns = Columns(desk, position, width, height, metrics.column, chosen);
	scene.columns = static_cast<int>(columns.size());
	const int pitch = metrics.strip + metrics.gap;

	for (int column = 0; column < scene.columns; ++column)
	{
		std::vector<BayArea> bays;
		std::vector<int> weights, needs;
		for (const Bay* const home : columns[column])
		{
			const Bay& bay = *home;
			BayArea entry;
			entry.bay = &bay;
			entry.folded = folded.count(bay.id) != 0;
			entry.content = static_cast<int>(desk.StripsIn(position, bay).size()) * pitch
				+ (HasGroups(position, bay, look) ? static_cast<int>(desk.Groups(position, bay.id).size()) * (metrics.group + metrics.gap) : 0);
			const int least = scene.columns == 1 ? 0 : metrics.strip / 2;
			needs.push_back(metrics.header + kDivider + (entry.folded ? 0 : std::max(least, entry.content + (entry.content > 0 ? 2 * kMargin : 0))));
			weights.push_back(entry.folded ? 0 : bay.weight);
			bays.push_back(entry);
		}

		// Of a folded bay the title is always there, or it could not be unfolded.
		std::vector<int> titles(bays.size(), 0);
		int room = height;
		for (std::size_t i = 0; i < bays.size(); ++i)
			if (bays[i].folded)
			{
				titles[i] = std::min(needs[i], room);
				room -= titles[i];
				needs[i] = 0;
			}

		// Whatever is short of room, the runways are not.
		int need = 0;
		for (const int each : needs)
			need += each;
		for (std::size_t i = 0; i < bays.size(); ++i)
			if (need > room && bays[i].bay->id == BayId::Runway)
				weights[i] *= 10;

		// The strips of a sector have the most on them.
		const auto edge = [&](int at)
		{
			const bool wide = position == Position::Area && scene.columns == 3 && at > 0 && at < 3;
			return area.left + (wide ? width * (at == 1 ? 28 : 71) / 100 : width * at / scene.columns);
		};
		const int left = edge(column);
		const int right = edge(column + 1) - (column + 1 < scene.columns ? kDivider : 0);
		std::vector<int> heights = Share(room, weights, needs);
		for (std::size_t i = 0; i < bays.size(); ++i)
			heights[i] += titles[i];
		int y = area.top;
		for (std::size_t i = 0; i < bays.size(); ++i)
		{
			BayArea& entry = bays[i];
			const Bay& bay = *entry.bay;
			entry.area = { left, y, right, y + heights[i] };
			entry.header = { left, y, right, std::min<LONG>(y + metrics.header, entry.area.bottom) };
			entry.body = { left, entry.header.bottom, right, std::max<LONG>(entry.header.bottom, entry.area.bottom - kDivider) };
			y += heights[i];
			if (entry.folded)
			{
				scene.bays.push_back(entry);
				continue;
			}
			if (jersey)
			{
				// The buttons are at the end of the title, and a narrow one has no room for the longer.
				entry.rail = { left, entry.body.top, left + rail, entry.body.bottom };
				const unsigned style = StyleOf(bay);
				const int button = metrics.header - 4;
				int end = right - metrics.header;
				if ((style & kPlans) != 0 && right - left > 14 * metrics.header)
				{
					entry.plan = { end - 5 * button / 2, y - heights[i] + 2, end, y - heights[i] + 2 + button };
					end = entry.plan.left - 4;
				}
				if ((style & kSorts) != 0 && right - left > 11 * metrics.header)
					entry.sort = { end - button, y - heights[i] + 2, end, y - heights[i] + 2 + button };
			}

			const int inside = entry.body.bottom - entry.body.top - 2 * kMargin;
			const auto wanted = scroll.find(bay.id);
			entry.scroll = wanted == scroll.end() ? 0 : std::max(0, std::min(wanted->second, entry.content - inside));

			// Works from the front to the back, whichever end the front is at.
			int along = kMargin - entry.scroll;
			const auto next = [&](int tall)
			{
				RECT box = { left + (jersey ? rail + 1 : kMargin), 0, right - (jersey ? 1 : kMargin), 0 };
				if (bay.fromBottom)
				{
					box.bottom = entry.body.bottom - along;
					box.top = box.bottom - tall;
				}
				else
				{
					box.top = entry.body.top + along;
					box.bottom = box.top + tall;
				}
				along += tall + metrics.gap;
				return box;
			};
			const auto add = [&](const std::string& id)
			{
				const Strip& strip = *desk.FindStrip(position, id);
				StripArea placed;
				placed.id = id;
				placed.area = next(metrics.strip);
				if (strip.cocked)
					placed.area.left += kCocked;
				const Flight* const flight = desk.Find(id);
				if (!strip.info && flight != nullptr)
				{
					const RECT inner = InnerOf(placed.area, metrics);
					const Position role = desk.RoleIn(position, strip.bay);
					const Kind kind = desk.KindOf(position, *flight);
					const Marks& marks = desk.MarksOf(id);
					const bool oldQnh = desk.HasOldQnh(position, *flight);
					if (look == Look::Paper && metrics.twoLines)
						FillForm(placed, inner, FormOf(role, kind), CellsOf(role, kind), metrics, marks.note.size(), oldQnh, false);
					else if (jersey && metrics.twoLines)
						FillForm(placed, inner, JerseyFormOf(role, strip.bay, kind, marks.flown), CellsOf(role, kind), metrics, marks.note.size(), oldQnh, true);
					else
						placed.boxes = BoxesIn(inner, look == Look::Digital && desk.HasReleaseBox(position, id) ? WithRelease(CellsOf(role, kind)) : CellsOf(role, kind), metrics, marks.note.size(), !marks.service.empty() || oldQnh);
				}
				entry.strips.push_back(placed);
			};

			const std::vector<std::string> strips = desk.StripsIn(position, bay);
			if (!HasGroups(position, bay, look))
				for (const std::string& id : strips)
					add(id);
			else
			{
				for (const std::string& group : desk.Groups(position, bay.id))
				{
					entry.groups.push_back({ group, next(metrics.group) });
					for (const std::string& id : strips)
						if (desk.GroupOf(position, bay.id, id) == group)
							add(id);
				}
			}
			scene.bays.push_back(entry);
		}
	}
	return scene;
}

// Within a merged bay the strips around the point say which part of it is meant. Where they leave
// a choice the strip stays what it is, and in the empty space behind all of them as well. So an
// aircraft only gets another state when its strip is put among those that have it.
static void AimWithin(Target& target, const BayArea& area, const Desk& desk, Position position, POINT point, const std::string& dragged)
{
	const Bay& bay = *area.bay;
	const auto partOf = [&](BayId id) { return static_cast<int>(std::find(bay.parts.begin(), bay.parts.end(), id) - bay.parts.begin()); };
	const auto partOfStrip = [&](const StripArea& strip) { return partOf(desk.FindStrip(position, strip.id)->bay); };
	const Strip* const strip = desk.FindStrip(position, dragged);
	int part = partOf(desk.PartFor(position, bay, dragged));
	const auto choose = [&]
	{
		target.bay = bay.parts[part];
		if (strip != nullptr && !strip->info && strip->bay != target.bay)
			target.into = FindBay(position, target.bay)->title;
	};
	if (area.folded)
	{
		choose();
		return;
	}

	std::vector<const StripArea*> others;
	for (const StripArea& each : area.strips)
		if (each.id != dragged)
			others.push_back(&each);
	const auto next = std::find_if(others.begin(), others.end(), [&](const StripArea* each)
	{
		const int middle = (each->area.top + each->area.bottom) / 2;
		return bay.fromBottom ? point.y > middle : point.y < middle;
	});
	bool among = next != others.end();
	if (!among && !others.empty())
	{
		const RECT& last = others.back()->area;
		among = (bay.fromBottom ? last.top - point.y : point.y - last.bottom) < (last.bottom - last.top) / 2;
	}
	if (strip != nullptr && strip->info && next != others.begin())
		part = partOfStrip(**(next - 1));	// it has no state, so it goes right there
	else if (among)
	{
		const int front = next == others.begin() ? 0 : partOfStrip(**(next - 1));
		const int back = next == others.end() ? static_cast<int>(bay.parts.size()) - 1 : partOfStrip(**next);
		part = std::max(front, std::min(part, back));
	}
	choose();
	if (among && next != others.end() && partOfStrip(**next) == part)
		target.before = (*next)->id;

	// The line is where the strip will be, which is not always where the point is.
	int at = bay.fromBottom ? area.body.bottom - kMargin : area.body.top + kMargin;
	for (const StripArea* const each : others)
	{
		if (each->id == target.before || partOfStrip(*each) > part)
			break;
		at = bay.fromBottom ? each->area.top - 1 : each->area.bottom + 1;
	}
	target.mark = { area.body.left + kMargin, at, area.body.right - kMargin, at };
}

Target TargetAt(const Scene& scene, const Desk& desk, Position position, POINT point, const std::string& dragged)
{
	Target target;
	const BayArea* const bay = scene.BayAt(point);
	if (bay == nullptr)
		return target;
	target.valid = true;
	target.bay = bay->bay->id;
	const bool merged = !bay->bay->parts.empty();
	if (merged)
		AimWithin(target, *bay, desk, position, point, dragged);
	if (bay->folded)
	{
		target.mark = bay->header;
		return target;
	}

	RECT edge = { bay->body.left + kMargin, bay->body.top + kMargin, bay->body.right - kMargin, bay->body.top + kMargin };
	if (merged)
		edge = target.mark;
	else if (bay->bay->fromBottom)
		edge.top = edge.bottom = bay->body.bottom - kMargin;
	for (const GroupArea& group : bay->groups)
	{
		if (&group != &bay->groups.front() && group.area.top > point.y)
			break;
		target.group = group.name;
		edge.top = edge.bottom = group.area.bottom + 1;
	}

	for (const StripArea& strip : bay->strips)
	{
		if (merged || strip.id == dragged || (!bay->groups.empty() && desk.GroupOf(position, target.bay, strip.id) != target.group))
			continue;
		const int middle = (strip.area.top + strip.area.bottom) / 2;
		if (bay->bay->fromBottom ? point.y > middle : point.y < middle)
		{
			target.before = strip.id;
			edge.top = edge.bottom = bay->bay->fromBottom ? strip.area.bottom + 1 : strip.area.top - 1;
			break;
		}
		edge.top = edge.bottom = bay->bay->fromBottom ? strip.area.top - 1 : strip.area.bottom + 1;
	}
	target.mark = edge;
	InflateRect(&target.mark, 0, 2);
	target.mark.top = std::max(target.mark.top, bay->body.top);
	target.mark.bottom = std::min(target.mark.bottom, bay->body.bottom);
	return target;
}

} // namespace ESFlightStripBay
