#include "PixelRun.h"
#include "ShiftCoin.h"

#include "PixelShiftStage.h"
#include "PixelShiftPlayer.h"
#include "PixelShiftDepot.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

using namespace Shift;

namespace PixelShelf
{
	const FVector Eye(-1420,-370,3900);
	const FRotator Lens(-10,0,0);
	constexpr float Field=23.f;
	constexpr float Distance=945.f;
	constexpr float Yaw=119.f;
	FVector Centre()
	{
		return Eye+Lens.Vector()*Distance;
	}

	FTransform Frame(int32 Index, FRotator Face, float ShelfScale, double WidthPx, FVector Origin, float Travel)
	{
		const float Span=2.f*Distance*FMath::Tan(FMath::DegreesToRadians(Field*.5f));
		const float PerPixel=Span/WidthPx;
		const float Zoom[]={8.80f,9.18f,8.13f};
		const float Middle[]={26.7f,20.1f,26.f};
		const FVector Offset(Middle[Index],0,Index==2?8.5:6.8);
		const FVector Up=FRotationMatrix(Lens).GetUnitAxis(EAxis::Z);
		const FVector Station=Centre()-FVector::RightVector*(63.f*PerPixel)+Up*(50.f*PerPixel);
		const float DefaultSize=Zoom[Index]*PerPixel;
		float Size=DefaultSize*1.22f;
		// Fit the entire gesture before it starts. A single box around the handle
		// and tip would keep changing size during rotation and eat most of the zoom.
		auto Fit=[&](FVector Point,double Radius=0.)
		{
			const FVector V=Face.RotateVector(Point-Offset);
			const double Depth=FVector::DotProduct(V,Lens.Vector())/Distance;
			// Distance from a sphere centre to a perspective plane. The screen
			// normal and depth axis are orthogonal, even with the tilted lens.
			auto Padding=[&](double Limit)
			{
				if (Radius==0.) { return 0.; }
				return Radius*FMath::Sqrt(FMath::Square(1./PerPixel)+FMath::Square(Limit/Distance));
			};
			for (double Sign:{1.,-1.})
			{
				const double UnitHeight=Sign*FVector::DotProduct(V,Up)/PerPixel;
				const double Bound=UnitHeight-(182+Sign*50)*Depth+Padding(182+Sign*50);
				if (Bound>0) { Size=FMath::Min(Size,float(182./Bound)); }
				const double HalfWidth=WidthPx*.5-28;
				const double Side=Sign*V.Y/PerPixel-HalfWidth*Depth+Padding(HalfWidth);
				if (Side>0) { Size=FMath::Min(Size,float((HalfWidth+Sign*63)/Side)); }
			}
		};
		auto Section=[&](double Low,double High,double Width,double Base,double Top)
		{
			for (double X:{Low,High}) for (double Y:{-Width,Width}) for (double Z:{Base,Top}) { Fit(FVector(X,Y,Z)); }
		};
		// Conservative section bounds measured from Cast, including all refill poses.
		Section(-24,-12,5.5,1.4,16);
		Section(-12,4,8.3,-11.4,20);
		if (Index==0)
		{
			Section(-11,38,7.5,-5.4,24.6);
			Section(33,78,7,2.5,19.7);
		}
		else if (Index==1)
		{
			Section(4,14,9.3,-5.4,23.9);
			Section(14,51,13.9,-2.6,23.9);
			Section(51,62,13.4,2,20);
			// Enclose the entire rotating rim, including the thickness of its
			// raised emblem. Fit both paths before firing so the zoom stays still.
			constexpr double Radius=4.53*CoinMotion::MaxScale;
			for (double Y:{-1.,1.})
			{
				const FVector Port=Origin*FVector(1,Y,1);
				Fit(Port,Radius);
				Fit(Port+FVector(Travel*.78,0,0),Radius);
				// The last 22% shrinks linearly to one percent of full size.
				Fit(Port+FVector(Travel,0,0),Radius*.01);
			}
		}
		else
		{
			Section(4,37,11,-5.4,22);
			Section(49,73,11.3,-.4,25.2);
			// Enclose the spinning funnel for every pitch without zooming as it leaves.
			Fit(Origin,16.);
			Fit(Origin+FVector(Travel,0,0),16.);
		}
		for (int I=0;Index!=1 && I<24;++I)
		{
			const FVector Rim(0,FMath::Cos(I*UE_PI/12),FMath::Sin(I*UE_PI/12));
			if (Index==2)
			{
				for (double X:{37.,50.}) { Fit(FVector(X,0,10.71)+Rim*17.35); }
			}
			else { Fit(Origin+FVector(Travel+1.5,0,0)+Rim*4.7); }
		}
		const float Neutral=FMath::Min(DefaultSize,Size*.905f);
		Size=ShelfScale<=1.f ? Neutral*ShelfScale : FMath::Lerp(Neutral,Size,(ShelfScale-1.f)/.22f);
		return FTransform(Face,Station-Face.RotateVector(Offset*Size),FVector(Size));
	}
}

void FPixelRun::ShowKit()
{
	if (!Portrait.IsValid()) { return; }
	using namespace PixelShelf;
	ClearRoom();
	bInspecting=true;
	bLeftTurn=bRightTurn=false;
	bFiring=bTap=false;
	ShelfAngle=Yaw;
	ShelfTilt=0;
	ShelfScale=1.f;
	
	Portrait->SetActorLocationAndRotation(Eye,Lens);
	auto* Studio=Portrait->GetCameraComponent();
	Studio->FieldOfView=Field;
	Studio->bOverrideAspectRatioAxisConstraint=true;
	Studio->AspectRatioAxisConstraint=AspectRatio_MaintainXFOV;
	Studio->PostProcessBlendWeight=1.f;
	auto& PP=Studio->PostProcessSettings;
	PP.bOverride_AutoExposureBias=true;
	PP.AutoExposureBias=-.68f;
	PP.bOverride_BloomIntensity=true;
	PP.BloomIntensity=.12f;
	PP.bOverride_ColorSaturation=true;
	PP.ColorSaturation=FVector4(1,1,1,.975);
	Player->SetViewTarget(Portrait.Get());
	// An isolated studio just for the interactive product view. The key and rim lights
	// do not reach the playfield. The same meshes, vertex colours and emitters are used.
	const FRotationMatrix Axes(Lens);
	const FVector Right=Axes.GetUnitAxis(EAxis::Y);
	const FVector Up=Axes.GetUnitAxis(EAxis::Z);
	const FVector Forward=Lens.Vector();
	auto Light=[this](FVector At,FColor Colour,float Power)
	{
		auto* C=NewObject<UPointLightComponent>(&Scene);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(Scene.GetRootComponent());
		C->SetWorldLocation(At);
		C->SetLightColor(FLinearColor::FromSRGBColor(Colour));
		C->SetAttenuationRadius(1030.f);
		C->SetSourceRadius(120);
		C->SetCastShadows(false);
		C->SetIntensityUnits(ELightUnits::Candelas);
		C->SetIntensity(Power);
		C->RegisterComponent();
		Site.Add(C);
	};
	Light(Centre()-Right*205-Forward*320+Up*250,FColor(255,229,214),45.f);
	Light(Centre()+Right*200+Forward*118+Up*175,FColor(140,215,255),26.f);
	Light(Centre()+Right*65-Forward*200-Up*144,FColor(184,209,251),9.f);
	auto Back=[this](FVector At,FVector Dimensions,FColor Tint)
	{
		auto* Plate=Part(TEXT("Chip"),nullptr,false);
		Plate->SetWorldTransform(FTransform(PixelShelf::Lens,At,Dimensions));
		Plate->SetMaterial(0,Ink(Tint));
		Site.Add(Plate);
	};
	Back(Centre()+Forward*525,FVector(10,4500,3500),FColor(13,25,42));
	// Broad steps of indigo match the pixel skyline. Keep the middle clear.
	for (int32 I=0; I<8; ++I)
	{
		const FColor Shade(15+I,30+I*2,53+I*3);
		Back(Centre()+Forward*(500-3*I)-Up*I*1.4,FVector(2,3600,448-34*I),Shade);
	}
	Preview.Start(701,ETool::Falcon,true);
	Preview.Mobs.Reset();
	Preview.Boxes.Reset();
	// The noninteractive parcel is outside the frame. A backstop outside the
	// inspection area resolves the flight without granting a stamp or score.
	FParcel& Marker=Preview.Mobs.AddDefaulted_GetRef();
	Marker.Id=++Preview.NextId;
	Marker.Pos=FVector(-1000,1500,0);
	Marker.Action(EAct::Rest,1.e7f);
	Preview.Boxes.Add({FVector(205,0,120),FVector(12,320,120),-1});
	Preview.Events.Reset();
	SelectShelf(ETool::Falcon);
}

void FPixelRun::SelectShelf(ETool Which)
{
	bFiring=bTap=false;
	
	Preview.Equip(Which);
	const FName Model=Tool(Which).Mesh;
	if (Appliance.Model!=Model)
	{
		Appliance.Reset();
		Appliance=MakeRig(Model);
	}
	Sfx(TEXT("Switch"),.33f);
}

bool FPixelRun::ShelfKey(FKey Key,EInputEvent Event)
{
	const bool Down=Event==IE_Pressed || Event==IE_DoubleClick;
	const bool Up=Event==IE_Released;
	if (Key==EKeys::A || Key==EKeys::Left) { bLeftTurn=!Up; return true; }
	if (Key==EKeys::D || Key==EKeys::Right) { bRightTurn=!Up; return true; }
	if (Key==EKeys::LeftMouseButton || Key==EKeys::SpaceBar)
	{
		if (Up) { bFiring=false; return true; }
	}
	if (!Down) { return !Up; }
	const int32 Hot=Key==EKeys::LeftMouseButton?Hover():INDEX_NONE;
	if (Key==EKeys::Escape || Key==EKeys::V || Key==EKeys::H || Hot==8)
	{
		ShowLobby();
		return true;
	}
	if (Key==EKeys::Enter || Hot==9)
	{
		bInspecting=bLeftTurn=bRightTurn=false;
		bFiring=bTap=false;
		Activate(int32(Preview.Current));
		return true;
	}
	const int32 Slot=Key==EKeys::One?0:Key==EKeys::Two?1:Key==EKeys::Three?2:Hot;
	if (Slot>=0 && Slot<3) { SelectShelf(ETool(Slot)); return true; }
	if (Key==EKeys::R) { Preview.Reload(); return true; }
	if (Key==EKeys::LeftMouseButton || Key==EKeys::SpaceBar) { bFiring=bTap=true; return true; }
	if (Key==EKeys::MouseScrollUp || Key==EKeys::MouseScrollDown)
	{
		ShelfScale=FMath::Clamp(ShelfScale+(Key==EKeys::MouseScrollUp?.08f:-.08f),.71f,1.22f);
	}
	if (Key==EKeys::W || Key==EKeys::Up) { ShelfTilt=FMath::Clamp(ShelfTilt+12.f,-55.f,55.f); }
	if (Key==EKeys::S || Key==EKeys::Down) { ShelfTilt=FMath::Clamp(ShelfTilt-12.f,-55.f,55.f); }
	if (Key==EKeys::RightMouseButton)
	{
		ShelfAngle=PixelShelf::Yaw;
		ShelfTilt=0;
		ShelfScale=1;
	}
	return true;
}

void FPixelRun::UpdateShelf(float Dt)
{
	using namespace PixelShelf;
	ShelfAngle=FRotator::NormalizeAxis(ShelfAngle+(int(bRightTurn)-int(bLeftTurn))*Dt*84.);
	const FVector Pedestal(0,0,115);
	auto& S=Preview;
	FInput Input;
	Input.Hero=FVector(0,0,92);
	Input.Origin=Pedestal+Depot.Hinges.FindChecked(S.Port());
	if (S.Current==ETool::Gemini)
	{
		Input.TwinLeft=Pedestal+Depot.Hinges.FindChecked(TEXT("Gemini_SunL"));
		Input.TwinRight=Pedestal+Depot.Hinges.FindChecked(TEXT("Gemini_SunR"));
	}
	Input.View=Input.Origin-FVector(190,0,0);
	Input.bFire=bFiring||bTap;
	// Keep the three silhouettes inside the studio area even facing the camera.
	const float Travel=S.Current==ETool::Tide?23.f:39.f;
	// Slow just the outgoing gesture. The count, side selection, queue,
	// switch cancellation and measured refill span use the real rule path.
	const EShot VisibleShape=S.Current==ETool::Falcon ? EShot::Tag : S.Current==ETool::Gemini ? EShot::Coin : EShot::Wave;
	const auto InFrame=[VisibleShape,Travel,X=Input.Origin.X](const FFlight& F)
	{
		return F.Type==VisibleShape && !F.bStationary && F.Pos.X>=X && F.Pos.X-X<Travel;
	};
	const auto* Flight=S.Flights.FindByPredicate(InFrame);
	// A held command reaching readiness on this frame may start on the next.
	// Never multiply an outstanding cooldown or the end of a refill by the preview rate.
	Input.bFire=Input.bFire && S.Wait<=0 && S.SwitchDelay<=0 && S.Refill<=0 && S.Count()>0 && !S.bPending;
	const bool bOpening=Input.bFire;
	float Rate=1.f;
	if (Flight || bOpening)
	{
		const float Speed=Flight ? float(Flight->Velocity.Size()) :
			(S.Current==ETool::Tide ? VortexSpeed : S.Current==ETool::Gemini ? CoinSpeed : TagSpeed);
		Rate=Travel/FMath::Max(Travel,.53f*Speed);
	}
	S.Tick(Dt*Rate,Input);
	bTap=false;
	for (const auto& Event:S.Events)
	{
		if (Event.What==EPulse::Fire)
		{
			const FName Cue=Event.Device==ETool::Falcon ? TEXT("Staple") : Event.Device==ETool::Gemini ? TEXT("Launch") : TEXT("Puff");
			if (Event.Device==ETool::Gemini) { Sfx(Cue,.54f,.97f); }
			else { Sfx(Cue,.50f); }
		}
		if (Event.What==EPulse::Reload)
		{
			Sfx(Event.Device==ETool::Falcon?TEXT("ClickIn"):(Event.Device==ETool::Gemini?TEXT("Ding"):TEXT("Spin")),.4f);
		}
	}
	S.Events.Reset();

	const FRotator Face(0,ShelfAngle,ShelfTilt);
	const FTransform Place=Frame(int32(S.Current),Face,ShelfScale,Layout.X,Depot.Hinges.FindChecked(S.Port()),Travel);
	const double Size=Place.GetScale3D().X;
	Appliance.Root->SetWorldTransform(Place);
	Appliance.DisplayCharge(S,Ink(FColor(255,159,49)));
	Use=0;
	for (const auto& F:S.Flights)
	{
		if (!InFrame(F) || !F.PlayerCast()) { continue; }
		const float Dist=float(F.Pos.X-Input.Origin.X);
		const FVector Point=Place.TransformPosition(F.Pos-Pedestal);
		const float Fade=FMath::Clamp((Travel-Dist)/(Travel*.22f),.01f,1.f);
		if (F.Type==EShot::Coin)
		{
			const FQuat Motion=Face.Quaternion()*CoinMotion::Rotation(Dist,F.SpinSide,true);
			Mark(TEXT("Coin"),Point,FVector(CoinMotion::Scale(Dist,true)*Size*Fade),FColor::Transparent,Motion.Rotator());
		}
		else if (F.Type==EShot::Wave)
		{
			const float Growth=FMath::Clamp(.42f+Dist/18.f,.42f,1.f);
			const FQuat Turn=Face.Quaternion()*FRotator(0,Dist*18.f,0).Quaternion();
			Mark(TEXT("Vortex"),Point,FVector(.088,.088,.124)*Growth*Size*Fade,FColor::Transparent,Turn.Rotator());
		}
		else { Mark(TEXT("Tag"),Point,FVector(Size*Fade),FColor::Transparent,Face); }
	}
	for (int32 I=Use;I<Buffer.Num();++I) { Buffer[I]->SetVisibility(false); }
}

#if WITH_DEV_AUTOMATION_TESTS
namespace PixelShelf
{
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftShelfFraming,"PixelShift.Automation.ShelfFraming",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FShiftShelfFraming::RunTest(const FString&)
	{
		const FVector Ports[]={{75.57,0,10.5},{59.94,-6.39,10},{71.15,0,10.71}};
		const FVector Tops[]={{12,0,24.55},{43,6,23.82},{43,0,27.75}};
		int32 Views=0;
		double Narrowest=1.e9;
		const FRotationMatrix Axes(Lens);
		for (double Screen:{1600.,900.*2560/1080})
		for (int I=0;I<3;++I)
		for (int Pitch:{-55,-48,-36,-24,-12,0,12,24,36,48,55})
		for (int Heading=0;Heading<360;Heading+=5)
		{
			const float Flight=I==2?23.f:39.f;
			const FRotator View(0,Heading,Pitch);
			const auto Wide=Frame(I,View,1.22f,Screen,Ports[I],Flight);
			const auto DefaultView=Frame(I,View,1.f,Screen,Ports[I],Flight);
			if (Wide.GetScale3D().X<DefaultView.GetScale3D().X*1.09) { AddError(TEXT("Scroll has too little travel")); return false; }
			if (I==1 && !Wide.Equals(Frame(I,View,1.22f,Screen,Ports[I]*FVector(1,-1,1),Flight)))
			{
				AddError(TEXT("The second coin changed the camera framing"));
				return false;
			}
			++Views;
			auto Measure=[&](FVector Point)
			{
				const FVector V=Wide.TransformPosition(Point)-Eye;
				const double D=FVector::DotProduct(V,Lens.Vector());
				const double Ratio=Screen/(2*D*FMath::Tan(FMath::DegreesToRadians(double(Field)*.5)));
				const double X=FVector::DotProduct(V,Axes.GetUnitAxis(EAxis::Y))*Ratio;
				const double Z=FVector::DotProduct(V,Axes.GetUnitAxis(EAxis::Z))*Ratio;
				Narrowest=FMath::Min(Narrowest,FMath::Min(Screen*.5-FMath::Abs(X),194.-FMath::Abs(Z-50.)));
			};
			Measure(Tops[I]);
			Measure(FVector(0,0,-11.3));
			for (double Side:{-1.,1.})
			for (int Step=0;Step<16;++Step)
			{
				const double Radius=I==2?9.2:4.25;
				const double Angle=Step*UE_DOUBLE_PI/8.;
				if (I==2)
				{
					for (double Travel:{0.,double(Flight)})
					{
						Measure(Ports[I]+FVector(Travel+Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle),Side*12.8));
					}
					continue;
				}
				if (I==1)
				{
					for (float Travel=0;Travel<=Flight;Travel+=1.5f)
					{
						const float Fade=FMath::Clamp((Flight-Travel)/(Flight*.22f),.01f,1.f);
						const FQuat Turn=CoinMotion::Rotation(Travel,float(-Side),true);
						const FVector Center=Ports[I]*FVector(1,Side,1)+FVector(Travel,0,0);
						for (double X:{-1.4,1.4})
						{
							const FVector Edge(X,Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle));
							Measure(Center+Turn.RotateVector(Edge)*CoinMotion::Scale(Travel,true)*Fade);
						}
					}
					continue;
				}
				Measure(Ports[I]*FVector(1,Side,1)+FVector(Flight,Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle)));
			}
		}
		AddInfo(FString::Printf(TEXT("%d studio poses, minimum free border %.2f"),Views,Narrowest));
		TestTrue(TEXT("Silhouettes remain inside the clear area at maximum zoom"),Narrowest>=8.);
		return true;
	}
}
#endif
