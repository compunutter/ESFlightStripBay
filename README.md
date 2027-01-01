# ESFlightStripBay

EuroScope plugin with electronic flight strip bays for Ground, Tower, Approach/Radar and Area, made to look and work like those of UK controllers. For top-down cover, one board can have several positions together, or all of them.

It shares one screen with the radar, for mouse and keyboard, or has a window outside EuroScope, such as on a second touch screen, and takes a digital pen.

![Tower](docs/tower.png)

The pictures here are drawn by the plugin with made-up traffic.

## Start

1. Load the plugin ([Install](#install)) and connect. The strip bays open inside EuroScope's window.
2. The position follows your login: `_DEL` and `_GND` get Ground, `_TWR` Tower, `_APP` and `_DEP` Approach, `_CTR` and `_FSS` Area.
3. The airport follows your login too. With a login that is not of one airport, you get the airports that are active in EuroScope's *Active airport/runway selector dialog*. **MENU → AIRPORTS** chooses others, such as `EGCC EGGP`.

The tabs **GND TWR APP AREA TWR+GND TWR+GND+APP ALL** change the board at any time. All of them are kept up to date, so nothing is lost by changing. The last three are for [top-down cover](#several-positions-together) and are never chosen for you. A narrow window leaves out the longest tabs, and **MENU** has them all. **MENU → AS LOGIN** goes back to following the login.

These are the usual digital strips. There are two other looks, [paper](#paper) and [those of Jersey](#digital-as-at-jersey).

## The strips

The colour is that of the holder on a real board, from CAP 493:

| Colour | Strip |
|---|---|
| Blue | Departure |
| Buff, with an orange edge | Arrival |
| Pink | Local, such as circuits |
| Green | Transit |
| Yellow, orange, red, white | Information strip |

| On the strip | Meaning |
|---|---|
| Dark button on the right | The usual next step, such as **PUSH**, **LINE UP** or **LAND** |
| Yellow **ASSUME** | Another controller is offering you this aircraft |
| Amber **> MTW** | Your handoff to that controller has not been accepted yet |
| Tick beside the squawk | Departure or circuit: marked as cleared, with **CLR** or by another controller. Arrival or transit: squawking the assigned code |
| Red squawk | In the air on another code than the assigned one, or 7500, 7600 or 7700 |
| **QNH** at the right-hand end | The QNH that the pilot has read back. Amber: EuroScope has a newer one, so it has to be passed again |
| ↑ or ↓ beside the level | Still to climb or descend to it. ILS, RNP, VOR, NDB or VIS: cleared approach |
| **LU**, **T/O**, **L**, **T&G**, **GA** | Lined up, cleared for take-off, cleared to land, cleared touch and go, going around |
| Red corner and white edge (red on paper) | Came by itself in the last 30 seconds and you have not clicked it |
| Light blue edge | Selected in EuroScope |
| White callsign on Approach and Area, and in those bays of a combined board | You are tracking it |

Most bays fill from the bottom, so the strip at the bottom is next.

## The boards

**Ground** goes from clearance to the holding point, and from the runway to the stand. The stand is the one that UK Controller Plugin has assigned.

![Ground](docs/ground.png)

**Tower** has the runway in the middle, with arrivals coming down to it and departures waiting below, like the real board. The runway strip turns red while anything is on it or cleared to use it. It also shows the last departure, its wake category and the time since.

A departure appears on Tower when it gets a ground state from start onwards, and on Approach from taxi. If nobody sets ground states, it appears on both as soon as it taxies. Until then it is on Ground or a combined board, under **PENDING DEPARTURES**.

**Approach** has a bay for the hold, in order of level, and boxes for heading, speed and level.

![Approach](docs/approach.png)

**Area** groups the accepted strips under their exit point, in order of time. A strip that you have transferred is struck out.

![Area](docs/area.png)

### Several positions together

These boards are for a controller who covers the positions below as well:

| Board | What it has |
|---|---|
| **TWR+GND** | Ground and Tower. The ground is on the left, the runway in the middle, and inbound, circuit and airborne aircraft on the right |
| **TWR+GND+APP** | Ground, Tower and Approach, without Area. A transit appears when it is offered to you, coordinated or yours |
| **ALL** | All positions, with the transits of Area |

Each aircraft has one strip that stays with you for as long as you have it, and its button leads all the way through:

- **Departure:** clearance, start, push, taxi, holding point, line up, take-off, assume, transfer to the next controller.
- **Arrival:** assume, cleared approach, land, vacated, on stand.

There is no transfer between these positions, because they are all you. The boxes change with the bay: the stand and clearance on the ground, and heading, speed and level in the air.

**TWR+GND** has no radar work in it. A departure goes to radar once it is airborne, and an arrival appears 30 miles out:

![Tower and Ground](docs/tower-ground.png)

**TWR+GND+APP** and **ALL** put arrivals and departures in columns of their own. This is **ALL**:

![All positions](docs/all.png)

**TWR+GND** and **TWR+GND+APP** are the same for every login. **ALL** adapts to yours:

| Login | What you get |
|---|---|
| `_APP`, `_DEP`, `_CTR`, `_FSS` | Everything, with inbound aircraft from 100 miles |
| `_DEL`, `_GND`, `_TWR` | No bays for the hold, active arrivals and transits, inbound aircraft from 30 miles, and **RADAR** instead of **ASSUME** on a departure. Those bays appear if a strip needs one |

**TWR+GND+APP** and **ALL** have the most bays, so they work best in a wide window. From about 1300 pixels they have four columns at medium size.

In a single column, because the window is narrow or with **MENU → COLUMNS → 1**, these three boards have five bays instead of up to fifteen:

| Bay | What is in it |
|---|---|
| **AIRBORNE / VFR** | Departures in the air, circuits and transits |
| **ARRIVALS** | Inbound, holding, active and on final. The next to land is at the bottom, above the runway |
| **RUNWAY** | As always |
| **DEPARTURES** | From the holding point, taxiing and starting to cleared and pending. The next to go is at the top, below the runway |
| **TAXI IN** | As always |

![TWR+GND+APP in one column](docs/merged.png)

The button of a strip still leads through every step, and the strip moves up or down its bay by itself. Drag a strip among those that are at another step and it gets that step too. The yellow line then says which, such as **HOLDING POINT**.

## Using them

| Mouse | Finger or pen | Effect |
|---|---|---|
| Click the button | Tap | The next step |
| Click the callsign | Tap | Select the aircraft in EuroScope |
| Point at the callsign | Hold the pen above it | Its radio callsign, such as *SPEEDBIRD 12A* for BAW12A |
| Point at the aircraft type | Hold the pen above it | What it is, such as *AIRBUS A320* for A320 |
| Click the QNH | Tap | It has been read back. The strip gets the airport's current QNH, also in place of an old one. Click again to type another or clear it |
| **MACH** in the speed dialog | The same | Mach numbers instead of knots, and **KNOTS** to go back. M78 or .78 can also be typed. One takes the place of the other |
| Click level, requested level, heading, speed, squawk, runway, FIS or note | Tap | Change it. Choose a value or type one and press Enter |
| Drag a strip | Drag it | Change the order, or move it to another bay |
| Right click a strip | Hold a finger or pen on it for a moment, or use the button on the pen | Everything else that can be done with it |
| Wheel | Drag the empty part of a bay | Scroll |
| Click the title of a bay | Tap | Fold or unfold it |
| Right click a bay | Hold a finger or pen on its title or an empty part | New strip, information strip, fold |

Dragging a strip onto the runway. The yellow line shows where it will go:

![Dragging a strip](docs/drag.png)

Choosing a level, a service, and the menu of a strip:

![Choosing a level](docs/level.png) ![Choosing a service](docs/fis.png) ![Menu of a strip](docs/menu.png)

Tap **WRITE** in the bottom bar to write on the strips with a **pen** or the mouse, and again to stop. While it is on, drag a strip by its callsign to move it. A pen held on the callsign still opens the menu. The eraser of a pen takes away what it touches, also without **WRITE**.

A pen or finger that slides a little on a button still presses it. To move the strip from there, drag until you are off the button.

**Cock out** in the menu pushes a strip out sideways as a reminder. **UNDO** brings back the last strip you removed.

**+STRIP** writes a strip for an aircraft without a flight plan: `GABCD PA28 circuits`. **+INFO** adds an information strip, such as *RUNWAY BLOCKED* or *WORK IN PROGRESS*. Both can be moved like any other.

**Pass strip to** in the menu sends the strip to another controller, as EuroScope's own strip pushing does. A strip that is passed to you appears on your board and in the `ESFlightStripBay` chat tab. EuroScope also passes the strip by itself with every handoff. That strip goes when the handoff is taken back. An IFR flight between other airports does not go on the boards of Ground and Tower: if you are logged in as a radar or area controller it goes on that board, and otherwise it is left out. The chat tab mentions that once for each controller who passes such strips, without being marked as unread. **+STRIP** with its callsign adds it. IFR flights that you track as a radar or area controller are not in *CIRCUIT / VFR* either, but on your own board.

### Radio callsigns and aircraft types

Point at a callsign to see how it is said. The names are those in EuroScope's `ICAO_Airlines.txt`. Registrations, and airlines that are not in the file, show nothing.

Point at an aircraft type to see its manufacturer and model, from `ICAO_Aircraft.txt`. The **SMALL** size has no box for the type.

EuroScope does not tell plugins which files it uses. The plugin takes the ones in the profile that EuroScope was started with, then looks in the sector file package around the loaded plugins, such as `Data\Datafiles`, and then in EuroScope's own `DataFiles`. `.strips airlines` says which file it found, and `.strips airlines C:\...\ICAO_Airlines.txt` chooses another. `.strips aircraft` does the same for the types.

### Departure releases

These are the releases of the [UK Controller Plugin](https://github.com/VATSIM-UK/uk-controller-plugin) (UKCP), through its server. You need UKCP on your computer, and the other controller needs UKCP or these strips. Tick **MENU → DEPARTURE RELEASES → REL BOX**, which is off until you do and counts for all windows. Digital strips of departures then have a **REL** box in place of the heading:

| Board | Where |
|---|---|
| Tower and the combined boards | From taxiing out until **T/O** |
| Approach | Under **PENDING DEPARTURES** |

![The box as it is requested, released and wanted, with its menus](docs/release.png)

Click it to choose a controller to request the release from, or to cancel it. If the release is wanted from you, the same menu has **Approve**, **With remarks**, **From a time**, **Reject** and **Acknowledge**. Put a heading or a level in the remarks, as UKCP has no fields for them. **Release** in the menu of the strip does the same where a strip is too narrow for the box, or **SMALL**. The heading is still in that menu. Paper strips have no such box.

| REL | The release |
|---|---|
| Grey | Is requested |
| Orange | Is wanted from you, or has been given from a time that is still to come |
| Green | Has been given, by everybody who was asked |
| Red | Has been rejected or has run out. This goes after a minute and a half |

The `ESFlightStripBay` chat tab says who requests, releases or rejects, with their remarks. What you do on the strips also shows in UKCP, and the other way round, within about ten seconds. A release that was requested before you logged in or ticked the box does not show.

The plugin signs in with the key that UKCP keeps in `%LOCALAPPDATA%\UKControllerPlugin\settings\api-settings.json`. It reads the key each time, sends it only to the server named in that file, and does not save or show it. It asks that server for news every ten seconds while you are logged in as a controller and your strips show releases, and otherwise not at all.

### Flight Information Service

The **FIS** box at the right-hand end of a strip says which service the aircraft is receiving: **BS** (Basic), **TS** (Traffic), **DS** (Deconfliction) or **PS** (Procedural). Click it to choose one. The strips of Approach and Area have it, and those of VFR and transit aircraft at Tower. Where a strip is too narrow for all of its boxes, it only appears once there is a service. **FIS** in the menu of the strip works at any width.

The same service can be seen and changed in your aircraft lists and tags, also for aircraft without a strip. In the settings of the list, choose for its FIS column:

| | |
|---|---|
| TAG item type | **ESFlightStripBay / Strip FIS or blank**. **Strip FIS** says *FIS* when there is no service, so that there is something to click in a tag |
| Left button | **ESFlightStripBay / Strip - FIS menu** |

The UK Controller Plugin has a service of its own, which other plugins can not read or change. If your lists show that one, what you choose there does not appear on the strips, nor the other way round, so use one or the other.

### QNH

Click the **QNH** box once the pilot has read it back, and the strip has the current QNH of the airport: that of departure, or of arrival for an inbound aircraft. A transit gets that of your first airport with a METAR. When EuroScope receives a METAR with another QNH, the strips that have the old one turn amber. Click the box again when the new one has been read back.

Without a METAR, a click asks for the QNH instead. The box is at the right-hand end, where CAP 493 has local information and Newquay writes the QNH, and below **FIS** where there is one. A strip that is too narrow for all of its boxes may leave it out until it is out of date, and **SMALL** has it only on Ground and Tower. **QNH** in the menu of the strip always works.

### What is shared with other controllers

These are changed in EuroScope, so other controllers and plugins see them: clearance, ground state, level, requested level, heading, speed or Mach number, direct, squawk, notes, tracking and handoffs. Moving a strip to a bay such as *TAXI OUT* sets that ground state too. The requested level goes over the filed one as with **F5** in EuroScope, and **AS FILED** sets it to the filed one again.

These are only on your own board: the order, line-up and landing clearances, a runway chosen on the strip, the service, the QNH, handwriting, cocked strips, information strips and strips written by hand. So is which of RNP, VOR and NDB an approach is: EuroScope only knows ILS and visual, so there, and for other controllers, it is an ILS approach. They last until EuroScope closes, or until ten minutes after the aircraft has gone.

The note of a strip and the scratch pad of the aircraft are the same text: change one and the other follows. In the scratch pad a note has a full stop in front, such as `.slot 1236`, so that EuroScope does not take it for a direct or a heading, and a colon becomes a full stop. Text from the scratch pad is shown without its first `.` or `/`. Codes that EuroScope and other plugins pass through the scratch pad do not become notes, and one that another plugin keeps there is not written over. A note that can not be put there, for instance because somebody else tracks the aircraft, stays on your own board, and the chat tab says so. Clear notes that are only about the ground, such as a stand, before you hand off a departure.

With **MENU → CLEAR SCRATCHPAD → ON T/O, VAC** ticked, the note and the scratch pad are cleared for you when you press **T/O** for a departure or **VAC** for an arrival, or drag its strip to *VACATED* or, on a combined board, *TAXI IN*. It is off until you tick it and counts for all windows. **STOP** does not bring the note back. Codes of other plugins, and notes on strips written by hand, stay.

A strip moves by itself when the aircraft's state changes: another controller sets a ground state, it takes off, or it comes within 12 miles of landing. It does not move back from where you have put it. The strip of a departure that lands at another airfield close by goes when it has landed there.

## The window

| | |
|---|---|
| **MENU → SMALL** | One line for each strip, to share the screen with the radar |
| **MENU → MEDIUM** | Two lines |
| **MENU → TOUCH** | Two large lines and an on-screen keyboard, for fingers and pens |
| **MENU → LOOK** | **DIGITAL**, **DIGITAL JERSEY** with the bays and strips of the [system at Jersey](#digital-as-at-jersey), or **PAPER**, strips in plastic holders like those of [Newquay Radar](#paper). Each window can have its own |
| **MENU → COLUMNS** | **AUTO** has as many columns as there is room for. **1** keeps a single column however wide the window is, with [fewer bays](#several-positions-together) on the combined boards, and **2**, **3** or **4** keep that many |
| **LEFT**, **RIGHT**, **BOTTOM** | Dock it to an edge of the radar. Drag its inner edge to change the size |
| **FLOATING** | Drag its top bar to move it, or an edge to change the size. It stays within EuroScope's window and above it |
| **OUTSIDE** | A window of its own, outside EuroScope's. It can go on any screen, has its own place in the task bar and stays when EuroScope is minimised. Like any other window, it can be covered by EuroScope, unless it is **ALWAYS ON TOP**. Its lower edge stays above the task bar, so that the buttons there can be reached |
| **2ND SCREEN** | The same, filling your other screen |
| **ALWAYS ON TOP** | A tick box. With it, the window stays above all others, including EuroScope's dialogs and other programs. Without it, a window within EuroScope is only above the radar and goes below EuroScope's own windows, and one that is **OUTSIDE** is like any other window |
| **-**, or double click the top bar | Collapse to one bar with the number of strips in each bay |
| **SOUND** | A tick box that is there with the **PAPER** look. With it, you hear a strip when you pick it up, put it down, or move it to another bay with a button, and the strip printer when a strip for a new aircraft appears. Strips that move by themselves are silent |
| **OPACITY** | See the radar through it |
| **CLEAR SCRATCHPAD** | A tick box, **ON T/O, VAC**, for [all windows](#what-is-shared-with-other-controllers) |
| **DEPARTURE RELEASES** | A tick box, **REL BOX**, for [all windows](#departure-releases) |
| **HEADING DIALOG** | A tick box, **xx0 / xx5 TOGGLE**, for all windows. Without it, the dialog has every heading in steps of 5 degrees. With it, the dialog is smaller: it has those that end in 0, and buttons to change to those that end in 5 and back |
| **NEW WINDOW** | Another board beside this one, such as Ground and Tower |

The heading dialog with **xx0 / xx5 TOGGLE**, and without:

![Headings with the toggle](docs/heading-toggle.png) ![All headings](docs/heading-all.png)

**BOTTOM**, below the radar:

![Docked at the bottom](docs/bottom.png)

**TOUCH**, for a second screen, with a heading written on QTR27 by pen:

![Touch size](docs/touch.png)

#### Digital as at Jersey

**MENU → LOOK → DIGITAL JERSEY** copies photographs of the electronic strips at Jersey. **TWR** is the board of the tower controller:

![Tower at Jersey](docs/jersey-tower.png)

**APP** is that of Approach:

![Approach at Jersey](docs/jersey-approach.png)

**ZONE**, which only this look has, is that of the radar controller, *Jersey Zone*, with a bay for each side that traffic comes from and leaves by:

![Jersey Zone](docs/jersey-zone.png)

Departures are blue, arrivals yellow, overflights green, and local flights and circuits pink. **GND**, **AREA** and the combined boards keep their own bays, in these colours. **TWR+GND** has no runway strips, as on the board of the tower controller, and the other combined boards keep them. It works at any airport, but the bays are made for Jersey.

| Bay | What comes there by itself |
|---|---|
| **Pending Arrivals** of Tower | Arrivals that Approach has given Tower as the next controller, and those within 30 miles that nobody tracks. Drag them to **Arrival Sequence** |
| **Pending Inbounds** of Zone | Arrivals within 100 miles, or offered to you, by the point where they come in, such as ORTAC or LELNA for the north. With another STAR, the side is where the first point of the STAR is. VFR, and IFR without a STAR or a usual point, go to **Pending In NON airways**, for you to drag to a side |
| **Active Bay** | Those that you have assumed |
| **Pending Departures**, **Guernsey Departures** | From taxiing until you assume them |
| **Transfer from App/Twr**, **With Tower** | Arrivals that you have handed on, until they land |

| On the strip, from left to right | Meaning |
|---|---|
| Time | Off blocks as filed, or expected to land. On the runway **ATD** or **ATA**: click it to note the time. A departure moves on |
| Box below it | The slot time. Click it to type one. It is orange while another one is to come |
| Callsign | With filed airspeed and rules above it, and type and squawk below it |
| Airport | With the SID or STAR and the runway. Click the SID for a clearance such as **RH**, **L180** or **R360**. It is orange then, and when the SID is not the one that was cleared |
| Large box | The holding point. Click it to type one |
| Levels | Cleared level and filed level, or cleared level and level now |
| Stand | With **REL** for a [departure release](#departure-releases), also without the tick in the menu: grey, yellow when requested, green when released and red when rejected. For a release by voice, choose **Requested** or **Released** yourself |
| ATIS letter, **QNH** | Orange until the pilot has the current one. Click it when that has been read back |
| Frequency | Of the next controller. Click it to hand off |
| Remarks | From the flight plan, or your note |
| Grey buttons | The next steps for the bay. **START**, **PUSH**, **T/O** and **T-GO** are dark once given, and **T/O** takes itself back. The number beside **T-GO** counts the touch and goes |

| Elsewhere | Meaning |
|---|---|
| Title of a bay | The name of the box under the mouse, and the number of strips. Click it to make it blue: new information strips go to that bay |
| Two arrows in the title | Find a flight plan that has no strip here |
| **FPL** in the title | A list, which also sorts and folds the bay |
| Dark left edge | Click it to scroll |
| **FPL** below | EuroScope's flight plan of the selected aircraft, or without one a new strip |
| **Edit Strip**, **Forced Assume**, **BIN** | For the aircraft selected in EuroScope, which has a yellow edge: its menu, start tracking it, and remove its strip. A strip can be dragged to **BIN** too |
| **Show BIN** | Choose one that was removed, to bring it back |
| **Find** | Select an aircraft by a part of its callsign |
| **Assign CJS** | Choose the board |
| **Draw** | The same as **WRITE** |
| **Brightness** | The same as **OPACITY** |
| QNH at the bottom | Flashes pink when it has changed, until you click it |
| **ATIS** or a letter at the bottom | The current ATIS. Click it to choose the letter, which EuroScope does not tell |

Most of this follows photographs and the answers in [issue 15](https://github.com/compunutter/ESFlightStripBay/issues/15), and the rest are assumptions. Buttons for systems that EuroScope does not have, such as **AFTN** and **ATS**, are left out, and **INFO** and **MENU** are added.

The order of the strips and handwriting on Tower and Approach are kept apart from those of the other two looks.

#### Paper

![Paper](docs/paper.png)

The forms are modelled on photographs of the strips at Newquay Radar: departures in blue holders, arrivals in buff ones, and transits on green paper. The button is on the bare end of the holder. What the controller decides is written in pen: levels, headings, speeds, services, QNH and notes.

| Strip | From left to right |
|---|---|
| Departure | Stand, time and runway. Rules, filed level and cleared level. Type, **callsign**, squawk and filed airspeed. State or level, service, SID with the route, and destination. Heading and speed. Note. Filed time en route above the QNH |
| Arrival | Stand, rules, runway and number in sequence. Filed level, cleared level, heading and speed. Origin, type, **callsign**, squawk and filed airspeed. Estimate above the fix of the STAR, distance, state or level, and service. QNH, filed time en route and note |
| Transit, local | Rules, filed level and runway. Cleared level and level. Heading and speed. Type, **callsign** and squawk. Origin above destination, state and service. QNH above the note |

A box that can be filled in is blank until it is, and turns blue under the mouse. A strip that is too narrow leaves out the least important boxes. **SMALL** has no room for the forms and keeps its one line.

**COLUMNS → 1**, in a window that has room for more:

![One column](docs/one-column.png)

**SMALL**, beside the radar:

![Small size](docs/small.png)

Collapsed:

![Collapsed](docs/collapsed.png)

The keyboard stays with EuroScope's command line, except while you type a value in a menu of the strips.

The place, size and look of every window are kept with the profile's plug-in settings. EuroScope asks to save those when it closes.

## Commands

| Command | Effect |
|---|---|
| `.strips` | Hide the windows, or show them |
| `.strips on` / `off` | Show or hide them |
| `.strips gnd` / `twr` / `app` / `zone` / `area` / `twr+gnd` / `twr+gnd+app` / `all` / `auto` | Choose the board of the first window. `topdown` is the same as `all`, and `zone` is only for the look of Jersey |
| `.strips airports EGCC EGGP` | Choose the airports. Without any, as the login |
| `.strips airlines C:\...\ICAO_Airlines.txt` | Take the [radio callsigns](#radio-callsigns-and-aircraft-types) from that file. Without one, look for it again |
| `.strips aircraft C:\...\ICAO_Aircraft.txt` | The same for the names of aircraft types |
| `.strips small` / `medium` / `touch` | Size |
| `.strips columns 1` / `2` / `3` / `4` / `auto` | Keep that many columns whatever the width, or as many as there is room for |
| `.strips digital` / `jersey` / `paper` | Look. `electronic` is the same as `digital` |
| `.strips left` / `right` / `bottom` / `float` / `outside` / `detach` | Where the first window is. `outside` is a window of its own, and `detach` puts that on a second screen |
| `.strips opacity 80` | 30 to 100 |
| `.strips top` | Always on top, or no longer |
| `.strips write` | Write with the pen or the mouse, or stop |
| `.strips collapse` | Collapse or open |
| `.strips reset` | Back to the first place and size, if a window is lost |
| `.strips new`, `.strips list` | Another window, and a list of them |
| `.strips update` | Look for a [new version](#new-versions), and open its page in your browser if there is one |
| `.strips update off` / `on` | Whether to look when EuroScope starts |
| `.strips 2 ...` | Any of these for window 2 only, and `.strips 2 remove` |

`.strip` acts on the aircraft selected in EuroScope, so it can be used in an alias:

| Command | Effect |
|---|---|
| `.strip` | The next step, as its button does |
| `.strip clear`, `start`, `push`, `taxi`, `hp`, `lineup`, `takeoff`, `land`, `touchandgo`, `goaround`, `vacated`, `taxiin`, `park` | That step |
| `.strip assume`, `refuse`, `handoff`, `release`, `approach`, `hold`, `leave` | For Approach and Area |
| `.strip note SLOT 1236` | Put a note on it. Without text, take it away |
| `.strip fis bs` / `ts` / `ds` / `ps` | The service it receives. Without one, take it away |
| `.strip cock`, `menu`, `remove` | As in the menu |
| `.strip undo` | Bring back the last strip that was removed |
| `.strip new GABCD PA28 circuits` | Write a strip |
| `.strip info WIP TWY J` | Add an information strip |

For tags and lists there are four functions, **Strip - next step**, **Strip - menu**, **Strip - note** and **Strip - FIS menu**, and three items, **Strip note**, **Strip FIS** and **Strip FIS or blank**.

## Things to know

- EuroScope gives plugins no direct way to set a clearance or ground state. The plugin does it by putting EuroScope's own code in the scratch pad and at once putting your text back.
- If EuroScope does not accept a change, a line in the chat tab says so and the strip goes back after about five seconds. EuroScope only allows changes to aircraft that nobody else is tracking.
- The strip has the ground states of EuroScope. If you use another plugin that keeps its own, such as a departure list, it only follows those it also sets in EuroScope.
- An aircraft gets its strip even when EuroScope has not correlated it, such as with its transponder off or on another code.
- The times on an arrival are worked out from its distance and speed at that moment.
- The strips are made to resemble the real ones from photographs and CAP 493. They do not work exactly like EFPS, EXCDS, the system at Jersey or any other.

## Install

EuroScope is 32-bit. Build **Release | Win32** and load `bin\Win32\Release\ESFlightStripBay.dll`.

1. Other SET → Plug-ins → Load, and select `ESFlightStripBay.dll`.
2. Select ESFlightStripBay in the list, and move **Standard ES radar screen** from *Forbidden to draw on types* to *Allowed to draw on types*. Do the same for other types of radar screen that you use.
3. Close a radar screen that was already open, and open it again.

The plugin draws nothing on the radar screen. It needs one to open the flight plan window, and to keep docked strips clear of the tool bar and the chat. The strips themselves also work without steps 2 and 3.

### New versions

When EuroScope starts, the plugin asks GitHub in the background which version is the latest, and says so in the `ESFlightStripBay` chat tab if there is a newer one. It downloads and replaces nothing by itself, and sends nothing about you or your EuroScope. If GitHub cannot be reached, it says nothing.

`.strips update off` stops that. It is kept with the profile's plug-in settings.

## Build

Requires Visual Studio 2022 or 2026 with the C++ desktop workload. The EuroScope plugin header and import library are already in [ESFlightStripBay/sdk](ESFlightStripBay/sdk).

Open [ESFlightStripBay.sln](ESFlightStripBay.sln), choose **Release** and **Win32**, and build. Do not build x64: EuroScope will not load it.

## Tests

`tests\build.ps1` builds these into `tests\bin`. None of them needs EuroScope.

| Program | Purpose |
|---|---|
| `unit_tests` | Checks how strips move, what their boxes show, the layout, commands and settings |
| `window_tests [folder]` | Uses the windows with a mouse, keyboard, finger and pen, and measures the drawing time |
| `render <folder>` | Saves pictures of every board, size and look |
| `adapter\run <dll> [folder]` | Runs the finished plugin in a stand-in for EuroScope |
