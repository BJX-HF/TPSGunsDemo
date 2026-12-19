#include "ShiftRules.h"

namespace Shift
{
	EFormation FormationFor(int32 Seed,int32 Room,int32 Wave)
	{
		// Keep the first four, the eight after the projectile pick and each boss
		// phase authored. The first test of a build starts immediately after its pick.
		if (Room<0 || Wave<0 || (Room==0 && Wave==0) || IsBossRoom(Room) || Wave>=WavesInRoom(Room))
		{
			return EFormation::Standard;
		}
		// Each three-wave phrase contains all three tests. Every ordering occurs,
		// with no repeated neighbours even across the loop into endless.
		static constexpr uint8 Order[]={0,1,2, 1,2,0, 2,0,1, 2,1,0, 1,0,2, 0,2,1};
		constexpr uint32 BeforeEndless=(CampaignRooms-CampaignRooms/5)*2-1;
		const uint32 Index=Room<CampaignRooms?uint32((Room-Room/5)*2+Wave-1):
			BeforeEndless+uint32(Room-CampaignRooms);
		const uint32 Key=(uint32(Seed)*2654435761u+7919u)>>12;
		const uint32 Slot=(Index+3u*(Key%6u))%UE_ARRAY_COUNT(Order);
		const uint32 Twist=(Key/6u)%3u;
		const uint32 Step=(Key/18u)%2u+1u;
		return EFormation(1u+(Twist+Order[Slot]*Step)%3u);
	}

	void FSimulation::OrderFront(TArray<EKind>& Types) const
	{
		// Pull individuals out of this wave's own roster. Leave all skater
		// trios intact. A requested red bee will be inserted after this step.
		int32 At=0;
		const auto Bring=[&](EKind Type)
		{
			for (int32 I=At;I<Types.Num();++I)
			{
				if (Types[I]!=Type) { continue; }
				// Shift instead of swapping: even a unit after a trio must not split it.
				for (int32 J=I;J>At;--J) { Types[J]=Types[J-1]; }
				Types[At++]=Type;
				return true;
			}
			return false;
		};
		const auto Front=[&]()
		{
			if (!Bring(EKind::Ram) && !Bring(EKind::Crab)) { Bring(EKind::Runner); }
		};
		const auto Ranger=[&]()
		{
			if (!Bring(EKind::Fork) && !Bring(EKind::Bee)) { Bring(EKind::Runner); }
		};
		switch (Formation)
		{
			case EFormation::Column:
				// A moving wedge. Sidestep to put its leader and followers in line.
				Bring(EKind::Runner);
				Bring(EKind::Runner);
				Bring(EKind::Runner);
				break;
			case EFormation::Pincer:
				// Two approaches with support on just one side. Break either arm.
				Bring(EKind::Runner);
				Bring(EKind::Runner);
				Ranger();
				break;
			case EFormation::Escort:
				// A melee lead screens two ranged attackers. A flank opens the back row.
				Front();
				Ranger();
				Ranger();
				break;
			case EFormation::Standard: return;
		}
	}

	bool FSimulation::FindFront(const FVector& Ground,const FVector& Inward,double Sign,FVector (&Out)[3]) const
	{
		if (Pending.Num()<3 || Formation==EFormation::Standard) { return false; }
		// The wedge fits one splash, the pincer is too wide for a direct jump,
		// and the escort links through its centre. Actual geometry matters.
		static constexpr double Offsets[][3][2]={
			{{950,0},{1140,105},{1140,-105}},
			{{590,788},{590,-788},{836,884}},
			{{930,0},{1240,382},{1240,-382}}
		};
		const auto& Shape=Offsets[int32(Formation)-1];
		for (int32 I=0;I<3;++I)
		{
			if (Pending[I]==EKind::Skater || Pending[I]==EKind::Boss) { return false; }
		}
		// Rotate the formation, never the player or the arena. If a corner or
		// carried-over cargo denies every legal approach, fall back to normal entry.
		for (int32 Attempt=0;Attempt<18;++Attempt)
		{
			const int32 Offset=(Attempt+1)/2*(Attempt%2?1:-1);
			const FVector Axis=Inward.RotateAngleAxis(Offset*20.*Sign,FVector::UpVector);
			const FVector Across(-Axis.Y,Axis.X,0.);
			if (Runway(Ground,Across,DangerRadius,43.f)<DangerRadius &&
				Runway(Ground,-Across,DangerRadius,43.f)<DangerRadius) { continue; }
			bool bLegal=true;
			for (int32 I=0;I<3 && bLegal;++I)
			{
				const EKind KindId=Pending[I];
				const FVector Position=Ground+Axis*Shape[I][0]+Across*(Sign*Shape[I][1]);
				const FVector Eye=Position+FVector(0,0,Kind(KindId).Eye.Z);
				if (!EntryClear(KindId,Position,860.f) || !Visible(Input.Hero,Eye)) { bLegal=false; break; }
				for (int32 J=0;J<I;++J)
				{
					const double Pad=Kind(KindId).Radius+Kind(Pending[J]).Radius+65.;
					if (FVector::DistSquared2D(Position,Out[J])<Pad*Pad) { bLegal=false; break; }
				}
				Out[I]=Position;
			}
			if (bLegal) { return true; }
		}
		return false;
	}
}
