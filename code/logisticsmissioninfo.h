#ifndef LOGISTICSMISSIONINFO_H
#define LOGISTICSMISSIONINFO_H
/*************************************************************************************************\
LogisticsMissionInfo.h			: Interface for the LogisticsMissionInfo component.
//---------------------------------------------------------------------------//
// Copyright (C) Microsoft Corporation. All rights reserved.                 //
//===========================================================================//
\*************************************************************************************************/

#ifndef ELIST_H
#include"elist.h"
#endif

#include"estring.h"

#define MAX_PLAYER_NAME_LENGTH 64

//*************************************************************************************************
class FitIniFile;
class MercMode;
/**************************************************************************************************
CLASS DESCRIPTION
LogisticsMissionInfo:
**************************************************************************************************/
#include"mc2xsupport.h"

class LogisticsMissionInfo
{
	public:

		LogisticsMissionInfo();
		~LogisticsMissionInfo();
		
		
		long init( FitIniFile& file ); // init campaign
		void save( FitIniFile& file );
		long load( FitIniFile& file );// init previously saved stuff


		long getAvailableMissions( const char** missions, int& numberOfEm );
		long getCurrentMissions( const char** missions, int& numberOfEm );

		bool getMissionAvailable( const char* missionName );

		bool isMissionComplete( const char* missionName );
		bool isSingleMission() const;

		long setNextMission( const char* missionName );
		void setMissionComplete( );

		long getCurrentLogisticsTuneId();

		long getCurrentMissionId();
		
		const EString& getCurrentPurchaseFile() const;
		const EString& getCurrentMission() const { return currentMissionName; }
		const EString& getLastMission() const { return lastMissionName; }

		long				getCurrentDropWeight() const;
		const char*			getCurrentVideo() const;
		const char*			getCurrentOperationFile() const;
		const char*			getCurrentMissionDescription() const;
		const char*			getCurrentMissionFriendlyName() const;
		const char*			getMissionFriendlyName( const char* missionName ) const;
		const char*			getCurrentABLScriptName() const;

		int					getCurrentRP() const;
		int					getCBills() const { return CBills; }
		void				incrementCBills(int amount) { CBills += amount; }
		void				decrementCBills(int amount) { CBills -= amount; }

		const EString& 		getCampaignName( ) const { return campaignName; }
		const EString&		getCampaignDisplayName() const { return campaignDisplayName; }

		bool				campaignOver() const;
		// whether winning the current mission ends the campaign (by the rule
		// setMissionComplete moves on to the next group with)
		bool				isLastMission() const;

		const char*			getCurrentBigVideo() const;
		const char*			getFinalVideo() const;

		void				setMultiplayer();
		void				setPurchaseFile( const char* fileName );

//		long				getMaxTeams() const { return maxTeams; }
//		long				getMaxPlayers() const { return maxPlayers; }

		int					getAdditionalPurachaseFiles( const char** list, long& maxCount );
		void				addBonusPurchaseFile( const char* fileName ); // extra bonus
		int					getPlayedPurchaseFiles( const char** list, int maxCount ) const;

		bool				skipLogistics();
		bool				showChooseMission();

		bool				skipPilotReview();
		bool				skipSalvageScreen();
		bool				skipPurchasing();

		void				setSingleMission( const char* pName );

		// mercenary mode, planning/future-features/OPEN-WORLD.md
		bool				isMercenary() const { return merc != NULL; }
		bool				mercJumpSelected() const;
		bool				mercChampionSelected() const;
		bool				mercRivalSelected() const;
		bool				mercJump();
		void				mercAddRepairBill( float damageFraction, long tons );
		void				mercMissionDone( bool hasMechs );
		void				mercMissionLost();
		bool				mercShowBoardAfterLoss();
		void				mercRefreshJumps();

		bool				canHaveSalavageCraft();
		bool				canHaveRepairTruck();
		bool				canHaveScoutCopter();
		bool				canHaveArtilleryPiece();
		bool				canHaveAirStrike();
		bool				canHaveSensorStrike();
		bool				canHaveMineLayer();
		// wolfman-MC2X's own support units (mc2xsupport.h): a switch per unit
		bool				canHaveMC2XSupport( int missionSwitch );
		bool				getVideoShown();
		void				setVideoShown();

		long				getCurrentMissionNumber()
		{
			return currentMission;
		}

		void				setCurrentMissionNumber(long cMission);


	
	private:

	
		class MissionInfo
		{
		public:
			~MissionInfo();
			EString missionDescriptiveName;
			EString fileName;
			EString description;
			EString purchaseFileName;
			EString videoName;
			bool mandatory;
			bool completePrevious;
			bool completed;
			long resourcePoints;
			long additionalCBills;
			long dropWeight;
			bool playLogistics;
			bool playSalvage;
			bool playPilotPromotion;
			bool playPurchasing;
			bool playMissionSelection;
			bool hidden;
			bool enableSalavageCraft;
			bool enableRepairTruck;
			bool enableScoutCopter;
			bool enableArtilleryPiece;
			bool enableAirStrike;
			bool enableSensorStrike;
			bool enableMineLayer;
			// wolfman-MC2X's <x>EnabledDefault switches, mc2xsupport::Switch order
			bool enableMC2XSupport[mc2xsupport::kSwitchCount];
			bool locked = false;	// on the star map, but its button is disabled
		};	

		typedef EList<MissionInfo*, MissionInfo*> MISSION_LIST;
		typedef EList< char*, char* > FILE_LIST;


		class MissionGroup
		{
		public:
			long numberToBeCompleted;
			EString videoFileName;
			EString operationFileName;
			EString bigVideoName;
			EString ablBrainName;
			long logisticsTuneId = 0;
			MISSION_LIST infos;
			// only a group with a "PreVideo" set this, and saving a campaign
			// (after each mission's results) wrote it for every group
			bool	bigVideoShown = false;
			bool	videoShown = false;
		};


		// DATA

		EString					campaignName;
		EString					campaignDisplayName;
		EString					playerName;
		EString					currentMissionName;
		EString					finalVideoName;
		long					currentStage;
		long					currentMission;

		long					lastStage;
		long					lastMission;
		EString					lastMissionName;

		MissionGroup*			groups;
		long					groupCount;

		long					CBills;

		void					clear();
		bool					bMultiplayer;

		FILE_LIST				additionalPurchaseFiles;

		MercMode*				merc;
		long					mercCBillsBefore;
		bool					mercRivalJustWon;
		void					mercSelectFirstOpen();
		void					mercRebuildBoard();

		LogisticsMissionInfo::MissionInfo* getPreviousMission();
		void readMissionInfo( FitIniFile& file, LogisticsMissionInfo::MissionInfo* pInfo );




		// HELPER FUNCTIONS

};


//*************************************************************************************************
#endif  // end of file ( LogisticsMissionInfo.h )
