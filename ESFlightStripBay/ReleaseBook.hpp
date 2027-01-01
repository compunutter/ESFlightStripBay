#pragma once

#include "ApiLink.hpp"
#include "Desk.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace ESFlightStripBay
{

class Json;

// A controller as EuroScope knows it.
struct Station
{
	std::string callsign;
	double frequency = 0;
};

struct ReleaseRequest
{
	enum class State { Asked, Acknowledged, Approved, Rejected };

	int id = 0;
	std::string callsign;
	int from = 0, to = 0;		// positions, by the numbers that the server has for them
	State state = State::Asked;
	long long ends = 0;			// the request, if nobody answers. Times are in seconds since 1970
	long long validFrom = 0, validUntil = 0;	// 0 is without an end
	long long decided = 0;
	std::string remarks;
};

// The departure releases of the UK Controller Plugin, as its server has them. It asks the server
// what is new every ten seconds, as that plugin does, and passes on what the user decides. What was
// requested before it began to listen is not known, because the server only tells what happens.
class ReleaseBook
{
public:
	typedef std::function<void(const ApiCall&)> Sender;

	explicit ReleaseBook(const Sender& sender) : m_Send(sender) {}

	// Every second. Without a user who wants to know, or a login, it forgets everything and asks nothing.
	void Update(bool wanted, const Station& myself, const std::vector<Station>& others, long long now);
	void Receive(const ApiAnswer& answer);

	std::vector<ReleaseRequest> Of(const std::string& callsign) const;
	std::map<std::string, Released> States() const;
	std::vector<Station> Targets(const std::string& callsign) const;	// whom a release can be requested from now
	std::string NameOf(int position) const;		// the login there, or that of the position
	bool IsMine(int position) const { return position != 0 && position == m_Mine; }
	bool HasEnded(const ReleaseRequest& request) const { return request.state == ReleaseRequest::State::Approved && request.validUntil != 0 && request.validUntil < m_Now; }
	bool IsLater(const ReleaseRequest& request) const { return request.state == ReleaseRequest::State::Approved && request.validFrom > m_Now; }
	std::string Problem() const;				// why it does not work, in a few words, or nothing
	std::vector<std::string> TakeNews();		// to tell the user

	void Request(const std::string& callsign, const std::string& target);
	void Cancel(int id);
	void Acknowledge(int id);
	void Reject(int id, const std::string& remarks);
	void Approve(int id, int delay, int seconds, const std::string& remarks);	// both in seconds, and 0 is without an end

	static long long TimeIn(const std::string& text);	// "2026-12-29 20:05:00", or 0
	static std::string TimeText(long long time);		// the same the other way round
	static std::string Shortly(long long time);			// "2005Z"

private:
	enum class Kind { Positions, Sync, Events, Request, Cancel, Acknowledge, Reject, Approve };

	struct Position
	{
		std::string callsign;
		double frequency = 0;
		bool requests = false, receives = false;
	};

	struct Pending
	{
		Kind kind = Kind::Positions;
		ReleaseRequest request;		// as it will be when the server agrees
	};

	void Forget();
	void Ask(Kind kind, const char* method, const std::string& path, const std::string& body = std::string(), const ReleaseRequest& request = ReleaseRequest());
	bool IsAsking(Kind kind) const;
	void Listen(const ApiAnswer& answer, Kind kind);
	void Heard(const std::string& event, const Json& data);
	void Put(const ReleaseRequest& request);
	void Expire();
	int PositionOf(const Station& station) const;
	ReleaseRequest* Find(int id);

	Sender m_Send;
	std::map<int, Position> m_Positions;
	std::map<int, ReleaseRequest> m_Requests;
	std::map<int, Pending> m_Pending;
	std::vector<Station> m_Others;
	std::vector<std::string> m_News;
	Station m_Myself;
	long long m_Now = 0, m_NextPositions = 0, m_NextEvents = 0;
	int m_Mine = 0;
	int m_LastEvent = -1;		// until the server has said where it is
	int m_Ticket = 0;
	int m_Failures = 0;			// in a row
	int m_Status = 200;			// of the last time it listened
	bool m_Told = false;		// that it does not work
};

} // namespace ESFlightStripBay
