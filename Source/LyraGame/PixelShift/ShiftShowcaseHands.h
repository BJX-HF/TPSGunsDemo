#pragma once

#include "ShiftRules.h"

#if !UE_BUILD_SHIPPING
// Takes only observations from the previous frame. No access to the pawn, clock,
// combat RNG or the list of enemies still waiting to enter the scene.
struct FShiftShowcaseHands
{
	struct FAction
	{
		int32 FocusId=INDEX_NONE;
		FRotator Turn=FRotator::ZeroRotator;
		bool bFire=false, bReload=false, bDeploy=false;
	};

	void Init(int32 Seed,int32 Side,float TurnScale,float BurstScale);
	FAction Step(const Shift::FSimulation& S,float Dt,double HorizontalFov,double Aspect);

private:
	FRandomStream Random;
	float Turn=1, Burst=1;
	int32 Focus=INDEX_NONE, SideBias=1;
	float LookIn=0, Commit=0, ReadIn=0, ShootIn=0, NextStep=0, PlaceIn=0;
	float Hold=0, SearchIn=0;
	int32 StopAt=0;
	FRotator Desired=FRotator::ZeroRotator, Speed=FRotator::ZeroRotator;
	FVector2D Offset=FVector2D::ZeroVector;
	bool bTurning=false;
};
#endif
