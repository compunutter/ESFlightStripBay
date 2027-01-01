#include "Json.hpp"

#include <cstdlib>
#include <cstring>

namespace ESFlightStripBay
{

class Json::Reader
{
public:
	explicit Reader(const std::string& text) : m_At(text.c_str()), m_End(m_At + text.size()) {}

	bool Whole(Json& value)
	{
		if (!Value(value, 0))
			return false;
		Space();
		return m_At == m_End;
	}

private:
	void Space()
	{
		while (m_At != m_End && (*m_At == ' ' || *m_At == '\t' || *m_At == '\r' || *m_At == '\n'))
			++m_At;
	}

	bool Skip(char c)
	{
		Space();
		if (m_At == m_End || *m_At != c)
			return false;
		++m_At;
		return true;
	}

	bool Word(const char* word)
	{
		const std::size_t length = std::strlen(word);
		if (static_cast<std::size_t>(m_End - m_At) < length || std::strncmp(m_At, word, length) != 0)
			return false;
		m_At += length;
		return true;
	}

	bool Value(Json& value, int depth)
	{
		if (depth > 32)
			return false;
		Space();
		if (m_At == m_End)
			return false;
		switch (*m_At)
		{
		case '{':
		case '[':
		{
			const bool object = *m_At++ == '{';
			const char close = object ? '}' : ']';
			value.m_Type = object ? Type::Object : Type::List;
			if (Skip(close))
				return true;
			do
			{
				if (object)
				{
					std::string name;
					Space();
					if (!String(name) || !Skip(':'))
						return false;
					value.m_Names.push_back(name);
				}
				value.m_Items.emplace_back();
				if (!Value(value.m_Items.back(), depth + 1))
					return false;
			} while (Skip(','));
			return Skip(close);
		}
		case '"':
			value.m_Type = Type::Text;
			return String(value.m_Text);
		case 't':
		case 'f':
			value.m_Type = Type::Bool;
			value.m_Number = *m_At == 't' ? 1 : 0;
			return Word(*m_At == 't' ? "true" : "false");
		case 'n':
			return Word("null");
		default:
		{
			if (*m_At != '-' && (*m_At < '0' || *m_At > '9'))
				return false;
			char* end = nullptr;
			value.m_Type = Type::Number;
			value.m_Number = std::strtod(m_At, &end);
			if (end == m_At || end > m_End)
				return false;
			m_At = end;
			return true;
		}
		}
	}

	bool Hex(unsigned& code)
	{
		code = 0;
		for (int i = 0; i < 4; ++i, ++m_At)
		{
			if (m_At == m_End)
				return false;
			const char c = *m_At;
			const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
			if (digit < 0)
				return false;
			code = code * 16 + static_cast<unsigned>(digit);
		}
		return true;
	}

	static void Append(std::string& text, unsigned code)
	{
		if (code < 0x80)
			text += static_cast<char>(code);
		else if (code < 0x800)
		{
			text += static_cast<char>(0xC0 | (code >> 6));
			text += static_cast<char>(0x80 | (code & 0x3F));
		}
		else if (code < 0x10000)
		{
			text += static_cast<char>(0xE0 | (code >> 12));
			text += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
			text += static_cast<char>(0x80 | (code & 0x3F));
		}
		else
		{
			text += static_cast<char>(0xF0 | (code >> 18));
			text += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
			text += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
			text += static_cast<char>(0x80 | (code & 0x3F));
		}
	}

	bool String(std::string& text)
	{
		if (m_At == m_End || *m_At != '"')
			return false;
		for (++m_At; m_At != m_End; )
		{
			const char c = *m_At++;
			if (c == '"')
				return true;
			if (c != '\\')
			{
				text += c;
				continue;
			}
			if (m_At == m_End)
				return false;
			switch (const char escaped = *m_At++)
			{
			case 'n': text += '\n'; break;
			case 't': text += '\t'; break;
			case 'r': text += '\r'; break;
			case 'b': text += '\b'; break;
			case 'f': text += '\f'; break;
			case '"':
			case '\\':
			case '/': text += escaped; break;
			case 'u':
			{
				unsigned code = 0, second = 0;
				if (!Hex(code))
					return false;
				if (code >= 0xD800 && code < 0xDC00)
				{
					if (!Word("\\u") || !Hex(second) || second < 0xDC00 || second > 0xDFFF)
						return false;
					code = 0x10000 + ((code - 0xD800) << 10) + (second - 0xDC00);
				}
				Append(text, code);
				break;
			}
			default: return false;
			}
		}
		return false;
	}

	const char* m_At;
	const char* m_End;
};

bool Json::Parse(const std::string& text, Json& value)
{
	value = Json();
	if (Reader(text).Whole(value))
		return true;
	value = Json();
	return false;
}

std::string Json::Quote(const std::string& text)
{
	std::string quoted = "\"";
	for (const char c : text)
	{
		if (c == '"' || c == '\\')
			quoted += '\\';
		quoted += c >= ' ' && c < 127 ? c : static_cast<unsigned char>(c) < ' ' ? ' ' : '?';
	}
	return quoted + "\"";
}

const Json& Json::operator[](const char* name) const
{
	static const Json nothing;
	for (std::size_t i = 0; i < m_Names.size(); ++i)
		if (m_Names[i] == name)
			return m_Items[i];
	return nothing;
}

int Json::Integer() const
{
	return m_Type == Type::Number && m_Number > -2147483648.0 && m_Number < 2147483647.0 ? static_cast<int>(m_Number) : 0;
}

} // namespace ESFlightStripBay
