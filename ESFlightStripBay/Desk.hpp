#pragma once

#include "Bays.hpp"
#include "Flight.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace ESFlightStripBay
{

// Everything a controller can do with a strip. Which of them apply is up to Desk::Actions.
enum class Action
{
	None,
	Clear, CancelClearance, Start, Push, Taxi, ToTower, TaxiIn, Park,
	HoldingPoint, LineUp, TakeOff, CancelTakeOff, Land, TouchAndGo, CancelLanding, GoAround, Vacated, Airborne, ToRadar,
	Assume, Refuse, ClearedApproach, CancelApproach, Hold, LeaveHold, Handoff, Release,
	Remove
};

const char* ButtonText(Action action);	// a few letters
const char* MenuText(Action action);

// Handwriting, in fractions of the strip so that it fits any size.
struct InkPoint
{
	float x, y;
};
typedef std::vector<InkPoint> Stroke;

enum class InfoColour { Yellow, Orange, Red, White };

// What a controller has written on a strip in effect, whichever board it is on.
// The UK Flight Information Services of CAP 774.
struct Service
{
	const char* code;
	const char* name;
};

inline constexpr Service kServices[] = { { "BS", "Basic" }, { "TS", "Traffic" }, { "DS", "Deconfliction" }, { "PS", "Procedural" } };

// How the release of a departure stands. The controller says so, because the UK Controller Plugin does not.
// How the release of a departure stands. Wanted is by this controller, Later is released from a time
// that is still to come, and Refused also when it has run out.
enum class Released { No, Asked, Yes, Refused, Wanted, Later };

struct Marks
{
	bool linedUp = false;
	bool takeOff = false;
	bool land = false;
	bool touchAndGo = false;
	bool goAround = false;
	bool grounded = false;			// has been seen on the ground before its departure
	bool taxied = false;			// has been seen moving before its departure
	bool flown = false;				// has been seen in the air
	bool away = false;				// on the ground, but not where it came from
	bool worked = false;			// this controller has tracked it
	std::string runway;				// chosen here instead of EuroScope's
	std::string airborneAt, landedAt;
	std::string note;
	std::string service;			// one of kServices, or none
	std::string qnh;				// that the pilot has read back, such as 1013
	std::string point;				// holding point, or whatever takes the place of the stand
	std::string atis;				// the letter that the pilot has
	std::string slot;				// take-off time of Network Management, as "1235"
	bool slotDue = false;			// another one is to come
	std::string instead;			// of the SID, such as RH or L180
	std::string clearedSid;			// that it had when it was cleared
	Released release = Released::No;
	int approach = 0;				// that it is cleared for, if EuroScope has no value for it
	int touches = 0;				// how often it has touched and gone
	unsigned long long seen = 0;	// when EuroScope last knew the aircraft
	unsigned printed = 0;			// a bit for each position that has had a strip for it
};

struct Strip
{
	std::string id;					// the callsign, or "#1" for an information strip
	bool info = false;
	std::string text;				// of an information strip
	InfoColour colour = InfoColour::Yellow;

	BayId bay = BayId::Hidden;
	BayId automatic = BayId::Hidden;	// where the aircraft's state would put it
	bool removed = false;			// by hand, until its state changes
	bool cocked = false;			// pushed out sideways as a reminder
	bool fresh = false;				// arrived by itself and not looked at yet
	unsigned long long since = 0;	// when it was put where it is
	std::vector<Stroke> ink;
};

struct Board
{
	std::map<std::string, Strip> strips;
	std::map<BayId, std::vector<std::string>> bays;	// from the next to act to the last
	std::set<BayId> sortedByHand;
	std::vector<std::string> bin;	// removed by hand, the latest at the end
	int printed = 0;				// strips for aircraft that are new here, ever

	const std::vector<std::string>& In(BayId bay) const;
};

struct LastDeparture
{
	std::string callsign;
	char wake = ' ';
	unsigned long long ticks = 0;
};

// All strips of all positions. There is a board for each position and they are all kept up to
// date, so changing between them or showing several, as in top-down cover, loses nothing.
class Desk
{
public:
	explicit Desk(Controls& controls);

	// Airports are ICAO codes, or the start of one for a whole region.
	void SetAirports(const std::vector<std::string>& airports);
	const std::vector<std::string>& Airports() const { return m_Airports; }
	void SetTransition(int feet) { m_Transition = feet; }
	int Transition() const { return m_Transition; }
	void SetRunways(const std::vector<ActiveRunway>& runways);
	std::vector<std::string> RunwayNames() const;
	void SetPressure(const std::string& airport, const std::string& pressure);
	std::string PressureAt(const std::string& airport) const;	// as in the METAR, such as Q1013

	// Whether the QNH of an airport has changed since the controller last took note of it.
	bool HasNewQnh(const std::string& airport) const { return m_NewQnh.count(airport) != 0; }
	void NoteQnh(const std::string& airport) { m_NewQnh.erase(airport); }

	// The letter of the ATIS that is on the air. EuroScope does not tell it.
	void SetInformation(const std::string& letter) { m_Information = letter; }
	const std::string& Information() const { return m_Information; }

	// Whether this controller works with radar. A tower that covers ground and delivery does
	// not, and the board with all positions leaves that to the controllers above. The other
	// combined boards say themselves whether radar is a part of them.
	void SetRadar(bool radar);
	std::vector<const Bay*> Shown(Position position) const;
	std::vector<std::string> StripsIn(Position position, const Bay& bay) const;	// also of all parts of a merged bay
	BayId PartFor(Position position, const Bay& merged, const std::string& id) const;	// where a strip belongs in it
	Position RoleIn(Position position, BayId bay) const;	// whose work a bay is
	Position RoleFor(Position position, const std::string& id) const;	// the same for the bay of a strip

	bool Wants(const std::string& callsign, const std::string& origin, const std::string& destination, Control control) const;
	void Update(const std::vector<Flight>& flights, const Clock& now);

	const Board& At(Position position) const { return m_Boards[static_cast<int>(position)]; }
	const Flight* Find(const std::string& callsign) const;
	const Marks& MarksOf(const std::string& callsign) const;
	const Strip* FindStrip(Position position, const std::string& id) const;
	const Clock& Now() const { return m_Now; }
	Kind KindOf(Position position, const Flight& flight) const;
	std::string RunwayOf(Position position, const Flight& flight) const;
	std::string GroupOf(Position position, BayId bay, const std::string& id) const;
	std::vector<std::string> Groups(Position position, BayId bay) const;
	std::string QnhFor(Position position, const Flight& flight) const;	// that it should have, empty when not known
	bool HasOldQnh(Position position, const Flight& flight) const;		// has read back another one
	bool HasOldAtis(const Flight& flight) const;
	bool HasNewClearance(const Flight& flight) const;		// not the SID that it was cleared with
	const LastDeparture* LastFrom(const std::string& runway) const;

	bool IsWaiting(Position position, const std::string& callsign) const;	// for an answer to a handoff
	Action Next(Position position, const std::string& callsign) const;
	std::vector<Action> Actions(Position position, const std::string& callsign) const;	// without the next one
	void Perform(Position position, const std::string& callsign, Action action, const std::string& controller = std::string());

	// Puts a strip before another one of the bay, or behind all of them. Moving it to a bay
	// that stands for a ground state gives the aircraft that state.
	void Move(Position position, const std::string& id, BayId bay, const std::string& before, const std::string& group = std::string());

	void SetLevel(const std::string& callsign, int feet);
	void SetCruise(const std::string& callsign, int feet);		// 0 for the filed one
	void SetHeading(const std::string& callsign, int degrees);
	void SetSpeed(const std::string& callsign, int knots);		// instead of a Mach number, and 0 for neither
	void SetMach(const std::string& callsign, int hundredths);	// instead of a speed
	void SetSquawk(const std::string& callsign, const std::string& code);
	void SetDirect(const std::string& callsign, const std::string& fix);
	void SetRunway(const std::string& callsign, const std::string& runway);
	void SetNote(const std::string& callsign, const std::string& note);
	void SetQnh(const std::string& callsign, const std::string& qnh);
	void SetPoint(const std::string& callsign, const std::string& point);
	void SetAtis(const std::string& callsign, const std::string& letter);
	void SetLanded(const std::string& callsign);	// now
	void SetSlot(const std::string& callsign, const std::string& time, bool due);
	void SetInstead(const std::string& callsign, const std::string& clearance);	// of the SID, or nothing for that
	void SetReleased(const std::string& callsign, Released released);			// by hand
	void SetReleaseStates(const std::map<std::string, Released>& states) { m_ReleaseStates = states; }	// from the UK Controller Plugin
	Released ReleaseOf(const std::string& callsign) const;					// the latter if there is one

	// Whether the note, and the scratch pad with it, goes when the aircraft is cleared for take-off
	// here or has vacated.
	void SetClearsNotes(bool clears) { m_ClearsNotes = clears; }
	bool ClearsNotes() const { return m_ClearsNotes; }

	// Whether a departure has a box for its release instead of the heading, which it does not need yet.
	void SetReleases(bool releases) { m_Releases = releases; }
	bool Releases() const { return m_Releases; }

	// Whether the heading dialog has every tenth degree and buttons to change to those that end in 5,
	// or all of them at once.
	void SetTogglesHeadings(bool toggles) { m_TogglesHeadings = toggles; }
	bool TogglesHeadings() const { return m_TogglesHeadings; }
	bool HasReleaseBox(Position position, const std::string& callsign) const;
	bool MayRelease(Position position, const std::string& callsign) const;		// whatever the user has chosen
	const ActiveRunway* Home() const;	// a runway of the controller's airport, for where that is

	// Also for aircraft that have no strip, as those in EuroScope's own lists may have none. Whoever
	// knows that they are still there has to say so, or they are forgotten. False for an unknown service.
	bool SetService(const std::string& callsign, const std::string& code);
	std::vector<std::string> Served() const;
	void StillHere(const std::string& callsign);

	void Look(Position position, const std::string& id);
	void Cock(Position position, const std::string& id);
	void AddInk(Position position, const std::string& id, const Stroke& stroke);
	bool EraseInk(Position position, const std::string& id, InkPoint at, float reachX, float reachY);
	void ClearInk(Position position, const std::string& id);

	// "GBZNN BE76 circuits" makes a strip for an aircraft without a flight plan. If EuroScope
	// does know the callsign, its strip is brought onto this board instead.
	bool Write(Position position, const std::string& text);
	std::string AddInfo(Position position, BayId bay, const std::string& text, InfoColour colour);
	void SetInfo(Position position, const std::string& id, const std::string& text, InfoColour colour);
	void Bring(Position position, const std::string& callsign);	// sent by another controller

	// Whether a strip from another controller is of any use on this board.
	bool Accepts(Position position, const Flight& flight) const;
	void Passed(Position position, const std::string& callsign);	// brings it, for as long as it is offered if it comes with a handoff
	bool Recover(Position position);
	bool Recover(Position position, const std::string& callsign);
	void Resort(Position position, const Bay& bay);	// as it was before anyone moved strips

private:
	// What EuroScope has been told but may not know yet, as it comes back from the server.
	struct Asked
	{
		bool ground = false, clearance = false, level = false;
		GroundState state = GroundState::None;
		bool cleared = false;
		int feet = 0;
		unsigned long long until = 0;
	};

	// The scratch pad as it was last seen, so that only a change of it changes the note.
	struct Pad
	{
		std::string text;
		std::string sent;			// put there by the strip and not seen back yet
	};

	Board& BoardOf(Position position) { return m_Boards[static_cast<int>(position)]; }
	Strip* Get(Position position, const std::string& id);
	bool IsHome(const std::string& airport) const;
	bool IsNear(const std::string& airport) const;
	BayId AutomaticZone(const Flight& flight, const Marks& marks, BayId before) const;
	BayId AutomaticJerseyApproach(const Flight& flight, const Marks& marks, BayId before) const;
	BayId Automatic(Position position, const Flight& flight, const Marks& marks, BayId before) const;
	BayId AutomaticCombined(Position position, const Flight& flight, const Marks& marks, BayId before) const;
	bool WithRadar(Position position) const;
	void Place(Position position, const Flight& flight);
	void NotePrinted(Position position, const std::string& callsign);
	void PlaceAll(const Flight& flight);
	void Settle(Position position, Strip& strip, const Flight& flight);
	void Put(Position position, Strip& strip, BayId bay, const std::string& before);
	void Take(Position position, const std::string& id);
	void Sort(Position position);
	double SortKey(const Bay& bay, const std::string& id) const;
	void Drop(const std::string& callsign);
	void Unpin(const Flight& flight);
	Asked& Ask(const std::string& callsign);
	void ReadPad(const Flight& flight, Marks& marks);
	void Honour(Flight& flight);
	void SetGround(Flight& flight, GroundState state);
	void SetClearance(Flight& flight, bool cleared);
	void NoteDone(const Flight& flight);
	void TookOff(const Flight& flight, Marks& marks);

	Controls& m_Controls;
	Board m_Boards[kPositions];
	bool m_Printing = false;	// whether a strip that comes now is for a new aircraft
	std::map<std::string, Flight> m_Flights;
	std::map<std::string, Marks> m_Marks;
	std::map<std::string, Asked> m_Asked;
	std::map<std::string, Pad> m_Pads;
	std::set<std::string> m_Pinned[kPositions];	// on the board whatever their state is
	std::map<std::string, std::pair<Position, unsigned long long>> m_Passed;	// pinned by another controller just now, and when
	std::vector<std::string> m_Airports;
	std::vector<ActiveRunway> m_Runways;
	std::map<std::string, std::string> m_Pressures;
	std::set<std::string> m_NewQnh;
	std::string m_Information;
	std::map<std::string, LastDeparture> m_LastDepartures;
	Clock m_Now;
	int m_Transition = 6000;
	bool m_Radar = true;
	bool m_ClearsNotes = false;
	bool m_Releases = false;
	std::map<std::string, Released> m_ReleaseStates;
	bool m_TogglesHeadings = false;
	int m_NextInfo = 1;
};

} // namespace ESFlightStripBay
