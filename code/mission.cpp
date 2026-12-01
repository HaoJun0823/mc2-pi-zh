//******************************************************************************************
//	mission.cpp - This file contains the mission class code
//		Missions are what scenarios were in MechCommander 1.
//
//	MechCommander 2
//
//---------------------------------------------------------------------------//
// Copyright (C) Microsoft Corporation. All rights reserved.                 //
//===========================================================================//

//----------------------------------------------------------------------------------
// Include Files
#ifndef MCLIB_H
#include"mclib.h"
#endif

#include"mc2xart.h"

#ifndef MISSION_H
#include"mission.h"
#endif

//#ifndef MOVE_H
#include"move.h"
//#endif

#ifndef MOVEMGR_H
#include"movemgr.h"
#endif

#ifndef GAMESOUND_H
#include"gamesound.h"
#endif

#ifndef SOUNDS_H
#include"sounds.h"
#endif

#ifndef COLLSN_H
#include"collsn.h"
#endif

#ifndef CMPONENT_H
#include"cmponent.h"
#endif

#ifndef OBJMGR_H
#include"objmgr.h"
#endif

#ifndef BLDNG_H
#include"bldng.h"
#endif

#ifndef TURRET_H
#include"turret.h"
#endif

#ifndef MOVER_H
#include"mover.h"
#endif

#ifndef MECH_H
#include"mech.h"
#endif

#ifndef GVEHICL_H
#include"gvehicl.h"
#endif

#ifndef CONTACT_H
#include"contact.h"
#endif

#ifndef TEAM_H
#include"team.h"
#endif

#ifndef COMNDR_H
#include"comndr.h"
#endif

#ifndef GROUP_H
#include"group.h"
#endif

#ifndef GAMECAM_H
#include"gamecam.h"
#endif

#ifndef MULTPLYR_H
#include"multplyr.h"
#endif

#ifndef WEAPONFX_H
#include"weaponfx.h"
#endif

#ifndef WEATHER_H
#include"weather.h"
#endif

#ifndef GATE_H
#include"gate.h"
#endif

#ifndef LOGISTICSDATA_H
#include"logisticsdata.h"
#endif

#ifndef LOGISTICSPILOT_H
#include"logisticspilot.h"
#endif

#ifndef GAMELOG_H
#include"gamelog.h"
#endif

#ifndef CELLIP_H
#include"cellip.h"
#endif

#ifndef PREFS_H
#include"prefs.h"
#endif

#include "../resource.h"

#include<gameos.hpp>
#include "benchdirector.h"
#include "utils/vr_controls.h"
#include "utils/vr_eye.h"
#include<utils/str_bounded.h>
#include"mc2xunits.h"

//----------------------------------------------------------------------------------
// Macro Definitions
//#define NUM_FIRERANGES		3

//----------------------------------------------------------------------------------
// Static globals
float minFrameRate = 4.0;
float minFrameLength = 1.0/4.0;

long MissionStartTime =	0;			//No Idea

Mission *mission = NULL;
unsigned long scenarioResult = mis_PLAYING;
long scenarioEndTurn = -1;

extern long GameDifficulty;
long MechSalvageChance = 100;

long globalPlayerSkills[4];		//Per spec.  Integer value = percentage * 100
long globalPlayerWeapons[4];
long globalEnemySkills[4];
long globalEnemyWeapons[4];

extern float WeaponRanges[NUM_WEAPON_RANGE_TYPES][2];
extern float OptimalRangePoints[NUM_WEAPON_RANGE_TYPES];
extern bool OptimalRangePointInRange[NUM_WEAPON_RANGE_TYPES][3];

float globalMissionValues[MAX_GLOBAL_MISSION_VALUES];

extern Stuff::Vector3D debugMechActorPosition[];
extern float mechDebugAngle[];
extern float torsoDebugAngle[];

extern Stuff::Vector3D debugGVActorPosition;

extern GameObjectFootPrint* tempSpecialAreaFootPrints;
extern long tempNumSpecialAreas;

// MechCommander Omnitech ABL commands (ablmc2.cpp): brain changes queued by
// setbrain / addmovertoplayer are applied outside any running script
extern void ablApplyQueuedBrains (void);
extern void ablClearQueuedBrains (void);
extern DWORD ServerPlayerNum;

extern bool useNonWeaponEffects;

extern unsigned long elementHeapSize;
extern unsigned long maxElements;
extern unsigned long maxGroups;
extern unsigned long missionHeapSize;
extern unsigned long polyHeapSize;
extern unsigned long spriteDataHeapSize;
extern unsigned long spriteHeapSize;

extern long	CurMultiplayCode;
extern long	CurMultiplayParam;

extern bool quitGame;
extern float MaxExtractUnitDistance;

extern bool useFog;
extern bool useShadows;
extern bool inViewMode;
extern unsigned long viewObject;
extern float loadProgress;

extern char TeamRelations[MAX_TEAMS][MAX_TEAMS];

ByteFlag *VisibleBits = NULL;		//What can currently be seen
ByteFlag *SeenBits = NULL;			//What HAS been seen

UserHeapPtr missionHeap = NULL;

unsigned int MultiPlayTeamId = 0xFFFFFFFF;
unsigned int MultiPlayCommanderId = 0xFFFFFFFF;

bool useSensors = true;
bool useCollisions = true;
long missionLineChanged = 0;
bool GeneralAlarm = false;

extern bool KillAmbientLight;

extern GameLog* CombatLog;
#ifndef FINAL
float CheatHitDamage = 0.0f;
#endif

bool neverEndingStory = false;

void GetBlockedDoorCells (int moveLevel, int door, char* openCells);
void PlaceStationaryMovers (MoveMap* map);
void PlaceMovers (void);
//---------------------------------------------------------------------------
void initABL (void);
void closeABL (void);

#define	MAX_DISABLE_AT_START	100
extern long NumDisableAtStart;
extern long DisableAtStart[MAX_DISABLE_AT_START];
bool showFrameRate = false;

bool Mission::terminationCounterStarted = false;
double Mission::missionTerminationTime = -1.0;
unsigned long Mission::terminationResult = mis_PLAYING;

extern float OneOverProcessorSpeed;
extern PriorityQueuePtr	openList;

//
// Macro used for statistic timing of main functions
//
#ifdef LAB_ONLY
#define ProfileTime(x,y)	x=GetCycles();y;x=GetCycles()-x;
extern __int64 MCTimeTerrainUpdate 	;
extern __int64 MCTimeCameraUpdate 		;
extern __int64 MCTimeWeatherUpdate 	;
extern __int64 MCTimePathManagerUpdate ; 
extern __int64 MCTimeRunBrainUpdate ;
extern __int64 MCTimePath1Update ;
extern __int64 MCTimePath2Update ;
extern __int64 MCTimePath3Update ;
extern __int64 MCTimePath4Update ;
extern __int64 MCTimePath5Update ;
extern __int64 MCTimeCalcGoal1Update ;
extern __int64 MCTimeCalcPath1Update;
extern __int64 MCTimeCalcPath2Update;
extern __int64 MCTimeCalcPath3Update;
extern __int64 MCTimeCalcPath4Update;
extern __int64 MCTimeCalcPath5Update;
extern __int64 MCTimeCalcGoal2Update ;
extern __int64 MCTimeCalcGoal3Update ;
extern __int64 MCTimeCalcGoal4Update ;
extern __int64 MCTimeCalcGoal5Update ;
extern __int64 MCTimeCalcGoal6Update ;
extern __int64 MCTimeTerrainGeometry 	; 
extern __int64 MCTimeCraterUpdate 		; 
extern __int64 MCTimeTXMManagerUpdate 	; 
extern __int64 MCTimeSensorUpdate 		; 
extern __int64 MCTimeLOSUpdate			; 
extern __int64 MCTimeCollisionUpdate 	; 
extern __int64 MCTimeMissionScript 	; 
extern __int64 MCTimeInterfaceUpdate 	; 
extern __int64 MCTimeMissionTotal; 

extern __int64 MCTimeLOSCalc;
extern __int64 MCTimeTerrainObjectsUpdate;
extern __int64 MCTimeMechsUpdate;
extern __int64 MCTimeVehiclesUpdate;
extern __int64 MCTimeTurretsUpdate;

extern __int64 MCTimeTerrainObjectsTL;
extern __int64 MCTimeMechsTL;
extern __int64 MCTimeVehiclesTL;
extern __int64 MCTimeTurretsTL;

extern __int64 MCTimeAllElseUpdate;

extern __int64 MCTimeAnimationCalc;

extern __int64 MCTimeABLLoad 			;
extern __int64 MCTimeMiscToTeamLoad 	; 
extern __int64 MCTimeTeamLoad 			; 
extern __int64 MCTimeObjectLoad 		; 
extern __int64 MCTimeTerrainLoad 		; 
extern __int64 MCTimeMoveLoad 			; 
extern __int64 MCTimeMissionABLLoad 	; 
extern __int64 MCTimeWarriorLoad 		; 
extern __int64 MCTimeMoverPartsLoad	; 
extern __int64 MCTimeObjectiveLoad 	; 
extern __int64 MCTimeCommanderLoad 	; 
extern __int64 MCTimeMiscLoad 			; 
extern __int64 MCTimeGUILoad 			; 

extern __int64 x1;

extern __int64 x;


#else
#define ProfileTime(x,y)	y;
#endif


long GameVisibleVertices		= 60;
float BaseHeadShotElevation		= 1.0f;

bool DisplayCameraAngle = false;
extern long MaxResourcePoints;
extern long resolutionX;
extern long resolutionY;
extern long renderer;

bool loadInMissionSave = false;
bool saveInMissionSave = false;

float forcedFrameRate = -1.0f;

extern bool 			invulnerableON;		//Used for tutorials so mechs can take damage, but look like they are taking damage!  Otherwise, I'd just use NOPAIN!!

#define DEFAULT_SKY			1

//----------------------------------------------------------------------------------
// MC2_OFFMAP_REPORT=1 (scripts/offmap_scan.py): on a mission's first frame,
// one [OFFMAP] line for each unit standing in the off-map strip along the
// map's edge, where units wait to come on. A unit there that never gets
// out can leave an objective that needs it impossible. With
// MC2_OFFMAP_AFTER=<seconds>, the same list again (as [OFFMAP-AFTER])
// once that much mission time has passed: who is still there.
static bool offMapAfterDone = false;
static void reportOffMapUnits (const char* missionName, const char* tag = "OFFMAP")
{
	static const char* report = getenv("MC2_OFFMAP_REPORT");
	if (!report || (report[0] != '1') || !ObjectManager || !GameMap || !land)
		return;
	long count = 0;
	for (long i = 0; i < ObjectManager->getNumMovers(); i++)
	{
		MoverPtr mover = ObjectManager->getMover(i);
		if (!mover || !mover->getExists() || mover->isDestroyed())
			continue;
		int row = 0, col = 0;
		land->worldToCell(mover->getPosition(), row, col);
		if (!GameMap->inBounds(row, col) || !GameMap->getOffMap(row, col))
			continue;
		const char* side = "enemy";
		if (mover->getCommanderId() == Commander::home->getId())
			side = "player";
		else if (Team::home && Team::home->isFriendly(mover->getTeam()))
			side = "ally";
		printf("[%s] %s: %s, %s (team %ld, commander %ld), starts off the map at %.0f %.0f (cell %d,%d)\n",
			tag, missionName, mover->getName(), side, (long)mover->getTeamId(), (long)mover->getCommanderId(),
			mover->getPosition().x, mover->getPosition().y, row, col);
		count++;
	}
	printf("[%s] %s: %ld unit(s) start off the map\n", tag, missionName, count);
	fflush(stdout);
}

//----------------------------------------------------------------------------------
// class Mission
//---------------------------------------------------------------------------
// MC2_DUMP_OBJECTS: one line per building and turret, as the objectives find
// them, and the map's size. Read by scripts/map_catalogue.py. id is the part
// id ABL orders take (coreAttack): computing it from the cell misses buildings
// keyed by another of their cells.
static void dumpObject (const char* kind, GameObjectPtr obj)
{
	if (!obj)
		return;
	int row = 0, col = 0;
	obj->getCellPosition(row, col);
	const char* name = obj->getName();
	printf("[OBJECT] %s type=%ld class=%d team=%ld x=%.6f y=%.6f row=%d col=%d id=%ld name=\"%s\"\n",
		kind, obj->getTypeHandle(), (int)obj->getObjectClass(), obj->getTeamId(),
		obj->getPosition().x, obj->getPosition().y, row, col, obj->getPartId(), name ? name : "");
}

static void dumpMapObjects (const char* missionName)
{
	printf("[MAP] %s side=%.1f vertices=%ld buildings=%ld turrets=%ld\n", missionName,
		Terrain::worldUnitsMapSide, Terrain::realVerticesMapSide,
		ObjectManager->getNumBuildings(), ObjectManager->getNumTurrets());
	for (long i = 0; i < ObjectManager->getNumBuildings(); i++)
		dumpObject("building", ObjectManager->getBuilding(i));
	for (long i = 0; i < ObjectManager->getNumTurrets(); i++)
		dumpObject("turret", ObjectManager->getTurret(i));
	fflush(stdout);
}

long Mission::update (void)
{
	if (active)
	{
		turn++;

		// Tell GameOS gameplay has begun: "-autoexit" counts frames from here
		// and scripts/smoke.sh checks for the marker it prints.
		if (!gameplayMarked)
		{
			gos_MarkGameplayStarted(missionFileName);
			gameplayMarked = true;
			// For the map catalogue (scripts/map_catalogue.py): every building
			// and turret as objectives see them (exact positions and cells)
			if (getenv("MC2_DUMP_OBJECTS"))
				dumpMapObjects(missionFileName);
			reportOffMapUnits(missionFileName);
			offMapAfterDone = false;	// once per mission, not per process
		}
		static const char* offMapAfter = getenv("MC2_OFFMAP_AFTER");
		if (offMapAfter && !offMapAfterDone && (scenarioTime >= (float)atof(offMapAfter)))
		{
			offMapAfterDone = true;
			reportOffMapUnits(missionFileName, "OFFMAP-AFTER");
		}

		// before any brain or the mission script runs this frame
		ablApplyQueuedBrains();

		memset(ObjectManager->moverLineOfSightTable, -1, ObjectManager->maxMovers*ObjectManager->maxMovers);

#ifdef LAB_ONLY
		MCTimeLOSCalc = 0;
		MCTimeAnimationCalc = 0;
#endif

		if (forcedFrameRate != -1.0f)
			frameLength /= forcedFrameRate;

		if ((missionLineChanged + 50) < turn)
		{
			#ifndef FINAL
            //sebi: debug hardware T&L
            extern bool bShadersDrawPathEnabled;
			if (userInput->getKeyDown(KEY_G) && userInput->ctrl() && !userInput->alt() && userInput->shift())
			{
				bShadersDrawPathEnabled ^= true;
			}		
            //~
			if (userInput->getKeyDown(KEY_X) && userInput->ctrl() && !userInput->alt() && !userInput->shift())
			{
				useCollisions ^= true;
				missionLineChanged = turn;
			}		
		
			if (userInput->getKeyDown(KEY_X) && userInput->ctrl() && userInput->alt() && userInput->shift())
			{
				saveInMissionSave = true;
				missionLineChanged = turn;
			}		

			if (userInput->getKeyDown(KEY_Z) && userInput->ctrl() && userInput->alt() && userInput->shift())
			{
				loadInMissionSave = true;
				missionLineChanged = turn;
			}		

			if (userInput->getKeyDown(KEY_Y) && userInput->ctrl() && !userInput->alt() && !userInput->shift())
			{
				DisplayCameraAngle ^= true;
				missionLineChanged = turn;
			}		

 			if (userInput->getKeyDown(KEY_N) && userInput->ctrl() && !userInput->alt() && !userInput->shift())
			{
				useSensors ^= true;
				missionLineChanged = turn;
			}

			if (userInput->getKeyDown(KEY_P) && userInput->ctrl() && userInput->alt() && userInput->shift())
			{
				LogisticsData::instance->setResourcePoints(100000);
				missionLineChanged = turn;
			}		

			if (userInput->getKeyDown(KEY_R) && userInput->ctrl() && userInput->alt() && userInput->shift())
			{
				if (forcedFrameRate == -1.0f)
					forcedFrameRate = 2.0f;
				else if (forcedFrameRate == 2.0f)
					forcedFrameRate = 5.0f;
				else if (forcedFrameRate == 5.0f)
					forcedFrameRate = 10.0f;
				else if (forcedFrameRate == 10.0f)
					forcedFrameRate = -1.0f;

				missionLineChanged = turn;
			}

			if (userInput->getKeyDown(KEY_C) && userInput->ctrl() && userInput->alt() && userInput->shift()) 
			{
				neverEndingStory = true;
				missionLineChanged = turn;
			}
			#endif
		}
	
		//---------------------------------------
		// The game believes we will drop well below par for a frame or two.
		// put the game into slo-mo so we don't lose any frames of animation.
		dynamicFrameTiming = true;
			
		//---------------------------------------
		//Save the game in-Mission if requested
		if (saveInMissionSave)
		{
            // sebi:
			//save("data" PATH_SEPARATOR "savegame" PATH_SEPARATOR "testgame.ims");
            char savegame_path[1024];
            S_snprintf(savegame_path, sizeof(savegame_path)/sizeof(savegame_path[0]), "%s" PATH_SEPARATOR "testgame.ims", savePath);
			save(savegame_path);
			saveInMissionSave = false;
		}

		//--------------------------------------------------
		// Update length of time scenario has been running.
		if (!missionInterface->isPaused() || MPlayer )
		{
			// wolfman-MC2X's airlift and supply carriers
			mc2xunits::update(frameLength);

			//First Frame we just set LastTimeGetTime.
			// After that, it increments based on System Time.
			// NOT the crazy GameOS frameRate.
			DWORD currentTimeGetTime = timeGetTime();
			if (gos_GetFixedFrameLength() > 0.0f)
			{
				// -bench: mission time follows the fixed step, so script
				// triggers fire on the same frame on every run
				scenarioTime += frameLength;
			}
			else if (LastTimeGetTime != 0xffffffff)
			{
				float milliseconds = currentTimeGetTime - LastTimeGetTime;
				scenarioTime += (milliseconds / 1000.0f);
			}
			LastTimeGetTime = currentTimeGetTime;

			soundSystem->clearIsPaused();
		}
		else
		{
			//Keep track of system time.  Just don't add it to scenarioTime!!
			DWORD currentTimeGetTime = timeGetTime();
			LastTimeGetTime = currentTimeGetTime;

			soundSystem->setIsPaused();
		}

		//--------------------------------------------------
		
		//------------------------------------------------------------------------
		// There is a TINYYYYYYYYYY chance this will never go if timeGetTime()
		// happens to return 0 (one millisecond every approx. 49 days). I can live
		// with that...

//		if (MPlayer && (MPlayer->startTime >= 0.0))
//			runningTime = (float)(gos_GetElapsedTime()) - MPlayer->startTime;
//		else if (MPlayer && (scenarioTime > 10.0))
//			Fatal(MissionStartTime, " runningTime is not working...why? ");

//		if (MPlayer)
//			actualTime = runningTime;
//		else
		//Try ALWAYS using SCENARIO Time.  This has been specially coded to be nummies!!
			actualTime = scenarioTime;

#if 0
		static bool tested = false;
		if ((scenarioTime > 15.0) && !tested) {
			tested = true;
			ABLFile* ablSaveFile;
			ABLi_saveEnvironment (ABLFile* ablFile) {

		}
#endif

		mcTextureManager->clearArrays();
		
		BenchStage("interface",ProfileTime(MCTimeInterfaceUpdate,missionInterface->update()));

		// VR and the touch screen: the controllers' command buttons and the
		// touch command bar are for here, not for typing in a menu's text box
		// or skipping a movie
		if (!missionInterface->isPaused() || missionInterface->isPausedWithoutMenu())
		{
			gos_VRMissionTakesOrders();
			gos_TouchMissionTakesOrders();
		}

		// -benchscenario: scripted battle and camera; after the interface
		// (input) and before the camera update, so its camera wins
		BenchDirector::update(missionFileName);
		// -benchfov: a headset-wide view for VR cost estimates. VR: what counts
		// as in view is what the player sees (planning/future-features/VR-FOV.md).
		// Every step: Camera::init and the mission scripts set their own.
		const float forcedFOV = (gos_GetBenchFOV() > 0.0f) ? gos_GetBenchFOV() : gos_GetVRFieldOfView();
		if (forcedFOV > 0.0f)
			eye->setFixedFieldOfView(forcedFOV);
		// VR: and it looks where the head does. Here, after the interface read
		// the pointer, which the frames since the last step projected through
		// the camera as it was until now.
		float vrHead[4];
		eye->setVRHead(gos_GetVRHead(vrHead) ? vrHead : NULL);

		BenchStage("camera",ProfileTime(MCTimeCameraUpdate,eye->update()));
		
		missionInterface->updateVTol();
		
		ProfileTime(MCTimeTerrainUpdate,land->update());

		//ALWAYS update weather AFTER the camera.  May change the lights!
		if (useNonWeaponEffects)
			ProfileTime(MCTimeWeatherUpdate,weather->update());		//Should the rain fall during a pause?
		
		missionInterface->updateWaypoints();

#ifdef USE_PATH_COST_TABLE
		GlobalMoveMap[0]->resetPathCostTable();
#endif
		if (gos_PathsOnWorker())
		{
			PathManager->queueForWorker();
		}
		else
		{
			BenchStage("paths",ProfileTime(MCTimePathManagerUpdate,PathManager->update()));
		}

		if (KillAmbientLight) {
	//		ambientRed<<16)+(ambientGreen<<8)+ambientBlue;
		}
		
		//-----------------------------------------------------------
		// Lastly, process the terrain geometry which loads textures
		// Must do this to keep from Locking during the updateRenders phase
		// Also reset the object flags because we recalc those during geometry!
		land->clearObjBlocksActive();
		land->clearObjVerticesActive();
		land->terrainTextures->update();


		BenchStage("terrain_geom",ProfileTime(MCTimeTerrainGeometry,land->geometry()));

		static const int benchObjects = gos_BenchStageId("objects");
		gos_BenchStageStart(benchObjects);
		if ( missionInterface->isPaused() && !MPlayer )
			ObjectManager->updateAppearancesOnly( true, true, true );
		else
			ObjectManager->update(true, true, true);
		// VR: terrain objects outside the game camera's view, drawn for the
		// head-tracked eyes: appearance only, the game update is as above
		if (gos_IsVR())
			ObjectManager->updateDrawnAppearances();
		gos_BenchStageStop(benchObjects);

		ProfileTime(MCTimeCraterUpdate,craterManager->update());
		
		//Do not UPDATE the textures during a pause.  
		//This uncaches things which only objectManager->update can cache back in!!!!!
		if ( !missionInterface->isPaused() || MPlayer )
			BenchStage("txm_update",ProfileTime(MCTimeTXMManagerUpdate,mcTextureManager->update()));

		//--------------------------------------
		// update sensor and contact managers...
		if (useSensors && ( !missionInterface->isPaused() || MPlayer ) )
			BenchStage("sensors",ProfileTime(MCTimeSensorUpdate, SensorManager->update()));

		if (useCollisions && ( !missionInterface->isPaused() || MPlayer ) )
			BenchStage("collisions",ProfileTime(MCTimeCollisionUpdate,ObjectManager->updateCollisions()));

		if (missionBrain)
		{
			if ( !missionInterface->isPaused() || MPlayer )
			{
				BenchStage("script",ProfileTime(MCTimeMissionScript,missionBrain->execute()));
				long missionResult = missionBrain->getInteger();
				if (missionResult == 9999)
					return(terminationResult = 9999);
				if (!MPlayer)
					terminationResult = missionResult;
			}
		}

		//----------------------------------------------------
		// Check is all player forces dead/disabled.
		if (!MPlayer && !terminationCounterStarted)
		{
			bool playerForceAllDead = true;
			for (long i=0;i<ObjectManager->getNumMovers();i++)
			{
				MoverPtr mover = ObjectManager->getMover(i);
				if (mover->getCommanderId() == Commander::home->getId())
					if (!mover->isDisabled() && !mover->isDestroyed() && mover->isOnGUI()) {
						playerForceAllDead = false;
						break;
					}
			}

			if (playerForceAllDead && !neverEndingStory)
			{
				terminationResult = mis_PLAYER_LOST_BIG;
				terminationCounterStarted = true;
				missionTerminationTime = actualTime + 5.0/*seconds*/;
			}
		}

		if (!neverEndingStory && terminationCounterStarted) 
		{
			if (missionTerminationTime <= actualTime) {
				if (ControlGui::instance->resultsDone()) {
					/* if the gui is finished rendering objective results then end it */
					scenarioResult = terminationResult;

					if ( !scenarioResult )
					{
						// mission brain frequently trashes the termination result
						if (!MPlayer) {
							int status = Team::home->objectives.Status();
							if (OS_SUCCESSFUL == status) 
								scenarioResult = mis_PLAYER_WIN_BIG;
							else
								scenarioResult = mis_PLAYER_LOST_BIG;
						}
					}

					// need to reset the termination result
				}
				else if (!MPlayer) {
					/* if all the player's dudes are dead then end it */
					bool playerForceAllDead = true;
					for (long i=0;i<ObjectManager->getNumMovers();i++)
					{
						MoverPtr mover = ObjectManager->getMover(i);
						if (mover->getCommanderId() == Commander::home->getId())
							if (!mover->isDisabled() && !mover->isDestroyed() && mover->isOnGUI()) {
								playerForceAllDead = false;
								break;
							}
					}

					if (playerForceAllDead)
					{
						terminationResult = mis_PLAYER_LOST_BIG;
						terminationCounterStarted = true;
						missionTerminationTime = actualTime + 5.0/*seconds*/;
					}
				}
			}
		} 
		else 
		{
			//As long as the ABL script returns -1, we won't do this.  NEEDED for Tutorials
			if (terminationResult != -1)
			{
				if (MPlayer) 
				{
					if (MPlayer->calcMissionStatus()) 
					{
						terminationCounterStarted = true;
						missionTerminationTime = actualTime + 5.0/*seconds*/;
						if (MPlayer->playerInfo[MPlayer->commanderID].winner)
							terminationResult = mis_PLAYER_WIN_BIG;
						else
							terminationResult = mis_PLAYER_LOST_BIG;

					}
				}
				else if (1 <= Team::home->objectives.Count()) 
				{
					int status = Team::home->objectives.Status();
					if (0 < Team::home->numPrimaryObjectives) 
					{
						if (OS_UNDETERMINED != status) 
						{
							if (!neverEndingStory)
							{
								if (OS_SUCCESSFUL == status) 
								{
									terminationResult = mis_PLAYER_WIN_BIG;
									terminationCounterStarted = true;
									missionTerminationTime = actualTime + 5.0/*seconds*/;
								} 
								else 
								{
									terminationResult = mis_PLAYER_LOST_BIG;
									terminationCounterStarted = true;
									missionTerminationTime = actualTime + 5.0/*seconds*/;
								}
							}
						}
					}
				}
			}
		}

		if (!MPlayer && !terminationCounterStarted)
		{
			if ((m_timeLimit != -1.0f) && (actualTime > m_timeLimit) && !neverEndingStory)
			{
				terminationResult = mis_PLAYER_LOST_BIG;
				terminationCounterStarted = true;
				missionTerminationTime = actualTime + 5.0/*seconds*/;
			}
		}

		if (userInput->getKeyDown(KEY_F) && !userInput->ctrl() && userInput->alt() && !userInput->shift())
		{
			showFrameRate ^= true;
			missionLineChanged = turn;
		}

#ifndef FINAL
		bool cheatWin = (userInput->getKeyDown(KEY_W) && userInput->shift() && userInput->ctrl() && userInput->alt());
		bool cheatLose = (userInput->getKeyDown(KEY_L) && userInput->shift() && userInput->ctrl() && userInput->alt()); 
		if (cheatWin)
			scenarioResult = mis_PLAYER_WIN_BIG;
		else if (cheatLose)
			scenarioResult = mis_PLAYER_LOST_BIG;

		//FORCE these to play to thwart any ABL bugs.
		// OPPOSITE for a reason!!!!!!!!
		// Duane decided to switch the order for our conveniance.  Thanks!!
		if ((terminationResult) && (terminationResult != -1) && (terminationResult < mis_PLAYER_DRAW))
		{
			soundSystem->playDigitalMusic(WIN_TUNE_0);
		}
		else if (terminationResult > mis_PLAYER_DRAW)
		{
			soundSystem->playDigitalMusic(LOSE_TUNE_0);
		}

		if (showFrameRate)
		{
			char text[1024];
			sprintf(text,"FrameRate: %f",1.0f/frameLength);
		
			DWORD width, height;
			Stuff::Vector4D moveHere;
			moveHere.x = 0.0f;
			moveHere.y = 0.0f;
		
			gos_TextSetAttributes (gosFontHandle, 0, gosFontScale, false, true, false, false);
			gos_TextStringLength(&width,&height,text);
		
			moveHere.z = width;
			moveHere.w = height;
		
			globalFloatHelp->setFloatHelp(text,moveHere,SD_GREEN,XP_BLACK,1.0f,true,false,false,false);
		}
#endif

#ifdef LAB_ONLY
		MCTimeMissionTotal 		= MCTimeTerrainUpdate +
									MCTimeCameraUpdate +
									MCTimeWeatherUpdate + 
									MCTimePathManagerUpdate +
									MCTimeRunBrainUpdate +
									MCTimePath1Update + 
									MCTimePath2Update + 
									MCTimePath3Update + 
									MCTimePath4Update + 
									MCTimePath5Update + 
									MCTimeCalcPath1Update +
									MCTimeCalcPath2Update +
									MCTimeCalcPath3Update +
									MCTimeCalcPath4Update +
									MCTimeCalcPath5Update +
									MCTimeCalcGoal1Update + 
									MCTimeCalcGoal2Update + 
									MCTimeCalcGoal3Update + 
									MCTimeCalcGoal4Update + 
									MCTimeCalcGoal5Update + 
									MCTimeCalcGoal6Update + 
									MCTimeTerrainGeometry +
									MCTimeInterfaceUpdate +
									MCTimeCraterUpdate +
									MCTimeTXMManagerUpdate +
									MCTimeSensorUpdate +
									MCTimeLOSUpdate +
									MCTimeCollisionUpdate +
									MCTimeMissionScript+ 
									MCTimeTerrainObjectsUpdate +
									MCTimeMechsUpdate +
									MCTimeVehiclesUpdate +
									MCTimeTurretsUpdate +
									MCTimeAllElseUpdate;
#endif
	}

	return scenarioResult;
}

//----------------------------------------------------------------------------------

long Mission::getStatus (void) {

	if (terminationCounterStarted)
		return(terminationResult);
	return(mis_PLAYING);
}

//----------------------------------------------------------------------------------
// VR: the controller's ray picks in the world (VR plan, Phase 3). The ray
// meets a unit (a sphere about each mover, so pointing at a mech's body picks
// it) or else the ground; that point, projected through the game camera, is
// where the mouse goes, so the game's own picking and orders work as they
// are. Points the game camera does not see cannot be picked, nor can ground
// outside the terrain window: nothing is drawn there, and the game only knows
// the window's tiles (Camera::inverseProject). Units out there are drawn, and
// picking one goes by its screen bounds, so they can.
static float vrGroundHeight (void*, float x, float y)
{
	// off the map there is no ground: getTerrainElevation would say 0 there,
	// and the ray would meet a flat plane beyond the edge
	const Stuff::Vector3D position(x,y,0.0f);
	if (!Terrain::IsValidTerrainPosition(position) || !land->isInWindow(position))
		return -1.0e6f;
	return land->getTerrainElevation(position);
}

//VR: the point in the world the controller's ray picked this frame, for the
//orders (vrWorldPickPoint): the mouse goes where it shows on the game
//camera's screen, but finding the ground under the mouse again goes through
//the terrain's tiles and can land elsewhere, far off on the tabletop
static bool vrPickValid = false;
static Stuff::Vector3D vrPickPoint;

bool vrWorldPickPoint (Stuff::Vector3D &point)
{
	if (!vrPickValid)
		return false;
	point = vrPickPoint;
	return true;
}

//VR on the tabletop: how much of the game's screen about its centre the
//interface leaves clear, which the game camera keeps the table inside
//(Camera::setCameraOrigin), so no point on the table shows under the panel,
//where picking it would click the panel; measured once a second, as buttons
//come and go
extern float vrTableClearRadius;

static bool vrPanelAt (int x, int y, void *missionGui)
{
	return ((MissionInterfaceManager *)missionGui)->isOverPanel(x,y);
}

static void vrMeasureTableClear (MissionInterfaceManager *missionGui)
{
	static long framesToMeasure = 0;
	if (!gos_GetVRTabletop() || !missionGui || --framesToMeasure > 0)
		return;
	framesToMeasure = 60;
	const float radius = vr_eye::clearRadius(Environment.screenWidth,Environment.screenHeight,vrPanelAt,missionGui);
	if (radius != vrTableClearRadius && gos_VRPickLog())
		printf("[VR] the interface leaves %.0f pixels clear about the screen's centre\n",radius);
	vrTableClearRadius = radius;
}

static void vrPickWorld (MissionInterfaceManager *missionGui)
{
	vrMeasureTableClear(missionGui);
	vrPickValid = false;
	float position[3], orientation[4];
	if (!gos_GetVRPointerRay(position,orientation))
		return;
	//a phone's tabletop: a finger on the interface drawn over the battle
	//picks nothing, and the mouse stays under it
	float touchX = 0.0f, touchY = 0.0f;
	if (gos_GetVRTouchPoint(&touchX,&touchY) && missionGui &&
		missionGui->isOverInterface((long)(touchX * Environment.screenWidth),(long)(touchY * Environment.screenHeight)))
	{
		gos_SetVRWorldPointer(false,0.0f,0.0f,0.0f);
		return;
	}
	Stuff::Vector3D origin, direction;
	float unitsPerMetre = 1.0f;
	if (!eye || !land || !eye->vrRayToWorld(position,orientation,origin,direction,unitsPerMetre))
	{
		gos_SetVRWorldPointer(false,0.0f,0.0f,0.0f);
		return;
	}
	const float o[3] = {origin.x, origin.y, origin.z};
	const float d[3] = {direction.x, direction.y, direction.z};

	float best = 0.0f;
	bool hit = vr_controls::rayHitsGround(o,d,vrGroundHeight,NULL,32.0f,8000.0f,best);
	Stuff::Vector3D target(o[0] + best * d[0], o[1] + best * d[1], o[2] + best * d[2]);
	// how far along the ray the pointer's dot is drawn: where it hit, except
	// on a unit, where it is level with the unit's centre (the ray's nearest
	// point to it), not on the pick sphere up to 7 m in front of it
	float shown = best;
	// the smallest unit sphere: a medium mech's (half of 10 to 12 m, times
	// 1.2), about 7 m. Small units at their own size were hard to hit. The
	// nearest sphere along the ray wins, so a big one does not hide a unit
	// in front of it.
	const float kMinPickRadius = 30.0f * 1.2f;
	for (long i=0;i<ObjectManager->getNumMovers();i++)
	{
		MoverPtr mover = ObjectManager->getMover(i);
		if (!mover || !mover->getExists() || mover->isDestroyed())
			continue;
		// a sphere about the box the unit's selection box is projected from,
		// so the point the game's picking gets is on the unit whatever its
		// size or height: power armour, a copter in flight. Without a box: a
		// mech is 10 to 12 m tall, a vehicle about 4 m (0.2 m a world unit).
		float c[3] = {0.0f, 0.0f, 0.0f};
		float radius = 0.0f;
		AppearancePtr appearance = mover->getAppearance();
		Stuff::Vector3D corner0, corner1;
		// (an empty box, never filled from a shape, would aim at the feet)
		if (appearance && appearance->worldSelectBox(corner0,corner1) && (corner0.z != corner1.z))
		{
			const float lo[3] = {corner0.x, corner0.y, corner0.z};
			const float hi[3] = {corner1.x, corner1.y, corner1.z};
			// no smaller than a mech's sphere (below): infantry, power armour
			// and light vehicles are as easy to point at as a medium mech,
			// and the aim point is still the box's centre
			vr_controls::boxPickSphere(lo,hi,kMinPickRadius,c,radius);
		}
		else
		{
			const float halfHeight = mover->isMech() ? 30.0f : 12.0f;
			const Stuff::Vector3D position = mover->getPosition();
			c[0] = position.x;
			c[1] = position.y;
			c[2] = position.z + halfHeight;
			radius = halfHeight * 1.2f;
			if (radius < kMinPickRadius)
				radius = kMinPickRadius;
		}
		float distance = 0.0f;
		if (vr_controls::rayHitsSphere(o,d,c,radius,distance) && (!hit || (distance < best)))
		{
			hit = true;
			best = distance;
			target = Stuff::Vector3D(c[0],c[1],c[2]);
			const float alongToCentre = (c[0] - o[0]) * d[0] + (c[1] - o[1]) * d[1] + (c[2] - o[2]) * d[2];
			shown = (alongToCentre > distance) ? alongToCentre : distance;
		}
	}
	// buildings: a ray meeting a wall must stop there, or the point it picks is
	// the ground behind, off the building on the game camera's screen. What the
	// game's picking skips (trees, rock clumps) does not stop it either.
	const Stuff::Vector3D rayOrigin(o[0],o[1],o[2]), rayDirection(d[0],d[1],d[2]);
	const long maxObjects = ObjectManager->getMaxObjects();
	for (long handle=1;handle<=maxObjects;handle++)
	{
		GameObjectPtr obj = ObjectManager->get(handle);
		if (!obj || !obj->getExists() || obj->isMover() || obj->isDestroyed() ||
			(obj->getObjectClass() == TREE) || (obj->getDamageLevel() == 36000000))
			continue;
		AppearancePtr appearance = obj->getAppearance();
		float distance = 0.0f;
		Stuff::Vector3D aimAt;
		if (appearance && appearance->canBeSeen() && appearance->worldRayHit(rayOrigin,rayDirection,distance,aimAt) &&
			(!hit || (distance < best)))
		{
			hit = true;
			best = distance;
			shown = distance;
			target = aimAt;
		}
	}

	Stuff::Vector4D screen(0.0f,0.0f,0.0f,0.0f);
	// in front: a hand pointing away from where the head looks would mirror
	const bool onScreen = hit && eye->isInFront(target) && eye->projectZ(target,screen);
	// the pick about once a second (gos_VRPickLog: MC2_XR_PICK_LOG=1)
	static int logCount = 0;
	if (gos_VRPickLog() && ((logCount++ % 72) == 0))
	{
		Stuff::Vector3D camera = eye->getPosition();
		printf("[VR] pick: ray (%.0f %.0f %.0f) dir (%.2f %.2f %.2f), %s at %.0f -> (%.0f %.0f %.0f), screen %s (%.0f %.0f z %.3f w %.5f of %ld x %ld), camera looks at (%.0f %.0f %.0f)\n",
			o[0],o[1],o[2],d[0],d[1],d[2],hit ? "hit" : "no hit",best,target.x,target.y,target.z,
			onScreen ? "on" : "off",screen.x,screen.y,screen.z,screen.w,
			(long)Environment.screenWidth,(long)Environment.screenHeight,camera.x,camera.y,camera.z);
	}
	if (!onScreen)
	{
		gos_SetVRWorldPointer(false,0.0f,0.0f,0.0f);
		return;
	}
	gos_SetVRWorldPointer(true,screen.x / Environment.screenWidth,screen.y / Environment.screenHeight,
		shown / unitsPerMetre);
	vrPickValid = true;
	vrPickPoint = target;
}

//----------------------------------------------------------------------------------

long Mission::render (void)
{
	if (active)
	{
		unsigned char tempAmbientLight[3];
		if (KillAmbientLight) {
			tempAmbientLight[0] = eye->ambientRed;
			tempAmbientLight[1] = eye->ambientGreen;
			tempAmbientLight[2] = eye->ambientBlue;
			eye->ambientRed = 0xFF;
			eye->ambientGreen = 0xFF;
			eye->ambientBlue = 0xFF;
		}
		BenchStage("world_render",eye->renderWorld());
		vrPickWorld(missionInterface);
	
		//-----------------------------------------------------
		// FOG time.  Set Render state to FOG on!
		DWORD fogColor = eye->fogColor;
		if (useFog)
		{
			gos_SetRenderState( gos_State_Fog, fogColor);
		}
		else
		{
			gos_SetRenderState( gos_State_Fog, 0);
		}
		
		gos_SetRenderState( gos_State_Fog, 0);
		
		static const int benchUiRender = gos_BenchStageId("ui_render");
		gos_BenchStageStart(benchUiRender);
		currentFloatHelp = 0;

		if (gos_VRHudDue())
		{
			FloatHelp::renderAll();
	
			if (missionInterface)
				missionInterface->render();
		}
		gos_BenchStageStop(benchUiRender);

		if (KillAmbientLight) {
			eye->ambientRed = tempAmbientLight[0];
			eye->ambientGreen = tempAmbientLight[1];
			eye->ambientBlue = tempAmbientLight[2];
		}
		
		//reset the TGL RAM pools.
		colorPool->reset();
		vertexPool->reset();
		facePool->reset();
		shadowPool->reset();
		trianglePool->reset();
	}
		
	return scenarioResult;
}

//----------------------------------------------------------------------------------
float applyDifficultySkill (float chance, bool isPlayer)
{
	if (isPlayer)
	{
		switch (GameDifficulty)
		{
			case 0:			//Easy
			case 1:			//Medium
			case 2:			//Hard
			case 3:			//Really Hard
				chance *= (float(globalPlayerSkills[GameDifficulty]) / 100.0);
				return(chance);
				break;

			default:
				return (chance);
				break;
		}
	}
	else
	{
		switch (GameDifficulty)
		{
			case 0:			//Easy
			case 1:			//Medium
			case 2:			//Hard
			case 3:			//Really Hard
				chance *= (float(globalEnemySkills[GameDifficulty]) / 100.0);
				return(chance);
				break;

			default:
				return(chance);
				break;
		}
	}
}

//----------------------------------------------------------------------------------
float applyDifficultyWeapon (float dmg, bool isPlayer)
{
	if (isPlayer)
	{
		switch (GameDifficulty)
		{
			case 0:			//Easy
			case 1:			//Medium -- NO CHANGE!
			case 2:			//Hard
			case 3:			//Very Hard
				dmg *= (float(globalPlayerWeapons[GameDifficulty]) / 100.0);
				break;
				
			default:
				break;
		}
	}
	else
	{
		switch (GameDifficulty)
		{
			case 0:			//Easy
			case 1:			//Medium -- NO CHANGE!
			case 2:			//Hard
			case 3:			//Very Hard
				dmg *= (float(globalEnemyWeapons[GameDifficulty]) / 100.0);
				break;
				
			default:
				break;
		}
	}

	//------------------------------------------------------------------
	// Must keep damage an integral part of .25 or bad things happen
	// In theory only needed for Multiplayer but better safe then...
	if (((float)((long)(dmg / 0.25)) * 0.25) != dmg)
	{
		dmg = ((float)((long)(dmg / 0.25)) * 0.25);
	}

	if (dmg < 0.0)
		dmg = 0.0;

	if (dmg > 255.0)
		dmg = 255.0;
		
	return dmg;
}

//----------------------------------------------------------------------------------
void InitDifficultySettings (FitIniFile *gameSystemFile)
{
	long result = gameSystemFile->seekBlock("DifficultySettings");
	gosASSERT(result == NO_ERR);
	
	result = gameSystemFile->readIdLongArray("PlayerSkills", globalPlayerSkills,4);
	gosASSERT(result == NO_ERR);
	
	result = gameSystemFile->readIdLongArray("EnemySkills",globalEnemySkills,4);
	gosASSERT(result == NO_ERR);
	
	result = gameSystemFile->readIdLongArray("PlayerWeapons",globalPlayerWeapons,4);
	gosASSERT(result == NO_ERR);
	
	result = gameSystemFile->readIdLongArray("EnemyWeapons",globalEnemyWeapons,4);
	gosASSERT(result == NO_ERR);
}	

//--------------------------------------------------
// Game System Constants -- Definitions here.
float maxVisualRange = 0.0;
unsigned long MaxTreeLOSCellBlock = 0;
float MaxVisualRadius = 0.0;
float fireVisualRange = 0.0;
extern float WeaponRange[];						//MOVER
extern float DefaultAttackRange;				//MOVER
float baseSensorRange = 0.0;
extern long visualRangeTable[];

extern unsigned char godMode;		//Can I simply see everything, enemy and friendly?
unsigned char revealTacMap = 0;		//Is Tacmap always revealed?
unsigned char footPrints = 0;		//Do we use/draw footprints?
bool CantTouchThis = false;

long tonnageDivisor = 1.0;			//Amount we divide tons under drop weight by to calc resource bonus
long resourcesPerTonDivided = 0;	//Tons per above divided number

float MineDamage = 0.0;			//Damage mine does per tile
float MineSplashDamage = 0.0;	//Damage mine explosion does to all in tile.
float MineSplashRange = 0.0;	//Range of Splash Damage
long MineExplosion = -1;		//Object ID of mine explosion
long MineLayThrottle = 0;		//Throttle setting of mine Layer
long MineSweepThrottle = 0;		//Throttle setting of mine sweeper
float StrikeWaitTime = 0.0f;	//Time between aerospace Spotter strike calls
float StrikeTimeToImpact = 0.0f;//Time it takes air strike to come in.
float MineWaitTime = 0.0;		//Time Mine Layer must sit in Tile before mine is laid.

long totalSmokeSpheres = 0;			//Maximum number of smoke spheres in world.
long totalSmokeShapeSize = 0;		//Amount we allocate to smoke heap for spheres/textures.

long maxFiresBurning = 0;			//Maximum number of fires allowed in world.
float maxFireBurnTime = 0.0;		//Maximum time a fire can be burning before it dies out.

bool force64MB = TRUE;				//Do we have between 64 and 32 Mb of memory?
bool force32Mb = FALSE;				//Do we have 32Mb of memory only?

float InfluenceRadius = -1.0;		//Capture Radius
float InfluenceTime = 0.0;			//Time inside to Capture

//----------------------------------------------------------------------------------

void Mission::createPartObject (long partIndex, MoverPtr mover) {

	//-----------------------------------
	// All parts are movers in this game!
	
	//------------------------------------------------------------------
	// Create the object -- If object is Not DESTROYED Already OR
	// it doesn't exist yet.  (parts[i].object = NULL
	//
	// This could NEVER have worked.  Destroyeds still need to be created.  Otherwise,
	// why is there code inside this IF which checks if destroyed?  I blame Glenn's Crazy Bracing Style!
	// Create the part just like always, just start it disabled.
	// 
	// If the mech is not on OUR team, you can recover it during the mission.
	// If the mech IS on our team, it starts shutdown and NOT added to Heidi's interface.
	// When we get close enough to it, it adds itself to Heidi's world and we can command it!
	if (parts[partIndex].objectWID == 0) 
	{
		ObjectTypePtr objType = ObjectManager->getObjectType(parts[partIndex].objNumber);
		Assert(objType != NULL, partIndex, " Mission.createPartObject: unable to get objType ");
		parts[partIndex].objectWID = mover->getWatchID();
		mover->init(true, objType);
		mover->setAwake(parts[partIndex].active ? true : false);
		mover->setHandle(ObjectManager->getHandle(mover));

		//----------------------------------------------
		// Load the profile data into the game object...
		// This is MONDO DIFFERENT NOW.
		// Profiles are in the mech's CSV file.  You should just init with mover with
		// the variant number and the rest is done in the mover itself.
		//
		// Heidi, this is what needs to change in the mission.fit files!
		// -fs 12/7/99		A date which will live in Infamy.
		// Must also load Ground Vehicles the OLDen WAY until further notice.
		switch (mover->getObjectClass()) 
		{
			case BATTLEMECH: 
				mover->init(parts[partIndex].variantNum);		
				break;

			case GROUNDVEHICLE:
			case ELEMENTAL:
			{
				// object2.pak or, for an Omnitech type number, its loose .fit
				{
					//--------------------------------------------------------
					// All new code here.  This will ask the objectType it is
					// loading what kind of objectType it is and create it
					// based on that instead of objTypeNum.
					FitIniFile profileFile;
					long result = ObjectTypeManager::openProfile(parts[partIndex].objNumber, profileFile);
					if (result != NO_ERR)
						STOP((" Mission.createPartObject: can't open file "));

					if (result == NO_ERR) 
					{
						//-------------------------------------------
						result = mover->init(&profileFile);
						if (result != NO_ERR)
							STOP((" Mission.createPartObject: bad Profile File "));
					}
					
					profileFile.close();
				}
			}
			break;
		}

		mover->setPilotHandle(parts[partIndex].pilot);
		mover->setTeamId(parts[partIndex].teamId, true);
		mover->setSquadId(parts[partIndex].squadId);
		mover->calcWeaponEffectiveness(TRUE);
		mover->calcWeaponEffectiveness(FALSE);
		
		if (parts[partIndex].controlType == CONTROL_PLAYER)
			mover->setControl(CONTROL_PLAYER);
		else if (MPlayer)
			mover->setControl(MPlayer->isServer() ? CONTROL_AI : CONTROL_NET);
		else
			mover->setControl(CONTROL_AI);

		mover->setPosition(parts[partIndex].position);
		mover->setLastValidPosition(parts[partIndex].position);
		mover->setRotation(parts[partIndex].rotation);
		mover->setCommanderId(parts[partIndex].commanderID);

		switch (mover->getObjectClass()) {
			case BATTLEMECH: {
				((BattleMechPtr)mover)->captureable = parts[partIndex].captureable;

				//-----------------------------------------
				// Make sure the pilot paints his Mech!
				// Use editor colors UNLESS this is on Commander::home
				AppearancePtr myActor = mover->getAppearance();

				if (MPlayer)
					myActor->resetPaintScheme( MPlayer->colors[MPlayer->playerInfo[mover->commanderId].stripeColor],
											   MPlayer->colors[MPlayer->playerInfo[mover->commanderId].stripeColor],
											   MPlayer->colors[MPlayer->playerInfo[mover->commanderId].baseColor[BASECOLOR_TEAM]]);
				else {
					if (mover->getCommanderId() == Commander::home->getId())
						myActor->resetPaintScheme(prefs.highlightColor, prefs.highlightColor, prefs.baseColor);
					else
						myActor->resetPaintScheme(parts[partIndex].highlightColor1,
												parts[partIndex].highlightColor2,
												parts[partIndex].baseColor);
					//myActor->setGesture(parts[partIndex].gestureId);  DOn't do this unless you want the mechs to start shutdown and power up!
				}
				}
				break;
			case GROUNDVEHICLE: {
				AppearancePtr myActor = mover->getAppearance();
				if (MPlayer)
					myActor->resetPaintScheme(MPlayer->colors[MPlayer->playerInfo[mover->commanderId].stripeColor],
											  MPlayer->colors[MPlayer->playerInfo[mover->commanderId].stripeColor],
											  MPlayer->colors[MPlayer->playerInfo[mover->commanderId].baseColor[BASECOLOR_TEAM]]);
				else {
					if (mover->getCommanderId() == Commander::home->getId())
						myActor->resetPaintScheme(prefs.highlightColor, prefs.highlightColor, prefs.baseColor);
					else
						myActor->resetPaintScheme(parts[partIndex].highlightColor1,
												  parts[partIndex].highlightColor2,
												  parts[partIndex].baseColor);
					//myActor->setGesture(parts[partIndex].gestureId);  DOn't do this unless you want the mechs to start shutdown and power up!
				}
				}
				break;
			case ELEMENTAL:
				break;
		}

		//-----------------------------------------------------------------
		// Set object Unique ID to be Part Number
		//parts[i].object->setIdNumber(i);

		if (MPlayer) {
			MPlayer->addToMoverRoster((MoverPtr)ObjectManager->getByWatchID(parts[partIndex].objectWID));
			MPlayer->addToPlayerMoverRoster(parts[partIndex].commanderID, (MoverPtr)ObjectManager->getByWatchID(parts[partIndex].objectWID));
			if (parts[partIndex].commanderID == MPlayer->commanderID)
				MPlayer->addToLocalMovers((MoverPtr)ObjectManager->getByWatchID(parts[partIndex].objectWID));
		}

		if (parts[partIndex].exists) 
		{
			mover->setExists(true);
		}
		else
			mover->setExists(false);

		if (parts[partIndex].destroyed) 
		{
			if (mover->getCommanderId() == Commander::home->getId())
			{
				mover->setStatus(OBJECT_STATUS_SHUTDOWN);
				mover->startDisabled = false;
				mover->setOnGUI(false);		//Even for non-player Team Parts.  It only FALSE if we link up with it later!!!!!
			}
			else
			{
				mover->setStatus(OBJECT_STATUS_DISABLED);
				mover->disable( UNDETERMINED_DEATH );
				mover->startDisabled = true;
				if (mover->sensorSystem)
					mover->sensorSystem->disable();
				mover->setOnGUI(true);		//Even for non-player Team Parts.  It only FALSE if we link up with it later!!!!!
			}
		}
		else
		{
			mover->setOnGUI(true);		//Even for non-player Team Parts.  It only FALSE if we link up with it later!!!!!
		}
	}
}

//---------------------------------------------------------------------------
long Mission::addMover (MoverInitData* moverSpec) {
	
	//--------------------------------------
	// Load the mechwarrior into the mech...
	MechWarriorPtr pilot = MechWarrior::newWarrior();
	if (!pilot)
		STOP(("Too many pilots in this mission!"));

	FullPathFileName pilotFullFileName;
	pilotFullFileName.init(warriorPath, moverSpec->pilotFileName, ".fit");
			
	FitIniFile* pilotFile = new FitIniFile;
	gosASSERT(pilotFile != NULL);
		
	long result = pilotFile->open(pilotFullFileName);
	gosASSERT(result == NO_ERR);
	result = pilot->init(pilotFile);
	gosASSERT(result == NO_ERR);

	pilotFile->close();
	delete pilotFile;
	pilotFile = NULL;

	//Copy logistics data to pilot AFTER loading old data.
	// ONLY if we overrode the data in logistics!!
	if (moverSpec->overrideLoadedPilot)
	{
		pilot->skills[MWS_GUNNERY] = pilot->skillRank[MWS_GUNNERY] = moverSpec->gunnerySkill;
		pilot->skills[MWS_PILOTING] = pilot->skillRank[MWS_PILOTING] = moverSpec->pilotingSkill;
		memcpy(pilot->specialtySkills,moverSpec->specialtySkills,sizeof(bool) * NUM_SPECIALTY_SKILLS);
		pilot->calcRank();
	}

	//*********************
	// NOTE: Need to send packet to other players in MP with new pilot and
	// mover data!
	//*********************

	long numErrors, numLinesProcessed;
	FullPathFileName brainFullFileName;
	if (MPlayer) {
		pilot->setBrainName("pbrain");
		brainFullFileName.init(warriorPath, "pbrain", ".abl");
		}
	else {
		pilot->setBrainName(moverSpec->brainFileName);
		brainFullFileName.init(warriorPath, moverSpec->brainFileName, ".abl");
	}
		
	long moduleHandle = ABLi_preProcess(brainFullFileName, &numErrors, &numLinesProcessed);
	gosASSERT(moduleHandle >= 0);
	pilot->setBrain(moduleHandle);

/*
typedef struct _MoverInitData {
	char			pilotFileName[50];
	char			brainFileName[50];
	char			profileName[50];
	long			objNumber;
	unsigned long	controlType;
	unsigned long	controlDataType;
	unsigned long	variant;
	float			position[2];
	long			rotation;
	char			teamID;
	char			commanderID;
	long			paintScheme;
	bool			active;
	bool			exists;
	char			icon;
	bool			capturable;
} MoverInitData;
*/
			//parts[i].gestureId = 2; // this has never changed
	ObjectTypePtr objType = ObjectManager->loadObjectType(moverSpec->objNumber);
	if (!objType)
		objType = ObjectManager->getObjectType(moverSpec->objNumber);
	if (objType) {
		MoverPtr mover = NULL;
		switch (objType->getObjectTypeClass()) {
			case BATTLEMECH_TYPE:
				mover = (MoverPtr)ObjectManager->newMech();
				break;
			case VEHICLE_TYPE:
				mover = (MoverPtr)ObjectManager->newVehicle();
				break;
		}

		if (mover) 
		{
			mover->init(true, objType);
			mover->setAwake(moverSpec->active);
			mover->setHandle(ObjectManager->getHandle(mover));

			//----------------------------------------------
			// Load the profile data into the game object...
			// This is MONDO DIFFERENT NOW.
			// Profiles are in the mech's CSV file.  You should just init with mover with
			// the variant number and the rest is done in the mover itself.
			//
			// Heidi, this is what needs to change in the mission.fit files!
			// -fs 12/7/99		A date which will live in Infamy.
			// Must also load Ground Vehicles the OLDen WAY until further notice.
			switch (mover->getObjectClass()) {
				case BATTLEMECH: 
					mover->init(moverSpec->variant);		
					break;
				case GROUNDVEHICLE:
				case ELEMENTAL:	
				{
					// object2.pak or, for an Omnitech type number, its loose .fit
					{
						//--------------------------------------------------------
						// All new code here.  This will ask the objectType it is
						// loading what kind of objectType it is and create it
						// based on that instead of objTypeNum.
						FitIniFile profileFile;
						long result = ObjectTypeManager::openProfile(moverSpec->objNumber, profileFile);
						if (result != NO_ERR)
							STOP((" Mission.createPartObject: can't open file "));
	
						if (result == NO_ERR) 
						{
							//-------------------------------------------
							result = mover->init(&profileFile);
							if (result != NO_ERR)
								STOP((" Mission.createPartObject: bad Profile File "));
						}
						
						profileFile.close();
					}
				}
				break;
			}

			mover->setPilotHandle(pilot->getIndex());
			mover->setTeamId(moverSpec->teamID, true);
			mover->calcWeaponEffectiveness(true);
			mover->calcWeaponEffectiveness(false);
		
			if (moverSpec->controlType == CONTROL_PLAYER)
				mover->setControl(CONTROL_PLAYER);
			else if (MPlayer)
				mover->setControl(MPlayer->isServer() ? CONTROL_AI : CONTROL_NET);
			else
				mover->setControl(CONTROL_AI);

			mover->setPosition(moverSpec->position);
			mover->setLastValidPosition(moverSpec->position);
			mover->setRotation(moverSpec->rotation);
			mover->setCommanderId(moverSpec->commanderID);

			switch (mover->getObjectClass()) {
				case BATTLEMECH: {
					((BattleMechPtr)mover)->captureable = moverSpec->capturable;
					//-----------------------------------------
					// Make sure the pilot paints his Mech!!			
					AppearancePtr myActor = mover->getAppearance();
					myActor->resetPaintScheme(moverSpec->highlightColor1,
											moverSpec->highlightColor2,
											moverSpec->baseColor);
					//myActor->setGesture(moverSpec->gestureID);  Don't do this unless you want things to start shutdown and power up!
					}
					break;
				case GROUNDVEHICLE:	{
					AppearancePtr myActor = mover->getAppearance();
					myActor->resetPaintScheme(moverSpec->highlightColor1,
											moverSpec->highlightColor2,
											moverSpec->baseColor);
					}
					break;
				case ELEMENTAL:
					break;
			}

			//-----------------------------------------------------------------
			// Set object Unique ID to be Part Number
			//parts[i].object->setIdNumber(i);

			if (MPlayer) {
				MPlayer->addToMoverRoster(mover);
				MPlayer->addToPlayerMoverRoster(moverSpec->commanderID, mover);
				if (moverSpec->commanderID == MPlayer->commanderID)
					MPlayer->addToLocalMovers(mover);
			}

			if (moverSpec->exists)
				mover->setExists(true);
			else
				mover->setExists(false);

			//---------------------------------------------------------------------------------
			// If we're not playing multiplayer, make sure all home commander movers have their
			// localMoverId set to 0, so the iface can at least check if a mover is player
			// controlled...
			if (!MPlayer && (Commander::home->getId() == moverSpec->commanderID))
				mover->setLocalMoverId(0);

			ObjectManager->modifyMoverLists(mover, MOVERLIST_ADD);
			Team::teams[moverSpec->teamID]->addToRoster(mover);
			missionInterface->addMover(mover);

			for (long i = 0; i < ObjectManager->getNumMovers(); i++) {
				MoverPtr curMover = ObjectManager->getMover(i);
				if (!curMover->isDisabled()) {
					if (curMover->sensorSystem)
						curMover->sensorSystem->scanMover(mover);
					if ( curMover->getPilot() )
						curMover->getPilot()->triggerAlarm(PILOT_ALARM_NEW_MOVER, mover->getWatchID());
				}
			}
	
			if (moverSpec->numComponents > 0) {
				if (mover->getObjectClass() != BATTLEMECH)
					STOP(("LogisticsMech was not a MECH!!"));
				((BattleMechPtr)mover)->resetComponents(moverSpec->numComponents, moverSpec->components);
			}	

            // sebi: !NB
            // set it so that object wil be drawn!!!
            // currently seems that newly created gvehicl wilnot be drawn because isOnGui set to false
            // (actually it was not initialized at all until I added it to GroundVehicle::init)
            // and if isOnGui == false, then alphaValue will be set to 0x00 (see gvehicl.cpp) and renderer will not render it because
            // there is no case in MC_TextureManager::renderLists() for only MC2_DRAWALPHA flag
            // how it works on Windows... who knows.
			mover->setOnGUI(true);

			return(mover->getHandle());
		}
	}
	else
		return -1;

	return(0);
}

//---------------------------------------------------------------------------

long Mission::addMover (MoverInitData* moveSpec, LogisticsMech* mechData)
{
	//OK, whole new ballgame here.
	// First, convert Heidi data to MoverInitData.
	// Then, create Mech using this data.
	// Then, Replace components to match logisticsMech Components.
	// Then, it should be good to go.
  
	MoverInitData mData;
	memset(&mData,0,sizeof(MoverInitData));
	
	copyBounded(mData.pilotFileName,mechData->getPilot()->getFileName());
	strcpy(mData.brainFileName,"pbrain");
	copyBounded(mData.csvFileName,mechData->getFileName());
	
	mData.rosterIndex = 255;
	mData.objNumber = mechData->getFitID();
	mData.controlType = moveSpec->controlType;
	mData.controlDataType = moveSpec->controlDataType;
	mData.variant = moveSpec->variant;
	mData.position.x = moveSpec->position.x;
	mData.position.y = moveSpec->position.y; 
	mData.position.z = moveSpec->position.z; 
	mData.rotation = moveSpec->rotation;
	mData.teamID = moveSpec->teamID;
	mData.commanderID = moveSpec->commanderID;
	mData.baseColor = moveSpec->baseColor;
	mData.highlightColor1 = moveSpec->highlightColor1;
	mData.highlightColor2 = moveSpec->highlightColor2;
	mData.gestureID = 2;
	mData.active = true;
	mData.exists = true;
	mData.icon = 0;
	mData.capturable = false;
	mData.overrideLoadedPilot = moveSpec->overrideLoadedPilot;
	mData.gunnerySkill = moveSpec->gunnerySkill;
	mData.pilotingSkill = moveSpec->pilotingSkill;
	memcpy(mData.specialtySkills,moveSpec->specialtySkills,sizeof(bool) * NUM_SPECIALTY_SKILLS);

	long moverHandle = addMover(&mData);

	//Now take the moverHandle and change the component data to match Heidi's passed logisticsMech.
	MoverPtr mMech = (MoverPtr)ObjectManager->get(moverHandle);
	if (mMech->getObjectClass() != BATTLEMECH)
		STOP(("LogisticsMech was not a MECH!!"));

	copyBounded( ((BattleMech*)mMech)->variantName, mechData->getName() );
		
	long totalComponents = mechData->getComponentCount();

	long *componentList = NULL;
	
	if ( totalComponents )
	{
		componentList = (long *)systemHeap->Malloc(sizeof(long) * totalComponents);
	
		long otherCount = totalComponents;
		mechData->getComponents(otherCount, componentList);

		if (otherCount != totalComponents)
			STOP(("Heidi's getComponentCount does not agree with count returned from getComponents"));

	}
	
	
	((BattleMechPtr)mMech)->resetComponents(totalComponents,componentList);
	
	return moverHandle;
}

//---------------------------------------------------------------------------

void DEBUGWINS_removeGameObject (GameObjectPtr obj);

long Mission::removeMover (MoverPtr mover) {

	DEBUGWINS_removeGameObject((GameObjectPtr)mover);
	missionInterface->removeMover(mover);
	if (MPlayer) {
		MPlayer->removeFromLocalMovers(mover);
		MPlayer->removeFromMoverRoster(mover);
	}
	ObjectManager->freeMover(mover);
	return(0);
}

//---------------------------------------------------------------------------

void Mission::tradeMover (MoverPtr mover, long newTeamID, long newCommanderID, char* pilotFileName, const char* brainFileName) {

	missionInterface->removeMover(mover);
	if (MPlayer) {
		MPlayer->removeFromLocalMovers(mover);
		MPlayer->removeFromPlayerMoverRoster(mover);
	}
	if (newCommanderID > -1) 
	{
		char realPilotName[256];
		strcpy(realPilotName,&(pilotFileName[MPlayer ? 4 : 3]));
		LogisticsPilot *lPilot = LogisticsData::instance->getPilot(realPilotName);
		mover->loadPilot(pilotFileName, brainFileName, lPilot);
	}
	ObjectManager->tradeMover(mover, newTeamID, newCommanderID);
	if (mover->sensorSystem)
		mover->sensorSystem->broken = false;
	if (MPlayer && (newCommanderID > -1)) {
		MPlayer->addToPlayerMoverRoster(newCommanderID, mover);
		if (newCommanderID == MPlayer->commanderID)
			MPlayer->addToLocalMovers(mover);
	}

	if (newCommanderID > -1) 
	{
		missionInterface->addMover(mover);
	}
}

//----------------------------------------------------------------------------

bool Mission::calcComplexDropZones (char* missionName, char dropZoneCID[MAX_MC_PLAYERS]) {

	for (long p = 0; p < MAX_MC_PLAYERS; p++)
		dropZoneCID[p] = -1;

	FullPathFileName missionFileName;
	missionFileName.init(missionPath,missionName,".fit");

	FitIniFile* missionFile = new FitIniFile;
	gosASSERT(missionFile != NULL);
	
	long result = missionFile->open(missionFileName);
	if (result != NO_ERR)
		STOP(("Unable to open Mission File %s",missionFileName));

	//------------------------------------------------------------
	// First, let's see how many teams and commanders there are...
	/*long maxTeamID = -1;
	long maxCommanderID = -1;
	for (long i = 0; i < MAX_MC_PLAYERS; i++) {
		if (MPlayer->playerInfo[i].team > maxTeamID)
			maxTeamID = MPlayer->playerInfo[i].team;
		if (MPlayer->playerInfo[i].commanderID > maxCommanderID)
			maxCommanderID = MPlayer->playerInfo[i].commanderID;
	}
	*/
	long dropZoneSetup[MAX_MC_PLAYERS] = {-1, -1, -1, -1, -1 ,-1 ,-1 ,-1};
	result = missionFile->seekBlock("Parts");
	gosASSERT(result == NO_ERR);
	result = missionFile->readIdULong("NumParts",numParts);
	gosASSERT(result == NO_ERR);
	if (numParts)
		for (long i = 1; i < long(numParts + 1); i++) {
			char partName[12];
			sprintf(partName,"Part%ld",i);
			
			//------------------------------------------------------------------
			// Find the object to load
			result = missionFile->seekBlock(partName);
			gosASSERT(result == NO_ERR);

			char teamID = -1;
			result = missionFile->readIdChar("TeamId", teamID);
			gosASSERT(result == NO_ERR);
			if ((teamID < 0) || (teamID >= MAX_TEAMS))
				STOP(("Mission.calcComplexDropZones: bad teamID"));

			char commanderID = -1;
			result = missionFile->readIdChar("CommanderId", commanderID);
			if (result != NO_ERR) {
				long cID;
				result = missionFile->readIdLong("CommanderId", cID);
				gosASSERT(result == NO_ERR);
				commanderID = (char)cID;
			}

			if ((commanderID < 0) || (commanderID >= MAX_MC_PLAYERS))
				STOP(("Mission.calcComplexDropZones: bad commanderID"));
			dropZoneSetup[commanderID] = teamID;
	}

	//------------------------------------------------------------------------------------
	// First, let's confirm that we have the correct player/team setup for this mission...
	long teamSize[MAX_TEAMS][2];
	for (long i = 0; i < MAX_TEAMS; i++) {
		teamSize[i][0] = 0;
		teamSize[i][1] = 0;
	}
/*	for (i = 0; i < MAX_MC_PLAYERS; i++)
		if (dropZoneSetup[i] > -1)
			teamSize[dropZoneSetup[i]][0]++;
	for (i = 0; i < MAX_MC_PLAYERS; i++)
		if (MPlayer->playerInfo[i].commanderID > -1)
			teamSize[MPlayer->playerInfo[i].team][1]++;
	for (i = 0; i < MAX_MC_PLAYERS; i++)
		if (teamSize[i][0] != teamSize[i][1])
			return(false);
*/
	//---------------------------------------------------------
	// We know everything's good, so hand out the drop zones...
	for (int i = 0; i < MAX_MC_PLAYERS; i++) {
		long index = RandomNumber(teamSize[MPlayer->playerInfo[i].team][0]--);
		for (long j = 0; j < MAX_MC_PLAYERS; j++)
			if (dropZoneSetup[j] == MPlayer->playerInfo[i].team) {
				if (index == 0) {
					dropZoneSetup[j] = -1;
					dropZoneCID[j] = i;
					break;
				}
				index--;
			}

	}

	missionFile->close();
	delete missionFile;
	missionFile = NULL;


	return(true);
}

//----------------------------------------------------------------------------

bool IsGateDisabled (int objectWID) {

	//--------------------------------------------------------------
	// Actually looks at the object and its parent, if it has one...
	if (objectWID < 1)
		return(false);
	GameObjectPtr obj = ObjectManager->getByWatchID(objectWID);
	// A destroyed gate is rubble, locked open with its cells clear
	// (Gate::destroyGate, or GameObjectManager::load for one destroyed at the
	// start); isDisabled() is also true for destroyed objects, so
	// without this the long-route search closed its area for good and long
	// orders never went through it (the 2001 code did the same).
	if (obj && obj->isDestroyed())
		return(false);
	if (obj && obj->isDisabled())
		return(true);
	// isBuilding() is also true for gates and turrets: use the virtual
	// getParent() rather than casting to Building
	if (obj && obj->isBuilding()) {
		GameObjectPtr parent = obj->getParent();
		if (parent)
			return(parent->isDisabled());
	}
	return(false);
}

//----------------------------------------------------------------------------

bool IsGateOpen (int objectWID) {

	//--------------------------------------------------------------
	// Actually looks at the object and its parent, if it has one...
	if (!objectWID)
		return(false);
	GameObjectPtr obj = ObjectManager->getByWatchID(objectWID);
	if (!obj)
		return(false);
	if (obj->getObjectClass() == GATE)
		return(((Gate*)obj)->opened);
	return(false);
}

//----------------------------------------------------------------------------
void Mission::init (const char *missionName, long loadType, long dropZoneID, Stuff::Vector3D* dropZoneList, char commandersToLoad[8][3], long numMoversPerCommander)
{
	neverEndingStory = false;
	invulnerableON = false;

	terminationResult = mis_PLAYING; 

	//Start finding the Leaks
	//systemHeap->startHeapMallocLog();
	//systemHeap->dumpRecordLog();

	loadProgress = 0.0f;

	loadProgress = 1.0f;

	if ((loadType == MISSION_LOAD_SP_QUICKSTART) || (loadType == MISSION_LOAD_SP_LOGISTICS)) {
		char teamRelationsForSP[MAX_TEAMS][MAX_TEAMS] = {
			{0, 2, 1, 2, 2, 2, 2, 2},
			{2, 0, 2, 2, 2, 2, 2, 2},
			{1, 2, 0, 2, 2, 2, 2, 2},
			{2, 2, 2, 0, 2, 2, 2, 2},
			{2, 2, 2, 2, 0, 2, 2, 2},
			{2, 2, 2, 2, 2, 0, 2, 2},
			{2, 2, 2, 2, 2, 2, 0, 2},
			{2, 2, 2, 2, 2, 2, 2, 0}
		};
		for (long i = 0; i < MAX_TEAMS; i++)
			for (long j = 0; j < MAX_TEAMS; j++) {
				Team::relations[i][j] = teamRelationsForSP[i][j];
				TeamRelations[i][j] = teamRelationsForSP[i][j];
			}
		}
	else {
		char teamRelationsForMP[MAX_TEAMS][MAX_TEAMS] = {
			{0, 2, 2, 2, 2, 2, 2, 2},
			{2, 0, 2, 2, 2, 2, 2, 2},
			{2, 2, 0, 2, 2, 2, 2, 2},
			{2, 2, 2, 0, 2, 2, 2, 2},
			{2, 2, 2, 2, 0, 2, 2, 2},
			{2, 2, 2, 2, 2, 0, 2, 2},
			{2, 2, 2, 2, 2, 2, 0, 2},
			{2, 2, 2, 2, 2, 2, 2, 0}
		};
		for (long i = 0; i < MAX_TEAMS; i++)
			for (long j = 0; j < MAX_TEAMS; j++) {
				Team::relations[i][j] = teamRelationsForMP[i][j];
				TeamRelations[i][j] = teamRelationsForMP[i][j];
			}
	}
				
	//-------------------------------------------
	// Always reset turn at scenario start
	turn = 0;
	terminationCounterStarted = 0;
	// one Mission object is reused for every mission (destroy() then init())
	gameplayMarked = false;
	// Omnitech ABL state is per mission
	ablClearQueuedBrains();
	if (LogisticsData::instance) {
		LogisticsData::instance->salvageCraftOverride = -1;
		LogisticsData::instance->repairTruckOverride = -1;
		LogisticsData::instance->artilleryPieceOverride = -1;
		LogisticsData::instance->deployerOverride = -1;
	}
	mc2xunits::reset();

	#ifdef LAB_ONLY
	x=GetCycles();
	#endif

	//-----------------------
	// Init the ABL system...
	initABL();

#ifdef LAB_ONLY
	x1=GetCycles();
	MCTimeABLLoad=x1-x;
#endif

	initBareMinimum();
	loadProgress = 4.0f;
	initTGLForMission();
	
	//--------------------------------------------------------------
	// Start the Mission Heap
	missionHeap = new UserHeap;
	gosASSERT(missionHeap != NULL);
	
	missionHeap->init(missionHeapSize,"MISSION");
	
	//--------------------------
	// Load Game System stuff...
	FullPathFileName fullGameSystemName;
	fullGameSystemName.init(missionPath, "gamesys", ".fit");
	
	FitIniFile* gameSystemFile = new FitIniFile;
	gosASSERT(gameSystemFile != NULL);
		
	long result = gameSystemFile->open(fullGameSystemName);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->seekBlock("WeaponRanges");
	gosASSERT(result == NO_ERR);

	float span[2];
	result = gameSystemFile->readIdFloatArray("Short", span, 2);
	gosASSERT(result == NO_ERR);
	WeaponRanges[WEAPON_RANGE_SHORT][0] = span[0];
	WeaponRanges[WEAPON_RANGE_SHORT][1] = span[1];

	result = gameSystemFile->readIdFloatArray("Medium", span, 2);
	gosASSERT(result == NO_ERR);
	WeaponRanges[WEAPON_RANGE_MEDIUM][0] = span[0];
	WeaponRanges[WEAPON_RANGE_MEDIUM][1] = span[1];

	result = gameSystemFile->readIdFloatArray("Long", span, 2);
	gosASSERT(result == NO_ERR);
	WeaponRanges[WEAPON_RANGE_LONG][0] = span[0];
	WeaponRanges[WEAPON_RANGE_LONG][1] = span[1];

	result = gameSystemFile->readIdFloatArray("OptimalRangePoints", OptimalRangePoints, 5);
	gosASSERT(result == NO_ERR);

	for (long i = 0; i < 5; i++)
		for (long j = 0; j < 3; j++) {
			OptimalRangePointInRange[i][j] = false;
			if (OptimalRangePoints[i] > WeaponRanges[j][0])
				if (OptimalRangePoints[i] <= WeaponRanges[j][1])
					OptimalRangePointInRange[i][j] = true;
		}

	result = gameSystemFile->seekBlock("General");
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdFloat("MaxVisualRange",maxVisualRange);
	gosASSERT(result == NO_ERR);
	MaxVisualRadius = maxVisualRange * 1.4142;

	result = gameSystemFile->readIdFloat("FireVisualRange",fireVisualRange);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdULong("MaxTreeLOSBlock",MaxTreeLOSCellBlock);
	if (result != NO_ERR)
		MaxTreeLOSCellBlock = 5;

	result = gameSystemFile->readIdFloatArray("WeaponRange", WeaponRange, NUM_FIRERANGES);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdFloat("DefaultAttackRange", DefaultAttackRange);
	if (result != NO_ERR)
		DefaultAttackRange = 75.0;

	result = gameSystemFile->readIdFloat("BaseSensorRange",baseSensorRange);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdLongArray("VisualRangeTable",visualRangeTable,256);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdFloat("BaseHeadShotElevation",BaseHeadShotElevation);
	if (result != NO_ERR)
		BaseHeadShotElevation = 1.0f;

	long forestMoveCost;
	result = gameSystemFile->readIdLong("ForestMoveCost", forestMoveCost);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdFloat("MaxUnitExtractDistance",MaxExtractUnitDistance);
	if (result != NO_ERR)
		MaxExtractUnitDistance = 1280.0f;	//Ten Tiles away
		
	//----------------------------------------------------------------------
	// Now that we have some base values, load the master component table...
	if (!MasterComponent::masterList) {
		char compFileName[1024];
		MasterComponent::tableFileName(compFileName, sizeof(compFileName));
		// without it every unit's weapons and ammo are garbage
		if (MasterComponent::loadMasterList(compFileName, 255, baseSensorRange) != NO_ERR)
			STOP(("cannot read the component table %s", compFileName));
	}

	result = gameSystemFile->readIdUChar("GodMode", godMode);
	if (result != NO_ERR)
		godMode = 0;

	unsigned char revealTacMap;
	result = gameSystemFile->readIdUChar("RevealTacMap", revealTacMap);
	if (result != NO_ERR)
		revealTacMap = 0;
		
	result = gameSystemFile->readIdUChar("FootPrints", footPrints);
	if (result != NO_ERR)
		footPrints = 1;

	result = gameSystemFile->readIdLong("BonusTonnageDivisor",tonnageDivisor);
	gosASSERT(result == NO_ERR);
	
	result = gameSystemFile->readIdLong("BonusPointsPerTon",resourcesPerTonDivided);
	gosASSERT(result == NO_ERR);
	
#ifndef FINAL
 	result = gameSystemFile->readIdFloat("CheatHitDamage",CheatHitDamage);
	if (result != NO_ERR)
		CheatHitDamage = 5.0f;
#endif
	
	//---------------------------------------
	// Read in difficulty here if it exits.
	InitDifficultySettings(gameSystemFile);

	result = Mover::loadGameSystem(gameSystemFile, maxVisualRange);
	gosASSERT(result == NO_ERR);

	//result = loadMultiplayerGameSystem(gameSystemFile);
	//gosASSERT(result == NO_ERR);

	result = BattleMech::loadGameSystem(gameSystemFile);
	gosASSERT(result == NO_ERR);

	//--------------------------------------------------------------------
	result = GroundVehicle::loadGameSystem(gameSystemFile);
	gosASSERT(result == NO_ERR);

#ifdef USE_ELEMENTALS
	result = loadElementalGameSystem(gameSystemFile);
	gosASSERT(result == NO_ERR);
#endif

	result = gameSystemFile->seekBlock("Mine");
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdFloat("BaseDamage", MineDamage);
	gosASSERT(result == NO_ERR);
		
	result = gameSystemFile->readIdFloat("SplashDamage", MineSplashDamage);
	gosASSERT(result == NO_ERR);
		
	result = gameSystemFile->readIdFloat("SplashRange", MineSplashRange);
	gosASSERT(result == NO_ERR);
		
	result = gameSystemFile->readIdLong("Explosion", MineExplosion);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdLong("MineLayThrottle", MineLayThrottle);
	if (result != NO_ERR)
		MineLayThrottle = 50;

	result = gameSystemFile->readIdLong("MineSweepThrottle", MineSweepThrottle);
	if (result != NO_ERR)
		MineSweepThrottle = 50;

	result = gameSystemFile->readIdFloat("MineWaitTime", MineWaitTime);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdFloat("StrikeWaitTime", StrikeWaitTime);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdFloat("StrikeTimeToImpact", StrikeTimeToImpact);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->seekBlock("Smoke");
	gosASSERT(result == NO_ERR);
	
	result = gameSystemFile->readIdLong("MaxSmokeSpheres",totalSmokeSpheres);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->readIdLong("TotalSmokeShapeSize",totalSmokeShapeSize);
	gosASSERT(result == NO_ERR);

	result = gameSystemFile->seekBlock("Fire");
	gosASSERT(result == NO_ERR);
	
	result = gameSystemFile->readIdLong("MaxFiresBurning", maxFiresBurning);
	gosASSERT(result == NO_ERR);
	
	result = gameSystemFile->readIdFloat("MaxFireBurnTime", maxFireBurnTime);
	gosASSERT(result == NO_ERR);

	memset(missionFileName,0,80);
	strncpy(missionFileName,missionName,79);

	FullPathFileName missionFileName;
	missionFileName.init(missionPath,missionName,".fit");

	duration = 60;
	
	missionFile = new FitIniFile;
	gosASSERT(missionFile != NULL);
	
	result = missionFile->open(missionFileName);
	if (result != NO_ERR)
		STOP(("Unable to open Mission File %s",missionFileName));

	if (!dropZoneList) {
		result = missionFile->seekBlock("Multiplayer");
		if (result == NO_ERR) {
			#if 0
			result = missionFile->readIdULong("TeamId", MultiPlayTeamId);
			gosASSERT(result == NO_ERR);
			result = missionFile->readIdULong("CommanderId", MultiPlayCommanderId);
			gosASSERT(result == NO_ERR);
			char sessionName[128];
			result = missionFile->readIdString("SessionName", sessionName, 127);
			gosASSERT(result == NO_ERR);
			char playerName[128];
			result = missionFile->readIdString("PlayerName", playerName, 127);
			gosASSERT(result == NO_ERR);
			bool isServer = false;
			result = missionFile->readIdBoolean("Server", isServer);
			gosASSERT(result == NO_ERR);
			unsigned long numPlayers;
			result = missionFile->readIdULong("NumPlayers", numPlayers);
			gosASSERT(result == NO_ERR);
			gosASSERT(MPlayer == NULL);
			MPlayer = new MultiPlayer;
			Assert(MPlayer != NULL, 0, " Unable to create MultiPlayer object ");
			MPlayer->setup();
			MPlayer->commanderID = MultiPlayCommanderId;
			//-------------------------------------------
			// If I'm the server, then create the game...
			if (isServer) {
				if (MPlayer->hostGame(sessionName, playerName, numPlayers)) {
					//---------------------------------------------
					//game hosted, so now wait for all check-ins...
					MPlayer->serverCID = MultiPlayCommanderId;//(MultiPlayCommanderId == ServerPlayerNum); //(gos_NetInformation(gos_AmITheServer) == 0);
				}
				}
			else {
				MPlayer->joinGame(NULL, sessionName, playerName);
				//MPlayer->numFitPlayers = numPlayers;
			}
			#endif
		}
	}

#ifdef LAB_ONLY
	x=GetCycles();
	MCTimeMiscToTeamLoad=x-x1;
#endif

	//-----------------------------------
	// Find the SKY Number and save it.
	// If no number, i.e. an old mission file,
	// simply make it 1 until its written out
	// in the magical editor (tm)
	result = missionFile->seekBlock("TheSky");
	if (result != NO_ERR)
		theSkyNumber = DEFAULT_SKY;
	else
	{
		result = missionFile->readIdLong("SkyNumber",theSkyNumber);
		if (result != NO_ERR)
			theSkyNumber = DEFAULT_SKY;
			
		if ((theSkyNumber < 1) || (theSkyNumber > 21))
			theSkyNumber = DEFAULT_SKY;
	}
		
	//-----------------------------------------
	// Begin Setting up Teams and Commanders...
	loadProgress = 10.0f;

	result = missionFile->seekBlock("Teams");
	Assert(result == NO_ERR, result, " Could not find Teams Block ");
	for (int i = 0; i < Team::numTeams; i++)
		if (Team::teams[i]) {
			delete Team::teams[i];
			Team::teams[i] = NULL;
		}
	Team::numTeams = 0;
	// Commander::destroy() decrements numCommanders, so read the count once
	// (as Mission::destroy does) or only half the commanders are freed.
	long numC = Commander::numCommanders;
	for (int i = 0; i < numC; i++)
		if (Commander::commanders[i]) {
			delete Commander::commanders[i];
			Commander::commanders[i] = NULL;
		}
	Commander::numCommanders = 0;

	//------------------------------------------------------------
	// First, let's see how many teams and commanders there are...
	long maxTeamID = -1;
	long maxCommanderID = -1;
	if (loadType == MISSION_LOAD_MP_LOGISTICS) {
		for (long i = 0; i < MAX_MC_PLAYERS; i++) {
			if (MPlayer->playerInfo[i].team > maxTeamID)
				maxTeamID = MPlayer->playerInfo[i].team;
			if (MPlayer->playerInfo[i].commanderID > maxCommanderID)
				maxCommanderID = MPlayer->playerInfo[i].commanderID;
		}
		}
	else {
		result = missionFile->seekBlock("Parts");
		gosASSERT(result == NO_ERR);
		result = missionFile->readIdULong("NumParts",numParts);
		gosASSERT(result == NO_ERR);
		if (numParts)
			for (int i = 1; i < long(numParts + 1); i++) {
				char partName[12];
				sprintf(partName,"Part%d",i);
				
				//------------------------------------------------------------------
				// Find the object to load
				result = missionFile->seekBlock(partName);
				gosASSERT(result == NO_ERR);

				char teamID = -1;
				result = missionFile->readIdChar("TeamId", teamID);
				gosASSERT(result == NO_ERR);

				char commanderID = -1;
				result = missionFile->readIdChar("CommanderId", commanderID);
				if (result != NO_ERR) {
					long cID;
					result = missionFile->readIdLong("CommanderId", cID);
					gosASSERT(result == NO_ERR);
					commanderID = (char)cID;
				}

				if (MPlayer && dropZoneList) {
					//-------------------------------------------------------------
					// Since dropZoneList is not NULL, we know this was not started
					// from the command-line...
					long origCommanderID = commanderID;
					commanderID = commandersToLoad[origCommanderID][0];
					teamID = commandersToLoad[origCommanderID][1];
				}

				if (commanderID > maxCommanderID)
					maxCommanderID = commanderID;
				if (teamID > maxTeamID)
					maxTeamID = teamID;
			}
	}

	// A mission with no parts (or none with a team and commander) would
	// leave teams[0] and commanders[0] NULL, and they are dereferenced
	// below. STOP only logs, so still create team 0 and commander 0.
	if ((maxTeamID < 0) || (maxCommanderID < 0)) {
		STOP(("Mission::init: %s has no parts with a TeamId and CommanderId", missionName ? missionName : "(null)"));
		if (maxTeamID < 0)
			maxTeamID = 0;
		if (maxCommanderID < 0)
			maxCommanderID = 0;
	}

	//----------------------------------------------
	// Now, init the teams and commanders we need...
	for (int i = 0; i <= maxTeamID; i++) {
		Team::teams[i] = new Team;
		Team::teams[i]->init(i);
	}
	for (int i = 0; i <= maxCommanderID; i++) {
		Commander::commanders[i] = new Commander;
		Commander::commanders[i]->setId(i);
	}
	
	if (MPlayer) {
		Team::home = Team::teams[MultiPlayTeamId];
		Commander::home = Commander::commanders[MultiPlayCommanderId];
		for (long i = 0; i <= maxCommanderID; i++)
			if (MPlayer->playerInfo[i].commanderID > -1)
				Commander::commanders[MPlayer->playerInfo[i].commanderID]->setTeam(Team::teams[MPlayer->playerInfo[i].team]);
		}
	else {
		Team::home = Team::teams[0];
		Commander::home = Commander::commanders[0];
		for (long i = 0; i <= maxCommanderID; i++) {
			if (commandersToLoad[i][0] > -1)
				Commander::commanders[commandersToLoad[i][0]]->setTeam(Team::teams[commandersToLoad[i][1]]);
		}
		Commander::commanders[0]->setTeam(Team::home);
	}

	//-----------------------------
	// Init Trigger Area Manager...
	if (Mover::triggerAreaMgr) {
		delete Mover::triggerAreaMgr;
		Mover::triggerAreaMgr = NULL;
	}
	Mover::triggerAreaMgr = new TriggerAreaManager;
	Assert(Mover::triggerAreaMgr != NULL, 0, " Mossion.init: unable to init triggerAreaMgr ");

	//-----------------------------------
	// Setup the Sensor System Manager...
	SensorManager = new SensorSystemManager;
	Assert(SensorManager != NULL, 0, " Unable to init sensor system manager ");
	result = SensorManager->init(true);
	Assert(result == NO_ERR, result, " could not start Sensor System Manager ");

	result = missionFile->seekBlock( "DropZone0" );
	if ( result == NO_ERR ) // lets not enforce drop zones for now
	{
		missionFile->readIdFloat( "PositionX", dropZone.x );
		missionFile->readIdFloat( "PositionY", dropZone.y );
	}
	else
	{
		dropZone.x = -1.f;
		dropZone.y = -1.f;
	}

#ifdef LAB_ONLY
	x1=GetCycles();
	MCTimeTeamLoad=x1-x;
#endif

	//-----------------------------------------------------------------
	// Load the names of the scenario tunes.
	//result = missionFile->seekBlock("Music");
	result = missionFile->seekBlock("MissionSettings");
	gosASSERT(result == NO_ERR);
		
	result = missionFile->readIdUChar("scenarioTuneNum",missionTuneNum);
	gosASSERT(result == NO_ERR);

	long numRPoints;
	result = missionFile->readIdLong("ResourcePoints",numRPoints);
	if (MaxResourcePoints > -1)
		numRPoints = MaxResourcePoints;
	if (MPlayer) {
		numRPoints = MPlayer->missionSettings.resourcePoints;
		for (long i = 0; i < MAX_MC_PLAYERS; i++) {
			MPlayer->playerInfo[i].resourcePoints = MPlayer->missionSettings.resourcePoints;
			MPlayer->playerInfo[i].resourcePointsGained = 0;
			MPlayer->playerInfo[i].resourcePointsAtStart = MPlayer->missionSettings.resourcePoints;
		}
	}
	LogisticsData::instance->setResourcePoints(numRPoints);

	if (MPlayer) {
		result = missionFile->readIdULong("NumRandomRPbuildings", MPlayer->numRandomResourceBuildings);
	}

	craterManager = (CraterManagerPtr)missionHeap->Malloc(sizeof(CraterManager));
	gosASSERT(craterManager != NULL);
		
	result = craterManager->init(1000,20479,"feet");
	gosASSERT(result == NO_ERR);
	
	//-----------------------------------------------------------------
	// Start the object system next.	
	ObjectManager = new GameObjectManager;
	if (!ObjectManager)
		Fatal(0, " Mission.init: unable to create ObjectManager ");
	ObjectManager->init("object2", 716799, 3072000);
	gosASSERT(result == NO_ERR);

	
	//-----------------------------------------------------------------
	// Start the collision detection system. -- Doesn't need objects?
	ObjectManager->initCollisionSystem(missionFile);

	//------------------------------------------------------------
	// Start the Terrain System

	FullPathFileName terrainFileName;
	terrainFileName.init( missionPath, missionName, ".pak" ); 

	PacketFile pakFile;
	result = pakFile.open( terrainFileName );
	gosASSERT( result == NO_ERR );

	land = new Terrain;

	land->getColorMapName(missionFile);

	gosASSERT(land != NULL);

	loadProgress = 15.0f;

#ifdef LAB_ONLY
	x=GetCycles();
	MCTimeObjectLoad=x-x1;
#endif

	long terrainInitResult = land->init(&pakFile, 0, GameVisibleVertices, loadProgress, 20.0 );

	if (terrainInitResult != NO_ERR)
	{
		STOP(("Could not load terrain.  Probably size was wrong!"));
	}

	loadProgress = 35.0f;

#ifdef LAB_ONLY
	x1=GetCycles();
	MCTimeTerrainLoad=x1-x;
#endif

	land->load( missionFile );

	loadProgress = 36.0f;

//	land->recalcWater();		//Should have already been done in the editor

	//----------------------------------------------------
	// Start GameMap for Movement System
	Assert(SimpleMovePathRange > 20, SimpleMovePathRange, " Simple MovePath Range too small ");
	MOVE_init(SimpleMovePathRange);
	if (pakFile.seekPacket(4) == NO_ERR)
	{
		if (pakFile.getPacketSize() != 0)
		{
			MOVE_readData(&pakFile, 4);
			if (GlobalMoveMap[0]->badLoad) {
				// Fatal() only logs in this port, and every later path query
				// would read the half-loaded move map: stop here instead
				Fatal(0, " Mission.init: unreadable move data (old version or unknown layout; re-save map) ");
				fprintf(stderr, "Mission.init: cannot load the movement data of this mission, exiting\n");
				exit(EXIT_FAILURE);
			}
			GameMap->placeMoversCallback = PlaceMovers;
			GlobalMoveMap[0]->isGateDisabledCallback = IsGateDisabled;
			GlobalMoveMap[1]->isGateDisabledCallback = IsGateDisabled;
			GlobalMoveMap[2]->isGateDisabledCallback = IsGateDisabled;
			GlobalMoveMap[0]->isGateOpenCallback = IsGateOpen;
			GlobalMoveMap[1]->isGateOpenCallback = IsGateOpen;
			GlobalMoveMap[2]->isGateOpenCallback = IsGateOpen;
		}
		else
			STOP(("Mission has not movement Data.  QuickSaved Map?"));
	}

	PathFindMap[SECTOR_PATHMAP]->blockedDoorCallback = GetBlockedDoorCells;
	PathFindMap[SECTOR_PATHMAP]->placeStationaryMoversCallback = PlaceStationaryMovers;
	PathFindMap[SIMPLE_PATHMAP]->placeStationaryMoversCallback = PlaceStationaryMovers;
	PathFindMap[SECTOR_PATHMAP]->forestCost = forestMoveCost;
	PathFindMap[SIMPLE_PATHMAP]->forestCost = forestMoveCost;
	PathManager = new MovePathManager;


	loadProgress = 40.0f;

#ifdef LAB_ONLY
	x=GetCycles();
	MCTimeMoveLoad=x-x1;
#endif

	//----------------------
	// Load ABL Libraries...
	long numErrors, numLinesProcessed;
	FullPathFileName libraryFileName;
	libraryFileName.init(missionPath, "orders", ".abx");
	ABLModulePtr library = ABLi_loadLibrary(libraryFileName, &numErrors, &numLinesProcessed);
	gosASSERT(library != NULL);

	FullPathFileName libraryFileName1;
	libraryFileName1.init(missionPath, "miscfunc", ".abx");
	library = ABLi_loadLibrary(libraryFileName1, &numErrors, &numLinesProcessed);
	gosASSERT(library != NULL);

	FullPathFileName libraryFileName2;
	char coreBrainFile[128];	// or wolfman-MC2X's mc2xcore.abx
	stockOrMC2XFileName(missionPath, "corebrain.abx", coreBrainFile, sizeof(coreBrainFile));
	libraryFileName2.init(missionPath, coreBrainFile, "");
	library = ABLi_loadLibrary(libraryFileName2, &numErrors, &numLinesProcessed);
	gosASSERT(library != NULL);
	
	//---------------------------
	// Load the mission script...
	//-----------------------------------------------------------------
	// We now read in the mission Script File Name
	result = missionFile->seekBlock("Script");
	gosASSERT(result == NO_ERR);
	
	result = missionFile->readIdString("ScenarioScript",missionScriptName,79);
	gosASSERT(result == NO_ERR);

	FullPathFileName brainFileName;
	brainFileName.init(missionPath, missionScriptName, ".abl");
	
	missionScriptHandle = ABLi_preProcess(brainFileName, &numErrors, &numLinesProcessed);
	gosASSERT(missionScriptHandle >= 0);
	// -1: the script is missing or not ABL. The mission brain is left
	// uninitialised, so say so here rather than fail later in its first run.
	if (missionScriptHandle < 0)
		STOP(("Mission::init: cannot load mission script %s", (const char*)brainFileName));
	
	missionBrain = new ABLModule;
	gosASSERT(missionBrain != NULL);
		
#ifdef _DEBUG
	long brainErr = 
#endif
		missionBrain->init(missionScriptHandle);
	gosASSERT(brainErr == NO_ERR);
	
	missionBrain->setName("Mission");
	//MissionBrain->setStep(TRUE);

	missionBrainParams = new ABLParam;
	gosASSERT(missionBrainParams != NULL);

	missionBrainCallback = missionBrain->findFunction("handlemessage", TRUE);

#ifdef LAB_ONLY
	x1=GetCycles();
	MCTimeMissionABLLoad=x1-x;
#endif

	loadProgress = 41.0f;

	//-------------------------------------------
	// Load all MechWarriors for this mission...
	MechWarrior::setup();

	result = missionFile->seekBlock("Warriors");
	gosASSERT(result == NO_ERR);

	unsigned long numWarriors;
	result = missionFile->readIdULong("NumWarriors",numWarriors);
	gosASSERT(result == NO_ERR);

	bool loadBrainParameters = (result == NO_ERR);
	if (numWarriors) 
	{
		for (long i = 1; i <= numWarriors; i++) 
		{
			char warriorName[12];
			sprintf(warriorName,"Warrior%ld",i);
			
			//-------------------------
			// Find the warrior to load
			result = missionFile->seekBlock(warriorName);
			Assert(result == NO_ERR, i, " Could not find Warrior Number Block ");

			char warriorFile[100];
			result = missionFile->readIdString("Profile", warriorFile, 99);
			Assert(result == NO_ERR, 0, " Could not find Warrior Profile in Warrior Number Block ");

			MechWarriorPtr pilot = MechWarrior::newWarrior();
			if (!pilot)
				STOP(("Too many pilots in this mission!"));
			
			//--------------------------------------
			// Load the mechwarrior into the mech...
			FullPathFileName pilotFullFileName;
			pilotFullFileName.init(warriorPath, warriorFile, ".fit");
			
			FitIniFile* pilotFile = new FitIniFile;
			gosASSERT(pilotFile != NULL);
		
			long result = pilotFile->open(pilotFullFileName);
			gosASSERT(result == NO_ERR);
			result = pilot->init(pilotFile);
			gosASSERT(result == NO_ERR);
			
			pilotFile->close();
			delete pilotFile;
			pilotFile = NULL;
			
			//----------------------------
			// Read in the Brain module...
			char moduleName[128];
			result = missionFile->readIdString("Brain", moduleName, 127);
			gosASSERT(result == NO_ERR);
			
			//------------------------------------------------------------
			// For now, all mplayer brains are pbrain. Need to change when
			// we allow ai brains in mplayer...
			long numErrors, numLinesProcessed;
			FullPathFileName brainFileName;
			if (MPlayer) {
				pilot->setBrainName("pbrain");
				brainFileName.init(warriorPath, "pbrain", ".abl");
				}
			else {
				pilot->setBrainName(moduleName);
				brainFileName.init(warriorPath, moduleName, ".abl");
			}
			
			long moduleHandle = ABLi_preProcess(brainFileName, &numErrors, &numLinesProcessed);
			gosASSERT(moduleHandle >= 0);
			
#ifdef _DEBUG
			long error = 
#endif
				pilot->setBrain(moduleHandle);
			gosASSERT(error == 0);
		}
	}

	if (loadBrainParameters) {
		//---------------------------------------------------------------
		// Load the brain parameter file and load 'em for each warrior...
		for (unsigned long i = 1; i <= numWarriors; i++) {
			result = MechWarrior::warriorList[i]->loadBrainParameters(missionFile, i);
			//Assert(result == NO_ERR, result, " Could not load Warrior Brain Parameters ");
		}
				
	}	
	
#ifdef LAB_ONLY
	x=GetCycles();
	MCTimeWarriorLoad=x-x1;
#endif

	loadProgress = 43.0f;

	//-----------------------------------------------------------------
  	// All systems are GO if we reach this point.  Now we need to
	// parse the scenario file for the Objects we need for this scenario
	// We then create each object and place it in the world at the 
	// position we read in with the frame we read in.
	result = missionFile->seekBlock("Parts");
	gosASSERT(result == NO_ERR);
		
	result = missionFile->readIdULong("NumParts",numParts);
	gosASSERT(result == NO_ERR);

	//--------------------------------------------------------------------------------
	// IMPORTANT NOTE: mission parts should always start with Part 1.
	// Part 0 is reserved as a "NULL" id for routines that reference the mission
	// parts. AI routines, Brain keywords, etc. use PART ID 0 as an "object not found"
	// error code. DO NOT USE PART 0!!!!!!! Start with Part 1...

#define MAX_SQUADS			256
#define	MAX_ALTERNATIVES	15
#define	USE_ALTERNATES

	loadProgress = 43.5f;

	long numMoversLoaded[MAX_MC_PLAYERS] = {0, 0, 0, 0, 0, 0, 0, 0};
	long numDropZonePositions = 0;
	if (numParts)
	{
		//-----------------------------------------------------
		// Since we leave part 0 unused, malloc numParts + 1...
		parts = (PartPtr)missionHeap->Malloc(sizeof(Part) * (numParts + 1));
		gosASSERT(parts != NULL);
		
		memset(parts,0,sizeof(Part) * (numParts + 1));

#ifdef USE_ALTERNATES
		//------------------------------------------------------------
		// Before we actually read in the parts, do some prep work for
		// determining squad alternatives...
		long numSquads = 0;
		long squadMap[MAX_SQUADS];
		for (long i = 0; i < MAX_SQUADS; i++)
			squadMap[i] = -1;
		long maxAlternatives[MAX_SQUADS];
		long randomAlternative[MAX_SQUADS];
		for (long s = 0; s < MAX_SQUADS; s++) {
			maxAlternatives[s] = 0;
			randomAlternative[s] = -1;
		}

		long bigAlternatives = 0;

		for (int i = 1; i < long(numParts + 1); i++) {
			char partName[12];
			sprintf(partName,"Part%d",i);

			result = missionFile->seekBlock(partName);
			gosASSERT(result == NO_ERR);
			unsigned long squadNum;
			result = missionFile->readIdULong("squadNum", squadNum);
			long squadIndex = 0;
			for (squadIndex = 0; squadIndex < numSquads; squadIndex++)
				if (squadMap[squadIndex] == squadNum)
					break;
			if (squadIndex == numSquads)
				squadMap[numSquads++] = squadNum;

			long alternatives[MAX_ALTERNATIVES];
			result = missionFile->readIdLongArray("IndicesOfAlternatives", alternatives, MAX_ALTERNATIVES);
			long numAlternatives = 0;
			for (numAlternatives = 0; numAlternatives < MAX_ALTERNATIVES; numAlternatives++)
				if (alternatives[numAlternatives] == -1)
					break;
			if (maxAlternatives[squadIndex] < numAlternatives)
				maxAlternatives[squadIndex] = numAlternatives;

			if (numAlternatives > bigAlternatives)
				bigAlternatives = numAlternatives;
		}

		if (MPlayer && (bigAlternatives > 0)) {
			PAUSE(("Mission.init: multiplayer map has random squads"));
			bigAlternatives = 0;
		}

		long alternateChoice = RandomNumber(bigAlternatives + 1);
		for (int s = 0; s < numSquads; s++)
		{
			randomAlternative[s] = alternateChoice;
			if (GameDifficulty >= 2)
			{
				randomAlternative[s]--;
				if (randomAlternative[s] < 1)
					randomAlternative[s] = 1;
			}
		}

		//--------------------------------------------------------
		// This block is optional, and is used for testing only...
		result = missionFile->seekBlock("Squads");
		if (result == NO_ERR)
			for (long i = 0; i < numSquads; i++) {
				char s[128];
				sprintf(s, "Squad%ld", i);
				unsigned long alternate = -1;
				result = missionFile->readIdULong(s, alternate);
				if (result == NO_ERR)
					randomAlternative[i] = alternate;
			}
#else
		long i;
#endif

		for (int i = 1; i < long(numParts + 1); i++)
		{
			char partName[12];
			sprintf(partName,"Part%d",i);
			
			//------------------------------------------------------------------
			// Find the object to load
			result = missionFile->seekBlock(partName);
			gosASSERT(result == NO_ERR);

#ifdef USE_ALTERNATES
			//----------------------------------------------------------------------
			// If we have alternatives, choose which one we're taking before we read
			// anything else in...
			bool usingAlternate = false;
			unsigned long realPilot = 0;
			unsigned long squadNum;
			result = missionFile->readIdULong("squadNum", squadNum);
			parts[i].squadId = squadNum;
			long squadIndex = 0;
			for (squadIndex = 0; squadIndex < numSquads; squadIndex++)
				if (squadMap[squadIndex] == squadNum)
					break;

			long alternatives[MAX_ALTERNATIVES];
			result = missionFile->readIdLongArray("IndicesOfAlternatives", alternatives, MAX_ALTERNATIVES);
			gosASSERT(result == NO_ERR);
			if (maxAlternatives[squadIndex]) 
			{
				long partId = i;
				if (randomAlternative[squadIndex] > 0)
					partId = alternatives[randomAlternative[squadIndex] - 1];
				if (partId == -1)
					continue;
				Assert(partId > 0, partId, " Mission.init: Bad Alternate ");

				//MUST save off ORIGINAL Pilot.  WE don't load the alternate pilots!!!!!
				usingAlternate = true;
				result = missionFile->readIdULong("Pilot", realPilot);
				gosASSERT(result == NO_ERR);

				sprintf(partName, "Part%ld", partId);
				result = missionFile->seekBlock(partName);
				gosASSERT(result == NO_ERR);
			}
#endif

			//------------------------------------------------------------------
			// Find out what kind of object this is.
			result = missionFile->readIdULong("ObjectNumber",parts[i].objNumber);
			gosASSERT(result == NO_ERR);

			//-------------------------------------------------
			// Read in the data needed to control the object...
			result = missionFile->readIdULong("ControlType", parts[i].controlType);
			gosASSERT(result == NO_ERR);

			result = missionFile->readIdULong("ControlDataType", parts[i].controlDataType);
			gosASSERT(result == NO_ERR);

			result = missionFile->readIdString("ObjectProfile", parts[i].profileName, 9);
			gosASSERT(result == NO_ERR);
				
			result = missionFile->readIdULong("VariantNumber", parts[i].variantNum);
			if (result != NO_ERR)
				parts[i].variantNum = 0;		//FOR NOW!!!!!!!!!!!!!!!!
												//MAKE a REAL error when Heidi fixes editor.
												//-fs 12/7/99

			if (usingAlternate)
			{
				parts[i].pilot = realPilot;
			}
			else
			{
				result = missionFile->readIdULong("Pilot", parts[i].pilot);
				gosASSERT(result == NO_ERR);
			}
			
			//------------------------------------------------------------------
			// Read the object's position, initial velocity and rotation.
			result = missionFile->readIdFloat("PositionX",parts[i].position.x);
			gosASSERT(result == NO_ERR);
				
			result = missionFile->readIdFloat("PositionY",parts[i].position.y);
			gosASSERT(result == NO_ERR);
				
			parts[i].position.z = -1.0;

			result = missionFile->readIdFloat("Rotation",parts[i].rotation);
			gosASSERT(result == NO_ERR);
				
			result = missionFile->readIdChar("TeamId",parts[i].teamId);
			gosASSERT(result == NO_ERR);
			//--------------------------------------------------------------------------
			// Hack for singleplayer, until editor spits this out properly for allies...
			if (!MPlayer && (parts[i].teamId == 2))
				parts[i].teamId = 0;
			
			if (dropZoneList && (dropZoneID == parts[i].teamId))
				dropZoneList[numDropZonePositions++] = parts[i].position;

			char cmdId = 0;
			result = missionFile->readIdChar("CommanderId", cmdId);
			if (result != NO_ERR)
			{
				result = missionFile->readIdLong("CommanderId", parts[i].commanderID);
				gosASSERT(result == NO_ERR);
			}
			else
			{
				parts[i].commanderID = cmdId;
			}

			if (loadType == MISSION_LOAD_MP_QUICKSTART) {
				long origCommanderID = parts[i].commanderID;
				parts[i].commanderID = commandersToLoad[origCommanderID][0];
				parts[i].teamId = commandersToLoad[origCommanderID][1];
				if (commandersToLoad[origCommanderID][0] > -1) {
					if (numMoversLoaded[commandersToLoad[origCommanderID][0]] == numMoversPerCommander) {
						parts[i].commanderID = -1;
						parts[i].teamId = -1;
						}
					else
						numMoversLoaded[commandersToLoad[origCommanderID][0]]++;
				}
			}

			parts[i].gestureId = 2; // this has never changed
	
			result = missionFile->readIdULong("BaseColor",parts[i].baseColor);
			if (result != NO_ERR || MPlayer )
				parts[i].baseColor = prefs.baseColor;
				
			result = missionFile->readIdULong("HighlightColor1",parts[i].highlightColor1);
			if (result != NO_ERR || MPlayer)
				parts[i].highlightColor1 = prefs.highlightColor;
				
			result = missionFile->readIdULong("HighlightColor2",parts[i].highlightColor2);
			if (result != NO_ERR || MPlayer )
				parts[i].highlightColor2 = prefs.highlightColor;
				
  			parts[i].velocity = 0;
			
			result = missionFile->readIdLong("Active",parts[i].active);
			gosASSERT(result == NO_ERR);

			result = missionFile->readIdLong("Exists",parts[i].exists);
			gosASSERT(result == NO_ERR);

			float fDamage = 0.0f;
			result = missionFile->readIdFloat("Damage",fDamage);
			if (result == NO_ERR) {
				if (fDamage >= 1.0) {
					parts[i].destroyed = true;
				};
			}

			result = missionFile->readIdChar("MyIcon", parts[i].myIcon);
			gosASSERT(result == NO_ERR);

			result = missionFile->readIdChar("MyIcon", parts[i].myIcon);
			gosASSERT(result == NO_ERR);

			result = missionFile->readIdBoolean("Captureable", parts[i].captureable);
			if (result != NO_ERR)
				parts[i].captureable = FALSE;

			float increment = 5.0f/(numParts + 1);
			loadProgress += increment;

		}
	}

	loadProgress = 48.5f;
	//--------------------------------------------------------------------------
	// Now that the parts data has been loaded, let's prep the ObjectManager for
	// the real things. First, count the number of objects we need...
	long numMechs = 0;
	long numVehicles = 0;
	for (int i = 1; i < (numParts + 1); i++) 
	{
		ObjectTypePtr objType = ObjectManager->loadObjectType(parts[i].objNumber);
		if (!objType)
			objType = ObjectManager->getObjectType(parts[i].objNumber);
		if (objType)
			switch (objType->getObjectTypeClass()) 
			{
				case BATTLEMECH_TYPE:
					numMechs++;
					break;
				case VEHICLE_TYPE:
					numVehicles++;
					break;
			}

		float increment = 6.5f/(numParts + 1);
		loadProgress += increment;
	}

	switch (loadType) 
	{
		case MISSION_LOAD_SP_QUICKSTART:
		case MISSION_LOAD_SP_LOGISTICS:
			break;
		case MISSION_LOAD_MP_QUICKSTART:
		case MISSION_LOAD_MP_LOGISTICS:
			numMechs = 64;
			numVehicles = 64;
			break;
	}

	loadProgress = 55.0f;

	pakFile.seekPacket( 1 );
	ObjectManager->countTerrainObjects(&pakFile, (numMechs + MAX_TEAMS * MAX_REINFORCEMENTS_PER_TEAM) + (numVehicles + MAX_TEAMS * MAX_REINFORCEMENTS_PER_TEAM)/* + ObjectManager->maxElementals*/ + 1);
	loadProgress = 58.0f;
	ObjectManager->setNumObjects(numMechs, numVehicles, 0, -1, -1, -1, 100, 50, 0, 130, -1);

	//-------------------------
	// Load the mech objects...
	long curMech = 0;
	long curVehicle = 0;
	for (long t = 0; t < 8; t++)
		for (long i = 1; i < (numParts + 1); i++) 
		{
			bool loadEm = true;
			if (loadType == MISSION_LOAD_MP_LOGISTICS)
				loadEm = false;
			if (loadType == MISSION_LOAD_SP_LOGISTICS)
				if (parts[i].commanderID == 0 && !parts[i].destroyed)
					loadEm = false;
			if (loadType == MISSION_LOAD_MP_QUICKSTART)
				if (parts[i].commanderID == -1)
					loadEm = false;
			if (loadEm) {
				ObjectTypePtr objType = ObjectManager->getObjectType(parts[i].objNumber);
				if (objType)
					switch (objType->getObjectTypeClass()) 
					{
						case BATTLEMECH_TYPE:
							if (parts[i].teamId == t) 
							{
								BattleMechPtr mech = ObjectManager->getMech(curMech++);
								createPartObject(i, mech);
								float increment = 10.0f/(numParts + 1);
								loadProgress += increment;
							}
							break;
						case VEHICLE_TYPE:
							if (parts[i].teamId == t) 
							{
								GroundVehiclePtr vehicle = ObjectManager->getVehicle(curVehicle++);
								createPartObject(i, vehicle);
								float increment = 10.0f/(numParts + 1);
								loadProgress += increment;
							}
							break;
					}
				}
			else 
			{
				MechWarrior::freeWarrior(MechWarrior::warriorList[parts[i].pilot]);
			}
		}

#ifdef LAB_ONLY
	x1=GetCycles();
	MCTimeMoverPartsLoad=x1-x;
#endif

	loadProgress = 68.0f;

	ObjectManager->loadTerrainObjects(&pakFile, loadProgress, 30);

	loadProgress = 98.0f;

	ObjectManager->buildMoverLists();

	if (MPlayer)
		MPlayer->initSpecialBuildings(commandersToLoad);

	//----------------------------------------------
	// Read in the Mission Time Limit.
	{
		m_timeLimit = -1.0f	/*seconds  IF -1.0 mission never times out!!! -fs*/;
		long result = 0;
		result = missionFile->seekBlock("MissionSettings");
		if (NO_ERR == result)
		{
			float tmpFloat = 0.0;
			result = missionFile->readIdFloat("TimeLimit", tmpFloat);
			if (NO_ERR == result)
			{
				m_timeLimit = tmpFloat;
			}
		}

		if ( MPlayer )
			m_timeLimit = MPlayer->missionSettings.timeLimit;
	}

	if (NumDisableAtStart) {
		for (long i = 0; i < NumDisableAtStart; i++)
			ObjectManager->getByWatchID(parts[DisableAtStart[i]].objectWID)->setDebugFlag(OBJECT_DFLAG_DISABLE, true);
	}

	//----------------------------------------------
	// Read in the Objectives.  Safe to have none.
	for (int i = 0; i <= maxTeamID; i++)
		Team::teams[i]->loadObjectives(missionFile);

/*	numObjectives = 0; // this refers to the number of *old* objectives
	objectives = 0;

	warning1 = FALSE;
	warning2 = FALSE;

	Team::home->objectives.Clear();
	Team::home->objectives.Read(missionFile);

	Team::home->numPrimaryObjectives = 0;
	CObjectives::EIterator it = Team::home->objectives.Begin();
	while (!it.IsDone())
	{
		if (1 == (*it)->Priority())
		{
			Team::home->numPrimaryObjectives += 1;
		}
		it++;
	}
	ReadNavMarkers(missionFile, Team::home->objectives);
*/
#ifdef LAB_ONLY
	x=GetCycles();
	MCTimeObjectiveLoad=x-x1;
#endif

	//----------------------------
	// Read in Commander Groups...
	for (long curCommanderId = 0; curCommanderId < MAX_MC_PLAYERS; curCommanderId++) {
		long numGroups = 0;
		char headingStr[128];
		
		if (commandersToLoad[curCommanderId][0] == -1)
			continue;

		sprintf(headingStr, "Commander%ldGroup:%ld", curCommanderId, numGroups);
		result = missionFile->seekBlock(headingStr);
		while (result == NO_ERR) {
			//---------------------------
			// Read in the Group Mates...
			bool pointSet = FALSE;
			long groupMates[MAX_MOVERGROUP_COUNT_START];
			result = missionFile->readIdLongArray("Mates", groupMates, MAX_MOVERGROUP_COUNT_START);
			Assert(result == NO_ERR, result, " could not find Mates in Group in Scenario File ");
			for (long curMate = 0; curMate < MAX_MOVERGROUP_COUNT_START; curMate++) {
				if ((groupMates[curMate] > 0) && parts[groupMates[curMate]].objectWID) {
					ObjectManager->setPartId(ObjectManager->getByWatchID(parts[groupMates[curMate]].objectWID), commandersToLoad[curCommanderId][0], numGroups, curMate);
					Commander::commanders[commandersToLoad[curCommanderId][0]]->getGroup(numGroups)->add((MoverPtr)ObjectManager->getByWatchID(parts[groupMates[curMate]].objectWID));
					if (!pointSet) {
						Commander::commanders[commandersToLoad[curCommanderId][0]]->getGroup(numGroups)->selectPoint(true);
						pointSet = true;
					}
				}
			}
			
			numGroups++;
			sprintf(headingStr, "Commander%ldGroup:%ld", curCommanderId, numGroups);
			result = missionFile->seekBlock(headingStr);
		}
	}

	//-----------------------------------------------------------------------
	// Now that the parts are loaded, let's build the roster for each team...
	for (int i = 0; i < Team::numTeams; i++)
		Team::teams[i]->buildRoster();

	//---------------------------------------------------------------------------------
	// If we're not playing multiplayer, make sure all home commander movers have their
	// localMoverId set to 0, so the iface can at least check if a mover is player
	// controlled...
	if (!MPlayer)
		Commander::home->setLocalMoverId(0);

#ifdef LAB_ONLY
	x1=GetCycles();
	MCTimeCommanderLoad=x1-x;
#endif

	//-----------------------------------------------------
	// This tracks time since scenario started in seconds.
	LastTimeGetTime = 0xffffffff;
	scenarioTime = 0.0;
	MissionStartTime = 0;
	runningTime = 0.0;
	actualTime = 0.0;

	gameSystemFile->close();
	delete gameSystemFile;
	gameSystemFile = NULL;

	//----------------------------
	// Create and load the Weather
	weather = new Weather;
	weather->init(missionFile);
	
 	//---------------------------------------------------------------
	// Start the Camera and Lists
	eye = new GameCamera;
	eye->init();
	gosASSERT(eye != NULL);

	result = eye->init(missionFile);
	gosASSERT(result == NO_ERR);

	eye->inMovieMode = false;

	loadProgress = 99.0;

#ifdef LAB_ONLY
	x=GetCycles();
	MCTimeMiscLoad=x-x1;
#endif

	//----------------------------------------------------------------------------
	// Start the Mission GUI
	missionInterface = new MissionInterfaceManager;
	gosASSERT(missionInterface != NULL);
	
	missionInterface->initTacMap( &pakFile, 2 );
	
	FullPathFileName missionScreenName;
	missionScreenName.init(artPath,"missionScrn",".fit");
	
	FitIniFile missionLoader;
	result = missionLoader.open(missionScreenName);
	gosASSERT(result == NO_ERR);
	
	missionInterface->init(&missionLoader);
	missionInterface->initMechs();
	missionLoader.close();
	
	//----------------------------------------------------------------------------
	userInput->setMouseCursor(mState_NORMAL);

	loadProgress = 100.0;

	
	//MechWarrior::initGoalManager(200);

	if (tempSpecialAreaFootPrints) {
		systemHeap->Free(tempSpecialAreaFootPrints);
		tempSpecialAreaFootPrints = NULL;
		tempNumSpecialAreas = 0;
	}

	Mover::initOptimalCells(32);

	//--------------------------------------------------
	// Close all walls and open gates and landbridges...
//	GameObjectPtr wallObjects[MAX_WALL_OBJECTS];
//	long numWalls = ObjectManager->getSpecificObjects(BUILDING, BUILDING_SUBTYPE_WALL, wallObjects, MAX_WALL_OBJECTS);
//	for (i = 0; i < numWalls; i++)
//		((BuildingPtr)wallObjects[i])->closeSubAreas();
//	long numLandBridges = ObjectManager->getSpecificObjects(BUILDING, BUILDING_SUBTYPE_LANDBRIDGE, wallObjects, MAX_WALL_OBJECTS);
//	for (i = 0; i < numLandBridges; i++)
//		((BuildingPtr)wallObjects[i])->openSubAreas();
//	for (i = 0; i < ObjectManager->getNumGates(); i++) {
//		GatePtr gate = ObjectManager->getGate(i);
//		gate->openSubAreas();
//	}

	if (CombatLog)
		MechWarrior::logPilots(CombatLog);

#ifdef LAB_ONLY
	x1=GetCycles();
	MCTimeGUILoad=x1-x;
#endif

#ifdef LAB_ONLY	
	//Add Mission Load statistics to GameOS Debugger screen!
	MCTimeABLLoad       *= OneOverProcessorSpeed;
	MCTimeMiscToTeamLoad*= OneOverProcessorSpeed;
	MCTimeTeamLoad      *= OneOverProcessorSpeed;
	MCTimeObjectLoad    *= OneOverProcessorSpeed;
	MCTimeTerrainLoad   *= OneOverProcessorSpeed;
	MCTimeMoveLoad      *= OneOverProcessorSpeed;
	MCTimeMissionABLLoad*= OneOverProcessorSpeed;
	MCTimeWarriorLoad   *= OneOverProcessorSpeed;
	MCTimeMoverPartsLoad*= OneOverProcessorSpeed;
	MCTimeObjectiveLoad *= OneOverProcessorSpeed;
	MCTimeCommanderLoad *= OneOverProcessorSpeed;
	MCTimeMiscLoad      *= OneOverProcessorSpeed;
	MCTimeGUILoad       *= OneOverProcessorSpeed;
#endif

	missionFile->close();
	delete missionFile;
	missionFile = NULL;
}

//----------------------------------------------------------------------------------
// Sets mission active.  Assumes that whatever we needed to do to the mission data
// set for logistis has been done and player is ready to play!
void DEBUGWINS_setGameObject (long debugObj, GameObjectPtr obj);
extern long GameObjectWindowList[3];
extern long NumGameObjectsToDisplay;

void Mission::start (void)
{
	active = true;
	for (long i = 0; i < NumGameObjectsToDisplay; i++)
		DEBUGWINS_setGameObject(-1, ObjectManager->getByWatchID(parts[GameObjectWindowList[i]].objectWID));
}

//----------------------------------------------------------------------------------
void Mission::initTGLForMission()
{
	//---------------------------------------------------------
	// End the Tiny Geometry Layer Heap for Logistics
	if (TG_Shape::tglHeap)
	{
		//Shut down the TGL RAM pools.
		if (colorPool)
		{
			colorPool->destroy();
			delete colorPool;
			colorPool = NULL;
		}
		
		if (vertexPool)
		{
			vertexPool->destroy();
			delete vertexPool;
			vertexPool = NULL;
		}

		if (facePool)
		{
			facePool->destroy();
			delete facePool;
			facePool = NULL;
		}

		if (shadowPool)
		{
			shadowPool->destroy();
			delete shadowPool;
			shadowPool = NULL;
		}

		if (trianglePool)
		{
			trianglePool->destroy();
			delete trianglePool;
			trianglePool = NULL;
		}
		
		TG_Shape::tglHeap->destroy();

		delete TG_Shape::tglHeap;
		TG_Shape::tglHeap = NULL;
	}

	loadProgress += 1.0f;

	//------------------------------------------------------
	// Start the Tiny Geometry Layer Heap for the Mission.
	if ( !TG_Shape::tglHeap )
	{
		//---------------------------------------------------------
		// 128 MB, not 40: room for the larger pools below (about 37 MB) and
		// the shapes. Reserved, not touched: pages cost memory only once used.
		unsigned long tglHeapSize = 128 * 1024 * 1024;

		TG_Shape::tglHeap = new UserHeap;
		TG_Shape::tglHeap->init(tglHeapSize,"TinyGeom");
		
		//Start up the TGL RAM pools.
		// Sixteen times the original sizes: a shape that finds a pool empty is
		// not drawn that turn (TG_Shape::MultiTransformShape), and in VR, where
		// every object in range is transformed, mc2_16 at FogPos 75 ran out
		// before the last mechs, which vanished. mc2_19's battle with shadows
		// peaks at about a fifth of these (80% of four times, 85% at FogPos 100).
		tglPoolsWarned = false;
		colorPool 		= new TG_VertexPool;
		colorPool->init(480000);
		
		vertexPool 		= new TG_GOSVertexPool;
		vertexPool->init(480000);
		
		facePool 		= new TG_DWORDPool;
		facePool->init(640000);
		
		shadowPool 		= new TG_ShadowPool;
		shadowPool->init(480000);
		
		trianglePool 	= new TG_TrianglePool;
		trianglePool->init(320000);
	}

	loadProgress += 4.0f;

	//Stupid hack for now.  Should really get from prefs!!
	// Needed cause Heidi resets in logistics.
	useFog = true;
	useShadows = prefs.useShadows;
}


//----------------------------------------------------------------------------------
void Mission::destroy (bool initLogistics)
{
	// before anything goes: the worker reads it, and its radio messages need it
	if (PathManager)
		PathManager->finishWorker();

	//---------------------------------------------------------------
	// Shutdown the Mission Interface
	if (missionInterface)
	{
		missionInterface->destroy();
		
		delete missionInterface;
		missionInterface = NULL;
	}
	
	delete missionBrain;
	missionBrain = NULL;

	delete missionBrainParams;
	missionBrainParams = NULL;

	//Team::home->objectives.Clear();

	//---------------------------------------------------------------
	// End the Camera and Lists
	if (eye)
	{
		eye->destroy();

		delete eye;
		eye = NULL;
	}

	if (PathManager) {
		PathManager->destroy();
		delete PathManager;
		PathManager = NULL;
	}
	MOVE_cleanup();

	MechWarrior::shutdown();
	
	delete weather;
	weather = NULL;

	//------------------------------------------------------------
	// End the Terrain System
	if (land)
	{
		land->destroy();

		delete land;
		land = NULL;
	}

	//--------------------------------------------------------------
	// Shut down the object system
	// CANNOT just delete heaps do to our ASSHOLE MUNGA/ADEPT
	// CODE which cannot be shutdown and restarted more then once.
	//
	// I wish I could just do demos and call that game experience!!!!
	//
	if (ObjectManager)
	{
		ObjectManager->destroy();
		delete ObjectManager;
		ObjectManager = NULL;
	}
	
	if (Mover::sortList)
	{
		delete Mover::sortList;
		Mover::sortList = NULL;
	}

	if (SensorSystem::sortList)
	{
		delete SensorSystem::sortList;
		SensorSystem::sortList = NULL;
	}

	if (GVAppearanceType::SensorTriangleShape)
	{
		delete GVAppearanceType::SensorTriangleShape;
		GVAppearanceType::SensorTriangleShape = NULL;
	}
	
	if (GVAppearanceType::SensorCircleShape)
	{
		delete GVAppearanceType::SensorCircleShape;
		GVAppearanceType::SensorCircleShape = NULL;
	}

	if (Mech3DAppearanceType::SensorSquareShape)
	{
		delete Mech3DAppearanceType::SensorSquareShape;
		Mech3DAppearanceType::SensorSquareShape = NULL;
	}
	
	if (MasterComponent::masterList) 
	{
		MasterComponent::freeMasterList();
	}

	//-----------------------------------
	// Get rid of the Effects manager
	if (weaponEffects)
		weaponEffects->destroy();

	delete weaponEffects;
	weaponEffects = NULL;

	if ( craterManager )
	{
		craterManager->destroy();
		missionHeap->Free( craterManager );
		craterManager = NULL;
	}

	//-----------------------------------
	// Sensors now stored in the missionHeap
	// Which goes away several lines below this
	//if (SensorManager)
	//{
	//	SensorManager->destroy();
	//	delete SensorManager;
	//	SensorManager = NULL;
	//}

	long numt = Team::numTeams;
	for (long i = 0; i < numt; i++)
		if (Team::teams[i]) {
			delete Team::teams[i];
			Team::teams[i] = NULL;
		}
	Team::numTeams = 0;
	// home pointed into the array just freed; readers check it for NULL.
	Team::home = NULL;

	long numC = Commander::numCommanders;
	for (int i = 0; i < numC; i++)
		if (Commander::commanders[i]) {
			delete Commander::commanders[i];
			Commander::commanders[i] = NULL;
		}
	Commander::numCommanders = 0;
	Commander::home = NULL;

	if (Mover::triggerAreaMgr) {
		delete Mover::triggerAreaMgr;
		Mover::triggerAreaMgr = NULL;
	}

	if (MoverGroup::goalMap)
	{
		systemHeap->Free(MoverGroup::goalMap);
		MoverGroup::goalMap = NULL;
	}

	if (MoverGroup::goalOpenList)
	{
		delete MoverGroup::goalOpenList;
		MoverGroup::goalOpenList = NULL;
	}

	if (openList)
	{
		delete openList;
		openList = NULL;
	}

	if (Team::sortList)
	{
		delete Team::sortList;
		Team::sortList = NULL;
	}

	closeABL();

	//------------------------------------------------------------
	// End the Mission Heap
	if (missionHeap)
	{
		missionHeap->destroy();
		
		delete missionHeap;
		missionHeap = NULL;
	}
	
	if ( appearanceTypeList )
	{
		appearanceTypeList->destroy();
		delete appearanceTypeList;
		appearanceTypeList = NULL;
	}
	
	if (initLogistics)
		initTGLForLogistics();
	else
	{
		//---------------------------------------------------------
		// End the Tiny Geometry Layer Heap for Logistics
		if (TG_Shape::tglHeap)
		{
			//Shut down the TGL RAM pools.
			if (colorPool)
			{
				colorPool->destroy();
				delete colorPool;
				colorPool = NULL;
			}

			if (vertexPool)
			{
				vertexPool->destroy();
				delete vertexPool;
				vertexPool = NULL;
			}

			if (facePool)
			{
				facePool->destroy();
				delete facePool;
				facePool = NULL;
			}

			if (shadowPool)
			{
				shadowPool->destroy();
				delete shadowPool;
				shadowPool = NULL;
			}

			if (trianglePool)
			{
				trianglePool->destroy();
				delete trianglePool;
				trianglePool = NULL;
			}

			TG_Shape::tglHeap->destroy();

			delete TG_Shape::tglHeap;
			TG_Shape::tglHeap = NULL;
		}
	}
	
//	userInput->mouseOff();

	active = FALSE;
	scenarioResult = mis_PLAYING;		//We've completed the mission.  Set it back to playing!
	GeneralAlarm = false;

	EllipseElement::removeTextureHandle();

	//The flush below will remove this one.
	Mover::holdFireIconHandle = 0;

	// the mesh list points at shapes and vertex buffers about to go
	mcTextureManager->clearArrays();
	mcTextureManager->flush();
	mcTextureManager->freeVertices();
	mcTextureManager->freeShapes();

	soundSystem->purgeSoundSystem();

	missionFileName[0] = 0;
	
	if (CObjective::s_markerFont)
	{
		delete CObjective::s_markerFont;
		CObjective::s_markerFont = NULL;
	}

	//Heading back to logistics now.  Change screen back to 800x600
//	if (renderer == 3)
//		gos_SetScreenMode(800,600,16,0,0,0,true,false,0,false,0,renderer);
//	else
//		gos_SetScreenMode(800,600,16,0,0,0,0,false,0,false,0,renderer);

	//Start finding the Leaks
	//systemHeap->dumpRecordLog();
}

//----------------------------------------------------------------------------------

void Mission::handleMultiplayMessage (long code, long param1) {

	if (missionBrainCallback) {
		CurMultiplayCode = code;
		CurMultiplayParam = param1;
		missionBrain->execute(NULL, missionBrainCallback);
		CurMultiplayCode = 0;
		CurMultiplayParam = 0;
	}
}

//----------------------------------------------------------------------------------

void Mission::startObjectiveTimers (void) {

	for (long i=0;i<(long)numObjectives;i++)
	{
		if (objectives[i].timeLeft > 0.0)
		{
			setObjectiveTimer(i,objectives[i].timeLeft);
		}
	}
}

//----------------------------------------------------------------------------------
long Mission::setObjectiveTimer (long objectiveNum, float timeLeft)
{
	gosASSERT((objectiveNum >= 0) && objectiveNum < (long)numObjectives);
		
	long timerNumber = OBJECTIVE_1_TIMER + objectiveNum;
	
	//------------
	// Add Timer.
	TimerPtr timer = timerManager->getTimer(timerNumber);
	gosASSERT(timer != NULL);
	timer->setTimer(timeLeft);

	return(NO_ERR);
}	

//----------------------------------------------------------------------------------
float Mission::checkObjectiveTimer (long objectiveNum)
{
	gosASSERT((objectiveNum >= 0) || objectiveNum < (long)numObjectives);

	long timerNumber = OBJECTIVE_1_TIMER + objectiveNum;
	unsigned long timeLeft = 0;

	TimerPtr timer = timerManager->getTimer(timerNumber);
	gosASSERT(timer != NULL);

	timeLeft = timer->getCurrentTime();
	
	return(timeLeft);
}	

//----------------------------------------------------------------------------------
long Mission::setObjectiveStatus (long objectiveNum, ObjectiveStatus status)
{
	gosASSERT((objectiveNum >= 0) || objectiveNum < (long)numObjectives);
	
	if (objectives)
		objectives[objectiveNum].status = status;
	
	return(NO_ERR);
}	

//----------------------------------------------------------------------------------
bool Mission::checkObjectiveSuccess (void)
{
	//NOW uses NEW(tm) objectives.
	long count = 0;
	bool result = false;
	if (Team::home->objectives.Count())
	{
		for ( CObjectives::EIterator iter = Team::home->objectives.Begin(); !iter.IsDone(); iter++, count++ )
		{
			//Must iterate through ALL objectives and check.
			result |= (*iter)->StatusChangedSuccess();
		}
	}
	
	return result;
}

//----------------------------------------------------------------------------------
bool Mission::checkObjectiveFailed (void)
{
	//NOW uses NEW(tm) objectives.
	long count = 0;
	bool result = false;
	if (Team::home->objectives.Count())
	{
		for ( CObjectives::EIterator iter = Team::home->objectives.Begin(); !iter.IsDone(); iter++, count++ )
		{
			//Must iterate through ALL objectives and check.
			result |= (*iter)->StatusChangedFailed();
		}
	}
	
	return result;
}

//----------------------------------------------------------------------------------
ObjectiveStatus Mission::checkObjectiveStatus (long objectiveNum)
{
	//NOW uses NEW(tm) objectives.
	long count = 0;
	if (Team::home->objectives.Count())
	{
		for ( CObjectives::EIterator iter = Team::home->objectives.Begin(); !iter.IsDone(); iter++, count++ )
		{
			if (count == objectiveNum)
			{
				return (*iter)->Status(Team::home->objectives);
			}
		}
	}
	
	return OS_UNDETERMINED;
}	

//----------------------------------------------------------------------------------
long Mission::setObjectiveType (long objectiveNum, ObjectiveType type)
{
	// (the original check used || and so passed every number)
	if (objectives && (objectiveNum >= 0) && (objectiveNum < (long)numObjectives))
		objectives[objectiveNum].type = type;
	
	return(NO_ERR);
}	

//----------------------------------------------------------------------------------
ObjectiveType Mission::checkObjectiveType (long objectiveNum)
{
	ObjectiveType result = PrimaryGoal;

	if (objectives && (objectiveNum >= 0) && (objectiveNum < (long)numObjectives))
		result = objectives[objectiveNum].type;
	
	return(result);
}	

//----------------------------------------------------------------------------------
void Mission::setObjectivePos (long objectiveNum, float realX, float realY, float realZ)
{
	gosASSERT((objectiveNum >= 0) || objectiveNum < (long)numObjectives);
		
	if (objectives)
	{
		objectives[objectiveNum].position.x = realX;
		objectives[objectiveNum].position.y = realY;
		objectives[objectiveNum].position.z = realZ;
	}
}


//---------------------------------------------------------------------------


