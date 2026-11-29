#ifndef UISMOKEWALK_H
#define UISMOKEWALK_H

#include <cstddef>

// The front-end screens a UI smoke walk ("-uismoke <walk>", scripts/smoke.sh)
// can visit. Unknown means "no screen is settled": a transition animation,
// a fade, or a dialog the walk does not know.
enum class UiScreen {
	Unknown = -1,
	MainMenu,
	OptionsGraphics,	// the four tabs of the options screen (OptionsXScreen)
	OptionsAudio,
	OptionsGameplay,
	OptionsHotkeys,
	CampaignSelect,		// "new campaign" dialog (LogisticsSaveDialog::beginCampaign)
	SingleMission,		// "single mission" dialog (MPLoadMap::beginSingleMission)
	MissionSelection,
	Briefing,
	MechBay,
	MechLab,
	MechPurchase,
	PilotReady,
	Mission,			// gameplay has started (the "[MISSION]" marker); a win
						// leads to the results screens (campaign missions only)
	Salvage,			// mission results: salvage (SalvageMechScreen)
	PilotReview,		// mission results: pilot review (PilotReviewScreen)
	Promotion,			// pilot review's promotion dialog (PilotPromotionArea), which
						// opens by itself when a pilot gains a rank
	MechlopediaMechs,	// the six tabs of the Mechlopedia (main menu "Encyclopedia")
	MechlopediaBuildings,
	MechlopediaVehicles,
	MechlopediaWeapons,
	MechlopediaPilots,
	MechlopediaHistory,
	Save,				// "save game" dialog (LogisticsSaveDialog::begin)
	Load,				// "load game" dialog (LogisticsSaveDialog::beginLoad)
	MpConnection,		// multiplayer: how to connect (MPConnectionType)
	MpBrowser,			// multiplayer: the games on the local network (MPGameBrowser)
	MpParams,			// multiplayer: a lobby, its map and players (MPParameterScreen)
	MpPrefs,			// multiplayer: this player's name and colours (MPPrefs)
	Count
};

// A button the driver presses (code/uismokedriver.cpp maps these to button
// ids): one that leads to another screen, or, from BuyMech on, one that does
// something on the current screen ("<screen>+<action>" in a walk).
enum class UiAction {
	None,
	OpenOptions,		// main menu "Options"
	OptionsTab0,		// options screen tab buttons
	OptionsTab1,
	OptionsTab2,
	OptionsTab3,
	OptionsCancel,		// options screen "Cancel": reloads prefs, writes nothing
	NewCampaign,		// main menu "New Campaign"
	DialogAccept,		// campaign dialog "OK" (first entry: the campaign)
	DialogCancel,
	SingleMission,		// main menu "Single Mission"
	SingleAccept,		// single mission dialog "OK" (first mission in the list)
	SingleCancel,
	Next,				// logistics screen "Next" / purchase "Accept" / pilot ready "Launch"
	Previous,			// logistics screen "Back" / mech lab "Cancel"
	ChangeLoadout,		// mech bay -> mech lab
	BuyMechs,			// mech bay -> mech purchase
	WinMission,			// mission -> results: no button, the driver wins the
						// mission as the Ctrl+Alt+Shift+W cheat does
	SalvageDone,		// salvage "Done"
	PilotReviewDone,	// pilot review "Done"
	PromotionConfirm,	// promotion "Confirm", back to pilot review
	MissionOptions,		// mission -> options: no button, the driver asks for the
						// options screen as Ctrl+O does
	OpenMechlopedia,	// main menu "Encyclopedia" (opens on the tab it last showed)
	MechlopediaTab0,	// Mechlopedia tab buttons
	MechlopediaTab1,
	MechlopediaTab2,
	MechlopediaTab3,
	MechlopediaTab4,
	MechlopediaTab5,
	MechlopediaExit,	// Mechlopedia "Main Menu": back where it was opened from
	MainMenu,			// logistics screen "Main Menu"
	ReturnToGame,		// main menu "Return to Game", back to that logistics screen
	OpenSave,			// main menu "Save Game" (only in a campaign, from logistics)
	OpenLoad,			// main menu "Load Game"
	SaveAccept,			// save dialog "Save": back to the logistics screen
	LoadAccept,			// load dialog "Load"
	OpenMultiplayer,	// main menu "Multiplayer"
	MpBrowse,			// connection screen, local network panel: look for games
	MpHost,				// connection screen, local network panel: host, naming the game
	MpJoin,				// browser: join the first game, once there is one
	MpLaunch,			// lobby: the host launches once it can, a client says it is ready
	MpPickMap,			// lobby: the map named by MC2_UISMOKE_MAP, from the host's map list
	MpOpenPrefs,		// lobby: this player's name and colours
	MpPrefsName,		// prefs: a name for this player, by whether it hosts
	MpPrefsColour,		// prefs: a base colour, by whether it hosts
	MpPause,			// browser: some seconds, for another player to see that this one left
	MpOthers,			// lobby: wait for someone else to be in it
	MpAlone,			// lobby: wait for them to have left
	MpLeave,			// lobby: back, answering yes to the disconnect question
	MpAwaitHostGone,	// lobby or mission: the host leaves, and the game goes back to the main menu
	MpAwaitGameEnd,		// mission: played out by a scenario, its results close, and back to the connection screen
	MpChooseMechs,		// lobby: the host turns quickstart off, so each player buys their own units
	// in-screen actions
	BuyMech,			// mechpurchase+buy: buy the first variant that fits
	AddToForce,			// mechbay+add: put the selected mech in the force
	AssignPilot,		// pilotready+pilot: give the selected mech slot the selected pilot
	ShowMech,			// pilotready+mech: show the first mech of the force, not the pilot
	PickSkill,			// promotion+skill: check the first specialty skill
	NameSave,			// save+name: type the walk's save name ("uismoke")
	PickSave,			// load+pick: pick the walk's save from the list
	PickTutorial,		// campaign+tutorial: pick the tutorial instead of the campaign
	PickCampaign,		// campaign+pick: pick the campaign MC2_UISMOKE_CAMPAIGN names
	SwapVariant,		// mechlab+swap: pick another variant in the variant list
	OwnVariant,			// mechlab+own: pick the mech's own variant again
	LabAccept,			// mechlab+accept: leave by Accept, not Cancel, at the next step
	PickMercenary,		// campaign+merc: pick the mercenary campaign
	MercChampion,		// missionselection+champion: select the licence fight on the board
	MercJump,			// missionselection+jump: jump to the first world that is open
	MercRival,			// missionselection+rival: select the rival's fight on the board
	LoseMission			// mission+lose: the walk's next step loses the mission, not wins it
};

const char* uiScreenName(UiScreen s);
UiScreen uiScreenFromName(const char* name, size_t len);

// The button that takes the player from one screen straight to the other, or
// UiAction::None if there is no such button.
UiAction uiRoute(UiScreen from, UiScreen to);

// The in-screen action called name on screen s ("buy" on mechpurchase), or
// UiAction::None if that screen has no such action.
UiAction uiScreenAction(UiScreen s, const char* name, size_t len);
const char* uiActionName(UiAction a);	// "buy", or "" for a route action

// A walk through the front end: the screens to visit, in order. Pure logic
// (no game, GL or SDL) so it can be unit tested; the driver tells it each
// frame which screen is settled, and it says what to do.
class UiSmokeWalk {
public:
	static const long MAX_STEPS = 64;
	static const long DEFAULT_HOLD_FRAMES = 60;
	static constexpr float DEFAULT_TIMEOUT_SECONDS = 60.0f;

	// "mainmenu,options-graphics,mainmenu,...": comma separated screen names,
	// each optionally followed by "+<action>" ("mechpurchase+buy"). The first
	// must be mainmenu (where the game starts), each pair of neighbouring
	// screens must have a route (or be one screen, the second with an action:
	// "mechlab+swap,mechlab+own"), and each action must belong to its screen.
	// On failure returns false with the reason in err.
	bool parse(const char* text, char* err, size_t errSize);

	long numSteps() const { return count; }
	UiScreen step(long i) const { return steps[i].screen; }
	UiAction stepAction(long i) const { return steps[i].action; }

	enum class Event {
		Waiting,	// nothing to do this frame
		Shown,		// screen() just settled: print its marker
		Act,		// press action()
		Done,		// every screen was shown and held
		Timeout,	// screen() did not appear in time
		Lost		// screen() went away before its hold ended
	};

	struct Result {
		Event event;
		UiScreen screen;	// Shown / Timeout / Lost: the screen; Act: the one it leads to
							// (the same screen for an in-screen action)
		UiAction action;	// Act only
	};

	// Called once per frame with the settled screen (or Unknown) and the
	// seconds since the last call (real time, so the timeout means the same on
	// a slow sanitized run). Each screen is held for holdFrames frames once it
	// settles, and must stay current all that time (else Lost); a step with
	// an action presses it at the end of the hold and holds the screen again.
	// A screen that does not settle within timeoutSeconds of the action that
	// asked for it ends the walk with Timeout.
	Result update(UiScreen current, float dt);

	long holdFrames = DEFAULT_HOLD_FRAMES;
	float timeoutSeconds = DEFAULT_TIMEOUT_SECONDS;

private:
	struct Step {
		UiScreen screen = UiScreen::Unknown;
		UiAction action = UiAction::None;	// in-screen action, or None
	};
	Step steps[MAX_STEPS] = {};
	long count = 0;
	long index = 0;			// the step being waited for or held
	bool holding = false;
	bool acted = false;		// this step's in-screen action has been pressed
	long held = 0;			// frames held so far
	float waited = 0.0f;	// seconds waited so far
	enum class State { Running, Done, TimedOut, Lost } state = State::Running;
};

#endif // UISMOKEWALK_H
