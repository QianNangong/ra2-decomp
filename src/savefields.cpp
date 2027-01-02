// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#define INCLUDE_COM
#include "always.h"
#include "ftimer.h"
#include "rect.h"
#include "saveload.h"
#include "_logic.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_script.h"
#include "_tactica.h"
#include "_vanim.h"
#include "_warhead.h"
#include "_weapon.h"
#include "aircraft.h"
#include "airctype.h"
#include "aitrig.h"
#include "alphashp.h"
#include "anim.h"
#include "animtype.h"
#include "blight.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "dbgprint.h"
#include "empulse.h"
#include "enviro.h"
#include "factory.h"
#include "fog.h"
#include "globals.h"
#include "goptions.h"
#include "houstype.h"
#include "ilinkstm.h"
#include "infantry.h"
#include "infatype.h"
#include "init.h"
#include "ion.h"
#include "loaddlg.h"
#include "light.h"
#include "logic.h"
#include "overlay.h"
#include "overtype.h"
#include "ovrlight.h"
#include "particle.h"
#include "partsys.h"
#include "psystype.h"
#include "progress.h"
#include "ptype.h"
#include "revent.h"
#include "rules.h"
#include "savever.h"
#include "scenario.h"
#include "script.h"
#include "session.h"
#include "side.h"
#include "sidebar.h"
#include "smudtype.h"
#include "sun.h"
#include "super.h"
#include "suprtype.h"
#include "swizzle.h"
#include "tactical.h"
#include "taction.h"
#include "tag.h"
#include "tagtype.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "terrain.h"
#include "terrtype.h"
#include "tevent.h"
#include "tiberium.h"
#include "trigger.h"
#include "trigtype.h"
#include "tube.h"
#include "unit.h"
#include "unittype.h"
#include "vanim.h"
#include "vanimtype.h"
#include "vein.h"
#include "vox.h"
#include "warhead.h"
#include "wave.h"
#include "waypoint.h"
#include "weapon.h"
#include <math.h>
#include "geometry.h"
#include "airstrike.h"
#include "bomb.h"
#include "capmgr.h"
#include "parasite.h"
#include "slavemgr.h"
#include "spawnmgr.h"
#include "temporal.h"
#include "brain.h"
#include "cell.h"
#include "drive.h"
#include "droppod.h"
#include "fly.h"
#include "hover.h"
#include "rocket.h"
#include "jumpjet.h"
#include "levitate.h"
#include "mech.h"
#include "teleport.h"
#include "tunnel.h"
#include "walk.h"
#include "ship.h"
#include "mouse.h"
#include "kamikaze.h"
#include "bomblist.h"
#include "disklaser.h"
#include "radsite.h"

#include "campaign.h"
#include "isotype.h"
#include "lightcon.h"
#include "_infantr.h"

#include "savefields.h"
#include "stringtable.h"

// This is the wire schema. Base members precede derived members. Containers
// with custom allocation and resource restoration use their own Save/Load.
struct SaveFields {
	IStream *stream;
	bool reading;
	bool stable;
	HRESULT status = S_OK;

	template<class T> void value(T &item)
	{
		if (SUCCEEDED(status)) status = reading ? save::Read(stream, item) : save::Write(stream, item);
	}

	template<class T> void field(T &item)
	{
		if (FAILED(status)) return;
		if constexpr (std::is_pointer_v<T>) {
			value(item);
			if (reading && stable && SUCCEEDED(status)) {
				auto id = static_cast<unsigned>(reinterpret_cast<uintptr_t>(item));
				item = nullptr;
				status = Swizzler.RequestObject(id, &item);
			}
		} else if constexpr (std::is_array_v<T>) {
			using Elem = std::remove_extent_t<T>;
			if constexpr (std::is_arithmetic_v<Elem> && !std::is_same_v<Elem, bool>) {
				status = reading ? stream->Read(item, sizeof(item), nullptr) : stream->Write(item, sizeof(item), nullptr);
			} else {
				for (auto &member : item) field(member);
			}
		} else if constexpr (std::is_enum_v<T> || std::is_arithmetic_v<T>) {
			value(item);
		} else {
			fields(item);
		}
	}

	template<class... T> void visit(T &...items) { (field(items), ...); }

	// Earlier field tables named several unused bytes from the original
	// executable. Keep those positions constant without reading heap residue.
	template<size_t N> void reserved()
	{
		unsigned char zero[N]{};
		field(zero);
	}

	template<class T> void fields(TPoint2D<T> &p) { visit(p.X, p.Y); }
	template<class T> void fields(TPoint3D<T> &p) { visit(p.X, p.Y, p.Z); }
	template<class T> void fields(TVelocity3D<T> &p) { visit(p.X, p.Y, p.Z); }
	template<class T> void fields(TRect<T> &r) { visit(r.X, r.Y, r.Width, r.Height); }
	void fields(DirType &dir) { field(dir.Facing); }
	void fields(GUID &id) { visit(id.Data1, id.Data2, id.Data3, id.Data4); }
	void fields(RegionClass &region)
	{
		int threat = reading ? 0 : region.Threat_Value();
		field(threat);
		if (reading) {
			region.Reset_Threat();
			region.Adjust_Threat(threat, false);
		}
	}

	template<int N> void fields(TStringID<N> &id)
	{
		char *text = id;
		if (reading) {
			status = stream->Read(text, N, nullptr);
			text[N] = 0;
		} else {
			char encoded[N]{};
			memcpy(encoded, text, strnlen(text, N));
			status = stream->Write(encoded, N, nullptr);
		}
	}

	template<class T> void fields(CDTimerClass<T> &timer)
	{
		if constexpr (std::is_same_v<T, SystemTimerClass>) {
			bool running = !reading && timer.Is_Active();
			int remaining = reading ? 0 : timer.Value();
			visit(running, remaining);
			if (reading) {
				timer.Started = running ? timer.Timer() : -1;
				timer.DelayTime = remaining;
			}
		} else {
			visit(timer.Started, timer.DelayTime);
		}
	}
	template<class T> void fields(TTimerClass<T> &timer)
	{
		bool running = !reading && timer.Is_Active();
		int elapsed = reading ? 0 : timer.Value();
		visit(running, elapsed);
		if (reading) {
			timer.Started = running ? timer.Timer() : -1;
			timer.Accumulated = elapsed;
		}
	}
	template<class T> void fields(ProgressTimerClass<T> &timer)
	{
		visit(static_cast<CDTimerClass<T> &>(timer), timer.TotalTime);
	}

#ifdef RA2_GAME_TESTS
#define visit(first, ...) do { save::TraceField(#first ", " #__VA_ARGS__, &(first)); visit(first, __VA_ARGS__); } while (false)
#define field(member) do { save::TraceField(#member, &(member)); field(member); } while (false)
#endif
#define bit(member) do { bool flag = !reading && (member); value(flag); if (reading) (member) = flag; } while (false)

	void fields(AISlotsType &v)
	{
		visit(v.Difficulties, v.Countries, v.Colors, v.Starts, v.Allies);
	}

	void fields(AITriggerTypeClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.Type, v.Scope, v.TrigHouse, v.IsEnabled, v.House, v.MultiSide, v.TechLevelNeeded, v.CurWeight);
		visit(v.MinWeight, v.MaxWeight, v.IsAvailableInSkirmish, v.IsForBaseDefense, v.IsEnabledInEasy);
		visit(v.IsEnabledInMedium, v.IsEnabledInHard, v.ConditionObject, v.TeamTypeOne, v.TeamTypeTwo);
		visit(v.Params.Data, v.TimesSucceded, v.TimesExecuted);
	}

	void fields(AbilityFlagsType &v)
	{
		field(v.AbilitiesFlag);
	}

	void fields(AbstractClass &v)
	{
		visit(v.ID, v.AbstractFlags, v.unknown_18, v.Dirty);
	}

	void fields(AbstractTypeClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.IniName, v.UINameLabel, v.GivenName);
		// The instance is already constructed. Rebuild this transient pointer
		// here without running constructors over loaded timers or vectors.
		if (reading && SUCCEEDED(status))
			v.UIName = v.UINameLabel[0] ? StringTable::LoadString(v.UINameLabel, nullptr, __FILE__, __LINE__) : L"";
	}

	void fields(AircraftClass &v)
	{
		field(static_cast<FootClass &>(v));
		visit(v.Class, v.IsToSpendAmmo, v.Passenger, v.IsKamikaze, v.DockNowHeadingTo, v.unknown_bool_6D0);
		visit(v.unknown_bool_6D1, v.IsLockedStraight, v.NumParadropsLeft, v.IsCarryallNotLanding);
		field(v.IsReturningFromAttackRun);
	}

	void fields(AircraftTypeClass &v)
	{
		field(static_cast<TechnoTypeClass &>(v));
		visit(v.HeapID, v.IsCarryall, v.Trailer, v.SpawnDelay, v.IsRotorEquipped, v.IsRotorCustom, v.IsLandable);
		visit(v.IsFlyBy, v.IsFlyBack, v.IsAirportBound, v.IsFighter);
	}

	void fields(AirstrikeClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.AirstrikeTeam, v.EliteAirstrikeTeam, v.PlaneCount, v.PlanesLeft, v.PlanesReleased, v.unknown_38);
		visit(v.IsOnMission, v.IsAttacking, v.TeamDissolveFrame, v.AirstrikeRechargeTime);
		visit(v.EliteAirstrikeRechargeTime, v.Owner, v.Target, v.AirstrikeTeamType, v.EliteAirstrikeTeamType);
		field(v.FirstObject);
	}

	void fields(AlphaShapeClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Owner, v.DrawRect, v.IsToDelete);
	}

	void fields(AngerStruct &v)
	{
		visit(v.House, v.Level);
	}

	void fields(AnimClass &v)
	{
		field(static_cast<ObjectClass &>(v));
		field(static_cast<StageClass &>(v));
		visit(v.Type, v.OwnerObject, v.OwnerHouse, v.ParentBuilding, v.LightConvertIndex, v.PaletteName, v.TintColor, v.ZAdjust);
		visit(v.YSortAdjust, v.FlamingGuyCoords, v.FlamingGuyRetries, v.IsBuildingAnim, v.UnderTemporal, v.Paused);
		visit(v.Unpaused, v.PausedAnimFrame, v.Reverse, v.Bounce, v.TranslucencyLevel, v.TimeToDie);
		visit(v.AttachedBullet, v.Owner, v.Delay, v.Accum, v.ShapeFlags, v.IsBouncing, v.Loops);
		visit(v.IsAttachedToCell, v.IsToDeleteOnOverpass, v.IsInert, v.IsFogged, v.IsFlamingGuyEnd, v.IsToDelete);
		visit(v.IsBrandNew, v.Invisible, v.IsDisabled);
		reserved<1>();
	}

	void fields(AnimRandomRange &v)
	{
		visit(v.Min, v.Max);
	}

	void fields(AnimTypeClass &v)
	{
		field(static_cast<ObjectTypeClass &>(v));
		visit(v.HeapID, v.Biggest, v.MiddleFrameWidth, v.MiddleFrameHeight, v.unknown_2A4, v.Damage, v.Rate);
		visit(v.Start, v.LoopStart, v.LoopEnd, v.End, v.LoopCount, v.Next, v.SpawnsParticle, v.NumParticles);
		visit(v.DetailLevel, v.TranslucencyDetailLevel, v.RandomLoopDelay, v.RandomRate, v.Translucency, v.Spawns);
		visit(v.SpawnCount, v.Report, v.StopSound, v.BounceAnim, v.ExpireAnim, v.TrailerAnim, v.TrailerSeperation);
		visit(v.Elasticity, v.MinZVel, v.MaxZVel, v.MaxXYVel, v.Warhead, v.DamageRadius, v.TiberiumSpawnType);
		visit(v.TiberiumSpreadRadius, v.YSortAdjust, v.YDrawOffset, v.ZAdjust, v.MakeInfantry, v.RunningFrames);
		visit(v.IsFlamingGuy, v.IsVeins, v.IsMeteor, v.TiberiumChainReaction, v.IsTiberium, v.HideIfNoOre);
		visit(v.Bouncer, v.Tiled, v.ShouldUseCellDrawer, v.UseNormalLight, v.DemandLoad, v.IsFreeAfterPlaying);
		visit(v.IsAnimatedTiberium, v.AltPalette, v.Normalized, v.Layer, v.DoubleThick, v.Flat, v.Translucent);
		visit(v.Scorch, v.Flamer, v.Crater, v.ForceBigCraters, v.Sticky, v.PingPong, v.Reverse, v.Shadow);
		visit(v.PsiWarning, v.ShouldFogRemove);
	}

	void fields(BaseClass &v)
	{
		visit(v.PercentBuilt, v.PlacementCenter, v.BaseAreaRect, v.LastBaseAreaRect, v.House);
	}

	void fields(BaseNodeClass &v)
	{
		visit(v.Type, v.CellID, v.Placed, v.Attempts);
	}

	void fields(BombClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Owner, v.OwnerHouse, v.Target, v.DeathBomb, v.PlantingFrame, v.DetonationFrame, v.TickSound);
		visit(v.ShouldPlayTickingSound, v.Harmless);
	}

	void fields(BounceClass &v)
	{
		visit(v.Elasticity, v.Gravity, v.MaxVelocity, v.MyCoord, v.Velocity, v.Rotation, v.AngularVelocity);
	}

	void fields(BuildingClass &v)
	{
		field(static_cast<TechnoClass &>(v));
		visit(v.Class, v.Factory, v.CountDown, v.BState, v.QueueBState, v.WhoLastHurtMe, v.WhomToRepay);
		visit(v.LastStrength, v.AnimToTrack, v.PsiWarnAnim, v.PlacementDelay, v.Anims, v.AnimStates);
		visit(v.DamageFireAnims, v.RequiresDamageFires, v.Upgrades, v.LastSuperWeaponIndex, v.TurretIndex);
		visit(v.BuildingLight, v.GateTimer, v.LightSource, v.LaserFenceFrame, v.FirestormWallFrame);
		visit(v.BuildingStage, v.LastRenderRect, v.LastRenderCoord, v.LastRenderOffset, v.IsOn, v.IsOverpowered);
		visit(v.RegisteredAsPoweredUnitSource, v.SupportingPrisms, v.HasExtraPowerBonus, v.HasExtraPowerDrain);
		visit(v.FiringOccupantIndex, v.WasOnline, v.IsNominal, v.IsToRebuild, v.IsToRepair, v.HasEngineer);
		visit(v.CashProductionTimer, v.IsAllowedToSell, v.IsReadyToCommence, v.IsWrenchVisible, v.IsGoingToBlow);
		visit(v.IsSurvivorless, v.IsCharging, v.IsCharged, v.IsCaptured, v.HasOpened, v.UnusedBuildingBool1);
		visit(v.IsDamagedAnims, v.IsFogged, v.IsRepairing, v.HasBuildupData, v.IsPoweredOn, v.CloakGeneratorState);
		visit(v.CurrentCloakRadius, v.TranslucencyLevel, v.StorageFilledSlots, v.SecretProduction, v.ColorAdd);
		visit(v.ColorAddG, v.ColorAddB, v.unknown_int_6FC, v.Brightness, v.UpgradeLevel, v.GateFrame);
		if (SUCCEEDED(status) && unsigned(v.UpgradeLevel) > BUILDING_UPGRADE_MAX) status = E_INVALIDARG;
		visit(v.PrismStage, v.PrismTargetCoords, v.DelayBeforeFiring, v.TankBunkerState);
	}

	void fields(BuildingLightClass &v)
	{
		field(static_cast<ObjectClass &>(v));
		visit(v.Speed, v.RotationPivot, v.RotationTarget, v.Acceleration, v.IsOppositeDirection, v.Behavior);
		visit(v.Target, v.Owner);
	}

	void fields(BuildingTypeClass &v)
	{
		field(static_cast<TechnoTypeClass &>(v));
		visit(v.HeapID, v.BuildCat, v.HalfDamageSmokeLocation1, v.HalfDamageSmokeLocation2);
		visit(v.GateCloseDelay, v.LightVisibility, v.LightIntensity, v.LightRedTint, v.LightGreenTint);
		// ToTile belongs to the theater's tile library. Post_Read_Tile_Fixup
		// resolves it by INI name after the new theater is available.
		visit(v.LightBlueTint, v.PrimaryFirePixelOffset, v.SecondaryFirePixelOffset, v.ToOverlay);
		visit(v.BuildupFilename, v.BuildupSound, v.PackupSound, v.CreateUnitSound, v.UnitEnterSound);
		visit(v.UnitExitSound, v.WorkingSound, v.NotWorkingSound, v.PowersUpBuilding, v.FreeUnit);
		visit(v.SecretInfantry, v.SecretUnit, v.SecretBuilding, v.FoundationFace, v.Adjacent, v.ToBuild);
		visit(v.TargetCoordOffset, v.ExitCoordinate, v.StartFace, v.DeployFacing, v.Power, v.Drain, v.ExtraPower);
		visit(v.ExtraDrain, v.Size, v.ZHeight, v.OccupyHeight, v.MidPoint, v.DoorStages, v.Anims, v.AnimData);
		if (unsigned(v.Size) >= BSIZE_COUNT) {
			status = save::Error(stream);
			return;
		}
		// The reloaded art owns its own buffers. Never restore ownership flags
		// from a different process, especially during a partial load.
		visit(v.Upgrades, v.SpecialZOverlayZAdjust, v.NormalZAdjust);
		if (SUCCEEDED(status) && unsigned(v.Upgrades) > BUILDING_UPGRADE_MAX) status = E_INVALIDARG;
		visit(v.AntiAirValue, v.AntiArmorValue, v.AntiInfantryValue, v.ZShapePointMove, v.DrawRect, v.ExtraLight);
		visit(v.IsCanTogglePower, v.HasSpotlight, v.IsTemple, v.IsPlug, v.IsHoverPad, v.IsBase);
		visit(v.EligibleForAllyBuilding, v.EligibleForDelayKill, v.NeedsEngineer, v.CaptureEvaEvent);
		visit(v.ProduceCashStartup, v.ProduceCashAmount, v.ProduceCashDelay, v.InfantryGainSelfHeal);
		visit(v.UnitsGainSelfHeal, v.RefinerySmokeFrames, v.IsBibbed, v.IsWall, v.IsCaptureable, v.IsPowered);
		visit(v.PoweredSpecial, v.Overpowerable, v.Spyable, v.CanC4, v.WantsExtraSpace, v.IsUnsellable);
		visit(v.ClickRepairable, v.CanBeOccupied, v.CanOccupyFire, v.MaxNumberOccupants, v.ShowOccupantPips);
		if (FAILED(status)) return;
		if (static_cast<unsigned>(v.MaxNumberOccupants) > BuildingTypeClass::MaxOccupantSlots ||
			(!reading && v.MuzzleFlash.size() != static_cast<unsigned>(v.MaxNumberOccupants))) {
			status = E_INVALIDARG;
			return;
		}
		if (reading) v.MuzzleFlash.resize(v.MaxNumberOccupants);
		for (auto &offset : v.MuzzleFlash) field(offset);
		visit(v.DamageFireOffset, v.QueueingCell, v.NumberImpassableRows, v.RemoveOccupy);
		visit(v.AddOccupy, v.IsRadar, v.SpySat, v.IsHasChargeAnim, v.IsAnimDelayedFire, v.IsSiloDamage);
		visit(v.IsCanUnitRepair, v.IsCanUnitReload, v.Bunker, v.Cloning, v.Grinding, v.UnitAbsorb);
		visit(v.InfantryAbsorb, v.SecretLab, v.DoubleThick, v.IsFlat, v.IsDockUnload, v.IsRecoilless);
		visit(v.IsHasStupidGuardMode, v.IsBridgeRepairHut, v.IsGate, v.IsSAM, v.IsConstructionYard, v.IsNukeSilo);
		visit(v.IsRefinery, v.IsWeeder, v.IsWeaponsFactory, v.IsLaserFencePost, v.IsLaserFence, v.IsFirestormWall);
		visit(v.IsHospital, v.IsArmory, v.IsEMPulseCannon, v.IsTickTank, v.IsTurretAnimAVoxel);
		visit(v.IsBarrelAnimAVoxel, v.IsCloakGenerator, v.IsSensorArray, v.IsICBMLauncher, v.IsArtillary);
		visit(v.IsHelipad, v.OrePurifier, v.FactoryPlant, v.InfantryCostBonus, v.UnitsCostBonus);
		visit(v.AircraftCostBonus, v.BuildingsCostBonus, v.DefensesCostBonus, v.IsGDIBarracks, v.IsNODBarracks);
		visit(v.IsYuriBarracks, v.ChargedAnimTime, v.DelayedFireDelay, v.SuperWeapon, v.SuperWeapon2);
		visit(v.GateStages, v.PowersUpToLevel, v.IsDamagedDoor, v.IsInvisibleInGame, v.IsTerrainPalette);
		visit(v.IsCanPlaceAnywhere, v.IsExtraDamageStage, v.CanAIBuildThis, v.IsBaseDefense, v.CloakRadiusInCells);
		visit(v.ConcentricRadialIndicator, v.PsychicDetectionRadius, v.StartPitch, v.VoxelBarrelFile);
		visit(v.VoxelBarrelScale, v.VoxelBarrelOffsetToPitchPivotPoint, v.VoxelBarrelOffsetToRotatePivotPoint);
		visit(v.VoxelBarrelOffsetToBuildingPivotPoint, v.VoxelBarrelOffsetToBarrelEnd, v.IsDemandLoad);
		visit(v.IsDemandLoadBuildup, v.IsFreeBuildup, v.IsThreatRatingNode, v.PrimaryFireDualOffset);
		visit(v.ProtectWithWall, v.CanHideThings, v.CrateBeneath, v.LeaveRubble, v.CrateBeneathIsMoney);
		visit(v.TheaterImageFile, v.NumberOfDocks);
	}

	void fields(BuildingTypeClass::AnimControlType &v)
	{
		visit(v.Start, v.Count, v.Rate);
	}

	void fields(BuildingTypeClass::AnimDataType &v)
	{
		visit(v.Anim, v.AnimDamaged, v.AnimGarrisoned, v.Location, v.ZAdjust, v.YSort, v.Powered, v.PoweredLight);
		visit(v.PoweredEffect, v.PoweredSpecial);
	}

	void fields(BulletClass &v)
	{
		field(static_cast<ObjectClass &>(v));
		visit(v.Class, v.Payback, v.FirerHouse, v.IsInaccurate, v.Fuse, v.IsBright, v.field_E4, v.Velocity, v.BounceCount);
		visit(v.field_A4, v.IsLaunching, v.CourseLockCounter, v.TarCom, v.MaxSpeed, v.InheritedColor);
		visit(v.ClosureSamples, v.field_11C, v.SmoothedClosure, v.Warhead, v.AnimFrame, v.AnimRate, v.WeaponType);
		visit(v.SourceCoords, v.TargetCoords, v.LastMapCoords, v.DamageMultiplier);
		value(v.NextAnim);
		visit(v.SpawnNextAnim, v.Range);
	}

	void fields(BulletTypeClass &v)
	{
		field(static_cast<ObjectTypeClass &>(v));
		visit(v.IsAirburst, v.IsFloater, v.SubjectToCliffs, v.SubjectToElevation, v.SubjectToWalls, v.IsVeryHigh);
		visit(v.IsShadow, v.IsArcing, v.IsDropping, v.Level, v.IsInvisible, v.IsProximityArmed, v.IsFueled);
		visit(v.IsFaceless, v.IsInaccurate, v.FlakScatter, v.IsAntiAircraft, v.IsAntiGround, v.IsDegenerate);
		visit(v.IsBouncy, v.IsAnimPalette, v.FirersPalette, v.Cluster, v.AirburstWeapon, v.ShrapnelWeapon);
		visit(v.ShrapnelCount, v.DetonationAltitude, v.Vertical, v.Elasticity, v.Acceleration, v.Color, v.Trailer);
		visit(v.ROT, v.CourseLockDuration, v.SpawnDelay, v.ScaledSpawnDelay, v.Scalable, v.Arming, v.AnimLow);
		visit(v.AnimHigh, v.AnimRate, v.Flat);
	}

	void fields(CaptureManagerClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.MaxControlNodes, v.InfiniteMindControl, v.OverloadDeathSoundPlayed, v.OverloadPipState, v.Owner);
		field(v.OverloadDamageDelay);
	}

	void fields(CargoClass &v)
	{
		visit(v.Quantity, v.CargoHold);
	}

	void fields(ControlNode &v)
	{
		visit(v.OriginalOwner, v.Unit, v.LinkDrawTimer);
	}

	void fields(CellClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.CellID, v.BridgeDeckCell, v.UnusedCell, v.ITType, v.Tag, v.Rubble, v.Overlay, v.Smudge);
		visit(v.Passability, v.Owner, v.InfType, v.BridgeInfType, v.LastRedrawFrame, v.LastUnknownDrawFrame);
		visit(v.LastBridgeDrawFrame, v.LastBridgeDrawRect, v.CloakedBy, v.SensorsOfHouses);
		visit(v.DisguiseSensorsOfHouses, v.OccupiedBy, v.Jumpjet, v.OccupierPtr, v.BridgeOccupierPtr, v.Land);
		visit(v.RadLevel, v.RadSite, v.OccupyHeightsCoveringMe, v.Intensity, v.Ambient, v.Brightness);
		visit(v.TileBrightness, v.AltBrightness, v.RedTint, v.GreenTint, v.BlueTint, v.Tube);
		visit(v.LastBridgeDrawRedraws, v.IsIceGrowthAllowed, v.SubTile, v.Height, v.Ramp, v.Elevation);
		visit(v.OverlayData, v.SmudgeData, v.ShadowFrame, v.FogFrame, v.AdjacentObjectCount, v.Flag.Composite);
		field(v.BridgeFlag.Composite);
		bit(v.IsPlot);
		bit(v.IsCursorHere);
		bit(v.IsFoundationCopyHere);
		bit(v.IsMapped);
		bit(v.IsVisible);
		visit(v.ShroudCounter, v.GapsCoveringThisCell, v.VisibilityChanged, v.AlliedGapsCoveringThisCell);
		bit(v.IsFogVisible);
		bit(v.IsFogMapped);
		bit(v.IsWaypoint);
		bit(v.IsRadarCursor);
		bit(v.IsFlagged);
		bit(v.IsToShroud);
		bit(v.IsToFog);
		bit(v.IsBridgeDeck);
		bit(v.IsUnderBridge);
		bit(v.IsBridgeTraversable);
		bit(v.WasUnderBridge);
		bit(v.IsBridgeEastWest);
		bit(v.IsBridgeSurface);
		bit(v.IsBridgeDamaged);
		bit(v.IsToGrowIce);
		bit(v.IsToGrowVeins);
		bit(v.IsOvershadowed);
		bit(v.IsAnimAttached);
		bit(v.IsPredictedPath);
		bit(v.IsAffectedByEMP);
		bit(v.IsHorizontalLine);
		bit(v.IsVerticalLine);
		bit(v.IsFogged);
	}

	void fields(CellNode &v)
	{
		visit(v.Element, v.Score);
	}

	void fields(CellZoneStruct &v)
	{
		visit(v.Passability, v.Height, v.ZoneID);
	}

	void fields(CoordStruct &v)
	{
		visit(v.X, v.Y, v.Z);
	}

	void fields(CrateClass &v)
	{
		visit(v.Timer, v.Location);
	}

	void fields(CreditClass &v)
	{
		visit(v.Credits, v.Current, v.IsToRedraw, v.IsUp, v.IsAudible, v.Countdown);
	}

	void fields(DelayTimerClass &v)
	{
		visit(v.Duration, v.Timer, v.IsActive, v.IsToCountUp);
	}

	void fields(DifficultyClass &v)
	{
		visit(v.FirepowerBias, v.GroundspeedBias, v.AirspeedBias, v.ArmorBias, v.ROFBias, v.CostBias);
		visit(v.BuildSpeedBias, v.RepairDelay, v.BuildDelay, v.IsBuildSlowdown, v.IsWallDestroyer);
		field(v.IsContentScan);
	}

	void fields(DiskLaserClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Owner, v.Target, v.Weapon, v.Delay, v.Facing, v.Progress, v.Damage);
	}

	void fields(DisplayClass &v)
	{
		field(static_cast<MapClass &>(v));
		visit(v.ZoneCell, v.ZoneOffset, v.ProximityCheck, v.ShroudCheck, v.CurrentFoundationCopy_CenterCell);
		visit(v.CurrentFoundationCopy_TopLeftOffset, v.CurrentBuildingOwnerArrayIndexCopy, v.FollowingObject);
		visit(v.FollowingObjectPtr, v.PendingObjectPtr, v.PendingObject, v.PendingHouse, v.IsRepairMode);
		visit(v.IsSellMode, v.IsPowerMode, v.IsWaypointMode, v.PlaceBeaconMode, v.IsTargettingMode);
		visit(v.DraggedWaypointCoord, v.WaypointColor, v.IsRubberBand, v.IsTentative, v.IsShadowPresent, v.Band);
		visit(v.NewX, v.NewY);
	}

	void fields(DisplayClass::BandStruct &v)
	{
		visit(v.BandX, v.BandY);
	}

	void fields(DoInfoStruct &v)
	{
		visit(v.Frame, v.Count, v.Jump, v.Facing, v.SoundCount);
		for (auto &sound : v.Sounds) visit(sound.StartFrame, sound.Index);
	}

	void fields(DriveLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.CurrentRamp, v.PreviousRamp, v.RampTimer, v.DestinationCoord, v.HeadToCoord, v.SpeedAccum);
		visit(v.TargetSpeed, v.TrackNumber, v.TrackIndex, v.IsOnShortTrack, v.IsTurretLockedDown, v.IsRotating);
		visit(v.IsDriving, v.IsRocking, v.IsLocomotorUnlocked);
	}

	void fields(DropPodLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.Flipped, v.DestinationCoord);
	}

	void fields(DropshipLoadoutClass &v)
	{
		visit(v.CreationFrame, v.Unused1, v.Unused2, v.UnusedBool1, v.EntryCount);
		if (FAILED(status)) return;
		if (unsigned(v.EntryCount) > ARRAY_SIZE(v.Entries)) {
			status = save::Error(stream);
			return;
		}
		// Empty loadout slots are not object references. Preserve the fixed
		// number of ID slots on disk without ever reading their old contents.
		for (int i = 0; i < ARRAY_SIZE(v.Entries) && SUCCEEDED(status); ++i) {
			if (i < v.EntryCount) {
				field(v.Entries[i]);
			} else if (reading) {
				unsigned id = 0;
				v.Entries[i] = nullptr;
				status = save::ReadID(stream, id);
				if (id) status = save::Error(stream);
			} else {
				status = save::WriteID(stream, nullptr);
			}
		}
		field(v.TotalCost);
	}

	void fields(EMPulseClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.CellID, v.Spread, v.CreationFrame, v.Duration);
	}

	void fields(EnlistedMemberClass &v)
	{
		visit(v.Quantity, v.Class);
	}

	void fields(EnvironmentClass &v)
	{
		visit(v.Globals, v.CarryOverMoney, v.MissionTimer, v.Difficulty, v.Stage);
	}

	void fields(FacingClass &v)
	{
		visit(v.DesiredFacing, v.StartFacing, v.RotationTimer, v.ROT);
	}

	void fields(FactoryClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		field(static_cast<StageClass &>(v));
		visit(v.Object, v.OnHold, v.IsDifferent, v.Balance, v.OriginalBalance, v.SpecialItem, v.House);
		visit(v.IsSuspended, v.IsOnHold);
	}

	void fields(FlasherClass &v)
	{
		visit(v.FlashCount, v.IsBlushing);
	}

	void fields(FlyLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.AirportBound, v.DestinationCoord, v.HeadToCoord, v.IsMoving, v.FlightLevel, v.TargetSpeed);
		visit(v.CurrentSpeed, v.IsTakingOff, v.IsLanding, v.CommencedLanding, v.IsTumbling, v.CurrentROT, v.Riser);
		field(v.IsElevating);
	}

	void fields(FoggedObjectClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Overlay, v.House, v.OverlayData, v.RTTI, v.Position, v.BoundingRect, v.CellHeight, v.Smudge);
		visit(v.SmudgeData, v.CanDraw);
	}

	void fields(FoggedObjectClass::DrawRecord &v)
	{
		visit(v.TypeClass, v.FrameNumber, v.HeightAdjust, v.ZAdjust);
	}

	void fields(FootClass &v)
	{
		field(static_cast<TechnoClass &>(v));
		visit(v.CurrentPath, v.FollowTarget, v.WaypointOffsetCell, v.WaypointTargetCell, v.ThreatAvoidanceCoefficient);
		visit(v.TotalFramesWalked, v.IsMoveSoundPlaying, v.MoveSoundDelay, v.LastPathingCell, v.LastAdjacencyCell);
		visit(v.LastFlightMapCoords, v.LastSensorsCell, v.CurrentJumpjetMapCoords, v.LastTubeCoord, v.Speed, v.SpeedBias, v.NavCom);
		visit(v.SuspendedNavCom, v.MegaMission, v.MegaDestination, v.MegaTarget, v.unknown_5D0);
		visit(v.HasAttackMoveTarget, v.Team, v.Member, v.PatrolCell, v.Path, v.PathDelay, v.TryTryAgain);
		visit(v.BaseAttackTimer, v.SightTimer, v.BlockagePathDelay, v.HeadToCoord, v.CurrentTube);
		visit(v.CurrentTubeDir, v.NextWaypoint, v.IsToScatter, v.IsScanLimited, v.IsInitiated, v.IsNewNavCom);
		visit(v.IsPlanningToLook, v.IsDeploying, v.IsFiring, v.IsOverpowering, v.ShouldEnterAbsorber);
		visit(v.ShouldEnterOccupiable, v.ShouldGarrisonStructure, v.ParasiteEatingMe, v.LastBeParasitedStartFrame);
		visit(v.ParasiteImUsing, v.ParalysisTimer, v.IsMoveToSkipped, v.IsAttackedByLocomotor);
		visit(v.IsLetGoByLocomotor, v.IsRotating, v.IsUnloading, v.IsNavQueueLoop, v.IsScattering, v.IsIdle);
		visit(v.IonBlastYDrawOffset, v.IsCrushing, v.IsOccupyingCell, v.IsToPathAroundBlockage);
		field(v.IsDroppedFromTeam);
	}

	void fields(FuseClass &v)
	{
		visit(v.Timer, v.Arming, v.HeadTo, v.Proximity);
	}

	void fields(GScreenClass &v)
	{
		visit(v.ScreenX, v.ScreenY, v.DrawFlags);
	}

	void fields(GameOptionsType &v)
	{
		visit(v.MPModeIndex, v.ScenarioIndex, v.Bases, v.Credits, v.BridgeDestruction, v.Goodies, v.ShortGame);
		visit(v.SWAllowed, v.BuildOffAlly, v.GameSpeed, v.CrapEngineers, v.Ghosts, v.UnitCount, v.AIPlayers);
		visit(v.AIDifficulty, v.AISlots, v.AlliesAllowed, v.HarvTruce, v.CTF, v.FogOfWar, v.MCVRedeploy);
		field(v.ScenarioDescription);
	}

	void fields(GroundType &v)
	{
		visit(v.Cost, v.Build);
	}

	void fields(HouseClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.HeapID, v.Class, v.CountResourceGatherers, v.CountResourceDestinations, v.CountWarfactories);
		visit(v.InfantrySelfHeal, v.UnitsSelfHeal, v.Difficulty, v.FirepowerBias, v.GroundspeedBias);
		visit(v.AirspeedBias, v.ArmorBias, v.ROFBias, v.CostBias, v.BuildSpeedBias, v.RepairDelay, v.BuildDelay);
		visit(v.Control, v.ProductionMode, v.ActLike, v.IsHuman, v.IsPlayerControl, v.IsStarted, v.IsAlerted);
		visit(v.CanBuildNaval, v.MCVDeploysByWater, v.IsAITriggersOn, v.IsBaseBuilding, v.IsDiscovered);
		visit(v.IsDefeated, v.IsToDie, v.IsToWin, v.IsToLose, v.IsCivEvacuated, v.FirestormDefenseActivated);
		visit(v.IsThreatRatingNodeActive, v.IsRecalcNeeded, v.IPAddress, v.SquadID, v.LostConnection);
		visit(v.SelectedPath, v.Paths, v.IsVisionary, v.MapIsClear, v.IsTiberiumShort, v.IsSpied, v.IsThieved);
		visit(v.DidRepair, v.IsBuiltSomething, v.IsResigner, v.IsGiverUpper, v.IsAllToHunt, v.IsParanoid);
		visit(v.IsToLook, v.IQ, v.State, v.JustBuiltStructure, v.JustBuiltInfantry, v.JustBuiltUnit);
		visit(v.JustBuiltAircraft, v.Blockage, v.RepairTimer, v.AlertTime, v.BorrowedTime, v.PowerBlackoutTimer);
		visit(v.RadarBlackoutTimer, v.Side2TechInfiltrated, v.Side1TechInfiltrated, v.Side0TechInfiltrated);
		visit(v.BarracksInfiltrated, v.WarFactoryInfiltrated, v.InfantryAltOwner, v.UnitAltOwner);
		visit(v.AircraftAltOwner, v.BuildingAltOwner, v.AirportDocks, v.PoweredUnitCenters, v.CreditsSpent);
		visit(v.HarvestedCredits, v.StolenBuildingsCredits, v.CurUnits, v.OwnedNavy, v.CurBuildings);
		visit(v.CurInfantry, v.CurAircraft, v.Tiberium, v.Credits, v.Capacity, v.Weed, v.field_1BC);
		visit(v.AircraftTotals, v.InfantryTotals, v.UnitTotals, v.BuildingTotals, v.DestroyedAircraft);
		visit(v.DestroyedInfantry, v.DestroyedUnits, v.DestroyedBuildings, v.CapturedBuildings, v.TotalCrates);
		visit(v.AircraftFactories, v.InfantryFactories, v.UnitFactories, v.BuildingFactories, v.NumShipyards);
		visit(v.NumOrePurifiers, v.CostInfantryMult, v.CostUnitsMult, v.CostAircraftMult, v.CostBuildingsMult);
		visit(v.CostDefensesMult, v.Power, v.Drain, v.AircraftFactory, v.InfantryFactory, v.UnitFactory);
		visit(v.Primary_ForShips, v.BuildingFactory, v.Primary_Unused1, v.Primary_Unused2, v.Primary_Unused3);
		visit(v.Primary_ForDefenses, v.AircraftType_53D0, v.InfantryType_53D1, v.VehicleType_53D2);
		visit(v.ShipType_53D3, v.BuildingType_53D4, v.unknown_53D5, v.unknown_53D6, v.unknown_53D7);
		visit(v.DefenseType_53D8, v.FlagLocation, v.FlagHome, v.UnitsKilled, v.UnitsLost, v.BuildingsKilled, v.BuildingsLost);
		visit(v.WhoLastHurtMe, v.BaseSpawnCell, v.BaseCenter, v.Radius);
		for (auto &zone : v.ZoneInfo) visit(zone.AirDefense, zone.ArmorDefense, zone.InfantryDefense);
		visit(v.LATime, v.LAEnemy, v.ToCapture, v.RadarSpied, v.PointTotal, v.PreferredTarget);
		visit(v.PreferredTargetCell, v.PreferredDefensiveCell, v.PreferredDefensiveCell2);
		visit(v.PreferredDefensiveCellStartTime, v.Attack, v.Enemy, v.AITimer, v.PickEnemyTimer, v.BuildStructure);
		visit(v.BuildUnit, v.BuildInfantry, v.BuildAircraft, v.RatioAITriggerTeam, v.RatioTeamAircraft);
		visit(v.RatioTeamInfantry, v.RatioTeamUnits, v.BaseDefenseTeamCount, v.DropshipLoadouts);
		visit(v.CurrentDropship, v.HasCloakGenerator, v.RemapColorRGB, v.LaserColor, v.RecalcPower, v.RecalcRadar);
		visit(v.SpySatActive, v.IsBeingDrained, v.Edge, v.EMPDest, v.NukeDest, v.Allies, v.DamageTime, v.TeamTime);
		visit(v.TriggerTime, v.SpeakAttackDelay, v.SpeakPowerDelay, v.SpeakMoneyDelay, v.SpeakMaxedDelay);
		visit(v.Regions, v.IniName, v.UINameString, v.UIName, v.Scheme, v.StartingPoint, v.StartingAllies);
		visit(v.field_10E20, v.field_10E28, v.DefenseCostMultiplier, v.EnemyArmorForcePrediction);
		visit(v.EnemyAirForcePrediction, v.EnemyInfantryForcePrediction, v.TotalOwnedInfantryCost);
		visit(v.TotalOwnedVehicleCost, v.TotalOwnedAircraftCost, v.PowerSurplus, v.BuildNavalUnit);
	}

	void fields(HouseClass::AttackStruct &v)
	{
		visit(v.Timer, v.InitialAttack);
	}

	void fields(HouseClass::StartingTechnoStruct &v)
	{
		visit(v.Type, v.CellID);
	}

	void fields(HouseStaticClass &v)
	{
		visit(v.IQ, v.TechLevel, v.Allies, v.InitialCredits, v.Edge);
	}

	void fields(HouseTypeClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.ParentCountry, v.HeapID, v.House, v.Side, v.Scheme, v.DisguiseBlinkingVisibility);
		if (v.DisguiseBlinkingVisibility < -1 || v.DisguiseBlinkingVisibility > 15) {
			status = save::Error(stream);
			return;
		}
		visit(v.FirepowerBias, v.GroundspeedBias);
		visit(v.AirspeedBias, v.ArmorBias, v.ROFBias, v.CostBias, v.BuildSpeedBias, v.ArmorInfantryMult);
		visit(v.ArmorUnitsMult, v.ArmorAircraftMult, v.ArmorBuildingsMult, v.ArmorDefensesMult);
		visit(v.CostInfantryMult, v.CostUnitsMult, v.CostAircraftMult, v.CostBuildingsMult, v.CostDefensesMult);
		visit(v.SpeedInfantryMult, v.SpeedUnitsMult, v.SpeedAircraftMult, v.BuildtimeInfantryMult);
		visit(v.BuildtimeUnitsMult, v.BuildtimeAircraftMult, v.BuildtimeBuildingsMult, v.BuildtimeDefensesMult);
		visit(v.IncomeMult, v.Suffix, v.Prefix, v.IsMultiplay, v.IsMultiplayPassive, v.IsWallOwner, v.IsSmartAI);
	}

	void fields(HouseTypeClass::CountryName &v)
	{
		field(v.Buffer);
	}

	void fields(HoverLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.DestinationCoord, v.HeadToCoord, v.Facing, v.Height, v.Acceleration, v.Boost, v.Bounciness);
		visit(v.WasShoved, v.ShoveAccum, v.WasPushed);
	}

	void fields(InfantryClass &v)
	{
		field(static_cast<FootClass &>(v));
		visit(v.Class, v.Doing, v.Comment, v.Fear, v.IsBerzerk, v.IsTechnician, v.IsStoked, v.IsProne);
		visit(v.IsZoneCheat, v.WasSelected, v.unknown_6E0, v.ShouldDeploy, v.LastSurface);
		reserved<4>();
	}

	void fields(InfantryTypeClass &v)
	{
		field(static_cast<TechnoTypeClass &>(v));
		visit(v.HeapID, v.Pip, v.OccupyPip, v.OccupyWeapon, v.EliteOccupyWeapon, v.FireLaunch, v.ProneLaunch);
		visit(v.SecondaryFire, v.SecondaryProne, v.EnterWaterSound, v.LeaveWaterSound, v.IsCyborg, v.NotHuman);
		visit(v.Ivan, v.DirectionDistance, v.Occupier, v.Assaulter, v.HarvestRate, v.IsFearless, v.IsCrawling);
		visit(v.IsCapture, v.IsFraidyCat, v.IsTiberiumProof, v.IsCivilian, v.IsBomber, v.IsEngineer, v.IsAgent);
		visit(v.IsThief, v.IsVehicleThief, v.IsDoggie, v.Deployer, v.DeployedCrushable, v.UseOwnName);
		field(v.JumpJetTurn);
	}

	void fields(JumpjetLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.TurnRate, v.Speed, v.Climb, v.Crash, v.Height, v.Accel, v.Wobbles, v.Deviation, v.NoWobbles);
		visit(v.HeadToCoord, v.IsMoving, v.CurrentState, v.Facing, v.CurrentSpeed, v.TargetSpeed, v.FlightLevel);
		visit(v.CurrentWobble, v.IsLanding, v.IsPiggyReady);
	}

	void fields(KamikazeControl &v)
	{
		visit(v.Item, v.Cell);
	}

	void fields(LightSourceClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Intensity, v.RedTint, v.GreenTint, v.BlueTint, v.DetailLevel, v.Position, v.Visibility);
		field(v.IsEnabled);
	}

	void fields(LocomotionClass &v)
	{
		visit(v.Owner, v.LinkedTo, v.IsPowered, v.Dirty);
	}

	void fields(MapClass &v)
	{
		field(static_cast<GScreenClass &>(v));
		visit(v.unknown_10, v.ZoneCount, v.CellZoneCount, v.SubzoneTrackingEntryCount, v.PlayRect, v.LocalRect);
		visit(v.IterX, v.IterY, v.IterColumn, v.LocalIterX, v.LocalIterY, v.MapRect, v.TotalValue, v.MaxLevel);
		visit(v.XSize, v.YSize, v.Size, v.Crates, v.Redraws);
	}

	void fields(Matrix3D &v)
	{
		field(v.Row);
	}

	void fields(MechLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.DestinationCoord, v.HeadToCoord, v.IsMoving);
	}

	void fields(MissionClass &v)
	{
		field(static_cast<ObjectClass &>(v));
		visit(v.CurrentMission, v.SuspendedMission, v.MissionQueue, v.IsMissionUnloadStandby, v.Status);
		visit(v.CurrentMissionStartTime, v.MissionAccumulateTime, v.Timer);
	}

	void fields(MissionControlClass &v)
	{
		visit(v.Mission, v.IsNoThreat, v.IsZombie, v.IsRecruitable, v.IsParalyzed, v.IsRetaliate, v.IsScatter);
		visit(v.Rate, v.AARate);
	}

	void fields(MouseClass &v)
	{
		field(static_cast<ScrollClass &>(v));
		visit(v.IsSmall, v.unknown_byte_5559, v.CurrentMouseShape, v.NormalMouseShape, v.Frame);
	}

	void fields(NeuronClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Pointer1, v.Pointer2, v.CreationFrame, v.Unk1);
	}

	void fields(ObjectClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Riser, v.Next, v.Tag, v.AttachedBomb, v.CustomSound, v.BombVisible, v.Strength, v.EstimatedHealth);
		visit(v.IsDown, v.IsToDamage, v.unknown_7C, v.IsToDisplay, v.IsInLimbo, v.InOpenToppedTransport);
		visit(v.IsSelected, v.IsAnimAttached, v.Parachute, v.IsOnBridge, v.IsFalling, v.IsABomb, v.IsToExplode);
		visit(v.IsActive, v.Layer, v.IsSubmittedToLayer, v.IsVisible, v.Position);
	}

	void fields(ObjectTypeClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		field(v.RadialColor);
		reserved<1>();
		visit(v.Armor, v.MaxStrength, v.NoSpawnAlt, v.MaxSize);
		visit(v.CrushSound, v.AmbientSound, v.GraphicName, v.AlternateArcticArt, v.ArcticArtInUse);
		visit(v.AlphaGraphicName, v.IsTheater, v.IsCrushable, v.IsBombable, v.IsStealthy, v.IsSelectable);
		visit(v.IsLegalTarget, v.IsInsignificant, v.IsImmune, v.IsSentient, v.IsFootprint, v.IsVoxel);
		visit(v.IsNewTheater, v.IsHasRadialIndicator, v.IsIgnoresFirestorm, v.UseLineTrail, v.LineTrailColor);
		field(v.LineTrailColorDecrement);
	}

	void fields(OverlayTypeClass &v)
	{
		field(static_cast<ObjectTypeClass &>(v));
		visit(v.HeapID, v.Land, v.CellAnim, v.DamageLevels, v.DamagePoints, v.IsWall, v.IsTiberium, v.IsCrate);
		visit(v.IsCrateTrigger, v.IsNoUseTileLandType, v.IsVeinholeMonster, v.IsVeins, v.DemandLoad);
		visit(v.IsExplosive, v.IsChainReaction, v.IsOverrides, v.IsDrawFlat, v.IsRubble, v.IsARock, v.RadarColor);
	}

	void fields(ParasiteClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Owner, v.Victim, v.SuppressionTimer, v.DamageDeliveryTimer);
		value(v.GrappleAnim);
		visit(v.GrappleState, v.GrappleAnimFrame, v.GrappleAnimDelay, v.GrappleAnimGotInvalid);
	}

	void fields(ParticleClass &v)
	{
		field(static_cast<ObjectClass &>(v));
		visit(v.Class, v.Color, v.ColorIndex, v.ColorAccum, v.GasDrift, v.GasVelocity, v.UnusedCoord1, v.Speed);
		visit(v.FireTarget, v.FireOrigin, v.FireMoveDelta, v.MovementDirection, v.PrecisePosition, v.System);
		visit(v.RemainingEC, v.RemainingDC, v.StateAIAdvance, v.IsFireBelowGround, v.StateAI, v.Translucency);
		visit(v.WasSaved, v.IsToDie);
	}

	void fields(ParticleSystemClass &v)
	{
		field(static_cast<ObjectClass &>(v));
		visit(v.Class, v.CoordOffset, v.SpawnCoord, v.Source, v.Target, v.SpawnFrames, v.Lifetime);
		visit(v.SparkSpawnFrames, v.SparkRadius, v.IsMarkedForDeletion, v.IsRandomSparkDirection, v.OwnerHouse);
	}

	void fields(ParticleSystemTypeClass &v)
	{
		field(static_cast<ObjectTypeClass &>(v));
		visit(v.HoldsWhat, v.Spawns, v.SpawnFrames, v.Slowdown, v.ParticleCap, v.SpawnRadius, v.SpawnCutoff);
		visit(v.SpawnTranslucencyCutoff, v.BehavesLike, v.Lifetime, v.SpawnDirection, v.ParticlesPerCoord);
		visit(v.SpiralDeltaPerCoord, v.SpiralRadius, v.PositionPerturbationCoefficient);
		visit(v.MovementPerturbationCoefficient, v.VelocityPerturbationCoefficient, v.SpawnSparkPercentage);
		visit(v.SparkSpawnFrames, v.LightSize, v.LaserColor, v.IsLaser, v.OneFrameLight);
	}

	void fields(ParticleTypeClass &v)
	{
		field(static_cast<ObjectTypeClass &>(v));
		visit(v.NextParticleOffset, v.XVelocity, v.YVelocity, v.MinZVelocity, v.ZVelocityRange, v.ColorSpeed);
		visit(v.StartColor1, v.StartColor2, v.MaxDC, v.MaxEC, v.Warhead, v.Damage, v.StartFrame, v.NumLoopFrames);
		visit(v.Translucency, v.WindEffect, v.Velocity, v.Deacc, v.Radius, v.DeleteOnStateLimit, v.EndStateAI);
		visit(v.StartStateAI, v.StateAIAdvance, v.FinalDamageState, v.Translucent25State, v.Translucent50State);
		visit(v.IsNormalized, v.NextParticle, v.BehavesLike);
	}

	void fields(PolygonRasterStruct &v)
	{
		visit(v.Count, v.BaseY);
	}

	void fields(PolygonShapeStruct &v)
	{
		field(v.Count);
	}

	void fields(PowerClass &v)
	{
		field(static_cast<RadarClass &>(v));
		visit(v.IsToRedraw, v.FlashTimer, v.FlashCount, v.UpdateTimer, v.GreenPipCount, v.YellowPipCount);
		visit(v.RedPipCount, v.HasChanged, v.RecordedDrain, v.RecordedPower);
	}

	void fields(Quaternion &v)
	{
		visit(v.X, v.Y, v.Z, v.W);
	}

	void fields(RGBClass &v)
	{
		visit(v.Red, v.Green, v.Blue);
	}

	void fields(RadSiteClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.LightSource, v.RadLevelTimer, v.RadLightTimer, v.BaseCell, v.Spread, v.SpreadInLeptons);
		visit(v.RadLevel, v.LevelSteps, v.Intensity, v.Tint, v.IntensitySteps, v.IntensityDecrement);
		visit(v.RadDuration, v.RadTimeLeft);
	}

	void fields(RadarClass &v)
	{
		field(static_cast<DisplayClass &>(v));
		visit(v.RadX, v.RadY, v.RadWidth, v.RadHeight, v.RadOffX, v.RadOffY, v.RadIWidth, v.RadIHeight);
		visit(v.RadPWidth, v.RadPHeight, v.LastDrawRect, v.RadarCellWidth, v.RadarCellHeight, v.CellRedrawRect);
		visit(v.ZoomFactor, v.RadarScale, v.RadarX, v.field_149C, v.RadarY, v.RadarRect, v.RadarState);
		visit(v.RadarMode, v.SuspendedRadarMode, v.TransmissionState, v.IsScenarioHeld, v.IsMoviePlaying);
		visit(v.TransmissionVox, v.DoesRadarExist, v.IsToRedraw, v.FullRedraw, v.RadarViewRect);
		visit(v.OldRadarViewRect, v.RadarAnimFrame, v.RadarAnimTimer);
	}

	void fields(RadarEventClass &v)
	{
		visit(v.Type, v.Offset, v.Radius, v.RotationAngle, v.RotationSpeed, v.ColorFactor, v.ColorSpeed);
		visit(v.Location, v.DurationTimer, v.VisibilityTimer, v.IsRotating, v.IsVisible);
	}

	void fields(RadioClass &v)
	{
		field(static_cast<MissionClass &>(v));
		field(v.Old);
	}

	void fields(Random2Class &v)
	{
		visit(v.IsLocked, v.Index1, v.Index2, v.Table);
		if (unsigned(v.Index1) >= Random2Class::TABLE_SIZE || unsigned(v.Index2) >= Random2Class::TABLE_SIZE)
			status = save::Error(stream);
	}

	void fields(RecoilData &v)
	{
		visit(v.Turret, v.TravelPerFrame, v.TravelSoFar, v.State, v.TravelFramesLeft);
	}

	void fields(RocketLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.MovingDestination, v.MissionTimer, v.TrailerTimer, v.MissionState, v.Unknown44, v.CurrentSpeed);
		visit(v.IsAirborne, v.IsElite, v.CurrentPitch, v.CruiseDistance);
	}

	void fields(RocketStruct &v)
	{
		visit(v.PauseFrames, v.TiltFrames, v.PitchInitial, v.PitchFinal, v.TurnRate, v.RaiseRate, v.Acceleration);
		visit(v.Altitude, v.Damage, v.EliteDamage, v.BodyLength, v.LazyCurve, v.Type);
	}

	void fields(RulesClass &v)
	{
		visit(v.DetailMinFrameRateNormal, v.DetailMinFrameRateMovie, v.DetailBufferZoneWidth, v.AmmoCrateDamage);
		visit(v.LargeVisceroid, v.SmallVisceroid, v.AttackingAircraftSightRange, v.TunnelSpeed, v.TiberiumHeal);
		visit(v.SelfHealInfantryFrames, v.SelfHealInfantryAmount, v.SelfHealUnitFrames, v.SelfHealUnitAmount);
		visit(v.IsFreeMCV, v.IsBerzerkAllowed, v.PoseDir, v.DeployDir, v.DropPodPuff, v.WaypointAnimationSpeed);
		visit(v.BarrelExplode, v.BarrelParticle, v.RadarEventColorSpeed, v.RadarEventMinRadius, v.RadarEventSpeed);
		visit(v.RadarEventRotationSpeed, v.FlashFrameTime, v.RadarCombatFlashTime, v.MaxWaypointPathLength);
		visit(v.Wake, v.NukeTakeOff, v.InfantryExplode, v.FlamingInfantry, v.InfantryHeadPop, v.InfantryNuked);
		visit(v.InfantryVirus, v.InfantryBrute, v.InfantryMutate, v.Behind, v.AITriggerSuccessWeightDelta);
		visit(v.AITriggerFailureWeightDelta, v.AITriggerTrackRecordCoefficient, v.VeinholeMonsterStrength);
		visit(v.MaxVeinholeGrowth, v.VeinholeGrowthRate, v.VeinholeShrinkRate, v.VeinAttack, v.VeinDamage);
		visit(v.UnloadingHarvester, v.GDIHunterSeeker, v.NodHunterSeeker, v.GDIPowerTurbine, v.GDIFirestormGenerator);
		visit(v.FirestormWarhead, v.VeinholeWarhead, v.DefaultFirestormExplosionSystem);
		visit(v.FirestormActiveAnim, v.FirestormIdleAnim, v.FirestormAirAnim, v.FirestormGroundAnim);
		visit(v.DamageToFirestormDamageCoefficient, v.HunterSeekerDetonateProximity, v.HunterSeekerDescendProximity);
		visit(v.HunterSeekerDescentSpeed, v.HunterSeekerAscentSpeed, v.HunterSeekerEmergeSpeed);
		visit(v.MaximumQueuedObjects, v.AircraftFogReveal, v.WoodCrateImg, v.CrateImg, v.WaterCrateImg);
		visit(v.DigSound, v.CreateUnitSound, v.CreateInfantrySound, v.CreateAircraftSound, v.BaseUnderAttackSound);
		visit(v.GUIMainButtonSound, v.GUIBuildSound, v.GUITabSound, v.GUIOpenSound, v.GUICloseSound);
		visit(v.GUIMoveOutSound, v.GUIMoveInSound, v.GUIComboOpenSound, v.GUIComboCloseSound, v.GUICheckboxSound);
		visit(v.ScoreAnimSound, v.IFVTransformSound, v.PsychicSensorDetectSound, v.BuildingGarrisonedSound);
		visit(v.BuildingAbandonedSound, v.BuildingRepairedSound, v.CheerSound, v.PlaceBeaconSound);
		visit(v.DefaultChronoSound, v.StartPlanningModeSound, v.AddPlanningModeCommandSound, v.ExecutePlanSound);
		visit(v.EndPlanningModeSound, v.CrateMoneySound, v.CrateRevealSound, v.CrateFireSound, v.CrateArmourSound);
		visit(v.CrateSpeedSound, v.CrateUnitSound, v.CratePromoteSound, v.ImpactWaterSound, v.ImpactLandSound);
		visit(v.SinkingSound, v.BombTickingSound, v.BombAttachSound, v.YuriMindControlSound, v.ChronoInSound);
		visit(v.ChronoOutSound, v.SpySatActivationSound, v.SpySatDeactivationSound, v.UpgradeVeteranSound);
		visit(v.UpgradeEliteSound, v.VoiceIFVRepair, v.SlavesFreeSound, v.SlaveMinerDeploySound);
		visit(v.SlaveMinerUndeploySound, v.BunkerWallsUpSound, v.BunkerWallsDownSound, v.RepairBridgeSound);
		visit(v.PsychicDominatorActivateSound, v.GeneticMutatorActivateSound, v.PsychicRevealActivateSound);
		visit(v.MasterMindOverloadDeathSound, v.AirstrikeAbortSound, v.AirstrikeAttackVoice, v.MindClearedSound);
		visit(v.EnterGrinderSound, v.LeaveGrinderSound, v.EnterBioReactorSound, v.LeaveBioReactorSound);
		visit(v.ActivateSound, v.DeactivateSound, v.SpyPlaneCamera, v.LetsDoTheTimeWarpOutAgain);
		visit(v.LetsDoTheTimeWarpInAgain, v.DiskLaserChargeUp, v.SpyPlaneCameraFrames, v.Dig, v.IonBlast);
		visit(v.IonBeam, v.WeatherConBoltExplosion, v.DominatorWarhead, v.DominatorFirstAnim);
		visit(v.DominatorSecondAnim, v.DominatorFireAtPercentage, v.DominatorCaptureRange, v.DominatorDamage);
		visit(v.MindControlAttackLineFrames, v.DrainMoneyFrameDelay, v.DrainMoneyAmount, v.DrainAnimationType);
		visit(v.ControlledAnimationType, v.PermaControlledAnimationType, v.ChronoBlast, v.ChronoBlastDest);
		visit(v.ChronoPlacement, v.ChronoBeam, v.WarpIn, v.WarpOut, v.WarpAway, v.ChronoSparkle1);
		visit(v.IronCurtainInvokeAnim, v.ForceShieldInvokeAnim, v.WeaponNullifyAnim, v.AtmosphereEntry);
		visit(v.PrerequisiteProcAlternate, v.GateUpSound, v.GateDownSound, v.JumpjetTurnRate, v.JumpjetSpeed);
		visit(v.JumpjetClimb, v.JumpjetCruiseHeight, v.JumpjetAcceleration, v.JumpjetWobblesPerSecond);
		visit(v.JumpjetWobbleDeviation, v.IonCannonDamage, v.RailgunDamageRadius, v.PrismType);
		visit(v.PrismSupportModifier, v.PrismSupportMax, v.PrismSupportDelay, v.PrismSupportDuration);
		visit(v.PrismSupportHeight, v.V3Rocket, v.DMisl, v.CMisl, v.ParadropRadius, v.ZoomInFactor);
		visit(v.ConditionRedSparkingProbability, v.ConditionYellowSparkingProbability, v.TiberiumExplosionDamage);
		visit(v.TiberiumStrength, v.MinLowPowerProductionSpeed, v.MaxLowPowerProductionSpeed);
		visit(v.LowPowerPenaltyModifier, v.MultipleFactory, v.MaximumCheerRate, v.TreeFlammability);
		visit(v.MissileSpeedVar, v.MissileROTVar, v.MissileSafetyAltitude, v.DropPodWeapon, v.DropPodHeight);
		visit(v.DropPodSpeed, v.DropPodAngle, v.ScrollMultiplier, v.CrewEscape, v.ShakeScreen, v.HoverHeight);
		visit(v.HoverBob, v.HoverBoost, v.HoverAcceleration, v.HoverBrake, v.HoverDampen, v.PlacementDelay);
		visit(v.TireVoxelDebris, v.ScrapVoxelDebris, v.BridgeVoxelMax, v.CloakingStages, v.RevealTriggerRadius);
		visit(v.ShipSinkingWeight, v.IceCrackingWeight, v.IceBreakingWeight, v.CliffBackImpassability);
		visit(v.VeteranRatio, v.VeteranCombat, v.VeteranSpeed, v.VeteranSight, v.VeteranArmor, v.VeteranROF);
		visit(v.VeteranCap, v.CloakSound, v.SellSound, v.GameClosed, v.IncomingMessage, v.SystemError);
		visit(v.OptionsChanged, v.GameForming, v.PlayerLeft, v.PlayerJoined, v.MessageCharTyped, v.Construction);
		visit(v.BuildingDieSound, v.BuildingSlam, v.RadarOn, v.RadarOff, v.MovieOn, v.MovieOff, v.ScoldSound);
		visit(v.TeslaCharge, v.TeslaZap, v.GenericClick, v.GenericBeep, v.BuildingDamageSound, v.HealCrateSound);
		visit(v.ChuteSound, v.StopSound, v.GuardSound, v.ScatterSound, v.DeploySound, v.StormSound);
		visit(v.ShellButtonSlideSound, v.WallBuildSpeedCoefficient, v.ChargeToDrainRatio, v.TrackedUphill);
		visit(v.TrackedDownhill, v.WheeledUphill, v.WheeledDownhill, v.SpotlightMovementRadius);
		visit(v.SpotlightLocationRadius, v.SpotlightSpeed, v.SpotlightAcceleration, v.SpotlightAngle);
		visit(v.SpotlightRadius, v.WindDirection, v.CameraRange, v.FlightLevel, v.ParachuteMaxFallRate);
		visit(v.NoParachuteMaxFallRate, v.BuildingDrop, v.GDIGateOne, v.GDIGateTwo, v.NodGateOne, v.NodGateTwo);
		visit(v.WallTower, v.GDIPowerPlant, v.NodRegularPower, v.NodAdvancedPower, v.ThirdPowerPlant);
		visit(v.GDIWallDefense, v.GDIWallDefenseCoefficient, v.NodBaseDefenseCoefficient);
		visit(v.GDIBaseDefenseCoefficient, v.ComputerBaseDefenseResponse, v.MaximumBaseDefenseValue, v.Smoke1);
		visit(v.Smoke2, v.MoveFlash, v.BombParachute, v.Parachute, v.SmallFire, v.LargeFire, v.Paratrooper);
		visit(v.EliteFlashTimer, v.ChronoDelay, v.ChronoReinfDelay, v.ChronoDistanceFactor, v.ChronoTrigger);
		visit(v.ChronoMinimumDelay, v.ChronoRangeMinimum, v.SecretSum, v.AlliedDisguise, v.SovietDisguise);
		visit(v.ThirdDisguise, v.SpyPowerBlackout, v.SpyMoneyStealPercent, v.AttackCursorOnDisguise);
		visit(v.AIMinorSuperReadyPercent, v.AISafeDistance, v.HarvesterTooFarDistance, v.ChronoHarvTooFarDistance);
		visit(v.AIRestrictReplaceTime, v.ThreatPerOccupant, v.ApproachTargetResetMultiplier);
		visit(v.CampaignMoneyDeltaEasy, v.CampaignMoneyDeltaHard, v.GuardAreaTargetingDelay);
		visit(v.NormalTargetingDelay, v.AINavalYardAdjacency, v.MaximumBuildingPlacementFailures);
		visit(v.AICaptureLowMoneyMark, v.AICaptureWoundedMark, v.AISuperDefenseFrames, v.AISuperDefenseDistance);
		visit(v.PurifierBonus, v.OccupyDamageMultiplier, v.OccupyROFMultiplier, v.OccupyWeaponRange);
		visit(v.BunkerDamageMultiplier, v.BunkerROFMultiplier, v.BunkerWeaponRangeBonus);
		visit(v.OpenToppedDamageMultiplier, v.OpenToppedRangeBonus, v.OpenToppedWarpDistance);
		visit(v.FallingDamageMultiplier, v.CurrentStrengthDamage, v.Technician, v.Engineer, v.Pilot, v.AlliedCrew);
		visit(v.SovietCrew, v.ThirdCrew, v.FlameDamage, v.FlameDamage2, v.NukeWarhead, v.NukeProjectile);
		visit(v.NukeDown, v.MutateWarhead, v.MutateExplosionWarhead, v.EMPulseWarhead, v.EMPulseProjectile);
		visit(v.C4Warhead, v.CrushWarhead, v.V3Warhead, v.DMislWarhead, v.V3EliteWarhead, v.DMislEliteWarhead);
		visit(v.CMislWarhead, v.CMislEliteWarhead, v.IvanWarhead, v.IvanDamage, v.IvanTimedDelay);
		visit(v.CanDetonateTimeBomb, v.CanDetonateDeathBomb, v.IvanIconFlickerRate, v.DeathWeapon);
		visit(v.IronCurtainDuration, v.PsychicRevealRadius, v.IonCannonWarhead, v.VeinholeTypeClass);
		visit(v.InfantryBlinkDisguiseTime, v.EnemyInsignia, v.DisguiseBlinkingVisibility);
		if (unsigned(v.DisguiseBlinkingVisibility) > 15) {
			status = save::Error(stream);
			return;
		}
		visit(v.DefaultLargeGreySmokeSystem, v.DefaultSmallGreySmokeSystem);
		visit(v.DefaultSparkSystem, v.DefaultLargeRedSmokeSystem, v.DefaultSmallRedSmokeSystem);
		visit(v.DefaultDebrisSmokeSystem, v.DefaultFireStreamSystem, v.DefaultTestParticleSystem);
		visit(v.DefaultRepairParticleSystem, v.MyEffectivenessCoefficientDefault);
		visit(v.TargetEffectivenessCoefficientDefault, v.TargetSpecialThreatCoefficientDefault);
		visit(v.TargetStrengthCoefficientDefault, v.TargetDistanceCoefficientDefault);
		visit(v.DumbMyEffectivenessCoefficient, v.DumbTargetEffectivenessCoefficient);
		visit(v.DumbTargetSpecialThreatCoefficient, v.DumbTargetStrengthCoefficient);
		visit(v.DumbTargetDistanceCoefficient, v.EnemyHouseThreatBonus, v.TurboBoost, v.AttackInterval);
		visit(v.AttackDelay, v.PowerEmergencyFraction, v.AirstripRatio, v.AirstripLimit, v.HelipadRatio);
		visit(v.HelipadLimit, v.TeslaRatio, v.TeslaLimit, v.AARatio, v.AALimit, v.DefenseRatio, v.DefenseLimit);
		visit(v.WarRatio, v.WarLimit, v.BarracksRatio, v.BarracksLimit, v.RefineryLimit, v.RefineryRatio);
		visit(v.BaseSizeAdd, v.PowerSurplus, v.InfantryReserve, v.InfantryBaseMult, v.SoloCrateMoney);
		visit(v.TreeStrength, v.UnitCrateType, v.PatrolTime, v.DissolveUnfilledTeamDelay);
		visit(v.AIAlternateProductionCreditCutoff, v.AIUseTurbineUpgradeChance, v.CloakDelay, v.GameSpeedBias);
		visit(v.NervousBias, v.ExplosionSpread, v.SupressRadius, v.MaxIQ, v.IQSuperWeapons, v.IQProduction);
		visit(v.IQGuardArea, v.IQRepairSell, v.IQCrush, v.IQScatter, v.IQContentScan, v.IQAircraft, v.IQHarvester);
		visit(v.IQSellBack, v.AIBaseSpacing, v.SilverCrate, v.WoodCrate, v.WaterCrate, v.CrateMinimum);
		visit(v.CrateMaximum, v.LZScanRadius, v.FlareAnim, v.MinMoney, v.MPMoney, v.MPMaxMoney, v.MoneyIncrement);
		visit(v.MinUnitCount, v.MPUnitCount, v.MaxUnitCount, v.MPBuildLevel, v.GameSpeed, v.AIDifficultyStruct);
		visit(v.AIPlayers, v.IsMPBridgeDestruction, v.IsMPShadowGrow, v.Shroud, v.IsMPBasesOn, v.IsMPTiberiumGrow);
		visit(v.IsMPCrates, v.IsMPCaptureTheFlag, v.HarvesterTruce, v.MultiEngineer, v.AlliesAllowed, v.ShortGame);
		visit(v.FogOfWar, v.MCVRedeploys, v.SuperWeaponsAllowed, v.BuildOffAlly, v.AllyChangeAllowed);
		visit(v.DropZoneRadius, v.MessageDelay, v.SavourDelay, v.MaxPlayers, v.BaseDefenseDelay);
		visit(v.SuspendPriority, v.SuspendDelay, v.SurvivorFraction, v.AlliedSurvivorDivisor);
		visit(v.SovietSurvivorDivisor, v.ThirdSurvivorDivisor, v.ReloadRate, v.AutocreateTime, v.BuildupTime);
		visit(v.HarvesterLoadRate, v.HarvesterDumpRate, v.AtomDamage, v.Diff, v.GrowthRate, v.ShroudRate);
		visit(v.FogRate, v.IceGrowthRate, v.VeinGrowthRate, v.IceSolidifyDelay, v.AmbientLightChangeRate);
		visit(v.AmbientLightChangeStep, v.CrateTime, v.TimerWarning, v.TiberiumTransmogrify, v.NukeTime);
		visit(v.EMPulseTime, v.IonCannonTime, v.SpeakDelay, v.DamageDelay, v.Gravity, v.LeptonsPerSightIncrease);
		visit(v.Incoming, v.MinDamage, v.MaxDamage, v.RepairStep, v.RepairPercent, v.IRepairStep, v.RepairRate);
		visit(v.URepairRate, v.IRepairRate, v.ConditionGreen, v.ConditionYellow, v.ConditionRed);
		visit(v.RandomAnimateTime, v.CloseEnoughDistance, v.StrayDistance, v.RelaxedStray, v.GuardModeStray);
		visit(v.CrushDistance, v.CrateRadius, v.HomingScatter, v.BallisticScatter, v.RefundPercent);
		visit(v.BridgeStrength, v.BuildSpeedBias, v.C4Delay, v.RepairThreshhold, v.PathDelay, v.BlockagePathDelay);
		visit(v.MovieTime, v.TiberiumShortScan, v.TiberiumLongScan, v.SlaveMinerShortScan, v.SlaveMinerSlaveScan);
		visit(v.SlaveMinerLongScan, v.SlaveMinerScanCorrection, v.SlaveMinerKickFrameDelay, v.LightningDeferment);
		visit(v.LightningDamage, v.LightningStormDuration, v.LightningHitDelay, v.LightningScatterDelay);
		visit(v.LightningCellSpread, v.LightningSeparation, v.LightningPrintText, v.LightningWarhead);
		visit(v.ForceShieldRadius, v.ForceShieldDuration, v.ForceShieldBlackoutDuration);
		visit(v.ForceShieldPlayFadeSoundTime, v.MutateExplosion, v.CollapseChance, v.WeedCapacity);
		visit(v.ExtraUnitLight, v.ExtraInfantryLight, v.ExtraAircraftLight, v.IsComputerParanoid);
		visit(v.IsCurleyShuffle, v.IsBlendedFog, v.IsCompEasyBonus, v.IsFineDifficulty, v.IsExplosiveHarvester);
		visit(v.IsHealthBar, v.IsAllyReveal, v.IsSeparate, v.IsTreeTarget, v.IsNamed, v.IsAutoCrush);
		visit(v.IsSmartDefense, v.IsScatter, v.IsRevealByHeight, v.IsShroudedSubteranneanMovesAllowed);
		visit(v.IsShroudGrow, v.NodAIBuildsWalls, v.AIBuildsWalls, v.UseMinDefenseRule, v.EMPulseSparkles);
		visit(v.EngineerCaptureLevel, v.EngineerCaptureLevel_, v.TalkBubbleTime, v.RadDurationMultiple);
		visit(v.RadApplicationDelay, v.RadLevelMax, v.RadLevelDelay, v.RadLightDelay, v.RadLevelFactor);
		visit(v.RadLightFactor, v.RadTintFactor, v.RadColor, v.RadSiteWarhead, v.ElevationIncrement);
		visit(v.ElevationIncrementBonus, v.ElevationBonusCap, v.AlliedWallTransparency, v.WallPenetratorThreshold);
		visit(v.LocalRadarColor, v.LineTrailColorOverride, v.ChronoBeamColor, v.MagnaBeamColor);
		visit(v.OreTwinkleChance, v.OreTwinkle, v.ColorAdd, v.LaserTargetColor, v.IronCurtainColor);
		visit(v.BerserkColor, v.ForceShieldColor, v.DirectRockingCoefficient, v.FallBackCoefficient);
		visit(v.EnablePowerSurplus, v.PowerSurplusScaleToDrainAmount, v.AIAirTargetingFix);
	}

	void fields(ScenarioClass &v)
	{
		visit(v.Special, v.NextScenarioName, v.AltNextScenarioName, v.Home, v.AltHome, v.UniqueID, v.RandomNumber);
		visit(v.Difficulty, v.CDifficulty, v.ElapsedTimer, v.PauseTimer, v.HoldCount, v.IsGamePaused, v.Waypoint);
		visit(v.StartX, v.StartY, v.Width, v.Height, v.NumberStartingPoints, v.StartingPoints, v.HouseIndices);
		visit(v.HouseHomeCells, v.TeamsPresent, v.NumCoopHumanStartSpots, v.MissionTimer, v.MissionTimerText);
		visit(v.ShroudTimer, v.FogTimer, v.IceGrowthTimer, v.VeinGrowthTimer, v.AmbientChangeTimer, v.Scenario);
		visit(v.Theater, v.ScenarioName, v.Description, v.UIName, v.UINameLoaded, v.IntroMovie, v.BriefMovie);
		visit(v.WinMovie, v.LoseMovie, v.ActionMovie, v.PostScoreMovie, v.PreMapSelectMovie, v.BriefingText);
		visit(v.BriefingCSF, v.TransitTheme, v.PlayerHouse, v.CarryOverPercent, v.CarryOverCap, v.Percent);
		visit(v.GlobalFlags, v.LocalFlags, v.Views, v.BridgeCount, v.IsFreeRadar, v.IsTrainCargo, v.IsTibGrowth);
		visit(v.IsVeinGrowth, v.IsIceGrowth, v.IsBridgeChanged, v.IsGlobalChanged, v.IsAmbientLightChanged);
		visit(v.IsEndOfGame, v.IsInheritTimer, v.IsSkipScore, v.IsOneTimeOnly, v.IsNoMapSel, v.IsTruckCrate);
		visit(v.IsMoneyTiberium, v.IsTiberiumDeathToVisceroid, v.IsIgnoreGlobalAITriggers, v.PlayerSideIndex);
		visit(v.IsMultiplayerOnly, v.IsRandom, v.IsCrateBeenPickedUp, v.FadeTimer, v.Campaign);
		visit(v.StartingDropships, v.AmbientLight, v.CurrentAmbientLight, v.DesiredAmbientLight, v.NormalLighting);
		visit(v.IonAmbientLight, v.IonLighting, v.NukeAmbient, v.NukeLighting, v.NukeAmbientChangeRate);
		visit(v.DominatorAmbient, v.DominatorLighting, v.DominatorAmbientChangeRate, v.IsReadingScenario);
		visit(v.InitTime, v.Stage, v.IsInputLocked, v.ParTimeEasy, v.ParTimeMedium, v.ParTimeDifficult);
		visit(v.UnderParTitle, v.UnderParMessage, v.OverParTitle, v.OverParMessage, v.LSLoadMessage, v.LSBrief);
		visit(v.LS640BriefLocX, v.LS640BriefLocY, v.LS800BriefLocX, v.LS800BriefLocY, v.LS640BkgdName);
		visit(v.LS800BkgdName, v.LS800BkgdPal);
	}

	void fields(ScenarioClass::LightingStruct &v)
	{
		visit(v.RedTint, v.GreenTint, v.BlueTint, v.GroundLight, v.LevelLight);
	}

	void fields(ScenarioClass::ScenarioFlagType &v)
	{
		visit(v.VariableName, v.Value);
	}

	void fields(ScoutStruct &v)
	{
		visit(v.House, v.IsScouted);
	}

	void fields(ScriptClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Class, v.Unused1, v.CurrentLineNumber);
	}

	void fields(ScriptTypeClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.HeapID, v.Scope, v.MissionCount);
		if (FAILED(status)) return;
		if (unsigned(v.MissionCount) > ARRAY_SIZE(v.MissionList)) {
			status = save::Error(stream);
			return;
		}
		field(v.MissionList);
	}

	void fields(ScrollClass &v)
	{
		field(static_cast<TabClass &>(v));
		visit(v.Inertia, v.IsCoastScrollAllowed, v.RightPressPoint, v.IsDragOperation, v.IsEdgeScrollAllowed);
		field(v.IsMouseDown);
	}

	void fields(ShipLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.CurrentRamp, v.PreviousRamp, v.RampTimer, v.DestinationCoord, v.HeadToCoord, v.SpeedAccum);
		visit(v.TargetSpeed, v.TrackNumber, v.TrackIndex, v.IsOnShortTrack, v.IsTurretLockedDown, v.IsRotating);
		visit(v.IsDriving, v.IsRocking, v.IsLocomotorUnlocked);
	}

	void fields(SideClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
	}

	void fields(SidebarClass &v)
	{
		field(static_cast<PowerClass &>(v));
		visit(v.Column, v.ShutterFrame, v.ShutterStep, v.ActiveTabIndex, v.RedrawUntilFrame, v.IsCameoText);
		visit(v.IsSidebarActive, v.IsToRedraw, v.IsForceCompleteRedraw, v.IsToRedrawCredits, v.DiplomacyKills);
		visit(v.DiplomacyOwned, v.DiplomacyCredits, v.DiplomacyRung, v.DiplomacyPoints, v.DiplomacyWins);
		visit(v.DiplomacyLosses, v.DiplomacyDisconnects, v.DiplomacyWinStreak, v.IsLadderUpdated);
		visit(v.DiplomacyNumHouses, v.IsDemolishActive, v.IsRepairActive);
		if (v.ActiveTabIndex < 0 || v.ActiveTabIndex >= ARRAY_SIZE(v.Column) ||
			v.DiplomacyNumHouses < 0 || v.DiplomacyNumHouses > ARRAY_SIZE(v.DiplomacyHouses)) {
			status = save::Error(stream);
			return;
		}
		for (int i = 0; i < v.DiplomacyNumHouses; ++i) field(v.DiplomacyHouses[i]);
		if (reading) {
			for (int i = v.DiplomacyNumHouses; i < ARRAY_SIZE(v.DiplomacyHouses); ++i)
				v.DiplomacyHouses[i] = nullptr;
		}
	}

	void fields(SidebarClass::StripClass &v)
	{
		field(static_cast<StageClass &>(v));
		visit(v.AllowedToDraw, v.X, v.Y, v.ObjectRect, v.ID, v.IsToRedraw, v.IsBuilding, v.IsScrollingDown);
		visit(v.IsScrolling, v.Flasher, v.TopIndex, v.Scroller, v.Slid, v.LastSlid, v.BuildableCount);
		// A saved strip may be restored at a different resolution. Validate
		// the tab and row against storage capacity, not the current viewport.
		if (v.ID < 0 || v.ID >= SidebarClass::STRIPS ||
			v.TopIndex < 0 || v.TopIndex >= ARRAY_SIZE(v.Buildables) ||
			v.BuildableCount < 0 || v.BuildableCount > ARRAY_SIZE(v.Buildables)) {
			status = save::Error(stream);
			return;
		}
		for (int i = 0; i < v.BuildableCount; ++i) field(v.Buildables[i]);
		if (reading) {
			for (int i = v.BuildableCount; i < ARRAY_SIZE(v.Buildables); ++i)
				v.Buildables[i].Factory = nullptr;
		}
	}

	void fields(SidebarClass::StripClass::BuildType &v)
	{
		visit(v.BuildableID, v.BuildableType, v.IsAlt, v.Factory, v.ProductionState, v.Progress, v.FlashEndFrame);
	}

	void fields(SlaveManagerClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Owner, v.SlaveType, v.SlaveCount, v.RegenRate, v.ReloadRate, v.RespawnTimer, v.State);
		field(v.LastScanFrame);
	}

	void fields(SlaveManagerClass::SlaveControl &v)
	{
		visit(v.Slave, v.State, v.RespawnTimer);
	}

	void fields(SmudgeTypeClass &v)
	{
		field(static_cast<ObjectTypeClass &>(v));
		visit(v.HeapID, v.Width, v.Height, v.IsCrater, v.IsScorch);
	}

	void fields(SpawnManagerClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Owner, v.SpawnType, v.SpawnCount, v.RegenRate, v.ReloadRate, v.UpdateTimer, v.SpawnTimer);
		visit(v.Target, v.NewTarget, v.Status);
	}

	void fields(SpawnManagerClass::SpawnControl &v)
	{
		visit(v.Unit, v.Status, v.SpawnTimer, v.IsSpawnMissile);
	}

	void fields(SpecialClass &v)
	{
		bit(v.IsShadowGrow);
		bit(v.IsSpeedBuild);
		bit(v.IsFromInstall);
		bit(v.IsEscapeMovies);
		bit(v.IsCaptureTheFlag);
		bit(v.IsInert);
		bit(v.IsTGrowth);
		bit(v.IsTSpread);
		bit(v.IsMCVDeploy);
		bit(v.IsInitialVeteran);
		bit(v.IsAllianceFixed);
		bit(v.IsHarvesterImmune);
		bit(v.IsFogOfWar);
		bit(v.Bit2_16);
		bit(v.IsTExplode);
		bit(v.IsDestroyBridges);
		bit(v.IsTiberiumMeteorites);
		bit(v.IsIonStorms);
		bit(v.IsVisceroid);
	}

	void fields(StageClass &v)
	{
		visit(v.Stage, v.HasChanged, v.Timer, v.Rate, v.Step);
	}

	void fields(StorageClass &v)
	{
		field(v.Values);
	}

	void fields(SuperClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.CustomChargeTime, v.Class, v.House, v.Control, v.BlinkState);
		reserved<7>();
		visit(v.BlinkTimer, v.SpecialSoundDuration, v.SpecialSoundLocation, v.NeedsBuilding);
		reserved<1>();
		field(v.ChronoMapCoords);
		reserved<2>();
		value(v.Animation); // Load checks its presence before it queues the fixup.
		visit(v.AnimationGotInvalid, v.IsPresent, v.IsOneTime, v.IsReady, v.IsSuspended);
		reserved<3>();
		visit(v.ReadyFrame, v.OldStage, v.ChargeDrainState);
	}

	void fields(SuperWeaponTypeClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.HeapID, v.Weapon, v.VoxRecharge, v.VoxCharging, v.VoxImpatient, v.VoxSuspend, v.RechargeTime);
		visit(v.Type, v.Action, v.SpecialSound, v.StartSound, v.AuxBuilding, v.SidebarImage, v.UseChargeDrain);
		visit(v.IsPowered, v.DisableableFromShell, v.FlashSidebarTabFrames, v.AIDefendAgainst, v.PreClick);
		visit(v.PostClick, v.PreDependent, v.ShowTimer, v.IsManualControl, v.Range, v.LineMultiplier);
	}

	void fields(TActionClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.HeapID, v.Next, v.Action, v.Team, v.TriggerRect, v.EffectLocation, v.Value2, v.Tag, v.Trigger);
		visit(v.TechnoID, v.Text, v.Data.Value);
	}

	void fields(TEventClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.HeapID, v.Next, v.Event, v.Team, v.Data.Value, v.String, v.EventHouse);
	}

	void fields(TabClass &v)
	{
		field(static_cast<SidebarClass &>(v));
		visit(v.Credits, v.FlasherTimer, v.MoneyFlashTimer, v.ThumbActive, v.IsToRedraw, v.IsCommandBarDrawn);
	}

	void fields(Tactical &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.ScreenText, v.EndGameGraphicsFrame, v.LastAIFrame, v.Flags, v.TacPixelX, v.TacPixelY);
		visit(v.LastTacPixelX, v.LastTacPixelY, v.ZoomFactor, v.MoveFrom, v.MoveTo, v.MoveSpeed, v.MoveFactor);
		visit(v.TacticalCoord, v.LastTacticalCoord, v.DesiredTacticalCoord, v.IsFirstRender, v.IsToRedraw);
		visit(v.UnusedBool, v.VisibleCellRect, v.RubberBandStart, v.RubberBandEnd, v.WaypointAnimCounter);
		visit(v.WaypointAnimTimer, v.CoordToPixelMatrix, v.PixelToCoordMatrix, v.field_E14);
		if (reading) v.CellRedrawCount = v.SelectableCount = 0;
	}

	void fields(Tactical::FlagPair &v)
	{
		visit(v.field_58, v.field_59);
	}

	void fields(TagClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Class, v.Trigger, v.AttachCount, v.CellID, v.IsToDie, v.IsCurrentlySprung);
	}

	void fields(TagTypeClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.HeapID, v.Persistence, v.FirstTrigger);
	}

	void fields(TaskForceClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.Group, v.ClassCount, v.Scope);
		if (FAILED(status)) return;
		if (unsigned(v.ClassCount) > ARRAY_SIZE(v.Members)) {
			status = save::Error(stream);
			return;
		}
		for (int i = 0; i < ARRAY_SIZE(v.Members); ++i) {
			if (reading || i < v.ClassCount) {
				field(v.Members[i]);
			} else {
				EnlistedMemberClass unused(0, nullptr);
				field(unused);
			}
		}
	}

	void fields(TeamClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Class, v.Script, v.House, v.HouseToScout, v.Zone, v.ClosestMember, v.MissionTarget, v.Target);
		visit(v.UnusedPtr1, v.Total, v.Risk, v.CreationFrame, v.Member, v.TimeOut, v.SuspendTimer, v.Tag);
		visit(v.IsDeleteTypeWhenDone, v.IsRegrouping, v.NeedsReinforcement, v.IsForcedActive, v.IsHasBeen);
		visit(v.IsFullStrength, v.IsUnderStrength, v.IsReforming, v.IsLagging, v.IsAltered, v.JustAltered);
		visit(v.IsMoving, v.IsNextMission, v.TargetNotAssigned, v.IsLeaveMap, v.Suspended, v.Succeeded);
		field(v.Quantity);
	}

	void fields(TeamMissionClass &v)
	{
		visit(v.Mission, v.Data.Value);
	}

	void fields(TeamTypeClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.HeapID, v.Group, v.VeteranLevel, v.IsLoadable, v.IsFull, v.IsAnnoyance, v.IsGuardSlower);
		visit(v.IsRecruiter, v.IsAutocreate, v.IsPrebuilt, v.IsReinforcable, v.IsWhiner, v.IsAggressive);
		visit(v.IsLooseRecruit, v.IsSuicide, v.IsDroppod, v.IsUseTransportOrigin, v.IsDropship, v.OnTransOnly);
		visit(v.RecruitPriority, v.MaxAllowed, v.Fear, v.MindControlDecision, v.House, v.idxHouse, v.TechLevel);
		visit(v.Tag, v.Origin, v.TransportOrigin, v.Number, v.Script, v.TaskForce, v.Scope, v.TaskForceMZone);
		visit(v.IsReachCheckNeeded, v.HasNavalTransport, v.AvoidThreats, v.IsIonImmune);
		visit(v.TransportsReturnOnUnload, v.AreTeamMembersRecruitable, v.IsBaseDefense, v.OnlyTargetHouseEnemy);
	}

	// Distributed fire consults these lists between scans. A single count keeps
	// each candidate paired with the threat score used by the simulation CRC.
	void targets(DynamicVectorClass<AbstractClass *> &items, DynamicVectorClass<int> *scores = nullptr)
	{
		if (FAILED(status)) return;
		int count = items.Count();
		if (!reading && scores && scores->Count() != count) {
			status = save::Error(stream, STG_E_WRITEFAULT);
			return;
		}
		status = reading ? save::ReadCount(stream, count) : save::WriteCount(stream, count);
		if (FAILED(status)) return;
		if (reading) {
			items.Clear();
			if (scores) scores->Clear();
			if (count && (!items.Resize(count) || (scores && !scores->Resize(count)))) {
				status = save::Error(stream, E_OUTOFMEMORY);
				return;
			}
		}
		for (int i = 0; i < count && SUCCEEDED(status); ++i) {
			if (reading) {
				unsigned id = 0;
				status = save::ReadID(stream, id);
				if (FAILED(status)) return;
				if (!id || !items.Add(nullptr) || (scores && !scores->Add(0))) {
					status = save::Error(stream);
					return;
				}
				status = Swizzler.RequestObject(id, &items[i]);
			} else {
				status = items[i] ? save::WriteID(stream, items[i]) : save::Error(stream, STG_E_WRITEFAULT);
			}
			if (scores) field((*scores)[i]);
		}
	}

	void fields(TechnoClass &v)
	{
		field(static_cast<RadioClass &>(v));
		field(static_cast<FlasherClass &>(v));
		field(static_cast<StageClass &>(v));
		visit(v.Cargo, v.Transporter, v.LastFireBulletFrame, v.CurrentTurretNumber, v.LastTurretNumber);
		visit(v.BehindAnim, v.DeployAnim, v.InAir, v.CurrentWeaponNumber, v.CurrentRanking);
		visit(v.CurrentGattlingStage, v.GattlingValue, v.TurretAnimFrame, v.InitialOwner, v.Veterancy);
		visit(v.ArmorBias, v.FirepowerBias, v.IdleTimer, v.RadarFlashTimer, v.TargetingTimer, v.IronCurtainTimer);
		visit(v.IronTintTimer, v.IronTintStage, v.AirstrikeTimer, v.AirstrikeTintTimer, v.AirstrikeTintStage);
		visit(v.ForceShielded, v.Deactivated, v.DrainTarget, v.DrainingMe, v.DrainAnim, v.Disguised);
		visit(v.DisguiseCreationFrame, v.InfantryBlinkTimer, v.DisguiseBlinkTimer, v.UnlimboingInfantry);
		visit(v.ReloadTimer, v.RadarPos, v.SpiedBy, v.Group, v.ArchivedTarget, v.House, v.Cloak, v.CloakingDevice);
		visit(v.CloakDelay, v.PredatorOffset, v.IsSightRevealed, v.LastSightCoords, v.LastSightRange);
		visit(v.LastSightHeight, v.GapSuperCharged, v.GeneratingGap, v.GapRadius, v.BeingWarpedOut, v.WarpingOut);
		field(v.unknown_bool_272);
		reserved<1>();
		visit(v.TemporalImUsing, v.TemporalTargetingMe, v.IsImmobilized);
		visit(v.TeleportState, v.ChronoLockRemaining, v.ChronoDestCoords, v.Airstrike, v.Berzerk);
		visit(v.BerzerkDurationLeft, v.SprayOffsetIndex, v.Uncrushable, v.DirectRockerLinkedUnit);
		visit(v.LocomotorTarget, v.LocomotorSource, v.TarCom, v.SuspendedTarCom, v.CaptureManager);
		visit(v.MindControlledBy, v.MindControlledByAUnit, v.MindControlRingAnim, v.MindControlledByHouse);
		visit(v.SpawnManager, v.SpawnOwner, v.SlaveManager, v.SlaveOwner, v.OriginallyOwnedByHouse);
		visit(v.BunkerLinkedItem, v.PitchAngle, v.Arm, v.ChargeTurretDelay, v.Ammo, v.PurchasePrice);
		visit(v.ParticleSystems, v.Wave, v.AngleRotatedSideways, v.AngleRotatedForwards);
		visit(v.RockingSidewaysPerFrame, v.RockingForwardsPerFrame, v.EnteredByInfType, v.Storage, v.unknown_34C);
		visit(v.Door, v.BarrelPitch, v.PrimaryFacing, v.SecondaryFacing, v.BurstIndex, v.TargetingLaserTimer);
		visit(v.SoundRandomSeed, v.SinkingYOffset, v.CountedAsOwned, v.IsSinking, v.WasSinkingAlready);
		visit(v.IsNeedingRescue, v.IsUseless, v.IsTickedOff, v.IsCloakable, v.IsLeader, v.IsALoaner);
		visit(v.IsInPlayfield, v.TurretRecoil, v.BarrelRecoil, v.IsTethered, v.IsAlternativeTether);
		visit(v.IsOwnedByPlayer, v.IsDiscoveredByPlayer, v.IsDiscoveredByComputer, v.IsALemon, v.UnusedCooldown);
		visit(v.CanCloakDuringRearm, v.SightIncrease, v.IsTeamRecruitable, v.IsAutocreateRecruitable, v.IsRadarTracked);
		visit(v.IsInTransport, v.IsRocking, v.WasCrashingAlready, v.IsBeingManipulated, v.BeingManipulatedBy);
		visit(v.ChronoWarpedByHouse, v.IsOnPatrol, v.IsMouseHovering, v.ShouldBeReselectOnUnlimbo, v.OldTeam);
		visit(v.CountedAsOwnedSpecial, v.Absorbed, v.IsOnWaypointPatrol, v.RadialFireSegment);
		visit(v.IsTurretRotateSoundPlaying, v.TurretIsRotating, v.IsGattlingSoundPlaying, v.unknown_4BC);
		visit(v.IsUnusedGattlingSoundPlaying, v.unknown_4D8, v.SkipDeployVoice, v.LastTargetScanFrame);
		visit(v.QueueUpToEnter, v.StunDuration, v.ThreatPosed, v.ShouldLoseTargetNow, v.Disguise);
		field(v.DisguisedAsHouse);
		targets(v.CurrentTargets, &v.CurrentTargetThreatValues);
		targets(v.AttackedTargets);
	}

	void fields(TechnoTypeClass &v)
	{
		field(static_cast<ObjectTypeClass &>(v));
		visit(v.WalkRate, v.IdleRate, v.VeteranAbilities, v.EliteAbilities, v.SpecialThreatValue);
		visit(v.MyEffectivenessCoefficient, v.TargetEffectivenessCoefficient, v.TargetSpecialThreatCoefficient);
		visit(v.TargetStrengthCoefficient, v.TargetDistanceCoefficient, v.ThreatAvoidanceCoefficient);
		visit(v.SlowdownDistance, v.DeaccelerationFactor, v.AccelerationFactor, v.CloakingSpeed, v.Locomotor);
		visit(v.VoxelCenterY, v.VoxelCenterX, v.Weight, v.PhysicalSize, v.Size, v.SizeLimit, v.HoverAttack);
		visit(v.VHPScan, v.InitialMission, v.RollAngle, v.PitchSpeed, v.PitchAngle, v.BuildLimit, v.Category);
		visit(v.Unused2, v.DeployTime, v.FireAngle, v.PipScale, v.PipsDrawForAll, v.LeptonMindControlOffset);
		visit(v.PixelSelectionBracketDelta, v.PipWrap, v.DeploysInto, v.UndeploysInto, v.PowersUnit);
		visit(v.PoweredUnit, v.AuxSound1, v.AuxSound2, v.CreateSound, v.DamageSound, v.ImpactWaterSound);
		visit(v.ImpactLandSound, v.CrashingSound, v.SinkingSound, v.VoiceFalling, v.VoiceCrashing, v.VoiceSinking);
		visit(v.VoiceEnter, v.VoiceCapture, v.TurretRotateSound, v.EnterTransportSound, v.LeaveTransportSound);
		visit(v.DeploySound, v.UndeploySound, v.ChronoInSound, v.ChronoOutSound, v.VoiceHarvest);
		visit(v.VoicePrimaryWeaponAttack, v.VoicePrimaryEliteWeaponAttack, v.VoiceSecondaryWeaponAttack);
		visit(v.VoiceSecondaryEliteWeaponAttack, v.VoiceDeploy, v.VoiceUndeploy, v.EnterGrinderSound);
		visit(v.LeaveGrinderSound, v.EnterBioReactorSound, v.LeaveBioReactorSound, v.ActivateSound);
		visit(v.DeactivateSound, v.MindClearedSound, v.MZone, v.ThreatRange, v.MaxDebris, v.MinDebris);
		visit(v.MaxPassengers, v.OpenTopped, v.SightRange, v.ResourceGatherer, v.ResourceDestination);
		visit(v.RevealToAll, v.Drainable, v.SensorsSight, v.DetectDisguiseRange, v.BombSight, v.LeadershipRating);
		visit(v.NavalTargeting, v.LandTargeting, v.BuildTimeMultiplier, v.MindControlRingOffset, v.Cost);
		visit(v.Soylent, v.FlightLevel, v.AirstrikeTeam, v.EliteAirstrikeTeam, v.AirstrikeTeamType);
		visit(v.EliteAirstrikeTeamType, v.AirstrikeRechargeTime, v.EliteAirstrikeRechargeTime, v.Level, v.Risk);
		visit(v.Reward, v.MaxSpeed, v.Speed, v.InitialAmmo, v.MaxAmmo, v.IFVMode, v.AirRangeBonus);
		visit(v.BerserkFriendly, v.SprayAttack, v.Pushy, v.Natural, v.Unnatural, v.CloseRange, v.Reload);
		visit(v.EmptyReload, v.ReloadIncrement, v.RadialFireSegments, v.DeployFireWeapon, v.DeployFire);
		visit(v.DeployToLand, v.MobileFire, v.OpportunityFire, v.DistributedFire, v.DamageReducesReadiness);
		visit(v.ReadinessReductionMultiplier, v.UnloadingClass, v.DeployingAnim, v.AttackFriendlies);
		visit(v.AttackCursorOnFriendlies, v.UndeployDelay, v.PreventAttackMove, v.Ownable, v.AIBasePlanningSide);
		visit(v.StupidHunt, v.IsAllowedToStartInMultiplayer, v.CameoFilename);
		visit(v.AltCameoFilename, v.Rotation, v.ROT, v.TurretOffset, v.CanBeHidden, v.Points);
		visit(v.NaturalParticleSystem, v.NaturalParticleLocation, v.RefinerySmokeParticleSystem);
		visit(v.DamageSmokeOffset, v.DamSmkOffScrnRel, v.DestroySmokeOffset, v.RefinerySmokeOffsetOne);
		visit(v.RefinerySmokeOffsetTwo, v.RefinerySmokeOffsetThree, v.RefinerySmokeOffsetFour, v.ShadowIndex);
		visit(v.Capacity, v.TurretNotExportedOnGround, v.Gunner, v.HasTurretTooltips, v.TurretCount);
		visit(v.WeaponCount, v.IsChargeTurret, v.TurretWeapon, v.AlternativeFLH, v.Weapons, v.ClearAllWeapons);
		visit(v.EliteWeapons, v.IsTypeImmune, v.IsMoveToShroud, v.IsTrainable, v.IsDamageSparks, v.IsTargetLaser);
		visit(v.IsImmuneToVeins, v.IsTiberiumHeal, v.IsCloakStop, v.IsTrain, v.IsDropship, v.IsToProtect);
		visit(v.IsDisableable, v.IsUnbuildable, v.IsDoubleOwned, v.IsInvisible, v.IsRadarVisible, v.IsLeader);
		visit(v.IsScanner, v.IsNominal, v.DontScore, v.DamageSelf, v.IsTurretEquipped, v.TurretRecoil);
		visit(v.TurretAnimData, v.BarrelAnimData, v.IsRepairable, v.IsCrew, v.Naval, v.IsRemappable);
		visit(v.IsCloakable, v.GapGenerator, v.GapRadiusInCells, v.SuperGapRadiusInCells, v.Teleporter);
		visit(v.IsGattling, v.WeaponStages, v.WeaponStage, v.EliteStage, v.RateUp, v.RateDown, v.IsSelfHealing);
		visit(v.IsExploding, v.DeathWeapon, v.DeathWeaponDamageModifier, v.IsNoAutoFire, v.TurretSpins);
		visit(v.TiltCrashJumpjet, v.Normalized, v.IsManualReload, v.IsVisibleLoad, v.IsLightningRod);
		visit(v.IsHunterSeeker, v.IsCrusher, v.OmniCrusher, v.OmniCrushResistant, v.IsTiltsWhenCrushes);
		visit(v.IsSubterranean, v.IsAutoCrush, v.Bunkerable, v.CanDisguise, v.PermaDisguise, v.DetectDisguise);
		visit(v.DisguiseWhenStill, v.CanApproachTarget, v.CanRecalcApproachTarget, v.ImmuneToPsionics);
		visit(v.ImmuneToPsionicWeapons, v.ImmuneToRadiation, v.Parasiteable, v.DefaultToGuardArea, v.Warpable);
		visit(v.ImmuneToPoison, v.ReselectIfLimboed, v.RejoinTeamIfLimboed, v.Slaved, v.Enslaves, v.SlavesNumber);
		visit(v.SlaveRegenRate, v.SlaveReloadRate, v.OpenTransportWeapon, v.Spawned, v.Spawns, v.SpawnsNumber);
		visit(v.SpawnRegenRate, v.SpawnReloadRate, v.MissileSpawn, v.Underwater, v.BalloonHover);
		visit(v.SuppressionThreshold, v.JumpjetTurnRate, v.JumpjetSpeed, v.JumpjetClimb, v.JumpjetCrash);
		visit(v.JumpjetHeight, v.JumpjetAccel, v.JumpjetWobbles, v.JumpjetNoWobbles, v.JumpjetDeviation);
		visit(v.JumpJet, v.Crashable, v.ConsideredAircraft, v.Organic, v.NoShadow, v.CanPassiveAquire);
		visit(v.CanRetaliate, v.RequiresStolenThirdTech, v.RequiresStolenSovietTech, v.RequiresStolenAlliedTech);
		visit(v.RequiredHouses, v.ForbiddenHouses, v.SecretHouses, v.UseBuffer, v.SecondSpawnOffset);
		visit(v.IsSelectableCombatant, v.IsAccelerates, v.DisableVoxelCache, v.DisableShadowCache, v.ZFudgeCliff);
		visit(v.ZFudgeColumn, v.ZFudgeTunnel, v.ZFudgeBridge, v.PaletteFile);
	}

	void fields(TeleportLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.DestinationCoord, v.LastCoords, v.IsMoving, v.Unknown35, v.Unknown36, v.State, v.Timer);
	}

	void fields(TemporalClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Owner, v.Target, v.LifeTimer, v.Unused_38, v.SourceSW, v.NextTemporal, v.PrevTemporal);
		visit(v.WarpRemaining, v.WarpPerStep);
	}

	void fields(TerrainClass &v)
	{
		field(static_cast<ObjectClass &>(v));
		field(static_cast<StageClass &>(v));
		visit(v.Class, v.IsOnFire, v.IsCrumbling, v.Unused1, v.Unused2, v.RenderPixelPos);
	}

	void fields(TerrainTypeClass &v)
	{
		field(static_cast<ObjectTypeClass &>(v));
		visit(v.HeapID, v.Foundation, v.RadarColor, v.AnimationRate, v.AnimationProbability);
		visit(v.TemperateOccupationBits, v.SnowOccupationBits, v.IsWaterBased, v.IsTiberiumSpawn, v.IsFlammable);
		visit(v.IsAnimated, v.IsVeinhole);
	}

	void fields(TiberiumClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.HeapID, v.SpreadDelay, v.SpreadPercentage, v.GrowthDelay, v.GrowthPercentage, v.CreditValue);
		visit(v.Power, v.Color, v.Overlay, v.FrameCount, v.Variety, v.RampVariety, v.SpreadCount, v.SpreadTimer);
		visit(v.GrowthCount, v.GrowthTimer);
	}

	void fields(TintStruct &v)
	{
		visit(v.Red, v.Green, v.Blue);
	}

	void fields(TriggerClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Class, v.LinkedTo, v.House, v.IsToDelete, v.Timer, v.IsTripped, v.IsActive);
	}

	void fields(TriggerTypeClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.HeapID, v.IsEnabledOnEasy, v.IsEnabledOnMedium, v.IsEnabledOnHard, v._IsEnabled, v.IsToInherit);
		visit(v.House, v.LinkedTo, v.FirstEvent, v.FirstAction);
	}

	void fields(TubeClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		visit(v.Enter, v.Exit, v.EnterDir, v.Dirs, v.Count);
	}

	void fields(TunnelLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.State, v.DestinationCoord, v.DigTimer, v.IsUnderground);
	}

	void fields(TurretAnimControl &v)
	{
		field(static_cast<TurretControl &>(v));
		field(v.UnknownBool);
	}

	void fields(TurretControl &v)
	{
		visit(v.Travel, v.CompressFrames, v.RecoverFrames, v.HoldFrames);
	}

	void fields(UnitClass &v)
	{
		field(static_cast<FootClass &>(v));
		visit(v.FiringSyncDelay, v.Class, v.FollowingMe, v.Flagged, v.IsFollowing, v.IsDumping, v.IsHarvesting);
		visit(v.TerrainPalette, v.VisceroidFacing, v.DeathCounter, v.Deployed, v.Deploying, v.Undeploying);
		visit(v.DeployFireReadyFrame, v.NonPassengerCount, v.ToolTipText);
	}

	void fields(UnitTrackerClass &v)
	{
		visit(v.UnitTotals, v.UnitCount, v.InNetworkFormat);
	}

	void fields(UnitTypeClass &v)
	{
		field(static_cast<TechnoTypeClass &>(v));
		visit(v.HeapID, v.MovementRestrictedTo, v.HalfDamageSmokeLocation, v.Passive, v.CrateGoodie, v.Harvester);
		visit(v.Weeder, v.IsFireAnim, v.IsLockTurret, v.DeployToFire, v.DeployFireWeaponConfigured, v.IsSimpleDeployer, v.IsTilter);
		visit(v.UseTurretShadow, v.TooBigToFitUnderBridge, v.CanBeach, v.SmallVisceroid, v.LargeVisceroid);
		visit(v.CarriesCrate, v.NonVehicle, v.StandingFrames, v.DeathFrames, v.DeathFrameRate, v.StartStandFrame);
		visit(v.StartWalkFrame, v.StartFiringFrame, v.StartDeathFrame, v.MaxDeathCounter, v.Facings);
		visit(v.FiringSyncFrame, v.BurstDelay, v.WalkFrames, v.FiringFrames, v.AltImageFile);
	}

	void fields(UnitTypeClass::AltName &v)
	{
		field(v.Buffer);
	}

	void fields(UnusedField &v)
	{
		field(v.Value);
	}

	void fields(Vector3 &v)
	{
		visit(v.X, v.Y, v.Z);
	}

	void fields(Vector4 &v)
	{
		visit(v.X, v.Y, v.Z, v.W);
	}

	void fields(VeinholeLogic &v)
	{
		visit(v.GrowthCount, v.GrowthTimer);
	}

	void fields(VeinholeMonsterClass &v)
	{
		field(static_cast<ObjectClass &>(v));
		visit(v.GrowthLogic, v.CurrentState, v.DesiredState, v.Control, v.LogicTimer, v.CellID, v.ShapeFrame);
		visit(v.IsDead, v.IsToPuffGas, v.VeinCount);
	}

	void fields(VeterancyClass &v)
	{
		field(v.Experience);
	}

	void fields(VoxelAnimClass &v)
	{
		field(static_cast<ObjectClass &>(v));
		field(static_cast<BounceClass &>(v));
		visit(v.Unused1, v.Class, v.AttachedParticleSys, v.House, v.IsToDie, v.IsInvisible, v.ECCounter);
	}

	void fields(VoxelAnimTypeClass &v)
	{
		field(static_cast<ObjectTypeClass &>(v));
		visit(v.IsNormalized, v.IsTranslucent, v.IsSharesSourceData);
		reserved<1>();
		visit(v.VoxelIndex, v.Duration);
		visit(v.Elasticity, v.MinAngularVelocity, v.MaxAngularVelocity, v.MinZVel, v.MaxZVel, v.MaxXYVel);
		field(v.IsMeteor);
		reserved<3>();
		visit(v.Spawns, v.SpawnCount, v.StartSound, v.StopSound, v.BounceAnim);
		visit(v.ExpireAnim, v.TrailerAnim, v.Damage, v.DamageRadius, v.Warhead, v.AttachedSystem, v.IsTiberium);
		reserved<3>();
	}

	void fields(WalkLocomotionClass &v)
	{
		field(static_cast<LocomotionClass &>(v));
		visit(v.DestinationCoord, v.HeadToCoord, v.IsMoving, v.IsProcessingMovement, v.IsReallyMoving);
	}

	void fields(WarheadTypeClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.Deform, v.Modifier, v.ProneDamage, v.DeformThreshhold, v.InfantryDeath, v.SpreadFactor);
		visit(v.CellInset, v.PercentAtMax, v.CausesDelayKill, v.DelayKillFrames, v.DelayKillAtMax);
		visit(v.CombatLightSize, v.Particle, v.IsWallDestroyer, v.WallAbsoluteDestroyer, v.PenetratesBunker);
		visit(v.IsWoodDestroyer, v.IsTiberiumDestroyer, v.IsOrganic, v.IsSparky, v.Sonic, v.IsFire);
		visit(v.IsConventional, v.IsRocker, v.DirectRocker, v.IsBright, v.CLDisableRed, v.CLDisableGreen);
		visit(v.CLDisableBlue, v.IsEMEffect, v.MindControl, v.Poison, v.IvanBomb, v.ElectricAssault, v.Parasite);
		visit(v.Temporal, v.IsLocomotor, v.Locomotor, v.Airstrike, v.Psychedelic, v.BombDisarm, v.Paralyzes);
		visit(v.Culling, v.MakesDisguise, v.NukeMaker, v.Radiation, v.PsychicDamage, v.AffectsAllies, v.Bullets);
		visit(v.IsVeinhole, v.ShakeXlo, v.ShakeXhi, v.ShakeYlo, v.ShakeYhi, v.MaxDebris, v.MinDebris);
	}

	void fields(WaveClass &v)
	{
		field(static_cast<ObjectClass &>(v));
		visit(v.Target, v.Type, v.StartCoord, v.EndCoord, v.WaveStartMiddle, v.WaveEndMiddle, v.WaveEndLeft);
		visit(v.WaveEndRight, v.WaveStartLeft, v.WaveStartRight, v.WaveEndLeftCoord, v.WaveEndRightCoord);
		visit(v.WaveStartLeftCoord, v.WaveStartRightCoord, v.IsWaveActive, v.ShouldEnd, v.field_12E, v.field_12F);
		visit(v.WaveEC, v.WaveCount, v.WaveProgress, v.FadeProgress, v.WaveShape, v.ActiveWave, v.MagPoints);
		visit(v.DrawData, v.DirectionStrides, v.Direction, v.LaserEC, v.Source, v.Facing, v.WaveIntensityTable);
	}

	void fields(WaveClass::ActiveWaveStruct &v)
	{
		visit(v.StartMiddle, v.EndMiddle, v.EndLeft, v.EndRight, v.StartLeft, v.StartRight);
	}

	void fields(WaveClass::MagPointStruct &v)
	{
		visit(v.X, v.Y);
	}

	void fields(WaypointClass &v)
	{
		field(v.Location);
	}

	void fields(WaypointPathClass &v)
	{
		field(static_cast<AbstractClass &>(v));
		field(v.CurrentWaypoint);
	}

	void fields(WeaponDataStruct &v)
	{
		visit(v.Weapon, v.FireFLH, v.BarrelLength, v.BarrelThickness);
	}

	void fields(WeaponTypeClass &v)
	{
		field(static_cast<AbstractTypeClass &>(v));
		visit(v.AmbientDamage, v.Burst, v.Bullet, v.Attack, v.MaxSpeed, v.WarheadPtr, v.ROF, v.Range);
		visit(v.MinimumRange, v.OccupantAnim, v.AssaultAnim, v.OpenToppedAnim, v.AttachedParticleSystem);
		visit(v.LaserInnerColor, v.LaserOuterColor, v.LaserOuterSpread, v.UseFireParticles, v.UseSparkParticles);
		visit(v.OmniFire, v.DistributedWeaponFire, v.IsRailgun, v.IsLobber, v.IsBright, v.IsSonic, v.Spawner);
		visit(v.LimboLaunch, v.DecloakToFire, v.CellRangefinding, v.FireOnce, v.NeverUse, v.RevealOnFire);
		visit(v.TerrainFire, v.SabotageCursor, v.MigAttackCursor, v.DisguiseFireOnly, v.DisguiseFakeBlinkTime);
		visit(v.InfiniteMindControl, v.FireWhileMoving, v.DrainWeapon, v.FireInTransport, v.Suicide);
		visit(v.IsTurboBoosted, v.IsSupressed, v.IsCamera, v.IsElectric, v.IsLaser, v.DiskLaser, v.IsLine);
		visit(v.IsBigLaser, v.IsHouseColor, v.LaserDuration, v.IsIonSensitive, v.AreaFire, v.IsElectricBolt);
		visit(v.DrawBoltAsLaser, v.IsAlternateColor, v.IsRadBeam, v.IsRadEruption, v.RadLevel, v.IsMagBeam);
	}

	void fields(YRWeaponDataStruct &v)
	{
		field(static_cast<WeaponDataStruct &>(v));
		field(v.TurretLocked);
	}

	void fields(ZoneConnectionClass &v)
	{
		visit(v.From, v.To, v.IsPassable, v.Type);
	}

#undef bit
#ifdef RA2_GAME_TESTS
#undef visit
#undef field
#endif
};

namespace save {
namespace {
template<class T> HRESULT transfer(SaveFields &archive, void *object)
{
	archive.field(*static_cast<T *>(object));
	return archive.status;
}

struct ClassEntry {
	unsigned tag;
	const std::type_info &type;
	bool locomotor;
	IPersistStream *(*create)();
	HRESULT (*fields)(SaveFields &, void *);
};

template<class T> ClassEntry entry(unsigned tag)
{
	return {tag, typeid(T), std::is_base_of_v<LocomotionClass, T>,
		[]() -> IPersistStream * { return new T(); }, transfer<T>};
}

// Only these in-process game classes can be constructed from a save.
const ClassEntry registry[] = {
	entry<AITriggerTypeClass>(1),
	entry<AircraftClass>(2),
	entry<AircraftTypeClass>(3),
	entry<AirstrikeClass>(4),
	entry<AlphaShapeClass>(5),
	entry<AnimClass>(6),
	entry<AnimTypeClass>(7),
	entry<BombClass>(8),
	entry<BuildingClass>(9),
	entry<BuildingLightClass>(10),
	entry<BuildingTypeClass>(11),
	entry<BulletClass>(12),
	entry<BulletTypeClass>(13),
	entry<CaptureManagerClass>(14),
	entry<CellClass>(15),
	entry<DiskLaserClass>(16),
	entry<DriveLocomotionClass>(17),
	entry<DropPodLocomotionClass>(18),
	entry<EMPulseClass>(19),
	entry<FactoryClass>(20),
	entry<FlyLocomotionClass>(21),
	entry<FoggedObjectClass>(22),
	entry<HouseClass>(23),
	entry<HouseTypeClass>(24),
	entry<HoverLocomotionClass>(25),
	entry<InfantryClass>(26),
	entry<InfantryTypeClass>(27),
	entry<JumpjetLocomotionClass>(28),
	entry<LightSourceClass>(29),
	entry<MechLocomotionClass>(30),
	entry<NeuronClass>(31),
	entry<OverlayTypeClass>(32),
	entry<ParasiteClass>(33),
	entry<ParticleClass>(34),
	entry<ParticleSystemClass>(35),
	entry<ParticleSystemTypeClass>(36),
	entry<ParticleTypeClass>(37),
	entry<RadSiteClass>(38),
	entry<RocketLocomotionClass>(39),
	entry<ScriptClass>(40),
	entry<ScriptTypeClass>(41),
	entry<ShipLocomotionClass>(42),
	entry<SideClass>(43),
	entry<SlaveManagerClass>(44),
	entry<SmudgeTypeClass>(45),
	entry<SpawnManagerClass>(46),
	entry<SuperClass>(47),
	entry<SuperWeaponTypeClass>(48),
	entry<TActionClass>(49),
	entry<TEventClass>(50),
	entry<Tactical>(51),
	entry<TagClass>(52),
	entry<TagTypeClass>(53),
	entry<TaskForceClass>(54),
	entry<TeamClass>(55),
	entry<TeamTypeClass>(56),
	entry<TeleportLocomotionClass>(57),
	entry<TemporalClass>(58),
	entry<TerrainClass>(59),
	entry<TerrainTypeClass>(60),
	entry<TiberiumClass>(61),
	entry<TriggerClass>(62),
	entry<TriggerTypeClass>(63),
	entry<TubeClass>(64),
	entry<TunnelLocomotionClass>(65),
	entry<UnitClass>(66),
	entry<UnitTypeClass>(67),
	entry<VoxelAnimClass>(68),
	entry<VoxelAnimTypeClass>(69),
	entry<WalkLocomotionClass>(70),
	entry<WarheadTypeClass>(71),
	entry<WaveClass>(72),
	entry<WaypointPathClass>(73),
	entry<WeaponTypeClass>(74),
};
}

HRESULT TransferFields(IStream *stream, const std::type_info &type, void *object, bool reading)
{
	return TransferFields(stream, type, object, reading, false);
}

HRESULT TransferFields(IStream *stream, const std::type_info &type, void *object, bool reading, bool stable)
{
#ifdef RA2_GAME_TESTS
	TraceRecord(type.name(), object);
#endif
	SaveFields archive{stream, reading, true};
	for (const auto &record : registry) {
		if (record.type == type) return record.fields(archive, object);
	}
	// Temporary list entries can move. Their owners bind the final pointer slots.
	archive.stable = stable || type == typeid(ScenarioClass) || type == typeid(RulesClass)
		|| type == typeid(MouseClass) || type == typeid(BaseClass) || type == typeid(VeinholeMonsterClass)
		|| type == typeid(ControlNode);
	if (type == typeid(AngerStruct)) return transfer<AngerStruct>(archive, object);
	if (type == typeid(BaseClass)) return transfer<BaseClass>(archive, object);
	if (type == typeid(BaseNodeClass)) return transfer<BaseNodeClass>(archive, object);
	if (type == typeid(Cell)) return transfer<Cell>(archive, object);
	if (type == typeid(CellNode)) return transfer<CellNode>(archive, object);
	if (type == typeid(CellZoneStruct)) return transfer<CellZoneStruct>(archive, object);
	if (type == typeid(CDTimerClass<FrameTimerClass>)) return transfer<CDTimerClass<FrameTimerClass>>(archive, object);
	if (type == typeid(ControlNode)) return transfer<ControlNode>(archive, object);
	if (type == typeid(Coord)) return transfer<Coord>(archive, object);
	if (type == typeid(DoInfoStruct)) return transfer<DoInfoStruct>(archive, object);
	if (type == typeid(EnvironmentClass)) return transfer<EnvironmentClass>(archive, object);
	if (type == typeid(FoggedObjectClass::DrawRecord)) return transfer<FoggedObjectClass::DrawRecord>(archive, object);
	if (type == typeid(GameOptionsType)) return transfer<GameOptionsType>(archive, object);
	if (type == typeid(GroundType)) return transfer<GroundType>(archive, object);
	if (type == typeid(HouseClass::StartingTechnoStruct)) return transfer<HouseClass::StartingTechnoStruct>(archive, object);
	if (type == typeid(KamikazeControl)) return transfer<KamikazeControl>(archive, object);
	if (type == typeid(MissionControlClass)) return transfer<MissionControlClass>(archive, object);
	if (type == typeid(MouseClass)) return transfer<MouseClass>(archive, object);
	if (type == typeid(Point3D)) return transfer<Point3D>(archive, object);
	if (type == typeid(CoordStruct)) return transfer<CoordStruct>(archive, object);
	if (type == typeid(Point2D)) return transfer<Point2D>(archive, object);
	if (type == typeid(RGBClass)) return transfer<RGBClass>(archive, object);
	if (type == typeid(RadarEventClass)) return transfer<RadarEventClass>(archive, object);
	if (type == typeid(Random2Class)) return transfer<Random2Class>(archive, object);
	if (type == typeid(RulesClass)) return transfer<RulesClass>(archive, object);
	if (type == typeid(ScenarioClass)) return transfer<ScenarioClass>(archive, object);
	if (type == typeid(ScoutStruct)) return transfer<ScoutStruct>(archive, object);
	if (type == typeid(SlaveManagerClass::SlaveControl)) return transfer<SlaveManagerClass::SlaveControl>(archive, object);
	if (type == typeid(SpawnManagerClass::SpawnControl)) return transfer<SpawnManagerClass::SpawnControl>(archive, object);
	if (type == typeid(VeinholeMonsterClass)) return transfer<VeinholeMonsterClass>(archive, object);
	if (type == typeid(WaypointClass)) return transfer<WaypointClass>(archive, object);
	if (type == typeid(ZoneConnectionClass)) return transfer<ZoneConnectionClass>(archive, object);
	return Error(stream, E_INVALIDARG);
}

HRESULT SaveObject(IStream *stream, IPersistStream *object)
{
	if (!stream || !object) return Error(stream, E_POINTER);
	for (const auto &record : registry) {
		if (record.type == typeid(*object)) {
			HRESULT hr = Write(stream, record.tag);
			if (SUCCEEDED(hr)) hr = object->Save(stream, FALSE);
			return FAILED(hr) ? Error(stream, hr) : hr;
		}
	}
	return Error(stream, E_NOINTERFACE);
}

HRESULT LoadObject(IStream *stream, REFIID iid, void **out, const std::type_info *expected)
{
	if (!stream || !out) return Error(stream, E_POINTER);
	*out = nullptr;
	unsigned tag = 0;
	if (FAILED(Read(stream, tag))) return Error(stream);
	for (const auto &record : registry) {
		if (record.tag != tag) continue;
		if (expected && record.type != *expected) return Error(stream);
		if (record.locomotor != (iid == IID_ILocomotion)) return Error(stream);
		IPersistStream *object = record.create();
		if (!object) return Error(stream, E_OUTOFMEMORY);
		object->AddRef();
		HRESULT hr = object->Load(stream);
		if (SUCCEEDED(hr)) hr = object->QueryInterface(iid, out);
		object->Release();
		return FAILED(hr) ? Error(stream, hr) : hr;
	}
	return Error(stream, E_NOINTERFACE);
}
}
