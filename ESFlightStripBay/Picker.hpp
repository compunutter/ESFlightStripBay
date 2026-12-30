#pragma once

#include "Painter.hpp"

#include <functional>
#include <string>
#include <vector>

namespace ESFlightStripBay
{

struct Choice
{
	enum class Style { Normal, Accent, Heading, Tick };	// Tick has a box that shows if it is on

	std::string text;
	std::string value;
	Style style = Style::Normal;
	bool on = false;	// the current one
};

struct PickerContent
{
	std::string title;
	bool typed = false;		// takes text from the keyboard as well
	bool filter = false;	// and the text finds a choice
	bool keys = false;		// shows letters to press, for screens without a keyboard
	std::string text;		// to begin with
	std::string label;		// what to type
	int columns = 4;
	std::vector<Choice> choices;
};

// A popup with buttons, used for values, menus and lists. There is no list or edit control in
// it, because those are too small for fingers.
class Picker
{
public:
	typedef std::function<void(const std::string& value)> Chosen;

	explicit Picker(Painter& painter);
	~Picker();
	Picker(const Picker&) = delete;
	Picker& operator=(const Picker&) = delete;

	// Next to a point on the screen. What has been chosen comes after the popup has gone, so
	// it is fine to open the next one from there.
	void Open(HWND owner, POINT at, Size size, Look look, const PickerContent& content, const Chosen& chosen);
	void Close();
	bool IsOpen() const { return m_Window != nullptr; }
	HWND Window() const { return m_Window; }

	// The button with this value as it is shown now, for the tests.
	bool Find(const std::string& value, RECT& area) const;
	const PickerContent& Content() const { return m_Content; }
	const std::string& Typed() const { return m_Text; }

private:
	struct Button
	{
		Choice choice;
		RECT area;
	};

	static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
	static LRESULT CALLBACK KeyHook(int code, WPARAM wParam, LPARAM lParam);
	LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);
	void Lay();
	void Paint(HDC dc);
	void Press(POINT point);
	void Type(const std::string& text);
	void Choose(const std::string& value);
	void Submit();
	const Button* ButtonAt(POINT point) const;

	Painter& m_Painter;
	HWND m_Window = nullptr;
	HWND m_Before = nullptr;	// had the keyboard
	HHOOK m_Hook = nullptr;
	Size m_Size = Size::Medium;
	Look m_Look = Look::Digital;
	PickerContent m_Content;
	Chosen m_Chosen;
	std::string m_Text;
	bool m_Fresh = false;		// the text is what was there, and typing replaces it
	std::vector<Button> m_Buttons;
	int m_Width = 0, m_Height = 0;
	int m_Row = 0;				// height of a button
	int m_Most = 0;				// height that fits on the screen
	int m_Scroll = 0, m_Longest = 0;
	POINT m_Hover = { -1, -1 };
};

HINSTANCE ModuleHandle();

} // namespace ESFlightStripBay
