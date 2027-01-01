#include "ReleaseBook.hpp"
#include "Json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ESFlightStripBay
{

namespace
{

// As the UK Controller Plugin has them.
const int kPollSeconds = 10;
const int kRequestSeconds = 300;
const int kShownAfterwards = 90;
const double kSameFrequency = 0.001;
const std::size_t kMostRemarks = 255;

std::string Facility(const std::string& callsign)
{
	const std::string facility = callsign.substr(0, callsign.find_first_of("_-"));
	return facility == "ESX" ? "ESSEX" : facility == "SOL" ? "SOLENT" : facility == "THA" || facility == "TMS" ? "THAMES" : facility;
}

std::string TypeOf(const std::string& callsign)
{
	const std::size_t at = callsign.find_last_of("_-");
	return at == std::string::npos ? callsign : callsign.substr(at + 1);
}

// EuroScope and the strips have no UTF-8.
std::string Plain(const std::string& text)
{
	std::string plain;
	for (const char c : text)
	{
		const unsigned char byte = static_cast<unsigned char>(c);
		if (byte >= 0x80 && byte < 0xC0)
			continue;	// belongs to the character before
		plain += byte >= 0xC0 || byte == 127 ? '?' : byte < ' ' ? ' ' : c;
	}
	return plain;
}

// Days since 1970, from Howard Hinnant's public "days_from_civil".
long long Days(int year, int month, int day)
{
	year -= month <= 2;
	const long long era = year / 400;
	const int ofEra = static_cast<int>(year - era * 400);
	const int ofYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
	return era * 146097 + ofEra * 365 + ofEra / 4 - ofEra / 100 + ofYear - 719468;
}

} // namespace

long long ReleaseBook::TimeIn(const std::string& text)
{
	const char shape[] = "0000-00-00 00:00:00";
	if (text.size() < sizeof(shape) - 1)
		return 0;
	int numbers[6] = {};
	int which = 0;
	for (std::size_t i = 0; i < sizeof(shape) - 1; ++i)
	{
		if (shape[i] != '0')
		{
			if (text[i] != shape[i])
				return 0;
			++which;
		}
		else if (text[i] < '0' || text[i] > '9')
			return 0;
		else
			numbers[which] = numbers[which] * 10 + (text[i] - '0');
	}
	if (numbers[0] < 1970 || numbers[1] < 1 || numbers[1] > 12 || numbers[2] < 1 || numbers[2] > 31)
		return 0;
	return Days(numbers[0], numbers[1], numbers[2]) * 86400 + numbers[3] * 3600 + numbers[4] * 60 + numbers[5];
}

std::string ReleaseBook::TimeText(long long time)
{
	long long days = time / 86400;
	const int rest = static_cast<int>(time % 86400);
	int year = 1970;
	while (Days(year + 1, 1, 1) <= days)
		++year;
	int month = 12;
	while (Days(year, month, 1) > days)
		--month;
	days -= Days(year, month, 1);
	char text[40];
	std::snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d", year, month, static_cast<int>(days) + 1, rest / 3600, rest / 60 % 60, rest % 60);
	return text;
}

std::string ReleaseBook::Shortly(long long time)
{
	const std::string text = TimeText(time);
	return text.substr(11, 2) + text.substr(14, 2) + "Z";
}

void ReleaseBook::Forget()
{
	// The positions are still the same.
	m_Requests.clear();
	for (auto entry = m_Pending.begin(); entry != m_Pending.end(); )
		entry = entry->second.kind == Kind::Positions ? std::next(entry) : m_Pending.erase(entry);
	m_Mine = 0;
	m_LastEvent = -1;
	m_NextEvents = m_NextPositions = 0;
	m_Failures = 0;
	m_Status = 200;
	m_Told = false;
}

void ReleaseBook::Update(bool wanted, const Station& myself, const std::vector<Station>& others, long long now)
{
	m_Now = now;
	if (!wanted || myself.callsign.empty() || myself.callsign != m_Myself.callsign)
		Forget();
	m_Myself = myself;
	m_Others = others;
	if (!wanted || myself.callsign.empty())
		return;
	Expire();

	if (m_Positions.empty())
	{
		if (!IsAsking(Kind::Positions) && now >= m_NextPositions)
			Ask(Kind::Positions, "GET", "/controller-positions-v2");
		return;
	}
	const int mine = PositionOf(myself);
	if (mine != m_Mine)
	{
		Forget();	// on another frequency it is another position
		m_Mine = mine;
	}
	if (m_Mine == 0 || now < m_NextEvents || IsAsking(Kind::Sync) || IsAsking(Kind::Events))
		return;
	if (m_LastEvent < 0)
		Ask(Kind::Sync, "GET", "/plugin-events/sync");
	else
		Ask(Kind::Events, "GET", "/plugin-events/recent?previous=" + std::to_string(m_LastEvent));
}

void ReleaseBook::Ask(Kind kind, const char* method, const std::string& path, const std::string& body, const ReleaseRequest& request)
{
	ApiCall call;
	call.ticket = ++m_Ticket;
	call.method = method;
	call.path = path;
	call.body = body;
	call.keyed = kind != Kind::Positions;
	Pending& pending = m_Pending[call.ticket];
	pending.kind = kind;
	pending.request = request;
	m_Send(call);
}

bool ReleaseBook::IsAsking(Kind kind) const
{
	return std::any_of(m_Pending.begin(), m_Pending.end(), [&](const std::pair<const int, Pending>& entry) { return entry.second.kind == kind; });
}

void ReleaseBook::Receive(const ApiAnswer& answer)
{
	const auto found = m_Pending.find(answer.ticket);
	if (found == m_Pending.end())
		return;		// from before the last login
	const Pending pending = found->second;
	m_Pending.erase(found);
	const bool good = answer.status >= 200 && answer.status < 300;

	switch (pending.kind)
	{
	case Kind::Positions:
	{
		Json list;
		if (good && Json::Parse(answer.body, list))
			for (const Json& each : list.Items())
				if (each["id"].Integer() > 0 && !each["callsign"].Text().empty())
				{
					Position& position = m_Positions[each["id"].Integer()];
					position.callsign = Plain(each["callsign"].Text());
					position.frequency = each["frequency"].Number();
					position.requests = each["requests_departure_releases"].IsTrue();
					position.receives = each["receives_departure_releases"].IsTrue();
				}
		if (m_Positions.empty())
		{
			m_NextPositions = m_Now + 60;
			m_Status = good ? kNotReached : answer.status;
		}
		else
			m_Status = 200;
		return;
	}
	case Kind::Sync:
	case Kind::Events:
		Listen(answer, pending.kind);
		return;
	case Kind::Request:
	{
		Json body;
		if (good && Json::Parse(answer.body, body) && body["id"].Integer() > 0)
		{
			ReleaseRequest request = pending.request;
			request.id = body["id"].Integer();
			Put(request);
			return;
		}
		break;
	}
	case Kind::Cancel:
		if (good)
		{
			m_Requests.erase(pending.request.id);
			return;
		}
		break;
	default:
		if (good)
		{
			if (ReleaseRequest* const request = Find(pending.request.id))
				*request = pending.request;
			return;
		}
		break;
	}

	const char* const what = pending.kind == Kind::Request ? "The request for a release of " : pending.kind == Kind::Cancel ? "Cancelling the request for " : "The answer for ";
	const char* const why = answer.status == kNoKey ? "the UK Controller Plugin has no key on this computer"
		: answer.status == 401 || (answer.status == 403 && pending.kind == Kind::Request) ? "the server did not accept the key of the UK Controller Plugin"
		: answer.status == 403 ? "the server says it is not yours"
		: answer.status == 404 ? "it no longer exists"
		: answer.status == 409 ? "it has already been answered"
		: answer.status == 422 ? pending.kind == Kind::Request ? "there may be one already, or that position takes none" : "the server did not take it"
		: "the server of the UK Controller Plugin could not be reached";
	m_News.push_back(what + pending.request.callsign + " did not work: " + why);
}

void ReleaseBook::Listen(const ApiAnswer& answer, Kind kind)
{
	Json body;
	bool good = answer.status == 200 && Json::Parse(answer.body, body);
	if (good && kind == Kind::Sync)
	{
		good = body["event_id"].Kind() == Json::Type::Number;
		if (good)
			m_LastEvent = body["event_id"].Integer();
	}
	else if (good)
	{
		good = body.Kind() == Json::Type::List;
		for (const Json& each : body.Items())
		{
			m_LastEvent = std::max(m_LastEvent, each["id"].Integer());
			Heard(each["event"]["event"].Text(), each["event"]["data"]);
		}
	}

	if (good)
	{
		if (m_Told)
			m_News.push_back("Departure releases work again");
		m_Told = false;
		m_Failures = 0;
		m_Status = 200;
		m_NextEvents = m_Now + kPollSeconds;
		return;
	}
	m_Status = answer.status == 200 ? kNotReached : answer.status;
	m_Failures = std::min(m_Failures + 1, 10);
	m_NextEvents = m_Now + std::min(kPollSeconds << std::min(m_Failures, 4), 120);
	if (m_Failures == 3 && !m_Told)
	{
		m_Told = true;
		m_News.push_back("Departure releases do not work at the moment: " + Problem());
	}
}

void ReleaseBook::Heard(const std::string& event, const Json& data)
{
	const int id = data["id"].Integer();
	if (event == "departure_release.requested")
	{
		ReleaseRequest request;
		request.id = id;
		request.callsign = Plain(data["callsign"].Text());
		request.from = data["requesting_controller"].Integer();
		request.to = data["target_controller"].Integer();
		request.ends = TimeIn(data["expires_at"].Text());
		if (id <= 0 || request.callsign.empty() || request.ends == 0 || Find(id) != nullptr)
			return;
		Put(request);
		if (IsMine(request.to))
			m_News.push_back(NameOf(request.from) + " requests a release of " + request.callsign);
		return;
	}
	ReleaseRequest* const request = Find(id);
	if (request == nullptr)
		return;
	const std::string who = NameOf(request->to);
	const auto reason = [&] { return request->remarks.empty() ? std::string() : ": " + request->remarks; };
	if (event == "departure_release.approved")
	{
		request->state = ReleaseRequest::State::Approved;
		request->validFrom = TimeIn(data["released_at"].Text());
		request->validUntil = TimeIn(data["expires_at"].Text());
		request->remarks = Plain(data["remarks"].Text());
		request->decided = m_Now;
		if (IsMine(request->from))
			m_News.push_back(who + " released " + request->callsign + (IsLater(*request) ? " from " + Shortly(request->validFrom) : "")
				+ (request->validUntil == 0 ? "" : " until " + Shortly(request->validUntil)) + reason());
	}
	else if (event == "departure_release.rejected")
	{
		request->state = ReleaseRequest::State::Rejected;
		request->remarks = Plain(data["remarks"].Text());
		request->decided = m_Now;
		if (IsMine(request->from))
			m_News.push_back(who + " rejected the release of " + request->callsign + reason());
	}
	else if (event == "departure_release.acknowledged")
	{
		if (request->state == ReleaseRequest::State::Asked)
			request->state = ReleaseRequest::State::Acknowledged;
	}
	else if (event == "departure_release.request_cancelled")
		m_Requests.erase(id);
}

// A new request takes the place of an earlier one to the same controller.
void ReleaseBook::Put(const ReleaseRequest& request)
{
	for (auto entry = m_Requests.begin(); entry != m_Requests.end(); )
		entry = entry->second.callsign == request.callsign && entry->second.to == request.to && entry->first < request.id ? m_Requests.erase(entry) : std::next(entry);
	m_Requests.emplace(request.id, request);
}

void ReleaseBook::Expire()
{
	for (auto entry = m_Requests.begin(); entry != m_Requests.end(); )
	{
		const ReleaseRequest& request = entry->second;
		const bool over = request.state == ReleaseRequest::State::Approved ? request.validUntil != 0 && request.validUntil + kShownAfterwards < m_Now
			: request.state == ReleaseRequest::State::Rejected ? request.decided + kShownAfterwards < m_Now : request.ends < m_Now;
		entry = over ? m_Requests.erase(entry) : std::next(entry);
	}
}

int ReleaseBook::PositionOf(const Station& station) const
{
	const std::string facility = Facility(station.callsign), type = TypeOf(station.callsign);
	for (const auto& entry : m_Positions)
		if (std::fabs(entry.second.frequency - station.frequency) < kSameFrequency && Facility(entry.second.callsign) == facility && TypeOf(entry.second.callsign) == type)
			return entry.first;
	return 0;
}

ReleaseRequest* ReleaseBook::Find(int id)
{
	const auto found = m_Requests.find(id);
	return found == m_Requests.end() ? nullptr : &found->second;
}

std::string ReleaseBook::NameOf(int position) const
{
	for (const Station& station : m_Others)
		if (PositionOf(station) == position)
			return station.callsign;
	const auto found = m_Positions.find(position);
	return found == m_Positions.end() ? "Another controller" : found->second.callsign;
}

std::vector<ReleaseRequest> ReleaseBook::Of(const std::string& callsign) const
{
	std::vector<ReleaseRequest> requests;
	for (const auto& entry : m_Requests)
		if (entry.second.callsign == callsign)
			requests.push_back(entry.second);
	return requests;
}

// One for each aircraft. What needs the user comes first, and it is only released when everybody has.
std::map<std::string, Released> ReleaseBook::States() const
{
	const auto stateOf = [&](const ReleaseRequest& request)
	{
		switch (request.state)
		{
		case ReleaseRequest::State::Approved: return HasEnded(request) ? Released::Refused : IsLater(request) ? Released::Later : Released::Yes;
		case ReleaseRequest::State::Rejected: return Released::Refused;
		default: return IsMine(request.to) ? Released::Wanted : Released::Asked;
		}
	};
	const auto rank = [](Released state)
	{
		return state == Released::Wanted ? 5 : state == Released::Refused ? 4 : state == Released::Asked ? 3 : state == Released::Later ? 2 : 1;
	};
	std::map<std::string, Released> states;
	for (const auto& entry : m_Requests)
	{
		const Released state = stateOf(entry.second);
		const auto put = states.emplace(entry.second.callsign, state);
		if (!put.second && rank(state) > rank(put.first->second))
			put.first->second = state;
	}
	return states;
}

std::vector<Station> ReleaseBook::Targets(const std::string& callsign) const
{
	std::vector<Station> targets;
	const auto mine = m_Positions.find(m_Mine);
	if (mine == m_Positions.end() || !mine->second.requests)
		return targets;
	const std::vector<ReleaseRequest> requests = Of(callsign);
	for (const Station& station : m_Others)
	{
		const int id = PositionOf(station);
		if (id == 0 || id == m_Mine || !m_Positions.at(id).receives)
			continue;
		// The server takes no second one before the first has been rejected or has ended.
		if (std::none_of(requests.begin(), requests.end(), [&](const ReleaseRequest& each) { return each.to == id && each.state != ReleaseRequest::State::Rejected && !HasEnded(each); }))
			targets.push_back(station);
	}
	return targets;
}

std::string ReleaseBook::Problem() const
{
	if (m_Status == kNoKey)
		return "UKCP has no key here";
	if (m_Status == 401 || m_Status == 403)
		return "UKCP key not accepted";
	if (m_Status != 200)
		return "No answer from UKCP";
	if (m_Myself.callsign.empty())
		return "Not connected";
	if (!m_Positions.empty() && m_Mine == 0)
		return "UKCP does not know your position";
	return std::string();
}

std::vector<std::string> ReleaseBook::TakeNews()
{
	std::vector<std::string> news;
	news.swap(m_News);
	return news;
}

void ReleaseBook::Request(const std::string& callsign, const std::string& target)
{
	for (const Station& station : Targets(callsign))
		if (station.callsign == target)
		{
			ReleaseRequest request;
			request.callsign = callsign;
			request.from = m_Mine;
			request.to = PositionOf(station);
			request.ends = m_Now + kRequestSeconds;
			Ask(Kind::Request, "POST", "/departure/release/request", "{\"callsign\":" + Json::Quote(callsign) + ",\"requesting_controller_id\":" + std::to_string(m_Mine)
				+ ",\"target_controller_id\":" + std::to_string(request.to) + ",\"expires_in_seconds\":" + std::to_string(kRequestSeconds) + "}", request);
			return;
		}
}

void ReleaseBook::Cancel(int id)
{
	if (const ReleaseRequest* const request = Find(id))
		if (IsMine(request->from))
			Ask(Kind::Cancel, "DELETE", "/departure/release/request/" + std::to_string(id), std::string(), *request);
}

void ReleaseBook::Acknowledge(int id)
{
	const ReleaseRequest* const found = Find(id);
	if (found == nullptr || !IsMine(found->to))
		return;
	ReleaseRequest request = *found;
	request.state = ReleaseRequest::State::Acknowledged;
	Ask(Kind::Acknowledge, "PATCH", "/departure/release/request/" + std::to_string(id) + "/acknowledge", "{\"controller_position_id\":" + std::to_string(m_Mine) + "}", request);
}

void ReleaseBook::Reject(int id, const std::string& remarks)
{
	const ReleaseRequest* const found = Find(id);
	if (found == nullptr || !IsMine(found->to))
		return;
	ReleaseRequest request = *found;
	request.state = ReleaseRequest::State::Rejected;
	request.remarks = remarks.substr(0, kMostRemarks);
	request.decided = m_Now;
	Ask(Kind::Reject, "PATCH", "/departure/release/request/" + std::to_string(id) + "/reject",
		"{\"controller_position_id\":" + std::to_string(m_Mine) + ",\"remarks\":" + Json::Quote(request.remarks) + "}", request);
}

void ReleaseBook::Approve(int id, int delay, int seconds, const std::string& remarks)
{
	const ReleaseRequest* const found = Find(id);
	if (found == nullptr || !IsMine(found->to))
		return;
	ReleaseRequest request = *found;
	request.state = ReleaseRequest::State::Approved;
	request.remarks = remarks.substr(0, kMostRemarks);
	request.validFrom = m_Now + delay;
	request.validUntil = seconds == 0 ? 0 : request.validFrom + seconds;
	request.decided = m_Now;
	Ask(Kind::Approve, "PATCH", "/departure/release/request/" + std::to_string(id) + "/approve",
		"{\"controller_position_id\":" + std::to_string(m_Mine) + ",\"released_at\":\"" + TimeText(request.validFrom) + "\",\"expires_in_seconds\":"
		+ (seconds == 0 ? "null" : std::to_string(seconds)) + ",\"remarks\":" + Json::Quote(request.remarks) + "}", request);
}

} // namespace ESFlightStripBay
