#pragma once

namespace off
{
	constexpr uint64_t dwEntityList            = 0x2714590;
	constexpr uint64_t dwLocalPlayerController = 0x2536300;
	constexpr uint64_t dwViewMatrix            = 0x25643D0;
	constexpr uint64_t dwGameRules             = 0x255E3F8;
	constexpr uint64_t dwGlobalVars            = 0x222AAD0;
	constexpr uint64_t dwPlantedC4             = 0x24C4F68;
	constexpr uint64_t dwSmokeGrenades         = 0x24BB610;
	constexpr uint64_t dwInfernos              = 0x25BE758;
	constexpr uint64_t dwViewAngles            = 0x2574BE8;
	constexpr uint64_t dwSensitivity           = 0x255BC48;
	constexpr uint64_t dwSensitivity_sensitivity = 0x58;
	constexpr uint64_t dwAttack                = 0x222E980;
	constexpr uint64_t dwAttack2               = 0x222EA10;

	constexpr uint64_t gv_map_candidates[]     = { 0x188, 0x1A0, 0x1A8, 0x1B0, 0x198, 0x180 };

	constexpr uint64_t gv_curtime              = 0x30;
	constexpr uint64_t gv_tickcount            = 0x44;
	constexpr uint64_t SmokeNext               = 0x1358;

	constexpr uint64_t m_nSmokeEffectTickBegin = 0x1360;
	constexpr uint64_t m_bDidSmokeEffect       = 0x1364;
	constexpr uint64_t m_vSmokeDetonationPos   = 0x1378;
	constexpr uint64_t m_flLastSmokeOverlayAlpha = 0x1530;
	constexpr uint64_t m_flFlashBangTime       = 0x14FC;
	constexpr uint64_t m_flFlashOverlayAlpha   = 0x1504;
	constexpr uint64_t m_bIsScoped             = 0x1ED0;
	constexpr uint64_t m_fireCount            = 0x1A48;
	constexpr uint64_t m_firePositions        = 0x1108;
	constexpr uint64_t m_drawableCount        = 0x8660;
	constexpr uint64_t m_nFireLifetime         = 0x1A50;
	constexpr uint64_t m_bInPostEffectTime     = 0x1A54;
	constexpr uint64_t m_nFireEffectTickBegin  = 0x1A5C;
	constexpr uint64_t m_bFireIsBurning        = 0x1708;

	constexpr uint64_t dwWindowWidth           = 0x9B42D8;
	constexpr uint64_t dwWindowHeight          = 0x9B42DC;

	constexpr uint64_t m_bBombPlanted          = 0x8C7;
	constexpr uint64_t m_pGameModeRules        = 0xDA0;

	constexpr uint64_t m_bBombTicking          = 0x1288;
	constexpr uint64_t m_nBombSite             = 0x128C;
	constexpr uint64_t m_flC4Blow              = 0x12B8;
	constexpr uint64_t m_bHasExploded          = 0x12BD;
	constexpr uint64_t m_flTimerLength         = 0x12C0;
	constexpr uint64_t m_bBeingDefused         = 0x12C4;
	constexpr uint64_t m_flDefuseCountDown     = 0x12D8;
	constexpr uint64_t m_bBombDefused          = 0x12DC;

	constexpr uint64_t m_vecViewOffset         = 0xF60;
	constexpr uint64_t m_fFlags                = 0x3F4;
	constexpr uint64_t m_vecAbsVelocity        = 0x3F8;
	constexpr uint64_t m_pWeaponServices       = 0x12F0;
	constexpr uint64_t m_hActiveWeapon         = 0x60;

	constexpr uint64_t m_pAimPunchServices     = 0x1598;
	constexpr uint64_t m_iShotsFired           = 0x1EE8;
	constexpr uint64_t AimPunchPredictableCache   = 0x88;
	constexpr uint64_t AimPunchUnpredictableCache = 0xD0;
	constexpr uint64_t AimPunchCacheData          = 0x8;
	constexpr uint64_t m_AttributeManager      = 0x1290;
	constexpr uint64_t m_Item                  = 0x50;
	constexpr uint64_t m_iItemDefinitionIndex  = 0x1BA;
	constexpr uint64_t m_flTurningInaccuracy   = 0x1A54;
	constexpr uint64_t m_fAccuracyPenalty      = 0x1A58;
	constexpr uint64_t m_flLastAccuracyUpdateTime = 0x1A5C;
	constexpr uint64_t m_flRecoilIndex         = 0x1A68;
	constexpr uint64_t m_grenadeParameterStashTime       = 0x1F50;
	constexpr uint64_t m_bGrenadeParametersStashed       = 0x1F54;
	constexpr uint64_t m_angStashedShootAngles           = 0x1F58;
	constexpr uint64_t m_vecStashedGrenadeThrowPosition  = 0x1F64;
	constexpr uint64_t m_vecStashedGrenadeThrowPawnCenter= 0x1F70;
	constexpr uint64_t m_vecStashedVelocity              = 0x1F7C;
	constexpr uint64_t m_pBulletServices       = 0x1570;
	constexpr uint64_t m_totalHitsOnServer     = 0x48;

	constexpr uint64_t m_ArmorValue = 0x1F00;
	constexpr uint64_t m_angEyeAngles = 0x3630;
	constexpr uint64_t m_pItemServices = 0x12F8;
	constexpr uint64_t m_bHasDefuser = 0x48;
	constexpr uint64_t m_bHasHelmet = 0x49;
	constexpr uint64_t m_pInGameMoneyServices = 0x818;
	constexpr uint64_t m_iAccount = 0x40;

	constexpr uint64_t m_bPinPulled            = 0x1F63;
	constexpr uint64_t m_flThrowStrength       = 0x1F70;

	constexpr uint64_t m_hPlayerPawn           = 0x92C;
	constexpr uint64_t m_hObserverPawn         = 0x930;
	constexpr uint64_t m_bPawnIsAlive          = 0x934;
	constexpr uint64_t m_iszPlayerName         = 0x6FC;

	constexpr uint64_t m_pObserverServices     = 0x1308;
	constexpr uint64_t m_iObserverMode         = 0x48;
	constexpr uint64_t m_hObserverTarget       = 0x4C;

	constexpr uint64_t m_iHealth               = 0x34C;
	constexpr uint64_t m_iTeamNum              = 0x3E7;
	constexpr uint64_t m_pGameSceneNode        = 0x330;

	constexpr uint64_t m_entitySpottedState    = 0x1EB8;
	constexpr uint64_t m_bSpottedByMask        = 0xC;

	constexpr uint64_t m_vecAbsOrigin          = 0xC8;
	constexpr uint64_t m_bDormant              = 0x103;

	constexpr uint64_t m_modelState            = 0x140;
	constexpr uint64_t BoneArray               = 0x80;
	constexpr uint64_t m_hModel                = 0xA0;
	constexpr uint64_t BoneStride              = 0x20;

	constexpr uint64_t EntityChunks            = 0x10;
	constexpr uint64_t IdentityStride          = 0x70;
	constexpr uint64_t dwGameEntitySystem_highestEntityIndex = 0x2120;
	constexpr uint64_t m_designerName          = 0x20;
	constexpr uint64_t m_hThrower              = 0x1290;
	constexpr uint64_t m_bExplodeEffectBegan   = 0x12FC;
	constexpr uint64_t m_bIsIncGrenade         = 0x1348;
}
