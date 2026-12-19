#include "ShiftShowcaseDeck.h"

#if !UE_BUILD_SHIPPING
#include "ShiftRules.h"

namespace ShiftShowcaseDeckPrivate
{
	using namespace Shift;
	using P=EPerk;

	// Pick order follows the two introductory choices, then one per clear and
	// a second on each boss. Only the deck, never the preview's waves, is kept.
	static constexpr P Sweep[]={
		P::SplitShot,P::Arc,P::Arc,P::SplitShot,P::SplitShot,P::Fast,P::Magazine,P::Arc,P::Power,P::SplitShot};
	static constexpr P Rebound[]={
		P::HeavyShot,P::Turret,P::Turret,P::Bounce,P::Magazine,P::HeavyShot,P::Fast,P::Bounce,P::Magazine};
	static constexpr P GuidedWinds[]={
		P::SeekingShot,P::Drone,P::Drone,P::SplitShot,P::SplitShot,P::Power,P::Fast,P::Drone,
		P::SplitShot,P::Power,P::SplitShot};
	static constexpr P Crossfire[]={
		P::Pierce,P::Drone,P::Drone,P::SeekingShot,P::Power,P::Pierce,P::Fast,P::Drone,
		P::Magazine,P::Power,P::Drone,P::Pierce,P::Power,P::Haste};
	static constexpr P CloseBurst[]={
		P::SplitShot,P::Arc,P::Arc,P::SplitShot,P::Magazine,P::SplitShot,P::Close,P::SplitShot,
		P::Arc,P::Power,P::SplitShot,P::Fast,P::Magazine,P::Power,P::SplitShot};
	static constexpr P Gate[]={
		P::HeavyShot,P::Turret,P::Turret,P::HeavyShot,P::Power,P::Magazine,P::Fast,P::HeavyShot,
		P::Turret,P::Power,P::Haste,P::Power};

	struct FDeck
	{
		ETool Device;
		int32 Room;
		TConstArrayView<P> Picks;
	};

	static const FDeck Decks[]={
		{ETool::Falcon,7,Sweep},
		{ETool::Gemini,6,Rebound},
		{ETool::Tide,8,GuidedWinds},
		{ETool::Falcon,10,Crossfire},
		{ETool::Gemini,11,CloseBurst},
		{ETool::Tide,9,Gate}
	};

	static bool Select(FSimulation& Preview,const FDeck& Deck)
	{
		if (Deck.Picks.Num()!=2+Deck.Room+Deck.Room/5) { return false; }
		for (const EPerk Perk:Deck.Picks)
		{
			Preview.State=EState::Choice;
			if (IsBossRoom(Preview.Room) && !Preview.BossPick) { Preview.BossPick=1; }
			// Choose validates starter slots and rank limits, then applies the real perk.
			const int32 Slot=Preview.StarterPage()?(Perk==P::Arc?1:Perk==P::Turret?2:0):0;
			Preview.Offer[Slot]=int32(Perk);
			Preview.OfferRanks[Slot]=1; // These authored builds list individual levels.
			if (!Preview.Choose(Slot)) { return false; }
		}
		return Preview.Room==Deck.Room && Preview.State==EState::Fight && Preview.Full();
	}
}

bool FShiftShowcaseDeck::Prepare(Shift::FSimulation& Sim,int32 Preset,int32 Seed)
{
	using namespace Shift;
	if (Preset<1 || Preset>int32(UE_ARRAY_COUNT(ShiftShowcaseDeckPrivate::Decks))) { return false; }
	const auto& Deck=ShiftShowcaseDeckPrivate::Decks[Preset-1];
	FSimulation Preview;
	Preview.Start(Seed,Deck.Device);
	if (!ShiftShowcaseDeckPrivate::Select(Preview,Deck)) { return false; }

	// Start owns the default player position and equipment. Discard its unopened
	// introductory wave before Enter generates the actual encounter and drops.
	Sim.Start(Seed,Deck.Device);
	Sim.Events.RemoveAll([](const FFeedback& E){ return E.What==EPulse::Wave; });
	Sim.Stats=FStats();
	Sim.NextId=0;
	Sim.Owned=MoveTemp(Preview.Owned);
	for (int32 I=0;I<CardCount;++I) { Sim.ExtraRanks[I]=Preview.ExtraRanks[I]; }
	Sim.Count()=Preview.Count();
	Sim.Stats.DroneCount=Sim.DroneCount();
	Sim.Stats.TurretCount=Sim.TurretCount();
	Sim.Stats.ArcCount=Sim.ArcCount();
	Sim.Enter(Deck.Room);
	return true;
}
#endif
