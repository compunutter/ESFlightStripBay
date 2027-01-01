#pragma once

#include <memory>
#include <string>

namespace ESFlightStripBay
{

struct ApiCall
{
	int ticket = 0;			// comes back with the answer
	std::string method;
	std::string path;		// behind ".../api"
	std::string body;		// JSON, or nothing
	bool keyed = true;		// needs the key of the user
};

const int kNotReached = 0;	// instead of a status
const int kNoKey = -1;

struct ApiAnswer
{
	int ticket = 0;
	int status = kNotReached;
	std::string body;
};

// Talks to the server of the UK Controller Plugin, each time on a thread of its own so that EuroScope
// never waits for it. The address and the key of the user are those in the settings of that plugin.
// They are read for each call, and the key goes nowhere but to that server.
class ApiLink
{
public:
	ApiLink();
	void Send(const ApiCall& call);
	bool Receive(ApiAnswer& answer);	// true for each one that there is

private:
	struct Shared;
	std::shared_ptr<Shared> m_Shared;
};

} // namespace ESFlightStripBay
