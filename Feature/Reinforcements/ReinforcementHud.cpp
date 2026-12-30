#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "Feature/Reinforcements/ReinforcementHud.h"
#include "Feature/Reinforcements/ReinforcementLogic.h"
#include "Feature/Reinforcements/ReinforcementState.h"

#include "Types.h"
#include "local.h"
#include "Video.h"
#include "vsurface.h"
#include "vobject.h"
#include "vobject_blitters.h"
#include "Font.h"
#include "Font Control.h"
#include "FileMan.h"
#include "mousesystem.h"
#include "GameSettings.h"
#include "Overhead.h"
#include "Interface.h"
#include "Interface Control.h"
#include "Map Information.h"
#include "RenderWorld.h"
#include "Soldier Control.h"
#include "ai.h"
#include "strategic.h"
#include "strategicmap.h"
#include "Strategic Movement.h"
#include "Queen Command.h"
#include "PreBattle Interface.h"
#include "Town Militia.h"
#include "Map Screen Interface Map.h"
#include "Reinforcement.h"

extern INT32 HEIGHT_PROGRESSBAR;
extern bool bHideTopMessage;

namespace Reinforcements
{
	namespace Hud
	{
		namespace
		{
			const UINT16 JAM_ICON_INDEX = 20u;
			const INT32 SIDE_EDGE_PAD = 4;
			const INT32 ICON_TEXT_GAP = 3;
			const INT32 ENTRY_GAP = 7;
			const INT32 TOP_BAR_SAFE_MARGIN_PAD = 6;
			const INT32 REALTIME_HOVER_HIDE_Y = 24;

			struct SideRenderData
			{
				HudDisplayMode mode;
				bool showJamIcon;
				bool hasCountdown;
				uint16_t turnsRemaining;
				uint8_t entryCount;
				std::array<HudDirectionEntry, 4> entries;

				bool HasContent() const noexcept
				{
					return mode != HudDisplayMode::Off && (showJamIcon || entryCount > 0u);
				}

				bool operator==(const SideRenderData& rhs) const noexcept
				{
					if (mode != rhs.mode
						|| showJamIcon != rhs.showJamIcon
						|| hasCountdown != rhs.hasCountdown
						|| turnsRemaining != rhs.turnsRemaining
						|| entryCount != rhs.entryCount)
					{
						return false;
					}
					for (uint8_t i = 0; i < entryCount; ++i)
					{
						const HudDirectionEntry& a = entries[i];
						const HudDirectionEntry& b = rhs.entries[i];
						if (a.originInsertCode != b.originInsertCode
							|| a.originSectorX != b.originSectorX
							|| a.originSectorY != b.originSectorY
							|| a.count != b.count
							|| a.countKnown != b.countKnown)
						{
							return false;
						}
					}
					return true;
				}

				bool operator!=(const SideRenderData& rhs) const noexcept
				{
					return !(*this == rhs);
				}
			};

			struct HudSnapshot
			{
				bool active;
				SideRenderData enemy;
				SideRenderData militia;

				bool operator==(const HudSnapshot& rhs) const noexcept
				{
					return active == rhs.active
						&& enemy == rhs.enemy
						&& militia == rhs.militia;
				}

				bool operator!=(const HudSnapshot& rhs) const noexcept
				{
					return !(*this == rhs);
				}
			};

			UINT32 g_enemyArrowVObj = 0u;
			bool g_hasEnemyArrowVObj = false;

			UINT32 g_militiaArrowVObj = 0u;
			bool g_hasMilitiaArrowVObj = false;

			bool g_hasLastTopBarSnapshot = false;
			HudSnapshot g_lastTopBarSnapshot = {};
			bool g_enemyRenderedOnTopBar = false;
			bool g_militiaRenderedOnTopBar = false;

			bool g_prevViewportEnemyDrawn = false;
			bool g_prevViewportMilitiaDrawn = false;
			INT32 g_prevViewportEnemyWidth = 0;
			INT32 g_prevViewportMilitiaWidth = 0;

			void ResetCachedState() noexcept
			{
				g_hasLastTopBarSnapshot = false;
				g_lastTopBarSnapshot = {};
				g_enemyRenderedOnTopBar = false;
				g_militiaRenderedOnTopBar = false;
				g_prevViewportEnemyDrawn = false;
				g_prevViewportMilitiaDrawn = false;
				g_prevViewportEnemyWidth = 0;
				g_prevViewportMilitiaWidth = 0;
			}

			bool TryLoadFourDirVObject(const char* relPath, UINT32& outHandle)
			{
				VOBJECT_DESC desc;
				std::memset(&desc, 0, sizeof(desc));
				desc.fCreateFlags = VOBJECT_CREATE_FROMFILE;
				FilenameForBPP(const_cast<STR>(relPath), desc.ImageFile);

				if (!FileExists(desc.ImageFile))
				{
					return false;
				}

				UINT32 handle = 0u;
				if (!AddVideoObject(&desc, &handle))
				{
					return false;
				}

				HVOBJECT hVObj = nullptr;
				if (!GetVideoObject(&hVObj, handle) || hVObj == nullptr || hVObj->usNumberOfObjects < 4u)
				{
					DeleteVideoObjectFromIndex(handle);
					return false;
				}

				outHandle = handle;
				return true;
			}

			void TintMilitiaArrowPalette(UINT32 handle)
			{
				HVOBJECT hVObj = nullptr;
				if (!GetVideoObject(&hVObj, handle) || hVObj == nullptr || hVObj->p16BPPPalette == nullptr)
				{
					return;
				}

				// Match strategic-map merc arrow shading slots [2..5] with a crisp militia-green ramp.
				hVObj->p16BPPPalette[2] = Get16BPPColor(static_cast<UINT32>(FROMRGB(165, 255, 165)));
				hVObj->p16BPPPalette[3] = Get16BPPColor(static_cast<UINT32>(FROMRGB(115, 235, 115)));
				hVObj->p16BPPPalette[4] = Get16BPPColor(static_cast<UINT32>(FROMRGB(70, 195, 75)));
				hVObj->p16BPPPalette[5] = Get16BPPColor(static_cast<UINT32>(FROMRGB(35, 140, 45)));
			}

			bool IsJamIconAvailable(UINT16& outWidth, UINT16& outHeight)
			{
				outWidth = 0u;
				outHeight = 0u;
				if (guiASSIGNMENTICONS == 0u)
				{
					return false;
				}
				HVOBJECT hVObj = nullptr;
				if (!GetVideoObject(&hVObj, guiASSIGNMENTICONS)
					|| hVObj == nullptr
					|| hVObj->usNumberOfObjects <= JAM_ICON_INDEX
					|| hVObj->pETRLEObject == nullptr)
				{
					return false;
				}
				outWidth = hVObj->pETRLEObject[JAM_ICON_INDEX].usWidth;
				outHeight = hVObj->pETRLEObject[JAM_ICON_INDEX].usHeight;
				return outWidth > 0u && outHeight > 0u;
			}

			bool GetArrowDimensions(bool isEnemy, uint8_t originInsertCode, UINT16& outWidth, UINT16& outHeight, UINT16& outSubimage)
			{
				outWidth = 0u;
				outHeight = 0u;
				outSubimage = OriginDirToTravelArrowIndex(originInsertCode);

				const bool loaded = isEnemy ? g_hasEnemyArrowVObj : g_hasMilitiaArrowVObj;
				const UINT32 handle = isEnemy ? g_enemyArrowVObj : g_militiaArrowVObj;
				if (!loaded)
				{
					return false;
				}

				HVOBJECT hVObj = nullptr;
				if (!GetVideoObject(&hVObj, handle)
					|| hVObj == nullptr
					|| hVObj->usNumberOfObjects <= outSubimage
					|| hVObj->pETRLEObject == nullptr)
				{
					return false;
				}

				outWidth = hVObj->pETRLEObject[outSubimage].usWidth;
				outHeight = hVObj->pETRLEObject[outSubimage].usHeight;
				return outWidth > 0u && outHeight > 0u;
			}

			void AsciiToWide(const char* src, CHAR16* dst, size_t dstLen) noexcept
			{
				if (dst == nullptr || dstLen == 0u)
				{
					return;
				}
				size_t i = 0u;
				if (src != nullptr)
				{
					while (i + 1u < dstLen && src[i] != '\0')
					{
						dst[i] = static_cast<CHAR16>(static_cast<unsigned char>(src[i]));
						++i;
					}
				}
				dst[i] = L'\0';
			}

			HudDisplayMode ClampDisplayMode(UINT8 rawValue) noexcept
			{
				switch (rawValue)
				{
				case 1u:
					return HudDisplayMode::ArrowsOnly;
				case 2u:
					return HudDisplayMode::ArrowsAndTurns;
				case 3u:
					return HudDisplayMode::Full;
				default:
					return HudDisplayMode::Off;
				}
			}

			uint8_t CardinalDirFromOrigin(INT16 battleX, INT16 battleY, INT16 originX, INT16 originY) noexcept
			{
				if (originX == battleX && originY == battleY - 1)
				{
					return INSERTION_CODE_NORTH;
				}
				if (originX == battleX + 1 && originY == battleY)
				{
					return INSERTION_CODE_EAST;
				}
				if (originX == battleX && originY == battleY + 1)
				{
					return INSERTION_CODE_SOUTH;
				}
				if (originX == battleX - 1 && originY == battleY)
				{
					return INSERTION_CODE_WEST;
				}
				return 255u;
			}

			void MergeDirectionEntry(
				SideRenderData& side,
				uint8_t originInsertCode,
				int16_t originX,
				int16_t originY,
				uint16_t addCount,
				bool countKnown)
			{
				if (originInsertCode > INSERTION_CODE_WEST)
				{
					return;
				}

				for (uint8_t i = 0; i < side.entryCount; ++i)
				{
					if (side.entries[i].originInsertCode == originInsertCode)
					{
						const uint32_t sum = static_cast<uint32_t>(side.entries[i].count) + static_cast<uint32_t>(addCount);
						side.entries[i].count = (sum > 65535u) ? static_cast<uint16_t>(65535u) : static_cast<uint16_t>(sum);
						if (side.entries[i].originSectorX == 0 && originX >= 1 && originX <= 16)
						{
							side.entries[i].originSectorX = originX;
							side.entries[i].originSectorY = originY;
						}
						// Only keep countKnown true when all merged sources for this direction have known counts.
						side.entries[i].countKnown = side.entries[i].countKnown && countKnown;
						return;
					}
				}

				if (side.entryCount < 4u)
				{
					HudDirectionEntry entry = {};
					entry.originInsertCode = originInsertCode;
					entry.originSectorX = originX;
					entry.originSectorY = originY;
					entry.count = addCount;
					entry.countKnown = countKnown;
					side.entries[side.entryCount++] = entry;
				}
			}

			uint16_t CountReinforcingMobileEnemiesInSector(INT16 srcX, INT16 srcY, INT16 battleX, INT16 battleY)
			{
				uint32_t total = 0u;
				GROUP* pGroup = gpGroupList;
				while (pGroup != nullptr)
				{
					if (!pGroup->fPlayer && !pGroup->fVehicle && pGroup->pEnemyGroup != nullptr
						&& pGroup->ubSectorX == srcX && pGroup->ubSectorY == srcY
						&& CanMobileEnemyGroupReinforce(
							static_cast<MovingEnemyMode>(gGameExternalOptions.ubAllowEnemyMovingReinforcements),
							pGroup->fBetweenSectors != FALSE,
							pGroup->ubNextX,
							pGroup->ubNextY,
							battleX,
							battleY))
					{
						total += static_cast<uint32_t>(pGroup->pEnemyGroup->ubNumAdmins)
							+ static_cast<uint32_t>(pGroup->pEnemyGroup->ubNumTroops)
							+ static_cast<uint32_t>(pGroup->pEnemyGroup->ubNumElites);
					}
					pGroup = pGroup->next;
				}
				return (total > 65535u) ? static_cast<uint16_t>(65535u) : static_cast<uint16_t>(total);
			}

			void PopulateEnemySide(SideRenderData& enemy)
			{
				enemy = {};
				enemy.mode = ClampDisplayMode(gGameExternalOptions.ubShowEnemyReinforcements);
				if (enemy.mode == HudDisplayMode::Off)
				{
					return;
				}

				const INT16 battleX = gWorldSectorX;
				const INT16 battleY = gWorldSectorY;
				const bool jammed = (SectorJammed() != FALSE);
				const bool missingRadio = (DoesEnemyNeedRadioOperatorInSector(battleX, battleY) != FALSE)
					&& (TeamHasActiveRadioOperator(ENEMY_TEAM) == FALSE);

				// 1. Collect already-pulled pending enemies in this battle sector (these still spawn even when jammed/no radio).
				bool hasPendingInSector = false;
				const UINT32 battleKnowledge = WhatPlayerKnowsAboutEnemiesInSector(battleX, battleY);
				const bool battleCountKnown = (battleKnowledge == KNOWS_HOW_MANY
					|| battleKnowledge == KNOWS_HOW_MANY_AND_WHERE_GOING
					|| TeamHasListeningRadioOperator(OUR_TEAM) != FALSE);

				for (GROUP* pGroup = gpGroupList; pGroup != nullptr; pGroup = pGroup->next)
				{
					if (pGroup->fPlayer || pGroup->fVehicle || pGroup->pEnemyGroup == nullptr)
					{
						continue;
					}
					if (pGroup->ubSectorX != battleX || pGroup->ubSectorY != battleY)
					{
						continue;
					}

					const uint16_t inBattle = static_cast<uint16_t>(pGroup->pEnemyGroup->ubAdminsInBattle)
						+ static_cast<uint16_t>(pGroup->pEnemyGroup->ubTroopsInBattle)
						+ static_cast<uint16_t>(pGroup->pEnemyGroup->ubElitesInBattle);
					if (pGroup->ubGroupSize > inBattle)
					{
						const uint16_t pending = static_cast<uint16_t>(pGroup->ubGroupSize - inBattle);
						uint8_t dir = CardinalDirFromOrigin(battleX, battleY, pGroup->ubPrevX, pGroup->ubPrevY);
						int16_t origX = 0;
						int16_t origY = 0;
						if (dir <= INSERTION_CODE_WEST)
						{
							origX = pGroup->ubPrevX;
							origY = pGroup->ubPrevY;
						}
						else
						{
							dir = INSERTION_CODE_NORTH;
						}
						MergeDirectionEntry(enemy, dir, origX, origY, pending, battleCountKnown);
						hasPendingInSector = true;
					}
				}

				const SECTORINFO& battleSector = SectorInfo[SECTOR(battleX, battleY)];
				const uint16_t statTotal = static_cast<uint16_t>(battleSector.ubNumAdmins)
					+ static_cast<uint16_t>(battleSector.ubNumTroops)
					+ static_cast<uint16_t>(battleSector.ubNumElites);
				const uint16_t statInBattle = static_cast<uint16_t>(battleSector.ubAdminsInBattle)
					+ static_cast<uint16_t>(battleSector.ubTroopsInBattle)
					+ static_cast<uint16_t>(battleSector.ubElitesInBattle);
				if (statTotal > statInBattle)
				{
					const uint16_t pendingStat = static_cast<uint16_t>(statTotal - statInBattle);
					uint8_t dir = INSERTION_CODE_EAST;
					if (battleX < 16 && NumEnemiesInSector(static_cast<INT16>(battleX + 1), battleY) > 0)
					{
						dir = INSERTION_CODE_EAST;
					}
					else if (battleX > 1 && NumEnemiesInSector(static_cast<INT16>(battleX - 1), battleY) > 0)
					{
						dir = INSERTION_CODE_WEST;
					}
					else if (battleY < 16 && NumEnemiesInSector(battleX, static_cast<INT16>(battleY + 1)) > 0)
					{
						dir = INSERTION_CODE_SOUTH;
					}
					else if (battleY > 1 && NumEnemiesInSector(battleX, static_cast<INT16>(battleY - 1)) > 0)
					{
						dir = INSERTION_CODE_NORTH;
					}
					MergeDirectionEntry(enemy, dir, 0, 0, pendingStat, battleCountKnown);
					hasPendingInSector = true;
				}

				// 2. Collect visible eligible adjacent-sector reinforcements (stationary excess + incoming mobile groups).
				static const INT16 sDeltaX[4] = { 0, 1, 0, -1 };
				static const INT16 sDeltaY[4] = { -1, 0, 1, 0 };
				static const uint8_t ubInsertCode[4] = {
					INSERTION_CODE_NORTH,
					INSERTION_CODE_EAST,
					INSERTION_CODE_SOUTH,
					INSERTION_CODE_WEST
				};

				bool hasEligibleAdjacent = false;
				for (uint8_t i = 0u; i < 4u; ++i)
				{
					const INT16 srcX = static_cast<INT16>(battleX + sDeltaX[i]);
					const INT16 srcY = static_cast<INT16>(battleY + sDeltaY[i]);
					if (srcX < 1 || srcX > 16 || srcY < 1 || srcY > 16)
					{
						continue;
					}

					const UINT32 knowledge = WhatPlayerKnowsAboutEnemiesInSector(srcX, srcY);
					if (knowledge == KNOWS_NOTHING)
					{
						continue;
					}

					uint32_t incoming = 0u;
					if (::CanSectorReinforce(battleX, battleY, srcX, srcY, Faction::EnemyStationary, Context::TacticalTurn, 0))
					{
						UINT8 ad = 0, tr = 0, el = 0;
						GetNumberOfStationaryEnemiesInSector(srcX, srcY, &ad, &tr, &el);
						EnemyCounts excess = { 0, 0, 0 };
						const EnemyCounts neighbor = { ad, tr, el };
						AddStationaryExcessEnemies(excess, neighbor, gGameExternalOptions.ubMinEnemyGarrisonRemaining);
						incoming += TotalEnemies(excess);
					}

					if (::CanSectorReinforce(battleX, battleY, srcX, srcY, Faction::EnemyMobile, Context::TacticalTurn, 0))
					{
						incoming += CountReinforcingMobileEnemiesInSector(srcX, srcY, battleX, battleY);
					}

					if (incoming == 0u)
					{
						continue;
					}

					hasEligibleAdjacent = true;
					if (!jammed && !missingRadio)
					{
						const bool countKnown = (knowledge == KNOWS_HOW_MANY
							|| knowledge == KNOWS_HOW_MANY_AND_WHERE_GOING);
						const uint16_t clamped = (incoming > 65535u) ? static_cast<uint16_t>(65535u) : static_cast<uint16_t>(incoming);
						MergeDirectionEntry(enemy, ubInsertCode[i], srcX, srcY, clamped, countKnown);
					}
				}

				// If no pending enemies are already entering, jamming displays the jam icon in this slot.
				if (!hasPendingInSector && hasEligibleAdjacent && jammed)
				{
					enemy.showJamIcon = true;
					return;
				}

				if (enemy.entryCount > 0u)
				{
					enemy.hasCountdown = ComputeTurnsUntilNextWave(
						State::GetEnemyWaveTimer(),
						State::GetBattleTurnCounter(),
						enemy.turnsRemaining);
				}
			}

			void PopulateMilitiaSide(SideRenderData& militia)
			{
				militia = {};
				militia.mode = ClampDisplayMode(gGameExternalOptions.ubShowMilitiaReinforcements);
				if (militia.mode == HudDisplayMode::Off)
				{
					return;
				}

				if (gubEnemyEncounterCode == ENEMY_AMBUSH_CODE || gubEnemyEncounterCode == BLOODCAT_AMBUSH_CODE)
				{
					return;
				}

				if (PlayerMercsInSector(static_cast<UINT8>(gWorldSectorX), static_cast<UINT8>(gWorldSectorY), 0) == 0
					|| !(gTacticalStatus.uiFlags & WANT_MILITIA_REINFORCEMENTS))
				{
					return;
				}

				UINT8 sectors[4] = {};
				UINT8 insertCodes[4] = {};
				const UINT8 dirCount = GetReinforcingAdjacentSectors(
					gWorldSectorX,
					gWorldSectorY,
					Faction::Militia,
					Context::TacticalTurn,
					sectors,
					insertCodes,
					0);

				const bool jammed = (SectorJammed() != FALSE);
				bool hasEligible = false;

				for (UINT8 i = 0u; i < dirCount; ++i)
				{
					const INT16 srcX = SECTORX(sectors[i]);
					const INT16 srcY = SECTORY(sectors[i]);
					const SECTORINFO& neighbor = SectorInfo[sectors[i]];
					const MilitiaCounts counts = {
						neighbor.ubNumberOfCivsAtLevel[GREEN_MILITIA],
						neighbor.ubNumberOfCivsAtLevel[REGULAR_MILITIA],
						neighbor.ubNumberOfCivsAtLevel[ELITE_MILITIA]
					};
					const MilitiaCounts excess = ComputeMilitiaExcess(counts, gGameExternalOptions.ubMinMilitiaGarrisonRemaining);
					const uint16_t total = TotalMilitia(excess);
					if (total == 0u)
					{
						continue;
					}

					hasEligible = true;
					if (!jammed)
					{
						MergeDirectionEntry(militia, insertCodes[i], srcX, srcY, total, true);
					}
				}

				if (hasEligible && jammed)
				{
					militia.showJamIcon = true;
					return;
				}

				if (militia.entryCount > 0u)
				{
					militia.hasCountdown = ComputeTurnsUntilNextWave(
						State::GetMilitiaWaveTimer(),
						State::GetBattleTurnCounter(),
						militia.turnsRemaining);
				}
			}

			HudSnapshot BuildHudSnapshot()
			{
				HudSnapshot snap = {};
				if (!gfWorldLoaded
					|| gbWorldSectorZ > 0
					|| gWorldSectorX < 1 || gWorldSectorX > 16
					|| gWorldSectorY < 1 || gWorldSectorY > 16)
				{
					return snap;
				}

				if (!gGameExternalOptions.gfAllowReinforcements || !gGameExternalOptions.fTacticalReinforcements)
				{
					return snap;
				}

				if (NumEnemiesInSector(gWorldSectorX, gWorldSectorY) == 0)
				{
					return snap;
				}

				snap.active = true;
				PopulateEnemySide(snap.enemy);
				PopulateMilitiaSide(snap.militia);
				return snap;
			}

			INT32 MeasureSideWidth(const SideRenderData& side, bool isEnemy, INT32& outHeight)
			{
				outHeight = 0;
				if (!side.HasContent())
				{
					return 0;
				}

				if (side.showJamIcon)
				{
					UINT16 w = 0u, h = 0u;
					if (!IsJamIconAvailable(w, h))
					{
						return 0;
					}
					outHeight = static_cast<INT32>(h);
					return static_cast<INT32>(w);
				}

				const INT32 fontH = static_cast<INT32>(GetFontHeight(TINYFONT1));
				INT32 totalW = 0;

				for (uint8_t i = 0u; i < side.entryCount; ++i)
				{
					if (i > 0u)
					{
						totalW += ENTRY_GAP;
					}

					UINT16 arrowW = 0u, arrowH = 0u, subimage = 0u;
					const bool hasArrow = GetArrowDimensions(isEnemy, side.entries[i].originInsertCode, arrowW, arrowH, subimage);
					if (hasArrow)
					{
						totalW += static_cast<INT32>(arrowW);
						outHeight = (std::max)(outHeight, static_cast<INT32>(arrowH));
					}

					char labelAscii[64] = {};
					FormatHudEntryLabel(side.mode, side.entries[i], side.hasCountdown, side.turnsRemaining, labelAscii, sizeof(labelAscii));
					if (labelAscii[0] != '\0')
					{
						CHAR16 labelWide[64] = {};
						AsciiToWide(labelAscii, labelWide, sizeof(labelWide) / sizeof(labelWide[0]));
						const INT32 textW = static_cast<INT32>(StringPixLength(labelWide, TINYFONT1));
						if (hasArrow)
						{
							totalW += ICON_TEXT_GAP;
						}
						totalW += textW;
						outHeight = (std::max)(outHeight, fontH);
					}
				}

				return totalW;
			}

			void DrawSideStrip(
				UINT32 uiDestSurface,
				INT32 destClipWidth,
				INT32 destClipHeight,
				const SideRenderData& side,
				bool isEnemy,
				INT32 startX,
				INT32 bandTopY,
				INT32 bandHeight,
				bool invalidateOnFrameBuffer)
			{
				if (!side.HasContent())
				{
					return;
				}

				if (side.showJamIcon)
				{
					UINT16 w = 0u, h = 0u;
					if (!IsJamIconAvailable(w, h))
					{
						return;
					}
					const INT32 drawY = bandTopY + (bandHeight - static_cast<INT32>(h)) / 2;
					BltVideoObjectFromIndex(
						uiDestSurface,
						guiASSIGNMENTICONS,
						JAM_ICON_INDEX,
						static_cast<INT16>(startX),
						static_cast<INT16>(drawY),
						VO_BLT_SRCTRANSPARENCY,
						nullptr);
					if (invalidateOnFrameBuffer)
					{
						InvalidateRegion(startX, drawY, startX + static_cast<INT32>(w), drawY + static_cast<INT32>(h));
					}
					return;
				}

				SaveFontSettings();
				SetFontDestBuffer(uiDestSurface, 0, 0, destClipWidth, destClipHeight, FALSE);
				SetFont(TINYFONT1);
				SetFontBackground(FONT_MCOLOR_BLACK);
				SetFontForeground(isEnemy ? FONT_MCOLOR_LTRED : FONT_MCOLOR_LTGREEN);
				SetFontShadow(DEFAULT_SHADOW);

				const INT32 fontH = static_cast<INT32>(GetFontHeight(TINYFONT1));
				const UINT32 arrowHandle = isEnemy ? g_enemyArrowVObj : g_militiaArrowVObj;
				INT32 curX = startX;
				INT32 maxDrawnH = 0;

				for (uint8_t i = 0u; i < side.entryCount; ++i)
				{
					if (i > 0u)
					{
						curX += ENTRY_GAP;
					}

					UINT16 arrowW = 0u, arrowH = 0u, subimage = 0u;
					const bool hasArrow = GetArrowDimensions(isEnemy, side.entries[i].originInsertCode, arrowW, arrowH, subimage);
					if (hasArrow)
					{
						const INT32 arrowY = bandTopY + (bandHeight - static_cast<INT32>(arrowH)) / 2;
						BltVideoObjectFromIndex(
							uiDestSurface,
							arrowHandle,
							subimage,
							static_cast<INT16>(curX),
							static_cast<INT16>(arrowY),
							VO_BLT_SRCTRANSPARENCY,
							nullptr);
						curX += static_cast<INT32>(arrowW);
						maxDrawnH = (std::max)(maxDrawnH, static_cast<INT32>(arrowH));
					}

					char labelAscii[64] = {};
					FormatHudEntryLabel(side.mode, side.entries[i], side.hasCountdown, side.turnsRemaining, labelAscii, sizeof(labelAscii));
					if (labelAscii[0] != '\0')
					{
						CHAR16 labelWide[64] = {};
						AsciiToWide(labelAscii, labelWide, sizeof(labelWide) / sizeof(labelWide[0]));
						if (hasArrow)
						{
							curX += ICON_TEXT_GAP;
						}
						const INT32 textY = bandTopY + (bandHeight - fontH) / 2 + 1;
						mprintf(curX, textY, L"%s", labelWide);
						curX += static_cast<INT32>(StringPixLength(labelWide, TINYFONT1));
						maxDrawnH = (std::max)(maxDrawnH, fontH);
					}
				}

				RestoreFontSettings();

				if (invalidateOnFrameBuffer && curX > startX && maxDrawnH > 0)
				{
					InvalidateRegion(startX, bandTopY, curX + 1, bandTopY + (std::max)(bandHeight, maxDrawnH) + 1);
				}
			}

			void ClearTopBarSideMargins(UINT32 uiSurface)
			{
				const INT32 marginW = static_cast<INT32>(xResOffset);
				if (marginW <= 0 || HEIGHT_PROGRESSBAR <= 0)
				{
					return;
				}
				ColorFillVideoSurfaceArea(uiSurface, 0, 0, marginW, HEIGHT_PROGRESSBAR, 0);
				ColorFillVideoSurfaceArea(uiSurface, SCREEN_WIDTH - marginW, 0, SCREEN_WIDTH, HEIGHT_PROGRESSBAR, 0);
			}
		}

		void Init()
		{
			Shutdown();

			const char* enemyPath = (iResolution < _1024x768)
				? "INTERFACE\\enemy_between_sector_icons_800.sti"
				: "INTERFACE\\enemy_between_sector_icons_1024.sti";
			g_hasEnemyArrowVObj = TryLoadFourDirVObject(enemyPath, g_enemyArrowVObj);

			const char* militiaPath = (iResolution < _1024x768)
				? "INTERFACE\\merc_between_sector_icons_800.sti"
				: "INTERFACE\\merc_between_sector_icons_1024.sti";
			g_hasMilitiaArrowVObj = TryLoadFourDirVObject(militiaPath, g_militiaArrowVObj);
			if (g_hasMilitiaArrowVObj)
			{
				TintMilitiaArrowPalette(g_militiaArrowVObj);
			}
		}

		void Shutdown()
		{
			if (g_hasEnemyArrowVObj)
			{
				DeleteVideoObjectFromIndex(g_enemyArrowVObj);
				g_enemyArrowVObj = 0u;
				g_hasEnemyArrowVObj = false;
			}
			if (g_hasMilitiaArrowVObj)
			{
				DeleteVideoObjectFromIndex(g_militiaArrowVObj);
				g_militiaArrowVObj = 0u;
				g_hasMilitiaArrowVObj = false;
			}
			ResetCachedState();
		}

		void RenderOnTopBarSurface(UINT32 uiSurface)
		{
			ClearTopBarSideMargins(uiSurface);
			g_enemyRenderedOnTopBar = false;
			g_militiaRenderedOnTopBar = false;

			const HudSnapshot snap = BuildHudSnapshot();
			g_lastTopBarSnapshot = snap;
			g_hasLastTopBarSnapshot = true;

			if (!snap.active)
			{
				return;
			}

			const INT32 marginW = static_cast<INT32>(xResOffset);
			const bool smallPb = (gGameExternalOptions.fSmallSizeProgressbar != FALSE);

			INT32 enemyH = 0;
			const INT32 enemyW = MeasureSideWidth(snap.enemy, true, enemyH);
			if (enemyW > 0 && ShouldRenderInsideTopBar(true, smallPb, marginW - TOP_BAR_SAFE_MARGIN_PAD, enemyW))
			{
				DrawSideStrip(uiSurface, SCREEN_WIDTH, HEIGHT_PROGRESSBAR, snap.enemy, true, SIDE_EDGE_PAD, 0, HEIGHT_PROGRESSBAR, false);
				g_enemyRenderedOnTopBar = true;
			}

			INT32 militiaH = 0;
			const INT32 militiaW = MeasureSideWidth(snap.militia, false, militiaH);
			if (militiaW > 0 && ShouldRenderInsideTopBar(true, smallPb, marginW - TOP_BAR_SAFE_MARGIN_PAD, militiaW))
			{
				const INT32 rightStartX = SCREEN_WIDTH - SIDE_EDGE_PAD - militiaW;
				DrawSideStrip(uiSurface, SCREEN_WIDTH, HEIGHT_PROGRESSBAR, snap.militia, false, rightStartX, 0, HEIGHT_PROGRESSBAR, false);
				g_militiaRenderedOnTopBar = true;
			}
		}

		BOOLEAN SyncTopBarDirtyState(UINT32 uiSurface)
		{
			const HudSnapshot snap = BuildHudSnapshot();
			if (!g_hasLastTopBarSnapshot || snap != g_lastTopBarSnapshot)
			{
				RenderOnTopBarSurface(uiSurface);
				return TRUE;
			}
			return FALSE;
		}

		void RenderViewportOverlay()
		{
			const bool topBarVisible = (gTacticalStatus.fInTopMessage != FALSE);
			const bool hideByHover = bHideTopMessage
				|| (!topBarVisible && gGameSettings.fOptions[TOPTION_HIDE_TOP_BAR] && gusMouseYPos <= REALTIME_HOVER_HIDE_Y);

			bool drewEnemy = false;
			bool drewMilitia = false;
			INT32 enemyW = 0;
			INT32 militiaW = 0;

			if (!hideByHover)
			{
				const HudSnapshot snap = BuildHudSnapshot();
				if (snap.active)
				{
					const INT32 bandTopY = topBarVisible ? (HEIGHT_PROGRESSBAR + 2) : 4;
					const INT32 bandH = 16;

					if (!topBarVisible || !g_enemyRenderedOnTopBar)
					{
						INT32 enemyH = 0;
						enemyW = MeasureSideWidth(snap.enemy, true, enemyH);
						if (enemyW > 0)
						{
							DrawSideStrip(
								FRAME_BUFFER,
								SCREEN_WIDTH,
								gsVIEWPORT_WINDOW_END_Y,
								snap.enemy,
								true,
								SIDE_EDGE_PAD,
								bandTopY,
								(std::max)(bandH, enemyH),
								true);
							drewEnemy = true;
						}
					}

					if (!topBarVisible || !g_militiaRenderedOnTopBar)
					{
						INT32 militiaH = 0;
						militiaW = MeasureSideWidth(snap.militia, false, militiaH);
						if (militiaW > 0)
						{
							const INT32 rightStartX = (std::max)(SIDE_EDGE_PAD, SCREEN_WIDTH - SIDE_EDGE_PAD - militiaW);
							DrawSideStrip(
								FRAME_BUFFER,
								SCREEN_WIDTH,
								gsVIEWPORT_WINDOW_END_Y,
								snap.militia,
								false,
								rightStartX,
								bandTopY,
								(std::max)(bandH, militiaH),
								true);
							drewMilitia = true;
						}
					}
				}
			}

			// Repaint underlying world tiles cleanly when a viewport overlay hides or shrinks.
			if ((g_prevViewportEnemyDrawn && (!drewEnemy || enemyW < g_prevViewportEnemyWidth))
				|| (g_prevViewportMilitiaDrawn && (!drewMilitia || militiaW < g_prevViewportMilitiaWidth)))
			{
				SetRenderFlags(RENDER_FLAG_FULL);
			}

			g_prevViewportEnemyDrawn = drewEnemy;
			g_prevViewportMilitiaDrawn = drewMilitia;
			g_prevViewportEnemyWidth = enemyW;
			g_prevViewportMilitiaWidth = militiaW;
		}
	}
}
