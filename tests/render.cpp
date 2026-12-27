// Draws every position in both looks and several sizes, to be looked at: render.exe [folder]

#include "sample.hpp"
#include "../ESFlightStripBay/Painter.hpp"

#include <cstdio>
#include <objidl.h>
namespace Gdiplus
{
using std::max;
using std::min;
}
#include <gdiplus.h>

using namespace ESFlightStripBay;

namespace
{

bool SavePng(HBITMAP bitmap, const std::string& path)
{
	const CLSID png = { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
	Gdiplus::Bitmap image(bitmap, nullptr);
	return image.Save(std::wstring(path.begin(), path.end()).c_str(), &png, nullptr) == Gdiplus::Ok;
}

void Picture(Painter& painter, const Desk& desk, const std::string& path, int width, int height, Position position, Size size, bool paper,
	const std::string& selected = std::string(), bool collapsed = false, const std::string& dragged = std::string(), POINT drop = { 0, 0 }, int columns = 0)
{
	View view;
	view.desk = &desk;
	view.position = position;
	view.size = size;
	view.paper = paper;
	view.selected = selected;
	FrameState state;
	state.position = position;
	state.size = size;
	state.collapsed = collapsed;
	state.qnh = "Q1013";
	const RECT client = { 0, 0, width, collapsed ? BarHeight(size) : height };
	view.frame = Surround(desk, client, state);
	if (!collapsed)
		view.scene = Arrange(desk, position, view.frame.content, size, {}, {}, columns, paper);
	if (!dragged.empty())
	{
		const StripArea* const strip = view.scene.Find(dragged);
		view.dragged = dragged;
		view.offset = { drop.x - strip->area.left - 30, drop.y - strip->area.top - 20 };
		view.target = TargetAt(view.scene, desk, position, drop, dragged);
	}

	const HDC screen = GetDC(nullptr);
	const HDC dc = CreateCompatibleDC(screen);
	const HBITMAP bitmap = CreateCompatibleBitmap(screen, client.right, client.bottom);
	const HGDIOBJ old = SelectObject(dc, bitmap);
	painter.Paint(dc, client, view);
	SelectObject(dc, old);
	std::printf("%s %s\n", SavePng(bitmap, path) ? "ok    " : "FAILED", path.c_str());
	DeleteObject(bitmap);
	DeleteDC(dc);
	ReleaseDC(nullptr, screen);
}

} // namespace

int main(int argc, char** argv)
{
	const std::string folder = argc > 1 ? argv[1] : ".";
	Painter painter;
	NoControls controls;
	Desk desk(controls), sector(controls);
	Sample::Fill(desk);
	Sample::FillSector(sector);
	const char* const names[] = { "ground", "tower", "approach", "area", "all", "tower-ground", "tower-ground-approach" };
	for (int i = 0; i < kPositions; ++i)
	{
		const Position position = static_cast<Position>(i);
		const Desk& used = position == Position::Area ? sector : desk;
		const std::string name = folder + "\\" + names[i];
		const std::string selected = position == Position::Area ? "RYR40XC" : position == Position::Approach ? "SHT4C" : "VIR75Y";
		Picture(painter, used, name + "-electronic.png", 1200, 640, position, Size::Medium, false, selected);
		Picture(painter, used, name + "-paper.png", 1200, 640, position, Size::Medium, true, selected);
		Picture(painter, used, name + "-paper-narrow.png", 340, 900, position, Size::Small, true, selected);
		Picture(painter, used, name + "-paper-touch.png", 1920, 1040, position, Size::Large, true, selected);
		Picture(painter, used, name + "-narrow.png", 340, 900, position, Size::Small, false, selected);
		Picture(painter, used, name + "-touch.png", 1920, 1040, position, Size::Large, false, selected);
		Picture(painter, used, name + "-collapsed.png", 560, 0, position, Size::Medium, false, selected, true);
	}
	Picture(painter, desk, folder + "\\all-wide.png", 1600, 900, Position::All, Size::Medium, false, "SHT4C");
	Picture(painter, desk, folder + "\\tower-ground-approach-wide.png", 1600, 900, Position::TowerGroundApproach, Size::Medium, false, "SHT4C");
	Picture(painter, desk, folder + "\\tower-one-column.png", 900, 900, Position::Tower, Size::Medium, false, "VIR75Y", false, "", { 0, 0 }, 1);
	Picture(painter, desk, folder + "\\tower-ground-one-column.png", 700, 900, Position::TowerGround, Size::Medium, false, "VIR75Y", false, "", { 0, 0 }, 1);
	Picture(painter, desk, folder + "\\tower-ground-approach-one-column.png", 700, 1290, Position::TowerGroundApproach, Size::Medium, false, "SHT4C", false, "", { 0, 0 }, 1);
	Picture(painter, desk, folder + "\\all-one-column.png", 700, 1290, Position::All, Size::Medium, false, "SHT4C", false, "", { 0, 0 }, 1);
	Picture(painter, desk, folder + "\\all-one-column-paper.png", 700, 1290, Position::All, Size::Medium, true, "SHT4C", false, "", { 0, 0 }, 1);
	Picture(painter, desk, folder + "\\tower-ground-approach-tight.png", 700, 900, Position::TowerGroundApproach, Size::Medium, false, "", false, "", { 0, 0 }, 4);
	Picture(painter, desk, folder + "\\all-docked-bottom.png", 1920, 360, Position::All, Size::Medium, false);
	desk.SetRadar(false);
	Picture(painter, desk, folder + "\\all-for-tower.png", 1200, 700, Position::All, Size::Medium, false);
	desk.SetRadar(true);
	Picture(painter, desk, folder + "\\tower-bottom.png", 2400, 260, Position::Tower, Size::Medium, false);
	Picture(painter, desk, folder + "\\tower-docked-bottom.png", 1600, 360, Position::Tower, Size::Medium, false);
	Picture(painter, desk, folder + "\\tower-dragging.png", 1200, 640, Position::Tower, Size::Medium, false, "", false, "KLM60N", { 460, 330 });
	Picture(painter, desk, folder + "\\merged-dragging.png", 700, 900, Position::TowerGround, Size::Medium, false, "", false, "SHT8L", { 120, 640 }, 1);
	return 0;
}
