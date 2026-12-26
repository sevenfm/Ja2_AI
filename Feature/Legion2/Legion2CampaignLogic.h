#ifndef __LEGION2_CAMPAIGN_LOGIC_H
#define __LEGION2_CAMPAIGN_LOGIC_H

#include "Feature/CampaignMod/CampaignModTypes.h"
#include "Feature/Legion2/Legion2Types.h"

class SOLDIERTYPE;
struct STRATEGICEVENT;

namespace Legion2
{
	// Tactical & strategic campaign handlers invoked by Legion2Mod.
	BOOLEAN HandleCheckFactLogic(UINT16 usFact, UINT8 ubProfileID);
	BOOLEAN HandleNpcActionLogic(UINT8 ubTargetNPC, UINT16 usActionCode, UINT8 ubQuoteNum);
	BOOLEAN HandleStartDialogueMessageBoxLogic(UINT8 ubProfileID, UINT16 usMessageBoxType, CampaignMod::DialogueMsgBoxCallback pfnCallback);
	BOOLEAN HandleDialogueMessageBoxCallbackLogic(UINT16 usMessageBoxType, UINT8 ubExitValue);
	BOOLEAN HandleStrategicEventLogic(STRATEGICEVENT* pEvent);
	BOOLEAN GetCustomHistoryTextLogic(UINT8 ubCode, UINT8 ubSecondCode, INT16 sSectorX, INT16 sSectorY, STR16 pBuf, UINT32 uiBufChars);
	BOOLEAN ResolveCivQuoteFileLogic(UINT16 ubCivQuoteID, CHAR8* szFileName, UINT32 uiBufSize);
	BOOLEAN HandleRefusedSlotItemLogic(SOLDIERTYPE* pSoldier, UINT32 uiHandPos, UINT16 usReplaceItem);
	BOOLEAN HandleCustomItemUseLogic(SOLDIERTYPE* pSoldier, INT32 sGridNo, INT8 bLevel, UINT16 usHandItem);
	BOOLEAN HandleExplosionAtGridNoLogic(INT32 sGridNo, UINT32 uiDist);
	BOOLEAN ResolveAltMapSuffixLogic(INT16 sMapX, INT16 sMapY, INT8 bSectorZ, CHAR8* szExtension, UINT32 uiBufSize);

	void OnProfilesLoadedLogic();
	void OnSectorEnteredLogic(INT16 sMapX, INT16 sMapY, INT8 bSectorZ);
	void OnSoldierDeathLogic(SOLDIERTYPE* pSoldier);
	void OnSoldierSeenLogic(SOLDIERTYPE* pObserver, SOLDIERTYPE* pSeen);
	void OnDoorTouchedLogic(SOLDIERTYPE* pSoldier);
	void OnCivilianGroupAttackedLogic(SOLDIERTYPE* pAttacker, SOLDIERTYPE* pAttacked);
	BOOLEAN ResolveHostileCivSideLogic(SOLDIERTYPE* pSoldier, INT8* pbNewSide, BOOLEAN* pfConvertToEnemyTeam);
	BOOLEAN FormatNpcQuoteTextLogic(UINT8 ubProfileID, const CHAR16* szSrcQuote, CHAR16* szDstQuote, UINT32 uiDstChars);

	BOOLEAN IsLaptopAccessibleLogic() noexcept;
	BOOLEAN CanReceiveNewEmailLogic() noexcept;
	BOOLEAN OnFirstMercHiredLogic(SOLDIERTYPE* pSoldier);
	BOOLEAN ResolveSeveredHeadItemLogic(UINT8 ubProfileID, UINT16* pusHeadItem) noexcept;
	BOOLEAN ResolvePortraitOverrideLogic(UINT8 ubProfileID, INT32 iFaceFileID, BOOLEAN fBigFace, CHAR8* szFileName, UINT32 uiBufSize);
	BOOLEAN ResolveCustomDialogueFileLogic(UINT8 ubProfileID, UINT16 usQuoteNum, BOOLEAN fWavFile, BOOLEAN fIsNpcDialogue, CHAR8* szFileName, UINT32 uiBufSize);
	void ApplyNpcRecordOverrideLogic(UINT8 ubNPC, UINT8 ubRecord, void* pQuoteInfo);
	BOOLEAN CanTravelToSectorLogic(INT16 sSectorX, INT16 sSectorY, INT8 bSectorZ, BOOLEAN fByHeli, CHAR16* szDenyMsg, UINT32 uiBufChars);
	BOOLEAN GetCustomCreatureLairSectorLogic(UINT8* pubSector, UINT8* pubSectorZ, INT32* piLairID) noexcept;
}

#endif
