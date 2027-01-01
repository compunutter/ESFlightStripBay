#pragma once

#include <string>
#include <utility>
#include <vector>

namespace ESFlightStripBay
{

// A value that was read from JSON. What is missing or of another kind reads as nothing.
class Json
{
public:
	enum class Type { Null, Bool, Number, Text, List, Object };

	static bool Parse(const std::string& text, Json& value);
	static std::string Quote(const std::string& text);	// for writing, in ASCII

	Type Kind() const { return m_Type; }
	const Json& operator[](const char* name) const;
	const std::vector<Json>& Items() const { return m_Items; }
	const std::string& Text() const { return m_Text; }		// in UTF-8
	double Number() const { return m_Number; }
	int Integer() const;
	bool IsTrue() const { return (m_Type == Type::Bool || m_Type == Type::Number) && m_Number != 0; }

private:
	class Reader;

	Type m_Type = Type::Null;
	double m_Number = 0;
	std::string m_Text;
	std::vector<std::string> m_Names;	// of an object, and the items are its values
	std::vector<Json> m_Items;
};

} // namespace ESFlightStripBay
