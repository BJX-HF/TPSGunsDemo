#include "ShiftShowcaseHands.h"

#if !UE_BUILD_SHIPPING
using namespace Shift;

void FShiftShowcaseHands::Init(int32 Seed,int32 Side,float TurnScale,float BurstScale)
{
	*this=FShiftShowcaseHands();
	Random.Initialize(Seed^0x5371);
	SideBias=Side?Side:(Random.RandRange(0,1)?1:-1);
	Turn=TurnScale;
	Burst=BurstScale;
	PlaceIn=Random.FRandRange(.52f,.87f);
	SearchIn=.48f;
}

FShiftShowcaseHands::FAction FShiftShowcaseHands::Step(const FSimulation& S,float Dt,double HorizontalFov,double Aspect)
{
	FAction Out;
	if (S.State!=EState::Fight)
	{
		Focus=INDEX_NONE;
		bTurning=false;
		Speed=FRotator::ZeroRotator;
		Hold=0;
		return Out;
	}

	const auto& Eye=S.Input;
	const FRotator View=Eye.Ray.Rotation();
	const FVector Shoulder=Eye.Hero+FVector(0,0,33);
	const double Edge=FMath::Tan(FMath::DegreesToRadians(HorizontalFov*.48));
	const bool bClear= S.Visible(Shoulder,Eye.Origin);
	auto Seen=[&](const FParcel& P)
	{
		if (!bClear || !P.Alive() || (P.Act==EAct::Arrive && P.Progress()<.42f)) { return false; }
		const FVector To=P.Center()-Eye.View;
		const FVector Local=View.UnrotateVector(To);
		if (Local.X<=0 || FMath::Abs(Local.Y)>Local.X*Edge || FMath::Abs(Local.Z)*Aspect>Local.X*Edge ||
			S.BetweenHeroAndCamera(P) || !S.ViewVisible(Eye.View,P.Center()) || !S.Visible(Eye.Origin,P.Center())) { return false; }
		// A crowd can mask a distant target as completely as a container.
		const double Depth=To.Size();
		const FVector Ray=To/Depth;
		for (const auto& Other:S.Mobs)
		{
			if (!Other.Alive() || Other.Id==P.Id || S.BetweenHeroAndCamera(Other)) { continue; }
			const FVector D=Other.Center()-Eye.View;
			const double Along=FVector::DotProduct(D,Ray);
			if (Along>0 && Along<Depth && (D-Ray*Along).SizeSquared()<FMath::Square(.9*Kind(Other.Type).Radius)) { return false; }
		}
		return true;
	};
	LookIn-=Dt;
	Commit-=Dt;
	ReadIn-=Dt;
	ShootIn-=Dt;
	PlaceIn-=Dt;
	NextStep-=Dt;
	SearchIn-=Dt;
	const FParcel* Target=S.Mobs.FindByPredicate([&](const FParcel& P){return P.Id==Focus && Seen(P);});
	if (!Target && Focus!=INDEX_NONE)
	{
		Focus=INDEX_NONE;
		LookIn=Random.FRandRange(.06f,.14f);
		SearchIn=Random.FRandRange(.26f,.48f);
		bTurning=false;
	}
	if (LookIn<=0 && (!Target || (Commit<=0 && Hold<=0)))
	{
		LookIn=Random.FRandRange(.11f,.18f);
		double Best=DBL_MAX;
		for (const auto& P:S.Mobs)
		{
			if (!Seen(P)) { continue; }
			const double Distance=FVector::Dist2D(P.Pos,Eye.Hero);
			const double Angle=FMath::Abs(((P.Center()-Eye.View).Rotation()-View).GetNormalized().Yaw);
			const double Threat=P.IsCharger() && P.Act==EAct::Tell && Distance<640.?420.:0.;
			const double Score=Distance+Angle*20.-Threat-(P.Id==Focus?360.:0.);
			if (Score<Best) { Best=Score; Target=&P; }
		}
		if (Target && Target->Id!=Focus)
		{
			Focus=Target->Id;
			bTurning=false;
			Commit=Random.FRandRange(.65f,1.14f);
			ReadIn=Random.FRandRange(.13f,.24f);
			ShootIn=FMath::Max(ShootIn,ReadIn+Random.FRandRange(.08f,.16f));
			// Pick an area on the silhouette, never the weak point transform.
			Offset=FVector2D(Random.FRandRange(-.43f,.43f),Random.FRandRange(-.2f,.50f));
		}
	}
	if (Target && ReadIn<=0)
	{
		Out.FocusId=Focus;
		// Short sample-and-correct movements leave a little lag on moving enemies.
		if (NextStep<=0 || !bTurning)
		{
			const FVector Aim=Target->Center()+View.RotateVector(FVector(0,Offset.X,Offset.Y))*Kind(Target->Type).Radius;
			Desired=(Aim-Eye.View).Rotation();
			NextStep=Random.FRandRange(.075f,.125f);
			bTurning=true;
		}
	}
	else if (!Target && SearchIn<=0)
	{
		// Look into the next lane, then pause. No query of off-screen opponents.
		Desired=FRotator(-4.,View.Yaw+SideBias*Random.FRandRange(38.f,68.f),0.);
		SearchIn=Random.FRandRange(.49f,.83f);
		bTurning=true;
	}

	const FRotator Error=bTurning?(Desired-View).GetNormalized():FRotator::ZeroRotator;
	auto Axis=[&](double Delta,double& Rate,double Limit)
	{
		const double Demand=FMath::Abs(Delta)<.32?0.:FMath::Clamp(Delta*10.,-Limit,Limit)*Turn;
		const double Acceleration=Limit*8.5*Turn*Dt;
		Rate+=FMath::Clamp(Demand-Rate,-Acceleration,Acceleration);
		return Rate*Dt;
	};
	Out.Turn.Yaw=Axis(Error.Yaw,Speed.Yaw,175.);
	Out.Turn.Pitch=Axis(Error.Pitch,Speed.Pitch,96.);

	const int32 Fired=S.Stats.Fired[int32(S.Current)];
	const bool bFalcon=S.Current==ETool::Falcon;
	const bool bTide=S.Current==ETool::Tide;
	const bool bReady=S.Refill<=0 && S.Count()>0;
	if (Hold>0)
	{
		Hold-=Dt;
		if (!Target || !bReady || Fired>=StopAt || Hold<=0)
		{
			Hold=0;
			ShootIn=Random.FRandRange(.13f,.29f);
		}
	}
	if (Hold<=0 && PlaceIn<=0 && S.Turrets.Num()<S.TurretCount() && S.DeployWait()<=0)
	{
		Out.bDeploy=true;
		PlaceIn=Random.FRandRange(1.28f,2.05f);
		ShootIn=FMath::Max(ShootIn,.13f);
	}
	else if (Hold<=0 && bReady && !S.Full() && S.LastFire>.38f &&
		((!Target && S.Count()*3<=S.Capacity()*2) || S.Count()*5<=S.Capacity()))
	{
		Out.bReload=true;
	}
	else if (Hold<=0 && Target && bReady && ShootIn<=0 && S.Wait<=Dt && ReadIn<=0)
	{
		const FVector To=Target->Center()-Eye.View;
		const double Distance=To.Size();
		const double Opening=Kind(Target->Type).Radius+(bTide?85.:(bFalcon?6.:30.));
		const double Tolerance=FMath::Clamp(FMath::RadiansToDegrees(Opening/Distance),1.35,bTide?10.:6.);
		const bool InRange=!bTide || FVector::Dist2D(Target->Pos,Eye.Hero)<SweepRange+VortexBaseRadius*S.ProjectileScale();
		if (InRange && FVector::DotProduct(To/Distance,Eye.Ray)>FMath::Cos(FMath::DegreesToRadians(Tolerance)))
		{
			const int32 Shots=bFalcon?FMath::RoundToInt(Random.FRandRange(3.f,6.f)*Burst):1;
			StopAt=Fired+Shots;
			Hold=(Shots-1)*S.Interval()+Random.FRandRange(.08f,.14f);
		}
	}
	Out.bFire=Hold>0;
	return Out;
}
#endif
