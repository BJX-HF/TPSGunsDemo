#include "ShiftRules.h"

namespace Shift
{
	void FSimulation::SupportShot(FParcel& Target,EPerkSource Source,const FVector& Origin,int32 EffectId,float Amount)
	{
		const FVector Contact=Target.Center();
		const int32 Struck[]={Target.Id};
		PerkHit(Target,Amount,Source,Origin,EffectId);
		FinishLinks(Origin,Contact,Current,Source,EffectId,Amount,Struck,nullptr);
	}

	void FSimulation::FinishLinks(const FVector& Origin,const FVector& Contact,ETool Device,EPerkSource Source,
		int32 EffectId,float Amount,TConstArrayView<int32> Struck,const FFlight* Arc)
	{
		// Ordinary hits, additional rays and area contacts share one victim set
		// for this cast only. Nothing is kept on the enemy after the hit.
		const bool bSplit=Has(EPerk::SplitShot);
		const bool bHeavy=Has(EPerk::HeavyShot);
		const bool bFirst=!Arc || (!Arc->Pierced() && Arc->VortexContacts.Num()<=1);
		if (bFirst && Has(EPerk::SeekingShot)) { InterceptBolt(Origin,Device,Source,EffectId); }
		const int32 Jumps=Arc?0:Rank(EPerk::SummonBounce);
		if ((!bSplit && !bHeavy && !Jumps) || (Arc && Struck.Num()<2)) { return; }
		TArray<int32,TInlineAllocator<16>> Linked;
		const float Extra=Amount*SplitDamageScale;
		const auto Apply=[&](FParcel& Victim,const FVector& Start,ELink Link)
		{
			if (!Arc)
			{
				if (Jumps) { Linked.Add(Victim.Id); }
				PerkHit(Victim,Extra,Source,Start,EffectId,Link);
				return;
			}
			++Stats.ArcHits;
			Stats.ArcDamage+=AppliedDamage(Victim,Extra);
			Impact(Victim,Extra,EPulse::Burst,Victim.Center(),Device,Arc,&Start,false,Source,EffectId,Link);
		};
		const double AreaSq=FMath::Square(double(SplashReach));
		FParcel* Branch=nullptr;
		if (bSplit)
		{
			// Prefer an enemy outside the splash. If there is no such target, a
			// single contact still cannot deal both fork and splash damage.
			const double Range=Arc?ArcRange:Source==EPerkSource::Drone?DroneRange:TurretRange;
			const double ReachSq=FMath::Square(Range);
			double Best=DBL_MAX;
			for (FParcel& P:Mobs)
			{
				if (!P.Alive() || Struck.Contains(P.Id)) { continue; }
				const FVector At=P.Center();
				const double D=FVector::DistSquared(Origin,At);
				if (D>ReachSq || (Source==EPerkSource::Drone && !Visible(Input.Hero,At)) || !Visible(Origin,At)) { continue; }
				const bool bInside=bHeavy && FVector::DistSquared(Contact,At)<=AreaSq && Visible(Contact,At);
				const double Cost=D+(bInside?ReachSq+1.:0.);
				if (Cost>Best || (Cost==Best && Branch && Branch->Id<P.Id)) { continue; }
				Branch=&P;
				Best=Cost;
			}
			if (Branch) { Apply(*Branch,Origin,ELink::Fork); }
		}
		if (bHeavy)
		{
			for (FParcel& P:Mobs)
			{
				if (!P.Alive() || &P==Branch || Struck.Contains(P.Id)) { continue; }
				const FVector At=P.Center();
				if (FVector::DistSquared(Contact,At)>AreaSq || !Visible(Contact,At)) { continue; }
				Apply(P,Contact,ELink::Splash);
			}
		}

		// Keep the original fork and splash targets. Each remaining hop starts
		// at the previous contact, even when that victim died on impact.
		FVector From=Contact;
		float JumpDamage=Amount;
		for (int32 Jump=0;Jump<Jumps;++Jump)
		{
			FParcel* Next=nullptr;
			double Best=600.*600.;
			for (FParcel& P:Mobs)
			{
				if (!P.Alive() || Struck.Contains(P.Id) || Linked.Contains(P.Id)) { continue; }
				const FVector At=P.Center();
				const double Distance=FVector::DistSquared(From,At);
				if (Distance>Best || (Next && Distance==Best && P.Id>Next->Id) || !Visible(From,At)) { continue; }
				Next=&P;
				Best=Distance;
			}
			if (!Next) { break; }
			Linked.Add(Next->Id);
			JumpDamage*=.5f;
			const FVector To=Next->Center();
			PerkHit(*Next,JumpDamage,Source,From,EffectId,ELink::SummonBounce);
			From=To;
		}
	}

	void FSimulation::InterceptBolt(const FVector& Origin,ETool Device,EPerkSource Source,int32 EffectId)
	{
		// A real inbound bolt in the player's vicinity is required. Never touch
		// ground circles, charges, delayed salvos, player flights or expired bolts.
		FFlight* Threat=nullptr;
		double Earliest=DBL_MAX;
		const double Range=Source==EPerkSource::Drone?DroneRange:Source==EPerkSource::Turret?TurretRange:ArcRange;
		for (FFlight& F:Flights)
		{
			if (F.Type!=EShot::Bolt || F.Delay>0.f || F.Life<=0.f || F.Damage<=0.f ||
				FVector::DistSquared(F.Pos,Origin)>Range*Range ||
				FVector::DistSquared2D(F.Pos,Input.Hero)>FMath::Square(double(ArcRange))) { continue; }
			const double SpeedSq=F.Velocity.SizeSquared2D();
			if (SpeedSq<1.) { continue; }
			FVector Delta=Input.Hero-F.Pos;
			Delta.Z=0;
			const double Time=FVector::DotProduct(Delta,F.Velocity)/SpeedSq;
			if (Time<=0. || Time>=F.Life || Time>Earliest || (Time==Earliest && Threat && F.Id>Threat->Id)) { continue; }
			const FVector Closest=F.Pos+F.Velocity*Time;
			if (FVector::DistSquared2D(Closest,Input.Hero)>FMath::Square(double(OrbitRadius)) ||
				FMath::Abs(Closest.Z-Input.Hero.Z)>102. || !Visible(Input.Hero,F.Pos) || !Visible(Origin,F.Pos)) { continue; }
			Threat=&F;
			Earliest=Time;
		}
		if (!Threat) { return; }
		Threat->Life=0.f;
		++Stats.Intercepts;
		FFeedback& Cut=Event(EPulse::Intercept,Threat->Pos,0.f,INDEX_NONE,Threat->Sender,Origin);
		Cut.Link=ELink::Intercept;
		Cut.Device=Device;
		Cut.PerkSource=Source;
		Cut.EffectId=EffectId;
		Cut.FlightId=Threat->Id;
		Cut.bArc=Source==EPerkSource::None;
	}
}
