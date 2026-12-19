#include "PixelRun.h"
#include "PixelShiftPlayer.h"
#include "ShiftHUDIcons.h"
#include "ShiftGMPanel.h"
#include "ShiftAnkaNotice.h"
#include "ShiftStorySprites.h"
#include "ShiftThreatMap.h"

#include "CanvasItem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

using namespace Shift;

// Three embedded, nearest-filtered sprites. Upload them once per stage so
// the two full portraits each cost a single canvas tile during the story.
struct FShiftStoryArt
{
	struct FStorySprite
	{
		TStrongObjectPtr<UTexture2D> Texture;
		const ShiftStorySprites::FPortrait& Source;

		static TArray<FColor> Decode(const ShiftStorySprites::FPortrait& Sprite)
		{
			TArray<FColor> Colors;
			Colors.Reserve(Sprite.Width*Sprite.Height);
			for (int32 I=0;I<Sprite.Width*Sprite.Height;++I)
			{
				Colors.Add(Sprite.Palette[static_cast<uint8>(Sprite.Pixels[I])]);
			}
			return Colors;
		}

		explicit FStorySprite(const ShiftStorySprites::FPortrait& Sprite) : Source(Sprite)
		{
			const TArray<FColor> Colors=Decode(Sprite);
			const TConstArrayView64<uint8> Raw(reinterpret_cast<const uint8*>(Colors.GetData()),Colors.Num()*sizeof(FColor));
			Texture.Reset(UTexture2D::CreateTransient(Sprite.Width,Sprite.Height,PF_B8G8R8A8,NAME_None,Raw));
			if (Texture.IsValid())
			{
				Texture->Filter=TF_Nearest;
				Texture->AddressX=Texture->AddressY=TA_Clamp;
				Texture->SRGB=true;
				Texture->NeverStream=true;
				Texture->UpdateResource();
			}
		}
	};
	FStorySprite Siris{ShiftStorySprites::Siris};
	FStorySprite Anka{ShiftStorySprites::Anka};
	FStorySprite Visor{ShiftStorySprites::VR};
};

namespace ShiftHUD
{
	using C=FColor;
	using ShiftLetterpress::FSprite;
	// Paper for printed menus, dark ink for the in-world HUD. Orange,
	// sunflower and mint follow the three payloads.
	const C Navy(8,16,37),Ink(18,33,62),Lighter(35,57,88),Line(73,102,133),Text(255,251,233),
		Dust(186,210,227),Mint(100,246,200),Blue(113,219,255),Gold(255,203,71),Red(255,94,77),
		Paper(255,244,214),Fold(218,200,162),Print(30,43,70),SoftPrint(62,80,104),
		Coral(255,118,82),Post(255,93,66),Violet(190,155,255);
	const C Tools[]={Coral,Gold,Mint};
	const C Groups[]={Blue,Gold,Mint};
	const C Dyes[]={C(15,86,147),C(152,64,17),C(7,100,85)};
	const TCHAR* GroupName[]={TEXT("效果"),TEXT("火力"),TEXT("生存")};
	const C ZoneColor[]={Mint,Blue,C(255,149,88),Violet};
	constexpr FSprite SupplyBlast{
		".....a....."
		".a...a...a."
		"..aaahaaa.."
		"..aahhhaa.."
		"..ahwwwha.."
		"aahwwwwwhaa"
		"..ahwwwha.."
		"..aahhhaa.."
		"..aaahaaa.."
		".a...a...a."
		".....a.....",11,11};
	constexpr FSprite SupplyPulse{
		"...aaaaa..."
		"..a.....a.."
		".a..bbb..a."
		"a..b...b..a"
		"a.b..w..b.a"
		"a.b.www.b.a"
		"a.b..w..b.a"
		"a..b...b..a"
		".a..bbb..a."
		"..a.....a.."
		"...aaaaa...",11,11};
	struct FStoryLine
	{
		bool bAnka;
		const TCHAR* First;
		const TCHAR* Second=TEXT("");
	};
	constexpr FStoryLine Conversation[]={
		{false,TEXT("安卡？我刚戴上头显……怎么就站在码头上了？")},
		{true,TEXT("欢迎来到 07 号港！这是我做的新 VR 游戏《夜班退货》。"),TEXT("你是第一个来帮我测试的！")},
		{false,TEXT("那个箱子刚才冲我眨了眨眼。现在它在追我。")},
		{true,TEXT("咦？我昨晚只给它加了一个“自动退货”功能呀。")},
		{false,TEXT("……它想退的货，该不会是我吧？")},
		{true,TEXT("帮我跑完这十五关，看看能不能顺利通关！"),TEXT("我在外面给你送补给。")},
		{false,TEXT("那，测试报酬呢？")},
		{true,TEXT("奶茶一杯，通关再加一份布丁！")}
	};
	static_assert(UE_ARRAY_COUNT(Conversation)==FShiftIntro::PageCount);
	C Alpha(C Value,int32 A) { Value.A=uint8(FMath::Clamp(A,0,255)); return Value; }
	C Mix(C A,C B,float K)
	{
		return C(uint8(A.R+(B.R-A.R)*K),uint8(A.G+(B.G-A.G)*K),uint8(A.B+(B.B-A.B)*K),A.A);
	}
	FString Clock(float Seconds) { return FString::Printf(TEXT("%02d:%02d"),int32(Seconds)/60,int32(Seconds)%60); }
	FString ReloadCountdown(float Remaining)
	{
		// A positive remainder still blocks the next shot, even below half a hundredth.
		return FString::Printf(TEXT("剩 %.2f 秒"),FMath::Max(.01f,Remaining));
	}
	FString Number(int32 X) { return FString::FromInt(X); }
	FString Points(int32 Hundredths)
	{
		return Hundredths%100==0?Number(Hundredths/100):
			FString::Printf(TEXT("%d.%02d"),Hundredths/100,Hundredths%100);
	}
	int32 Family(int32 Id)
	{
		const auto Perk=EPerk(Id);
		if ((Perk>=EPerk::SplitShot && Perk<=EPerk::Bounce) ||
			Perk==EPerk::Arc || Perk==EPerk::DeathBurst || Perk==EPerk::Orbit ||
			Perk==EPerk::Trail || Perk==EPerk::Thunder || Perk==EPerk::Drone || Perk==EPerk::Turret || Perk==EPerk::Frost) { return 0; }
		if (Perk==EPerk::Barrier || Perk==EPerk::Repair || Perk==EPerk::Foam || Perk==EPerk::Night || Perk==EPerk::Cover ||
			Perk==EPerk::Leech || Perk==EPerk::Thorns || Perk==EPerk::ShieldOrb) { return 2; }
		return 1;
	}
	C ToneFor(int32 Id)
	{
		if (Id==int32(EPerk::Drone)) { return Mint; }
		if (Id==int32(EPerk::Turret)) { return Gold; }
		if (Id==int32(EPerk::Pierce)) { return Blue; }
		if (Id==int32(EPerk::Bounce)) { return Gold; }
		if (Id>=int32(EPerk::SplitShot) && Id<=int32(EPerk::SeekingShot)) { return Tools[Id-int32(EPerk::SplitShot)]; }
		return Groups[Family(Id)];
	}
	C SymbolTone(int32 Id)
	{
		switch (EPerk(Id))
		{
			case EPerk::Thorns:
			case EPerk::ShieldOrb: return Mint;
			case EPerk::Leech:
			case EPerk::SummonPower:
			case EPerk::Frenzy: return Coral;
			case EPerk::SummonBounce:
			case EPerk::Frost: return Blue;
			case EPerk::SummonHaste:
			case EPerk::Magazine:
			case EPerk::Haste:
			case EPerk::DeathBurst: return Gold;
			case EPerk::Barrier: return Blue;
			case EPerk::Orbit: return C(88,255,223);
			case EPerk::Trail: return C(255,120,64);
			case EPerk::Thunder: return C(211,180,255);
			case EPerk::Power:
			case EPerk::Precision: return Coral;
			default: return ToneFor(Id);
		}
	}
	const FSprite& Cargo(int32 I)
	{
		static const FSprite* const Signs[]={&ShiftLetterpress::Falcon,&ShiftLetterpress::DoubleSun,&ShiftLetterpress::Vortex};
		return *Signs[FMath::Clamp(I,0,2)];
	}
	const FSprite& Artwork(int32 Id)
	{
		static const FSprite* const Prints[]={
			&ShiftLetterpress::CloseMail,&ShiftLetterpress::Stopwatch,&ShiftLetterpress::Bubble,
			&ShiftLetterpress::Moon,&ShiftLetterpress::Umbrella,
			&ShiftLetterpress::SplitShot,&ShiftLetterpress::HeavyShot,&ShiftLetterpress::SeekingShot,
			&ShiftLetterpress::Pierce,&ShiftLetterpress::Bounce,
			&ShiftLetterpress::Arc,&ShiftLetterpress::DeathBurst,&ShiftLetterpress::Barrier,
			&ShiftLetterpress::Power,&ShiftLetterpress::Precision,&ShiftLetterpress::Repair,
			&ShiftLetterpress::Orbit,&ShiftLetterpress::Trail,&ShiftLetterpress::Thunder,&ShiftLetterpress::Drone,
			&ShiftLetterpress::Turret,&ShiftLetterpress::Leech,&ShiftLetterpress::Frenzy,
			&ShiftLetterpress::Magazine,&ShiftLetterpress::Haste,&ShiftLetterpress::Thorns,
			&ShiftLetterpress::ShieldOrb,&ShiftLetterpress::Frost,
			&ShiftLetterpress::SummonPower,&ShiftLetterpress::SummonHaste,&ShiftLetterpress::SummonBounce
		};
		static_assert(UE_ARRAY_COUNT(Prints)==CardCount);
		return Id>=0 && Id<CardCount?*Prints[Id]:ShiftLetterpress::WingedMail;
	}

	struct FPress
	{
		FPixelRun& R;
		UCanvas* Canvas;
		const FSimulation& S;
		const float W,H,X,Y,U;
		FPress(FPixelRun& Run,UCanvas* InCanvas):R(Run),Canvas(InCanvas),S(Run.Sim),W(Run.Layout.X),H(Run.Layout.Y),X(W*.5f),Y(H*.5f),U(Run.Unit) {}

		const FShiftStoryArt& StoryArt()
		{
			if (!R.StoryArt) { R.StoryArt=MakeShared<FShiftStoryArt>(); }
			return *R.StoryArt;
		}

		void Picture(const FShiftStoryArt::FStorySprite& Art,float L,float T,float Width,bool bLit=true)
		{
			const FLinearColor Tint=bLit?FLinearColor::White:FLinearColor(.32f,.39f,.58f,1.f);
			const float Height=Width*Art.Source.Height/Art.Source.Width;
			if (Art.Texture.IsValid() && Art.Texture->GetResource())
			{
				Canvas->K2_DrawTexture(Art.Texture.Get(),FVector2D(L,T)*U,FVector2D(Width,Height)*U,
					FVector2D::ZeroVector,FVector2D::UnitVector,Tint);
			}
		}

		void Rect(float L,float T,float Width,float Height,C Color)
		{
			if (Width<=0 || Height<=0 || Color.A==0) { return; }
			const FVector2D P(FMath::RoundToFloat(L*U),FMath::RoundToFloat(T*U));
			const FVector2D Size(FMath::Max(1.,FMath::RoundToDouble((L+Width)*U)-P.X),
				FMath::Max(1.,FMath::RoundToDouble((T+Height)*U)-P.Y));
			FCanvasTileItem Item(P,Size,FLinearColor::FromSRGBColor(Color));
			Item.BlendMode=SE_BLEND_Translucent;
			Canvas->DrawItem(Item);
		}
		void Stroke(float X1,float Y1,float X2,float Y2,float Size,C Color)
		{
			Canvas->K2_DrawLine(FVector2D(X1,Y1)*U,FVector2D(X2,Y2)*U,Size*U,FLinearColor::FromSRGBColor(Color));
		}
		void Type(const FString& Value,float L,float V,float Size,C Col,bool Center=false,bool Shadow=false,bool Heavy=true,bool Outline=false)
		{
			if (!Value.Len()) { return; }
			const auto Face=FCoreStyle::GetDefaultFontStyle(Heavy?TEXT("Bold"):TEXT("Regular"),FMath::Max(7.f,Size*U*.75f));
			FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(L*U),FMath::RoundToFloat(V*U)),FText::AsCultureInvariant(Value),Face,FLinearColor::FromSRGBColor(Col));
			// In UE 5.9 FCanvasSimpleTextItem::HasValidText requires a UFont even when a
			// Slate font descriptor supplies size, weight and CJK fallback.
			Item.Font=UEngine::GetMediumFont();
			Item.bCentreX=Center;
			Item.bCentreY=true;
			if (Shadow) { Item.EnableShadow(FLinearColor(0,0,0,.92f),FVector2D(U,FMath::Max(1.f,U*2))); }
			if (Outline) { Item.bOutlined=true; Item.OutlineColor=FLinearColor::FromSRGBColor(Alpha(Navy,Col.A)); }
			Canvas->DrawItem(Item);
		}


		void Bold(const FString& Value,float L,float V,float Size,C Color,bool Center=false)
		{
			// Some fallback CJK fonts have no bold face. Overprint by one actual
			// pixel, preserving counters even at 1280x720.
			Type(Value,L+1.f/U,V,Size,Color,Center);
			Type(Value,L,V,Size,Color,Center);
		}

		void Cut(float L,float T,float Width,float Height,C Color,float Step=5)
		{
			Rect(L+Step,T,Width-2*Step,Step,Color);
			Rect(L,T+Step,Width,Height-2*Step,Color);
			Rect(L+Step,T+Height-Step,Width-2*Step,Step,Color);
		}

		void Perforate(float L,float T,float Length,C Color,float Pitch=14,bool Upright=false)
		{
			for (float I=0;I+Pitch*.55f<=Length;I+=Pitch)
			{
				if (Upright) { Rect(L,T+I,2,Pitch*.55f,Color); }
				else { Rect(L+I,T,Pitch*.55f,2,Color); }
			}
		}

		void Key(const FString& Value,float L,float T,float Width,C Tone=Text,C Back=Lighter)
		{
			Cut(L,T+3,Width,29,Mix(Back,Navy,.52f),3);
			Cut(L,T,Width,29,Back,3);
			Rect(L+3,T,Width-6,2,Mix(Back,Text,.28f));
			Type(Value,L+Width*.5f,T+14,17,Tone,true);
		}

		void Spark(float L,float T,float Unit,C Color)
		{
			Rect(L-Unit*.5f,T-Unit*2.5f,Unit,Unit*5,Color);
			Rect(L-Unit*2.5f,T-Unit*.5f,Unit*5,Unit,Color);
			Rect(L-Unit*1.5f,T-Unit*1.5f,Unit*3,Unit*3,Color);
		}

		void Arrow(float L,float T,float Unit,C Color)
		{
			for(int Sign:{-1,1})
			{
				Rect(L,T+(Sign>0?2:-3)*Unit,2*Unit,Unit,Color);
				Rect(L+Unit,T+(Sign>0?1:-2)*Unit,2*Unit,Unit,Color);
			}
			Rect(L+2*Unit,T-Unit,2*Unit,2*Unit,Color);
		}

		void PrintSprite(const FSprite& Art,float L,float T,float Scale,C Tone,C Shade,C Dark=Navy)
		{
			const C Deep=Mix(Shade,Dark,.48f),FlashColor=Mix(Tone,Text,.45f);
			for (int32 Row=0;Row<Art.Rows;++Row)
			{
				const char* Pixels=Art.Data+Art.Columns*Row;
				for (int32 I=0;I<Art.Columns;)
				{
					const char Pixel=Pixels[I];
					int32 End=I+1;
					while (End<Art.Columns && Pixels[End]==Pixel) { ++End; }
					if (Pixel!='.')
					{
						const C Fill=Pixel=='w'?Text:Pixel=='a'?Tone:Pixel=='b'?Shade:Pixel=='c'?Deep:Pixel=='h'?FlashColor:
							Pixel=='n'?Ink:Pixel=='g'?Gold:Pixel=='e'?Blue:Dark;
						Rect(L+I*Scale,T+Row*Scale,(End-I)*Scale,Scale,Fill);
					}
					I=End;
				}
			}
		}

		void Emblem(int32 I,float L,float T,float Scale)
		{
			static const C Shades[]={C(196,46,60),C(226,116,26),C(7,144,166)};
			PrintSprite(Cargo(I),L,T,Scale,Tools[I],Shades[I]);
		}

		void Wordmark(float L,float T)
		{
			static const FSprite* const TypeBlocks[]={
				&ShiftLetterpress::TitleNight,&ShiftLetterpress::TitleShift,
				&ShiftLetterpress::TitleReturn,&ShiftLetterpress::TitleCargo};
			// Slight forward lean, two-colour type and a stepped extrusion.
			// Each character has an individually drawn 20x20 face.
			for (int Pass=0;Pass<3;++Pass)
			{
				for(int Letter=0;Letter<4;++Letter)
				{
					const FSprite& Art=*TypeBlocks[Letter];
					const C Front=Letter<2?Text:Gold;
					const C Base=Letter<2?C(29,139,156):C(198,60,45);
					for(int Row=0;Row<Art.Rows;++Row)
					{
						const float Skew=((19-Row)/2)*1.f;
						const float A=L+Letter*133+Skew+(Pass==0?3:0);
						const float B=T+Row*5.7f+(Pass==0?10:Pass==1?6:0);
						const char* Strip=Art.Data+Row*Art.Columns;
						const C Paint=Pass==0?Navy:Pass==1?Base:Row<3?Mix(Front,C::White,.3f):Front;
						for(int I=0;I<Art.Columns;)
						{
							if (Strip[I]!='#') { ++I; continue; }
							int End=I+1;
							while(End<Art.Columns && Strip[End]=='#') { ++End; }
							const float Border=Pass==0?3:0;
							Rect(A+I*5.7f-Border,B-Border,(End-I)*5.7f+2*Border,5.7f+2*Border,Paint);
							I=End;
						}
					}
				}
			}
		}

		void Digits(int32 Value,int32 Count,float L,float T,float Scale,C Color)
		{
			static constexpr uint8 Figures[][7]={
				{14,27,27,27,27,27,14},{6,14,6,6,6,6,15},{30,3,3,14,24,24,31},
				{30,3,3,14,3,3,30},{3,7,15,27,31,3,3},{31,24,24,30,3,3,30},
				{14,24,24,30,27,27,14},{31,3,3,6,12,12,12},{14,27,27,14,27,27,14},{14,27,27,15,3,3,14}
			};
			for (int32 Slot=Count-1;Slot>=0;--Slot)
			{
				const int32 Digit=FMath::Abs(Value%10);
				Value/=10;
				for(int32 Row=0;Row<7;++Row)
				{
					const int32 Bits=Figures[Digit][Row];
					for(int32 Col=0;Col<5;)
					{
						if (!(Bits&(16>>Col))) { ++Col; continue; }
						int32 End=Col+1;
						while(End<5 && (Bits&(16>>End))) { ++End; }
						Rect(L+(Slot*6+Col)*Scale,T+Row*Scale,(End-Col)*Scale,Scale,Color);
						Col=End;
					}
				}
			}
		}

		void Route(float L,float T,float Span,int32 Current)
		{
			const int32 Total=CampaignRooms;
			const float Step=Span/Total;
			for (int32 I=0;I<Total;++I)
			{
				const float A=L+I*Step;
				const bool Boss=IsBossRoom(I),Here=Current==I,Done=I<Current;
				const float Height=Here?20:Boss?14:8;
				const C Color=Here?Text:Done?Mint:Boss?Violet:Line;
				Cut(A,T-Height*.5f,Step-4,Height,Color,2);
				if (Here) { Rect(A+4,T-6,Step-12,12,Navy); }
			}
		}
		FString StageLabel() const
		{
			return S.IsEndless()?FString::Printf(TEXT("无尽   第 %d 波"),S.EndlessWave()):
				FString::Printf(TEXT("第 %d / %d 关"),S.Room+1,CampaignRooms);
		}

		void SoundStatus(float L,float V)
		{
			Key(TEXT("M"),L,V-15,34,Navy,R.bMuted?Gold:Paper);
			Type(R.bMuted?TEXT("已静音"):TEXT("声音 开"),L+43,V,17,R.bMuted?Gold:Text);
		}

		void Shelf()
		{
			const auto& P=R.Preview;
			const int Current=int(P.Current);
			const auto& Data=Tool(P.Current);
			const auto Focus=Tools[Current];
			const int Hot=R.Hover();
			const float L=X-567,T=Y-391;
			const TCHAR* Payloads[]={TEXT("连续射击"),TEXT("旋转金币"),TEXT("水龙卷")};
			const TCHAR* Instructions[]={
				TEXT("按住左键连续射击。每打出 3 发，顶部熄灭一格。"),
				TEXT("两枚金币依次飞出，命中时击退敌人。"),
				TEXT("水龙卷最远 11 米。命中后迅速停下，减速普通敌人并持续造成伤害。")
			};
			const TCHAR* Loading=P.Current==ETool::Gemini && P.Count()==1?TEXT("补一枚金币"):TEXT("换弹中");

			// Leave the entire existing inspection / tilt / zoom volume clear.
			Rect(0,0,W,Y-244,Navy);
			Rect(0,Y+144,W,H-(Y+144),Navy);
			Rect(0,Y-249,W,5,Ink);
			Rect(0,Y+144,W,4,Lighter);
			Cut(L,T,146,35,Focus,4);
			Bold(TEXT("VR 试用台"),L+74,T+17,20,Navy,true);
			Type(TEXT("射击慢放    换弹原速"),L+166,T+17,18,Dust);
			Rect(L+360,T+6,2,22,Line);
			Type(TEXT("实战    F1 辅瞄    J 自动射击    Tab 辅瞄换目标"),L+381,T+17,17,Dust);
			SoundStatus(L+783,T+17);
			Bold(Data.Name,L,T+90,54,Text);
			Emblem(Current,L+145,T+57,4);
			Bold(Payloads[Current],L+231,T+91,27,Focus);
			Type(TEXT("实战"),L+389,T+93,18,Dust);
			Key(TEXT("R"),L+443,T+78,36,Navy,Focus);
			Bold(TEXT("换弹"),L+493,T+92,20,Text);
			Type(P.Refill>0?ReloadCountdown(P.Refill):FString::Printf(TEXT("总长 %.2f 秒"),Data.Reload),
				L+557,T+93,19,P.Refill>0?Focus:Dust);

			Cut(X+346,Y-393,221,54,Hot==8?Text:Ink);
			Key(TEXT("V"),X+365,Y-382,34,Hot==8?Text:Focus,Hot==8?Ink:Lighter);
			Key(TEXT("Esc"),X+406,Y-382,52,Hot==8?Text:Focus,Hot==8?Ink:Lighter);
			Type(TEXT("返回"),X+510,Y-367,19,Hot==8?Navy:Text,true);
			const bool Twin=P.Current==ETool::Gemini;
			Type(TEXT("剩余弹药"),X+330,T+88,19,Dust);
			Digits(P.Count(),2,X+427,T+71,4,Focus);
			Type(FString::Printf(TEXT("/  %02d"),P.Capacity()),X+493,T+89,21,Text);
			// Order the two icons as seen from the preview camera. Rotating
			// the model must not require mentally swapping a left/right legend.
			float SocketDelta=0;
			if (Twin && R.Appliance.Root)
			{
				const auto* First=R.Appliance.Parts.Find(TEXT("SunL"));
				const auto* Second=R.Appliance.Parts.Find(TEXT("SunR"));
				if (First && Second)
				{
					const auto& Model=R.Appliance.Root->GetComponentTransform();
					SocketDelta=(Canvas->Project(Model.TransformPosition(First->Pivot)).X-
						Canvas->Project(Model.TransformPosition(Second->Pivot)).X)/U;
				}
			}
			auto SlotIndex=[SocketDelta](int32 I) { return SocketDelta>0?1-I:I; };
			const int GroupsCount=P.Current==ETool::Gemini?2:6;
			for(int i=0;i<GroupsCount;++i)
			{
				const int Index=Twin ? SlotIndex(i) : i;
				const float F=Twin?(FShiftRig::CoinReady(P,Index)?1.f:0.f):
					FMath::Clamp(float(P.Count()*GroupsCount)/P.Capacity()-Index,0.f,1.f);
				const float Cell=207.f/GroupsCount;
				Rect(X+364+Cell*i,T+117,Cell-5,8,Lighter);
				Rect(X+364+Cell*i,T+117,(Cell-5)*F,8,Focus);
			}

			for (int Side:{-1,1})
			{
				const float Edge=X+Side*631;
				for (int I=-7;I<=7;++I)
				{
					const float Length=I==0?32.f:I%3==0?17.f:8.f;
					Rect(Edge-(Side>0?Length:0),Y-50+I*21,Length,I?2:4,I?Line:Focus);
				}
				for (int Sgn:{-1,1})
				{
					const float Top=Y-50+Sgn*170;
					Rect(Edge-(Side>0?31:0),Top,31,4,Focus);
					Rect(Edge-(Side>0?4:0),Top-(Sgn>0?18:0),4,22,Focus);
				}
			}
			const TCHAR* Status=P.SwitchDelay>0?TEXT("切换中"):
				P.Refill>0?Loading:(P.Wait>0 || P.InTransit())?TEXT("射击中"):
				(P.LastFilled<.55f?TEXT("换弹完成"):P.Count()>0?TEXT("可以射击"):TEXT("自动换弹"));
			Cut(L,Y+155,138,37,Lighter,4);
			Type(Status,L+69,Y+173,18,Focus,true);
			if (P.Refill>0)
			{
				Rect(L,Y+189,138,4,Line);
				Rect(L,Y+189,138*P.Progress(),4,Focus);
			}
			const TCHAR* Note=Instructions[Current];
			if (Twin)
			{
				if (P.Refill>0)
				{
					Note=P.Count()==1?TEXT("只补空位，保留剩下的金币。"):TEXT("两枚一起补满。");
				}
				else if (P.Count()==1) { Note=TEXT("还剩 1 枚。按 R 补满。"); }
				else if (!P.Count()) { Note=TEXT("金币用完了，会自动换弹。"); }
				if (FMath::Abs(SocketDelta)<12.f) { Type(TEXT("按 A 或 D 旋转查看"),X+469,Y+173,17,Dust,true); }
				else for (int I=0;I<2;++I)
				{
					const bool bReady=FShiftRig::CoinReady(P,SlotIndex(I));
					const float Cell=X+414+I*104;
					Cut(Cell-47,Y+152,94,44,Ink,4);
					if (bReady) { PrintSprite(ShiftLetterpress::SingleSun,Cell-20,Y+154,2.7f,Gold,C(226,116,26)); }
					else { Type(P.Refill>0?TEXT("换弹中"):TEXT("空位"),Cell,Y+173,17,Dust,true); }
				}
			}
			Type(Note,L+160,Y+173,18,Text,false,false,false);

			for (int i=0;i<3;++i)
			{
				const float A=L+i*386,B=Y+207;
				const auto& Label=Tool(ETool(i));
				const bool On=Current==i;
				Cut(A,B,362,81,On?Paper:Hot==i?Lighter:Ink,7);
				Cut(A,B,65,81,On?Tools[i]:Lighter,7);
				Rect(A+55,B,10,81,On?Tools[i]:Lighter);
				Key(Number(i+1),A+14,B+24,36,On?Navy:Tools[i],On?Text:Navy);
				Emblem(i,A+77,B+18,3);
				Bold(Label.Name,A+141,B+40,25,On?Navy:Text);
				Type(Payloads[i],A+215,B+41,18,On?Print:Dust);
				Type(FString::Printf(TEXT("%02d"),P.Ammo[i]),A+326,B+41,20,On?Navy:Tools[i],true);
				if (Hot==i || On) { Rect(A+65,B+76,290,5,Tools[i]); }
			}
			Type(TEXT("左键或空格   试射       R   换弹       A D   旋转       W S   翻转"),L,Y+331,19,Text);
			Type(TEXT("滚轮   缩放      右键   重置视角       实战只用腰射，F 拾取武器卡"),L,Y+369,17,Dust,false,false,false);
			Cut(X+292,Y+321,275,67,Mix(Focus,Ink,.5f),6);
			Cut(X+292,Y+316,275,67,Hot==9?Text:Focus,6);
			Key(TEXT("Enter"),X+313,Y+334,67,Text,Ink);
			Bold(TEXT("用它开始"),X+401,Y+349,22,Navy);
			Arrow(X+523,Y+349,3,Navy);
		}


		void FirstConnection()
		{
			const FShiftIntro& Intro=R.Intro;
			const auto& Speech=Conversation[Intro.Page];
			const auto& CastArt=StoryArt();
			const C Accent=Speech.bAnka?Gold:Mint;
			const float L=X-664, T=Y+122;
			const auto Skip=FShiftIntro::SkipBounds(R.Layout);
			const auto Next=FShiftIntro::NextBounds(R.Layout);
			const FVector2D Mouse=R.Mouse();
			const bool SkipFocus=Skip.IsInsideOrOn(Mouse);
			const bool NextFocus=Next.IsInsideOrOn(Mouse);
			// A fixed harbour skyline also covers the isolated weapon studio.
			Rect(0,0,W,H,Navy);
			for (int32 Row=0;Row<15;++Row)
			{
				Rect(0,Y-411+Row*34,W,34,Mix(Navy,C(51,80,138),Row/14.f));
			}
			for (int32 I=0;I<62;++I)
			{
				const float A=FMath::Fmod(173.f*I+63.f,W);
				const float Top=Y-323+(I*I*7+93*I)%281;
				if (I%9==1) { Spark(A,Top,3,Mint); }
				else { Rect(A,Top,4,4,I%3?Dust:Gold); }
			}
			for (int32 I=0;I*83.f<W;++I)
			{
				const float A=83.f*I, Roof=Y+40-(I*53+I*I*29)%120;
				Rect(A,Roof,81,Y+60-Roof,Ink);
				Rect(A+11,Roof-9,26,9,Ink);
				for (int32 J=0;J<3;++J) { Rect(A+12+J*19,Roof+14,10,6,(I+J)%4?Line:Gold); }
			}
			Rect(0,Y+60,W,133,C(17,42,77));
			for (int32 I=0;I<36;++I)
			{
				Rect(FMath::Fmod(187.f*I,W),Y+63+(17*I)%56,16+13*(I%5),4,I%5?Line:Blue);
			}
			Picture(CastArt.Visor,L,Y-378,72);
			Bold(TEXT("第一次连接 · 07 号港"),L+94,Y-357,28,Text);
			Cut(Skip.Min.X,Skip.Min.Y,166,54,SkipFocus?Paper:Lighter,6);
			Key(TEXT("Esc"),Skip.Min.X+13,Skip.Min.Y+11,48,Ink,SkipFocus?Gold:Text);
			Bold(Intro.IsReplay()?TEXT("返回"):TEXT("跳过"),Skip.Min.X+87,Y-359,21,SkipFocus?Ink:Text);

			// Match both feet to the same dock. The speaker steps into the light.
			for (int32 Side=0;Side<2;++Side)
			{
				const bool On=Speech.bAnka==(Side==1);
				const float Mid=X+(Side?306.f:-306.f);
				const float Size=On?480.f:432.f;
				const float Lift=On?FMath::RoundToFloat(8*FMath::Clamp(Intro.PageAge/.12f,0.f,1.f)):0.f;
				Picture(Side?CastArt.Anka:CastArt.Siris,Mid-Size*.5f,T+19-Size-Lift,Size,On);
				if (On)
				{
					Spark(Mid+(Side?233:-233),Y-186,5,Accent);
					Spark(Mid+(Side?250:-250),Y-213,2,Text);
				}
			}
			Cut(L+7,T+10,1328,260,Navy,11);
			Cut(L,T,1328,260,Line,11);
			Cut(L+4,T+4,1320,252,Ink,8);
			Rect(L+17,T,1294,5,Accent);
			Cut(L+38,T-27,224,55,Accent,6);
			Bold(Speech.bAnka?TEXT("安卡希雅"):TEXT("瑟瑞斯"),L+150,T,26,Navy,true);
			Type(Speech.First,L+54,T+72,32,Text);
			Type(Speech.Second,L+54,T+119,32,Text);
			Perforate(L+54,T+156,1220,Line,16);
			Type(FString::Printf(TEXT("%02d / %02d"),Intro.Page+1,FShiftIntro::PageCount),L+55,T+196,20,Dust);
			for (int32 I=0;I<FShiftIntro::PageCount;++I)
			{
				Rect(L+157+I*28,T+192,21,8,I<=Intro.Page?Accent:Line);
			}
			const bool bReturn=Intro.IsReplay() && Intro.Last();
			Type(bReturn?TEXT("点击返回或按 Enter"):TEXT("单击左键、空格或 Enter"),L+421,T+196,19,Dust);
			Cut(Next.Min.X,Next.Min.Y+5,258,66,Navy,6);
			Cut(Next.Min.X,Next.Min.Y,258,66,NextFocus?Paper:Accent,6);
			Bold(bReturn?TEXT("返回主菜单"):Intro.Last()?TEXT("成交，开始测试"):TEXT("下一句"),
				Next.Min.X+113,Next.Min.Y+33,23,Navy,true);
			Arrow(Next.Min.X+215,Next.Min.Y+33,3,Navy);
		}

		void Lobby()
		{
			const float L=X-714;
			const int Hover=R.Hover();
			const float Bob=FMath::RoundToFloat(2.f*FMath::Sin(R.Life*3.f))*2;
			// A trimmed sign with a stepped edge opens onto the live diorama.
			Rect(0,0,X-153,H,Alpha(Navy,238));
			for(int I=0;I<24;++I)
			{
				Rect(X-153+I*12,0,12,H,Alpha(Navy,235-10*I));
			}
			PrintSprite(ShiftLetterpress::WingedMail,L-1,Y-390+Bob,3,Mint,C(16,156,178));
			Bold(TEXT("07  号港"),L+91,Y-370,21,Mint);
			Rect(L+196,Y-381,3,23,Line);
			Type(TEXT("尘白禁区 · 非官方同人游戏"),L+218,Y-369,20,Text);
			for (int I=0;I<3;++I) { Rect(L+510+I*14,Y-373,7,7,Mint); }
			Wordmark(L,Y-325);
			Spark(L+553,Y-301+Bob,5,Mint);
			Spark(L+545,Y-272-Bob,2,Text);
			Spark(L-9,Y-306-Bob,3,Gold);

			const auto& CastArt=StoryArt();
			Cut(L,Y-177,568,135,Ink,8);
			Picture(CastArt.Siris,L+9,Y-171,124);
			Picture(CastArt.Anka,L+435,Y-171,124);
			Picture(CastArt.Visor,L+258,Y-165,52);
			Bold(TEXT("安卡希雅的 VR 测试"),L+284,Y-107,24,Mint,true);
			Type(TEXT("试玩员　瑟瑞斯"),L+284,Y-68,19,Text,true);

			for (int32 i=0;i<3;++i)
			{
				const bool On=Hover==i || (Hover<0 && i==0);
				const float T=Y-14+i*89;
				const C Accent=Tools[i];
				const auto& ToolInfo=Tool(ETool(i));
				const C Stock=On?Paper:Ink;
				const C Main=On?Navy:Text;
				Cut(L,T+5,568,75,Navy,7);
				Cut(L,T,568,76,Stock,7);
				// A short ticket stub carries the matching keyboard shortcut.
				Cut(L,T,68,76,On?Accent:Lighter,7);
				Rect(L+60,T,12,76,On?Accent:Lighter);
				Perforate(L+70,T+4,72,On?Print:Line,10,true);
				Key(Number(i+1),L+16,T+21,39,On?Navy:Accent,On?Text:Navy);
				Emblem(i,L+86,T+13,3.25f);
				Bold(ToolInfo.Name,L+157,T+37,27,Main);
				Type(FString::Printf(TEXT("%d 发"),ToolInfo.Capacity),L+250,T+38,18,On?SoftPrint:Accent,true);
				Type(ToolInfo.Blurb,L+295,T+22,FCString::Strlen(ToolInfo.Blurb)>13?15:17,On?Print:Dust,false,false,false);
				Type(FString::Printf(TEXT("换弹总长   %.2f 秒"),ToolInfo.Reload),L+295,T+53,17,On?SoftPrint:Accent);
				if (On) { Arrow(L+527+Bob,T+38,3,Print); Arrow(L+541+Bob,T+38,3,Print); }
				else { Arrow(L+534,T+38,3,Accent); }
			}
			const float B=Y+310;
			const auto Trial=FPixelRun::TrialBounds(R.Layout);
			const auto Replay=FShiftIntro::ReplayBounds(R.Layout);
			Cut(Trial.Min.X,Trial.Min.Y,174,50,Hover==8?Mint:Lighter);
			Key(TEXT("V"),L+14,B-16,37,Hover==8?Mint:Navy,Hover==8?Navy:Mint);
			Bold(TEXT("试用武器"),L+67,B,19,Hover==8?Navy:Text);
			Cut(Replay.Min.X,Replay.Min.Y,152,50,Hover==11?Gold:Lighter);
			Arrow(Replay.Min.X+17,B,2.5f,Hover==11?Navy:Gold);
			Bold(TEXT("剧情重播"),Replay.Min.X+46,B,19,Hover==11?Navy:Text);
			SoundStatus(L+357,B);
			Key(TEXT("Q"),L+472,B-16,35);
			Type(TEXT("退出"),L+515,B,17,Text);
			const float Keys=Y+370;
			Key(TEXT("F1"),L,Keys-14,44,Navy,R.bAssist?Mint:Paper);
			Type(R.bAssist?TEXT("辅助瞄准  开"):TEXT("辅助瞄准  关"),L+54,Keys,17,R.bAssist?Mint:Text);
			Key(TEXT("J"),L+181,Keys-14,34,Navy,R.bAuto?Mint:Paper);
			Type(R.bAuto?TEXT("自动射击  开"):TEXT("自动射击  关"),L+225,Keys,17,R.bAuto?Mint:Text);
			Key(TEXT("Tab"),L+350,Keys-14,52,R.bAssist?Navy:Dust,R.bAssist?Mint:Lighter);
			Type(R.bAssist?TEXT("切换目标"):TEXT("开启辅瞄后换目标"),L+413,Keys,17,R.bAssist?Mint:Dust);
		}

		void Controls(float L,float T)
		{
			Type(R.bAssist?TEXT("F1   辅助瞄准  开"):TEXT("F1   辅助瞄准  关"),L,T,17,R.bAssist?Mint:Dust);
			Type(R.bAuto?TEXT("J   自动射击  开"):TEXT("J   自动射击  关"),L+188,T,17,R.bAuto?Mint:Dust);
		}


		struct FLines
		{
			FString First,Second;
			FString Detail{}; // Optional third line for a second changing value on the draft card.
		};
		static float CardTextSize(const FString& LineText,float Size,float Width)
		{
			float Em=0.f;
			for (TCHAR Glyph:LineText) { Em+=Glyph==' '?.34f:Glyph<128?.68f:1.f; }
			return FMath::Min(Size,Width/FMath::Max(1.f,Em));
		}
		// Drafts show the exact change from this loadout. Inventory views
		// deliberately report the current state without adding another rank.
		static FLines CardLines(const FSimulation& Run,int32 Id,bool Offer,int32 OfferedGain=1)
		{
			const auto& Data=Card(Id);
			const auto Perk=EPerk(Id);
			const int32 Rank=Run.Rank(Perk);
			const int32 Gain=Offer?FMath::Clamp(OfferedGain,0,RankLimit(Id)-Rank):0;
			const int32 NextRank=Rank+Gain;
			auto Change=[Offer](int32 Before,int32 After)
			{
				return Offer?FString::Printf(TEXT("%d → %d"),Before,After):Number(Before);
			};
			switch (Perk)
			{
				case EPerk::SummonPower:
					return {TEXT("支援机和炮台生效"),TEXT("召唤伤害  +")+Change(25*Rank,25*NextRank)+TEXT("%")};
				case EPerk::SummonHaste:
					return {TEXT("支援机和炮台生效"),TEXT("召唤攻速  +")+Change(20*Rank,20*NextRank)+TEXT("%")};
				case EPerk::SummonBounce:
					return {TEXT("支援机和炮台，6 米内弹跳"),
						TEXT("每跳保留 50%    最多 ")+Change(Rank,NextRank)+TEXT(" 次")};
				case EPerk::Leech:
				{
					auto Portion=[](int32 Level){ return FString::Printf(TEXT("%.1f%%"),Level*.5f); };
					const FString Rate=Offer && Rank>0?Portion(Rank)+TEXT(" → ")+Portion(NextRank):Portion(Offer?NextRank:Rank);
					return {TEXT("按实际伤害回血  ")+Rate,TEXT("每秒最多回  ")+Change(2*Rank,2*NextRank)+TEXT(" 点生命")};
				}
				case EPerk::Frenzy:
					return {TEXT("最多连续 4 发，停火 2.2 秒重置"),
						TEXT("每发攻速  +")+Change(FMath::RoundToInt(Run.FrenzyStep()*100.f),4+2*NextRank)+TEXT("%")};
				case EPerk::Magazine:
				{
					const int32 Capacity=Run.Capacity();
					return {Offer?FString::Printf(TEXT("弹容加基础值的 %d%%，立刻补入"),50*Gain):FString(TEXT("每级增加 50% 基础弹容")),
						TEXT("弹容  ")+Change(Capacity,Capacity+(NextRank-Rank)*Tool(Run.Current).Capacity/2)+TEXT(" 发")};
				}
				case EPerk::Haste:
					return {Data.SecondLine,TEXT("攻速  +")+Change(15*Rank,15*NextRank)+TEXT("%")};
				case EPerk::Thorns:
					return {Data.FirstLine,TEXT("反击伤害为实扣的  ")+Change(3*Rank,3*NextRank)+TEXT(" 倍")};
				case EPerk::ShieldOrb:
					return {Data.SecondLine,TEXT("击败掉球率  ")+Change(Rank?4+4*Rank:0,4+4*NextRank)+TEXT("%")};
				case EPerk::Frost:
					return {Data.SecondLine,TEXT("直击冻结率  ")+Change(Rank?1+2*Rank:0,1+2*NextRank)+TEXT("%")};
				case EPerk::Night:
				{
					const int32 Full=FMath::CeilToInt(Run.MaxHP);
					return {Offer?FString::Printf(TEXT("同时恢复 %d 点生命"),35*Gain):FString(TEXT("获得时恢复生命")),
						TEXT("生命上限  ")+Change(Full,Full+35*Gain)};
				}
				case EPerk::DeathBurst:
					return {TEXT("击败敌人时炸伤周围 3 米"),TEXT("爆炸伤害  ")+Change(Rank*60,NextRank*60)};
				case EPerk::Repair:
					return {TEXT("过关时恢复生命"),TEXT("恢复量  ")+Change(Rank*6,NextRank*6)};
				case EPerk::Power:
					return {TEXT("提高直击伤害"),Offer?FString::Printf(TEXT("加成  +%d%% → +%d%%"),Rank*15,NextRank*15):
						FString::Printf(TEXT("伤害加成  +%d%%"),Rank*15)};
				case EPerk::Precision:
					return {TEXT("命中白色弱点时额外增伤"),Offer?FString::Printf(TEXT("加成  +%d%% → +%d%%"),Rank*35,NextRank*35):
						FString::Printf(TEXT("额外加成  +%d%%"),Rank*35)};
				case EPerk::Drone:
					return {TEXT("跟随你，自动射击 12 米内敌人"),
						TEXT("无人机  ")+Change(Run.DroneCount(),NextRank)+TEXT(" 架")};
				case EPerk::Arc:
					return {TEXT("命中后电击 6 米内的下个敌人"),
						TEXT("最多连跳  ")+Change(Run.ArcCount(),NextRank)+TEXT(" 次")};
				case EPerk::Thunder:
				{
					auto Radius=[](int32 Level){ return Points(FMath::RoundToInt(ThunderReach(Level))); };
					auto Percent=[](int32 Level){ return FMath::RoundToInt(ThunderScale(Level)*100.f); };
					if (!Offer || Rank==0)
					{
						const int32 Level=FMath::Max(1,NextRank);
						return {TEXT("主弹命中弱点，落雷半径 ")+Radius(Level)+TEXT(" 米"),
							FString::Printf(TEXT("造成主弹伤害的 %d%%"),Percent(Level))};
					}
					const FString Now=Radius(Rank),After=Radius(NextRank);
					return {TEXT("落雷半径  ")+(Now==After?Now:Now+TEXT(" → ")+After)+TEXT(" 米"),
						FString::Printf(TEXT("主弹伤害的 %d%% → %d%%"),Percent(Rank),Percent(NextRank))};
				}
				case EPerk::Turret:
					return {TEXT("按 E 放在前方 2 米，优先打首领躯干"),
						TEXT("炮台上限  ")+Change(Rank,NextRank)+TEXT(" 座")};
				case EPerk::SplitShot:
					return {TEXT("向外画弧，4 米后平行飞行"),
						TEXT("副弹伤害 35%    额外 ")+Change(Rank,NextRank)+TEXT(" 束")};
				case EPerk::HeavyShot:
				{
					const float Scale=Run.ProjectileScale(), Next=HeavyMultiplier(NextRank);
					const int32 Now=FMath::RoundToInt(Scale*100.f), After=FMath::RoundToInt(Next*100.f);
					FLines Lines{Data.FirstLine,Offer?FString::Printf(TEXT("尺寸  %d%% → %d%%"),Now,After):
						FString::Printf(TEXT("尺寸  %d%%"),Now)};
					if (Run.Current==ETool::Gemini)
					{
						const float Metres=GeminiSplashRadius(Scale)/100.f;
						if (Offer)
						{
							Lines.Detail=FString::Printf(TEXT("主弹溅射半径  %.1f → %.1f 米"),Metres,GeminiSplashRadius(Next)/100.f);
						}
						else { Lines.Second+=FString::Printf(TEXT("    主弹溅射半径  %.1f 米"),Metres); }
					}
					return Lines;
				}
				case EPerk::Pierce:
					return {Data.SecondLine,TEXT("最多贯穿  ")+Change(Rank,NextRank)+TEXT(" 次")};
				case EPerk::Bounce:
					return {Data.SecondLine,TEXT("最多弹跳  ")+Change(Rank,NextRank)+TEXT(" 次")};
				case EPerk::Orbit:
					return {Data.SecondLine,TEXT("护刃  ")+Change(Run.OrbitCount(),NextRank)+TEXT(" 片")};
				case EPerk::Trail:
				{
					const int32 Level=Offer?NextRank:Rank;
					const auto Radius=[&Run](int32 N){ return Points(FMath::RoundToInt(TrailReach(N)*Run.AreaScale())); };
					const FString After=Radius(Level);
					const int32 Damage=FMath::RoundToInt(TrailDamage(Level));
					if (Offer && Rank>0)
					{
						return {FString::Printf(TEXT("伤害 %d → %d    %.1f → %.1f 秒"),FMath::RoundToInt(Run.TrailHit()),Damage,Run.TrailLifetime(),TrailSeconds(Level)),
							TEXT("半径  ")+Radius(Rank)+TEXT(" → ")+After+TEXT(" 米")};
					}
					return {FString::Printf(TEXT("走过留下 %.1f 秒火路"),TrailSeconds(Level)),
						FString::Printf(TEXT("半径 %s 米    每跳 %d 伤害"),*After,Damage)};
				}
				default: break;
			}
			return {Data.FirstLine,Data.SecondLine};
		}

		struct FOwned
		{
			int32 Id;
			int32 Copies;
		};
		FOwned AwardAt(int32 Recent) const
		{
			const int32 Id=S.Owned[S.Owned.Num()-Recent-1];
			return {Id,S.Rank(EPerk(Id))};
		}

		void AwardIcon(const FOwned& Item,float L,float T,float Scale,bool Highlight=false)
		{
			const C Color=SymbolTone(Item.Id);
			Cut(L,T,Scale,Scale,Highlight?Paper:Lighter,3);
			Cut(L+2,T+2,Scale-4,Scale-4,Navy,2);
			PrintSprite(Artwork(Item.Id),L+4,T+4,(Scale-8)/17.f,Color,Mix(Color,Ink,.45f),Print);
			if (Item.Copies>1)
			{
				const float Width=FMath::Min(Scale,Item.Copies>=10?27.f:17.f);
				Cut(L+Scale-Width,T+Scale-15,Width,16,Gold,2);
				Type(Item.Copies>=100?FString(TEXT("99+")):Number(Item.Copies),L+Scale-Width*.5f,T+Scale-8,Item.Copies>=100?12:14,Navy,true);
			}
		}

		struct FInventoryGrid
		{
			int32 Columns;
			float Icon,Pitch,RowPitch;
			FVector2f Origin;
			FVector2f Cell(int32 K) const { return Origin+FVector2f((K%Columns)*Pitch,(K/Columns)*RowPitch); }
		};

		static FInventoryGrid DraftGrid(int32 Count)
		{
			// Even rows leave enough clearance for the route and hover panel.
			static_assert(CardCount<=38);
			if (Count>19) { return {(Count+1)/2,34,40,37,FVector2f(120,-34)}; }
			return {19,37,Count>15?40.f:43.f,0,FVector2f(120,-19)};
		}

		// Reuse the heading while a collected item is under the pointer.
		// The offer and its hit regions stay put while comparing two effects.
		bool ChoiceStrip(float L,float V)
		{
			const int32 Shown=S.Owned.Num();
			const FInventoryGrid Grid=DraftGrid(Shown);
			const bool Dense=Shown>15;
			const auto Pointer=R.Mouse();
			int32 Hovered=INDEX_NONE;
			Type(FString::Printf(TEXT("已有 %d 项"),Shown),L,Dense?V-11:V,18,Dust);
			for (int32 K=0;K<Shown;++K)
			{
				const auto P=Grid.Cell(K);
				const float A=L+P.X,B=V+P.Y;
				const bool On=Pointer.X>=A && Pointer.X<A+Grid.Icon && Pointer.Y>=B && Pointer.Y<B+Grid.Icon;
				if (On) { Hovered=K; }
				AwardIcon(AwardAt(K),A,B,Grid.Icon,On);
			}
			if (Shown==0) { return false; }
			Type(TEXT("悬停查看"),Dense?L:L+128+Shown*Grid.Pitch,Dense?V+11:V,16,Dust);
			if (Hovered==INDEX_NONE) { return false; }
			const auto Item=AwardAt(Hovered);
			const auto Lines=CardLines(S,Item.Id,false);
			const C Tone=ToneFor(Item.Id);
			Cut(L,V-118,836,83,Ink,6);
			AwardIcon(Item,L+12,V-108,63,true);
			Bold(Card(Item.Id).Title,L+93,V-94,23,Tone);
			Type(FString::Printf(TEXT("已获得    %d 级"),Item.Copies),L+93,V-60,17,Dust);
			Rect(L+289,V-104,2,55,Line);
			Type(Lines.First,L+313,V-94,19,Text);
			Bold(Lines.Second,L+313,V-60,20,Tone);
			return true;
		}

		// All menu coordinates below are the same design units as Mouse().
		// No binding required. The sheet reveals details in the space normally
		// occupied by the stats, so an item never covers the one next to it.
		bool InspectAwards(float L,float T)
		{
			if (S.Owned.IsEmpty()) { return false; }
			const auto Mouse=R.Mouse();
			int32 Hovered=INDEX_NONE;
			// Long endless runs use two full rows of icons. Hovering any icon
			// shows the same title, rank and effect as during the draft.
			const int32 Count=S.Owned.Num();
			const bool Dense=Count>15;
			const bool IconsOnly=Count>21;
			const int32 Columns=Dense?7:5;
			const float Start=Dense?61.f:187.f,Pitch=Dense?119.f:142.f,Width=Pitch-5.f;
			if (Dense)
			{
				Type(FString::Printf(TEXT("强化  %d 项     悬停看效果"),Count),L+448,T+51,17,SoftPrint);
			}
			else
			{
				Type(FString::Printf(TEXT("强化  %d 项"),Count),L+61,T+376,18,Text);
				Type(TEXT("悬停看效果"),L+61,T+412,16,Dust);
			}
			for (int32 K=0;K<Count;++K)
			{
				const auto Award=AwardAt(K);
				if (IconsOnly)
				{
					const int32 Across=(Count+1)/2;
					const float A=L+61+(K%Across)*44,B=T+348+(K/Across)*49;
					const bool On=Mouse.X>=A && Mouse.X<A+41 && Mouse.Y>=B && Mouse.Y<B+41;
					if (On) { Hovered=K; }
					AwardIcon(Award,A,B,41,On);
					continue;
				}
				const float A=L+Start+K%Columns*Pitch;
				const float B=T+348+(K/Columns)*37;
				const bool On=Mouse.X>=A && Mouse.X<A+Width && Mouse.Y>=B && Mouse.Y<B+33;
				if (On) { Hovered=K; Cut(A,B,Width,33,Paper,3); }
				AwardIcon(Award,A+2,B+1,31,On);
				const TCHAR* Title=Card(Award.Id).Title;
				Type(Title,A+39,B+16,FMath::Min(16.f,(Width-40)/FCString::Strlen(Title)),On?Navy:ToneFor(Award.Id));
			}
			if (Hovered==INDEX_NONE) { return false; }
			const auto Item=AwardAt(Hovered);
			const auto& Info=Card(Item.Id);
			const auto Lines=CardLines(S,Item.Id,false);
			const C Color=ToneFor(Item.Id);
			Cut(L+52,T+218,850,120,Navy,5);
			AwardIcon(Item,L+69,T+237,80,true);
			Bold(Info.Title,L+174,T+251,25,Color);
			Type(Item.Copies>1?FString::Printf(TEXT("当前 %d 级"),Item.Copies):FString(TEXT("已获得")),L+174,T+296,17,Dust);
			Rect(L+350,T+234,2,86,Lighter);
			Type(Lines.First,L+376,T+253,20,Text);
			Bold(Lines.Second,L+376,T+294,21,Color);
			return true;
		}

		static FString CardTag(const FSimulation& Run,int32 Id)
		{
			if (Run.StarterPage())
			{
				if (Id==int32(EPerk::Drone)) { return TEXT("跟随射击"); }
				if (Id==int32(EPerk::Arc)) { return TEXT("连跳清群"); }
				if (Id==int32(EPerk::Turret)) { return TEXT("手动放置"); }
			}
			if (Id==int32(EPerk::Drone)) { return TEXT("无人机群"); }
			if (Id==int32(EPerk::Arc) || Id==int32(EPerk::Thunder)) { return TEXT("闪电强化"); }
			if (Id==int32(EPerk::Turret)) { return TEXT("炮台强化"); }
			return FString(GroupName[Family(Id)])+TEXT("强化");
		}

		struct FOfferPrint
		{
			int32 Grade,Gain,Level;
			FString Label() const
			{
				if (!Grade) { return FString(); }
				return FString::Printf(TEXT("%s  +%d"),Grade==3?TEXT("黄金"):Grade==2?TEXT("白银"):TEXT("青铜"),Gain);
			}
			C Metal() const { return Grade==3?Gold:Grade==2?C(208,230,251):C(255,165,109); }
		};
		static FOfferPrint PrintOffer(const FSimulation& Run,int32 Slot)
		{
			const int32 Id=Run.Offer[Slot],Gain=Run.OfferGain(Slot);
			return {Stackable(Id)?Run.OfferRanks[Slot]:0,Gain,Run.Rank(EPerk(Id))+Gain};
		}
		void Ticket(float A,float B,int32 Id,int32 Slot,bool On)
		{
			const auto& Info=Card(Id);
			const auto Offer=PrintOffer(S,Slot);
			const auto Lines=CardLines(S,Id,true,Offer.Gain);
			const int32 Group=Family(Id);
			const C Color=ToneFor(Id);
			const C Back=On?Text:Paper;
			const C Dye=Id==int32(EPerk::Drone)?Dyes[2]:
				Id==int32(EPerk::Turret)?Dyes[1]:Dyes[Group];
			const C Trim=On?Color:Fold;
			const float Lift=On?6:0;
			// The scalloped edges are outside the sign's printed area. The
			// original hit rectangle stays fixed when the ticket rises.
			Cut(A,B+9,406,315,Alpha(Navy,208),9);
			B-=Lift;
			if (On) { Cut(A-5,B-5,416,325,Color,9); }
			Rect(A+6,B+4,394,307,Back);
			for(int N=0;N<19;++N)
			{
				Rect(A+16+N*20,B,14,6,Back);
				Rect(A+16+N*20,B+309,14,6,Back);
			}
			for(int N=0;N<15;++N)
			{
				Rect(A,B+11+N*20,7,13,Back);
				Rect(A+399,B+11+N*20,7,13,Back);
			}
			Rect(A+14,B+14,378,138,Color);
			Rect(A+14,B+147,378,5,Mix(Color,Dye,.38f));
			// A two-colour print of the perk's effect or the actual payload.
			for(int N=0;N<3;++N)
			{
				const float D=20+N*14;
				Rect(A+257-D,B+47+N*13,D+24,5,Mix(Color,Dye,.18f));
			}
			if (Id>=int32(EPerk::SplitShot))
			{
				Cut(A+230,B+25,148,112,Ink,9);
				Rect(A+239,B+130,130,4,Navy);
				const C Symbol=SymbolTone(Id);
				PrintSprite(Artwork(Id),A+257,B+33,5.5f,Symbol,Mix(Symbol,Ink,.44f),Print);
				Spark(A+221,B+43,2,Text);
			}
			else
			{
				Spark(A+367,B+35,3,Text);
				Spark(A+247,B+112,2,Text);
				const bool bRedIcon=Group==1 || Id==int32(EPerk::Night);
				PrintSprite(Artwork(Id),A+258,B+30,5.8f,
					bRedIcon?Coral:Gold,bRedIcon?C(194,46,57):C(212,105,40),Print);
			}
			Key(Number(Slot+1),A+34,B+33,41,Text,Navy);
			if (Offer.Grade)
			{
				Cut(A+86,B+31,130,36,Navy,4);
				for (int32 N=0;N<Offer.Grade;++N)
				{
					Rect(A+96+N*6,B+51-N*4,4,7+N*4,Offer.Metal());
				}
				Bold(Offer.Label(),A+121,B+48,19,Offer.Metal());
				Rect(A+238,B+130,132,4,Offer.Metal());
			}
			else { Bold(CardTag(S,Id),A+89,B+48,19,Print); }
			Bold(Info.Title,A+32,B+105,FMath::Min(36.f,190.f/FCString::Strlen(Info.Title)),Navy);
			const bool ShowDetail=!Lines.Detail.IsEmpty();
			Type(Lines.First,A+32,B+(ShowDetail?177:191),CardTextSize(Lines.First,22,342),Print,false,false,false);
			Bold(Lines.Second,A+32,B+(ShowDetail?209:232),CardTextSize(Lines.Second,22,342),Dye);
			if (ShowDetail) { Bold(Lines.Detail,A+32,B+241,CardTextSize(Lines.Detail,21,342),Dye); }
			Perforate(A+33,B+264,344,Trim,12);
			const TCHAR* Combo=S.ComboHint(Id);
			const bool HasCombo=Combo && *Combo;
			const int32 Rank=S.Rank(EPerk(Id));
			if (HasCombo)
			{
				Spark(A+37,B+286,3,Dye);
				Bold(Combo,A+54,B+286,CardTextSize(Combo,17,240),Dye);
			}
			else if (RankLimit(Id)>1 && RankLimit(Id)<MAX_int32)
			{
				const int32 Level=Offer.Level;
				Bold(FString::Printf(TEXT("选后   %d / %d 级"),Level,RankLimit(Id)),A+33,B+286,17,Dye);
				const int32 Pitch=FMath::Min(22,126/RankLimit(Id));
				for (int32 K=0;K<RankLimit(Id);++K)
				{
					Rect(A+168+K*Pitch,B+281,Pitch-3,9,K<Rank?Dye:K<Level?Color:Fold);
				}
			}
			else if (Offer.Grade)
			{
				Bold(FString::Printf(TEXT("选后    %d 级"),Offer.Level),A+33,B+286,17,Dye);
			}
			if (On)
			{
				Cut(A+302,B+271,76,30,Navy,4);
				Type(TEXT("选择"),A+329,B+285,17,Text,true);
				Arrow(A+356,B+286,2,Color);
			}
			else { Arrow(A+355,B+285,2.5f,Dye); }
		}

		static FString LifeText(float Value)
		{
			// Keep fractional costs visible, including the last fraction above 1 HP.
			FString Digits=FString::SanitizeFloat(Value,0);
			if ((Value>0.f && Digits==TEXT("0")) || (Value>1.f && Digits==TEXT("1")))
			{
				Digits=FString::Printf(TEXT("%.7f"),Value);
			}
			return Digits;
		}

		static FString RerollLabel(const FSimulation& Run)
		{
			if (Run.Tickets>0) { return TEXT("免费重抽  1 次"); }
			if (!Run.CanReroll()) { return TEXT("生命不足，无法重抽"); }
			return TEXT("重抽  消耗 ")+LifeText(Run.RerollCost())+TEXT(" 点生命");
		}

		void RerollButton(int32 Hover)
		{
			const FBox2D Area=FPixelRun::RerollBounds(R.Layout);
			const float L=Area.Min.X,B=Area.Min.Y;
			const bool Enabled=S.CanReroll();
			const FString Label=RerollLabel(S);
			Cut(L,B,Area.GetSize().X,Area.GetSize().Y,Hover==10 && Enabled?Lighter:Ink,7);
			Key(TEXT("Tab"),L+20,B+26,53,Enabled?Navy:Dust,Enabled?Text:Lighter);
			Type(Label,L+91,B+41,CardTextSize(Label,20,284),!Enabled?Dust:S.Tickets?Mint:Coral);
		}

		FString Resources() const
		{
			return FString::Printf(TEXT("生命 %s / %d     护盾 %d     弹药 %d / %d"),
				*LifeText(S.HP),FMath::CeilToInt(S.MaxHP),FMath::CeilToInt(S.Shield),
				S.Count(),S.Capacity());
		}

		static FString RewardProgress(const FSimulation& Run)
		{
			return Run.BossPick>0?FString::Printf(TEXT("首领奖励    第 %d/2 次"),Run.BossPick):FString();
		}

		void Cards()
		{
			const int Hover=R.Hover();
			const float L=X-645;
			Rect(0,0,W,H,Alpha(Navy,214));
			Picture(StoryArt().Visor,L,Y+328,54);
			Type(TEXT("安卡希雅的 VR 测试"),L+72,Y+344,18,Dust);
			RerollButton(Hover);
			if (S.InWaveDraft())
			{
				Type(FString::Printf(TEXT("%s    第 1 波       %s"),Zone(S.Room),*Resources()),L,Y-311,21,Mint);
				Bold(S.StarterPage()?TEXT("选一种流派"):TEXT("选强化"),L-3,Y-239,48,Text);
				if (S.BuildDraft() && S.Stats.OpeningCard!=INDEX_NONE)
				{
					const int32 Id=S.Stats.OpeningCard;
					AwardIcon({Id,S.Rank(EPerk(Id))},L+307,Y-261,45);
					Type(FString::Printf(TEXT("已有  %s"),Card(Id).Title),L+367,Y-239,21,ToneFor(Id));
				}
				for (int32 I=0;I<3;++I) { Ticket(L+I*430,Y-162,S.Offer[I],I,Hover==I); }
				SoundStatus(X+520,Y+237);
				return;
			}
			Type(FString::Printf(TEXT("%s   %s已通过       %s"),*StageLabel(),Zone(S.Room),*Resources()),L,Y-363,21,Mint);
			if (!ChoiceStrip(L,Y-218))
			{
				Bold(TEXT("选 1 项强化"),L-3,Y-297,48,Text);
			}
			const float Next=X+252;
			const bool Final=S.Room==CampaignRooms-1;
			if (S.BossPick>0)
			{
				Bold(RewardProgress(S),Next,Y-356,25,Gold);
				if (!Final) { Route(Next,Y-304,353,S.Room+1); }
			}
			else if (S.IsEndless())
			{
				Type(TEXT("下一波"),Next,Y-356,19,Dust);
				Bold(FString::Printf(TEXT("无尽  %d    %s"),S.EndlessWave()+1,Zone(S.Room+1)),Next+85,Y-357,22,Text);
			}
			else if (!Final)
			{
				Type(TEXT("下一关"),Next,Y-356,19,Dust);
				Bold(FString::Printf(TEXT("%02d   %s"),S.Room+2,Zone(S.Room+1)),Next+85,Y-357,24,Text);
				Route(Next,Y-304,353,S.Room+1);
			}
			Type(FString::Printf(TEXT("当前武器    %s"),Tool(S.Current).Name),Next,Y-227,18,Dust);
			for (int32 i=0;i<3;++i)
			{
				const int32 Id=S.Offer[i];
				if (Id>=0) { Ticket(L+i*430,Y-162,Id,i,Hover==i); }
			}

			const float B=Y+199;
			if (S.CanRequest())
			{
				Cut(X+87,B,536,84,S.bRequest?Gold:Hover==4?Lighter:Ink,7);
				Key(TEXT("G"),X+108,B+26,42,S.bRequest?Text:Gold,S.bRequest?Navy:Lighter);
				Bold(S.bRequest?TEXT("已开启下关挑战   再按取消"):TEXT("开启下关挑战"),X+167,B+24,20,S.bRequest?Navy:Gold);
				Type(S.Room==1?TEXT("多 1 只红蜂   过关 +300 分   最先击败红蜂再加 200 分"):
					TEXT("多 1 只红蜂   过关 +300 分"),X+167,B+56,17,S.bRequest?Print:Text);
			}
			SoundStatus(X+520,Y+346);
		}

		void Recap()
		{
			const auto& Stats=S.Stats;
			const bool Paused=R.bPause;
			const bool Win=!Paused && S.CanStartEndless();
			const bool Tide=S.Current==ETool::Tide;
			const float L=X-477,T=Y-318;
			const C Color=Paused?Blue:(Win?Mint:Coral);
			const int Hover=R.Hover();
			Rect(0,0,W,H,Alpha(Navy,190));
			Cut(L+8,T+11,954,646,Alpha(Navy,180),9);
			Cut(L,T,954,646,Ink,9);
			Rect(L,T+9,954,188,Paper);
			Cut(L,T,954,23,Paper,9);
			for (int I=0;I<39;++I) { Rect(L+12+I*24,T+196,13,6,Paper); }
			Cut(L+58,T+34,142,34,Print,4);
			Bold(Paused?TEXT("操作说明"):TEXT("VR 测试报告"),L+129,T+51,19,Text,true);
			Type(FString::Printf(TEXT("本局编号   %06d"),S.Seed),L+223,T+51,19,SoftPrint);
			Bold(Paused?TEXT("测试暂停"):Win?TEXT("测试通关"):S.IsEndless()?TEXT("无尽测试结束"):TEXT("本次测试结束"),L+55,T+111,43,Navy);
			const FString Caption=FString::Printf(TEXT("%s     %s     %s"),*StageLabel(),Zone(S.Room),Tool(S.Current).Name);
			Type(!Paused && !Win?FString(TEXT("挑战失败    "))+Caption:Caption,
				L+59,T+165,18,!Paused && !Win?C(159,55,46):Print);
			if (Paused)
			{
				Picture(StoryArt().Visor,L+554,T+67,112);
				Bold(TEXT("安卡希雅的 VR 测试"),L+699,T+89,20,Print);
				Type(TEXT("试玩员　瑟瑞斯"),L+699,T+124,18,SoftPrint);
			}
			else
			{
				Cut(L+452,T+34,459,132,Ink,8);
				Picture(StoryArt().Anka,L+461,T+42,116);
				Bold(TEXT("安卡希雅"),L+589,T+62,20,Gold);
				Type(Win?TEXT("奶茶和布丁都给你留着。"):S.IsEndless()?TEXT("这份记录，"):TEXT("这次也算！奶茶照给，"),
					L+589,T+100,20,Text);
				Type(Win?TEXT("还想试试无尽模式吗？"):S.IsEndless()?TEXT("我得好好研究一下。"):TEXT("要再来一局吗？"),
					L+589,T+133,20,Text);
			}

			const bool Inspect=InspectAwards(L,T);
			if (!Inspect && Paused)
			{
				Type(TEXT("WASD  移动    空格  跳跃    Shift  闪避    左键  射击    F  拾取武器卡，保留强化"),L+60,T+230,18,Text);
				Key(TEXT("R"),L+60,T+250,36,Navy,Mint);
				Bold(TEXT("换弹"),L+109,T+265,20,Mint);
				const FString ReloadInfo=S.Refill>0?
					FString::Printf(TEXT("%s    总长 %.2f 秒"),*ReloadCountdown(S.Refill),S.RefillSpan):
					FString::Printf(TEXT("总长 %.2f 秒"),S.RefillTime());
				Type(ReloadInfo,L+182,T+265,18,Text);
				if (S.TurretCount()>0)
				{
					Key(TEXT("E"),L+532,T+250,36,Navy,Gold);
					Bold(TEXT("前方放置炮台"),L+580,T+265,20,Gold);
					Type(FString::Printf(TEXT("已放置 %d / %d"),S.Turrets.Num(),S.TurretCount()),L+730,T+265,18,Text);
				}
				Type(Resources(),L+60,T+306,18,Mint);
			}
			else if (!Inspect)
			{
				const FString Values[]={Number(Stats.Score),Clock(Stats.Time),Number(Stats.Kills),Number(Stats.SupplyTaken),
					Number(Tide?Stats.VortexShots:Stats.Criticals)};
				const TCHAR* Names[]={TEXT("得分"),TEXT("用时"),TEXT("击败敌人"),TEXT("获得补给"),Tide?TEXT("发射水龙卷"):TEXT("弱点命中")};
				for (int32 i=0;i<5;++i)
				{
					Type(Names[i],L+61+i*168,T+233,17,Dust);
					Type(Values[i],L+61+i*168,T+268,Values[i].Len()>7?26:32,i==0?Gold:Text);
				}
				Type(FString::Printf(TEXT("最高分  %d    %s%s"),R.Record,
					Win?TEXT("继续无尽，保留本局武器、强化与得分。"):
						TEXT("重新挑战保留局号和开局武器，强化重新选。"),R.bAssisted?TEXT("   已用辅助"):TEXT("")),
					L+61,T+315,17,Dust);
			}
			if (S.Owned.IsEmpty())
			{
				Type(TEXT("尚未获得强化"),L+61,T+378,19,Text);
			}
			Perforate(L+61,T+468,830,Line,17);
			const TCHAR* Keys[]={Paused?TEXT("P"):TEXT("Enter"),TEXT("N"),TEXT("H")};
			const TCHAR* Actions[]={Paused?TEXT("继续游戏"):Win?TEXT("继续无尽"):TEXT("重新挑战"),Paused?TEXT("从头重来"):TEXT("新开一局"),TEXT("返回大厅")};
			for (int i=0;i<3;++i)
			{
				const float A=X-405+i*277;
				const bool On=Hover==i+5 || (i==0 && Hover<5);
				const C Stock=On?(Win && i==0?Mint:Paper):Lighter;
				Cut(A,Y+177,259,77,On?Fold:Navy,7);
				Cut(A,Y+171,259,78,Stock,7);
				const bool Wide=!Paused && i==0;
				Key(Keys[i],A+(Wide?29:39),Y+194,Wide?68:40,On?Text:Color,On?Print:Ink);
				Bold(Actions[i],A+(Wide?115:95),Y+209,21,On?Navy:Text);
			}
			if (Paused) { Controls(L+61,T+601); }
			SoundStatus(Paused?L+575:X-148,T+601);
			Type(TEXT("Q  退出游戏"),Paused?L+771:X+52,T+601,17,Dust);
		}

		// Keep the two launch sides aligned with the model. The smaller
		// segments below them represent the expanded magazine in firing order.
		void ChargeRail(float L,float T)
		{
			const int32 Capacity=S.Capacity();
			const C Tone=S.LastFilled<.14f?Text:Tools[int32(S.Current)];
			if (S.Current==ETool::Gemini)
			{
				for (int Lane=0;Lane<2;++Lane)
				{
					const bool Charged=FShiftRig::CoinReady(S,Lane);
					const float A=L+Lane*145;
					Cut(A,T,133,Capacity>2?6:10,Charged?Tone:Lighter,2);
					if (Charged && int32(S.RightCoin())==Lane) { Rect(A+52,T-3,29,3,Text); }
					if (!Charged && Capacity==2) { Perforate(A+7,T+4,118,Line,10); }
				}
				if (Capacity>2)
				{
					const float Width=282.f/Capacity;
					for (int32 I=0;I<Capacity;++I) { Rect(L+I*Width,T+8,Width-4,4,I<S.Count()?Tone:Lighter); }
				}
				return;
			}
			constexpr int Segments=6;
			for (int Segment=0;Segment<Segments;++Segment)
			{
				const float Fraction=FMath::Clamp(float(S.Count()*Segments)/Capacity-Segment,0.f,1.f);
				const float A=L+Segment*47;
				Rect(A,T,43,10,Lighter);
				Rect(A,T,43*Fraction,10,Tone);
				// Clip individual notches to their group even at 9, 15, 27 or 45 shots.
				for (int I=1;I<Capacity;++I)
				{
					const float At=float(I*Segments)/Capacity-Segment;
					if (At>0.f && At<1.f) { Rect(A+43*At,T+5,1.5f,5,Navy); }
				}
			}
		}

		bool RushBonus() const { return S.Room==2 && S.bExpress; }

		const FParcel* Assisted=nullptr;
		void SelectionCorners(float A,float B,float Half,float Height=14.f)
		{
			// Folded corners mark the selected health bar even in grayscale.
			for (int SX:{-1,1})
			{
				for (int SY:{-1,1})
				{
					const float Edge=A+Half*SX,Base=B+Height*SY;
					Rect(Edge-(SX>0?8:1),Base-1,9,3,Blue);
					Rect(Edge-1,Base-(SY>0?7:1),3,8,Blue);
				}
			}
		}

		static bool GuardsRemain(const FSimulation& Run) { return IsBossRoom(Run.Room) && Run.bBossDown && Run.Remaining()>0; }
		static FString WaveCaption(const FSimulation& Run)
		{
			if (GuardsRemain(Run)) { return FString::Printf(TEXT("剩 %d 个护卫"),Run.Remaining()); }
			if (Run.IsEndless()) { return FString::Printf(TEXT("剩 %d 个敌人"),Run.Remaining()); }
			return FString::Printf(TEXT("%s %d/%d   剩 %d 个"),IsBossRoom(Run.Room)?TEXT("阶段"):TEXT("波次"),
				Run.Wave+1,WavesInRoom(Run.Room),Run.Remaining());
		}
		bool DualReward() const { return R.SupplyRewardTime>0 && R.SupplyHeal>0 && R.SupplyShield>0; }

		// All combat announcements share this region. Book the same bounds
		// before projecting damage numbers, enemy bars and supply markers.
		static FBox2f BannerBounds(float Width,float Height)
		{
			const FVector2f Mid(Width*.5f,Height*.22f);
			const FVector2f Half(200,48);
			return FBox2f(Mid-Half,Mid+Half);
		}

		void Banner(const FString& Sender,const FString& Message,const FSprite& Badge)
		{
			const auto Bounds=BannerBounds(W,H);
			const float L=Bounds.Min.X,T=Bounds.Min.Y;
			Cut(L+38,T+19,362,64,Alpha(Navy,208),6);
			Cut(L+38,T+16,362,64,Ink,6);
			Rect(L+100,T+29,2,38,Lighter);
			constexpr float Scale=96.f/FMath::Max(ShiftAnkaNotice::Width,ShiftAnkaNotice::Height);
			ShiftAnkaNotice::DrawPortrait([&](int32 PX,int32 PY,int32 PW,int32 PH,FColor Color)
			{
				Rect(L+PX*Scale,T+PY*Scale,PW*Scale,PH*Scale,Color);
			});
			Bold(Sender,L+116,T+48,CardTextSize(Sender,26.f,52.f),Gold);
			Bold(Message,L+172,T+48,CardTextSize(Message,26.f,164.f),Text);
			PrintSprite(Badge,L+348,T+31,2,Mint,C(18,124,137));
		}

		void SupplyNotice()
		{
			if (R.SupplyTime>0) { Banner(TEXT("安卡"),TEXT("给你送补给了"),ShiftLetterpress::SupplyChute); }
		}

		static FString GainText(ESupply Supply,float Amount)
		{
			const int32 Hundredths=FMath::RoundToInt(Amount*100.f);
			if ((Supply!=ESupply::Health && Supply!=ESupply::Shield) || Hundredths<=0) { return {}; }
			return FString(TEXT("+"))+Points(Hundredths);
		}

		void SupplyReward(float L,float B)
		{
			if (R.SupplyRewardTime<=0) { return; }
			const float Fade=FMath::Clamp(R.SupplyRewardTime/.16f,0.f,1.f);
			for (int32 I=0;I<2;++I)
			{
				const FString Caption=I?GainText(ESupply::Shield,R.SupplyShield):GainText(ESupply::Health,R.SupplyHeal);
				if (Caption.IsEmpty()) { continue; }
				const float Top=B-42-5*(1-Fade)-(I && R.SupplyHeal>0?37:0);
				const C Tone=Alpha(I?Blue:Mint,int32(255*Fade));
				Cut(L+183,Top,131,32,Alpha(Navy,int32(225*Fade)),4);
				PrintSprite(I?ShiftLetterpress::Shield:ShiftLetterpress::Heart,L+194,Top+5,2,Tone,Mix(Tone,Navy,.35f));
				Type(Caption,L+280,Top+15,Caption.Len()>5?16:19,Tone,true);
			}
		}

		// Centre on the sight in the same 1600 x 900 space as the reticle.
		static FBox2f ReloadBounds(float AimX,float AimY)
		{
			const FVector2f Centre(AimX,AimY+120.f),Half(60.f,21.f);
			return FBox2f(Centre-Half,Centre+Half);
		}

		void ReloadMeter(const FBox2f& Bounds)
		{
			const float L=Bounds.Min.X,T=Bounds.Min.Y;
			const C Tint=S.Count()>0?Blue:Gold;
			const int32 Hundredths=FMath::Max(1,FMath::RoundToInt(S.Refill*100.f));
			Cut(L,T,120,42,Alpha(Navy,221),5);
			PrintSprite(ShiftLetterpress::ReloadArrow,L+18,T+4,2,Tint,Line);
			Digits(Hundredths/100,1,L+46,T+7,2,Text);
			Rect(L+59,T+18,3,3,Text);
			Digits(Hundredths%100,2,L+66,T+7,2,Text);
			PrintSprite(ShiftLetterpress::Seconds,L+92,T+11,2,Dust,Line);

			// A continuous time track, distinct from the segmented ammo lamps.
			const float Fill=104.f*FMath::Clamp(S.Progress(),0.f,1.f);
			Rect(L+8,T+29,104,7,Lighter);
			Rect(L+8,T+29,Fill,7,Tint);
			Rect(L+8,T+29,Fill,2,Mix(Tint,Text,.40f));
			if (Fill>=3.f) { Rect(L+8+Fill-3,T+29,3,7,Text); }
		}

#if !UE_BUILD_SHIPPING
		void GMButton(const ShiftGMPanel::FControl& Control,const FVector2D& Pointer)
		{
			using namespace ShiftGMPanel;
			const int32 Id=Control.Index;
			FString Label;
			C Hue=Blue;
			bool Selected=false;
			switch (Control.Action)
			{
				case EAction::Resume: Label=TEXT("Tab    返回靶场"); Hue=Mint; Selected=true; break;
				case EAction::Restart: Label=TEXT("N    重新开始"); break;
				case EAction::Exit: Label=TEXT("Q    退出"); Hue=Coral; break;
				case EAction::Revive: Label=TEXT("Enter    满血复活"); Hue=Mint; Selected=true; break;
				case EAction::ResetMeter: Label=TEXT("清零"); break;
				case EAction::Equip:
					Label=Tool(ETool(Id)).Name; Hue=Tools[Id]; Selected=Id==int32(S.Current); break;
				case EAction::Spawn:
					Label=Enemies[Id].Title(); Hue=Enemies[Id].Type==EKind::Boss?Violet:Text; break;
				case EAction::Freeze:
					Label=S.GM.bFrozen?TEXT("冻结 AI   开"):TEXT("冻结 AI   关");
					Selected=S.GM.bFrozen; break;
				case EAction::Infinite:
					Label=S.GM.bInfinite?TEXT("敌人无限血   开"):TEXT("敌人无限血   关");
					Hue=Mint; Selected=S.GM.bInfinite; break;
				case EAction::Clear: Label=TEXT("清场"); Hue=Coral; break;
				case EAction::Add: Label=TEXT("+"); Hue=Mint; break;
				case EAction::Subtract: Label=TEXT("−"); break;
				case EAction::Remove: Label=TEXT("移除"); Hue=Coral; break;
				default: return;
			}
			const bool Can=Enabled(S,Control);
			const bool On=Selected || (Can && Control.Box.IsInsideOrOn(Pointer));
			const auto D=Control.Box.GetSize(),P=Control.Box.Min;
			const float Font=Control.Action==EAction::Add || Control.Action==EAction::Subtract?27.f:19.f;
			Cut(P.X,P.Y,D.X,D.Y,On?Hue:Can?Lighter:Navy,4);
			Type(Label,P.X+D.X*.5,P.Y+D.Y*.5-1,CardTextSize(Label,Font,D.X-10),On?Navy:Can?Hue:Line,true);
		}
		void GMPanel()
		{
			using namespace ShiftGMPanel;
			const bool Lost=S.State==EState::Defeat;
			const FVector2D Pointer=R.Mouse(),Base=Origin(R.Layout);
			const float L=Base.X,T=Base.Y;
			const auto Damage=FString::Printf(TEXT("%.1f"),S.GM.Damage);
			const auto Rate=FString::Printf(TEXT("%.1f"),S.GM.DPS());
			Rect(0,0,W,H,Alpha(Navy,209));
			if (Lost)
			{
				Cut(X-375,Y-142,750,284,Ink,10);
				Bold(TEXT("靶场    本次倒下"),X,Y-89,33,Coral,true);
				Type(TEXT("伤害  ")+Damage+TEXT("       DPS  ")+Rate,X,Y-32,22,Text,true);
				Type(TEXT("复活保留武器、强化与统计，并清空场上敌人"),X,Y+12,18,Dust,true);
			}
			else
			{
				Cut(L,T,1512,832,Navy,10);
				Cut(L,T,1512,82,Ink,10);
				Bold(TEXT("07    训练靶场"),L+24,T+41,30,Paper);
				Type(TEXT("GM    已暂停"),L+273,T+41,20,Mint);
				Type(Resources(),L+481,T+41,18,Text);
				Rect(L+406,T+102,2,700,Lighter);
				Type(TEXT("总伤害"),L+24,T+109,17,Dust);
				Type(TEXT("DPS"),L+155,T+109,17,Dust);
				Bold(Damage,L+24,T+143,CardTextSize(Damage,25,121),Gold);
				Bold(Rate,L+155,T+143,CardTextSize(Rate,25,118),Mint);
				Type(FString::Printf(TEXT("%.1f 秒"),S.GM.Seconds),L+338,T+164,16,Dust,true);
				Type(TEXT("武器"),L+24,T+193,19,Blue);
				Type(TEXT("准星前放置"),L+24,T+299,19,Blue);
				Type(FString::Printf(TEXT("场上 %d"),S.Remaining()),L+326,T+299,17,Dust,true);
				Type(TEXT("敌人状态"),L+24,T+602,19,Blue);
				Type(R.GMStatus,L+25,T+783,CardTextSize(R.GMStatus,18,362),Gold);
				Bold(FString::Printf(TEXT("强化    %d 项"),CardCount),L+422,T+108,21,Text);
				Type(TEXT("当前等级 / 上限"),L+623,T+108,17,Dust);
				int32 Focus=INDEX_NONE;
				for (int32 Id=0;Id<CardCount;++Id)
				{
					const auto At=Base+Row(Id);
					const bool Hovering=FBox2D(At,At+FVector2D(348,51)).IsInsideOrOn(Pointer);
					const int32 Rank=S.Rank(EPerk(Id)),Limit=RankLimit(Id);
					if (Hovering) { Focus=Id; }
					Cut(At.X,At.Y,348,51,Hovering?Lighter:Ink,4);
					const C Symbol=SymbolTone(Id);
					PrintSprite(Artwork(Id),At.X+6,At.Y+8,2,Symbol,Mix(Symbol,Ink,.44f),Print);
					const FString Title=Card(Id).Title;
					Type(Title,At.X+46,At.Y+25,CardTextSize(Title,19,84),Rank?Text:Dust);
					const FString Copies=Limit==MAX_int32?Number(Rank):FString::Printf(TEXT("%d/%d"),Rank,Limit);
					Type(Copies,At.X+159,At.Y+25,CardTextSize(Copies,17,52),Rank?Mint:Dust,true);
				}
				Perforate(L+425,T+768,1060,Line,13);
				if (Focus!=INDEX_NONE)
				{
					const FCard& Info=Card(Focus);
					Bold(Info.Title,L+425,T+796,19,SymbolTone(Focus));
					Type(Info.FirstLine,L+572,T+796,CardTextSize(Info.FirstLine,18,406),Text);
					Type(Info.SecondLine,L+1001,T+796,CardTextSize(Info.SecondLine,18,473),Dust);
				}
			}
			Visit(R.Layout,Lost,[&](const FControl& Control){ GMButton(Control,Pointer); });
		}
		void GMMeter(float L,float T)
		{
			Cut(L,T,289,83,Alpha(Navy,226),6);
			Key(TEXT("Tab"),L+11,T+12,52,Navy,Mint);
			Type(TEXT("靶场"),L+37,T+60,16,Mint,true);
			const FString Damage=FString::Printf(TEXT("伤害    %.1f"),S.GM.Damage);
			const FString DPS=FString::Printf(TEXT("DPS    %.1f"),S.GM.DPS());
			Type(Damage,L+80,T+23,CardTextSize(Damage,19,202),Text);
			Type(DPS,L+80,T+57,CardTextSize(DPS,19,202),Gold);
			Cut(W-342,T,298,51,Alpha(Navy,226),6);
			Type(FString::Printf(TEXT("%.1f 秒"),S.GM.Seconds),W-327,T+25,18,Dust);
			Type(FString::Printf(TEXT("敌人  %d"),S.Remaining()),W-210,T+25,18,Text);
			Key(TEXT("P"),W-90,T+10,33,Dust);
		}
#endif
		void StageMeter(float L,float T,C Slate)
		{
			const bool Endless=S.IsEndless();
			const bool BossRoom=IsBossRoom(S.Room);
			const C Accent=Endless?Gold:BossRoom?Violet:ZoneColor[ArenaIndex(S.Room)];
			Cut(L,T,289,83,Slate,6);
			Cut(L,T,76,83,Accent,6);
			Rect(L+67,T,10,83,Accent);
			if (Endless)
			{
				Bold(TEXT("无尽"),L+38,T+25,21,Navy,true);
				const int32 Index=S.EndlessWave();
				Type(Number(Index),L+38,T+56,Index>=10000?17:22,Navy,true);
			}
			else
			{
				Digits(S.Room+1,2,L+15,T+12,4,Navy);
				Type(FString::Printf(TEXT("/ %d"),CampaignRooms),L+38,T+59,17,Navy,true);
			}
			Bold(Zone(S.Room),L+94,T+24,21,Text);
			const FString Wave=WaveCaption(S);
			Type(Wave,L+94,T+58,CardTextSize(Wave,17,184),Accent);
			Cut(W-342,T,298,51,Slate,6);
			Type(Clock(S.Stats.Time),W-332,T+25,18,Dust);
			const FString Score=FString::Printf(TEXT("%06d"),S.Stats.Score);
			Type(Score,W-158,T+24,Score.Len()>8?16:Score.Len()>6?19:23,Text,true);
			Key(TEXT("P"),W-90,T+10,33,Dust);
		}

		void Bars()
		{
			const float L=44,T=36,B=H-126;
			const C Slate=Alpha(Navy,226);
#if !UE_BUILD_SHIPPING
			if (S.GM.bActive) { GMMeter(L,T); }
			else
#endif
			{ StageMeter(L,T,Slate); }

			// Keep health and shield in the same corner and on independent tracks.
			const C Vital=S.HP<S.MaxHP*.28f?Red:Mint;
			Cut(L,B,314,87,Slate,7);
			PrintSprite(ShiftLetterpress::Heart,L+14,B+13,2.6f,Vital,Mix(Vital,Navy,.35f));
			const int32 HP=FMath::CeilToInt(S.HP);
			const int32 Columns=Number(HP).Len();
			const float LifeScale=Columns>3?FMath::Min(3.f,11.f/Columns):4.f;
			Digits(HP,Columns,L+59,B+28-LifeScale*3.5f,LifeScale,Vital);
			Type(FString::Printf(TEXT("/ %d"),int32(S.MaxHP)),L+64+Columns*6*LifeScale,B+30,S.MaxHP>=10000?14:17,Dust);
			PrintSprite(ShiftLetterpress::Shield,L+212,B+15,2.25f,Blue,C(12,135,190));
			Type(Number(FMath::CeilToInt(S.Shield)),L+250,B+28,23,Blue);
			SupplyNotice();
			SupplyReward(L,B);
			Rect(L+17,B+52,280,11,Lighter);
			Rect(L+17,B+52,280*S.HP/S.MaxHP,11,Vital);
			Rect(L+17,B+68,280,6,Lighter);
			Rect(L+17,B+68,280*S.Shield/60,6,Blue);
			if (R.LeechFlash>0) { Rect(L+17,B+52,280*S.HP/S.MaxHP,4,Alpha(Text,224*R.LeechFlash/.16f)); }
			if (R.OrbFlash>0) { Rect(L+17,B+68,280*S.Shield/60,3,Alpha(Text,240*R.OrbFlash/.28f)); }
			for (int V=20;V<S.MaxHP && S.MaxHP<400;V+=20) { Rect(L+17+280*V/S.MaxHP,B+57,2,6,Navy); }
			for (int V=1;V<3;++V) { Rect(L+17+280.f*V/3,B+68,2,6,Navy); }

			const int32 I=int32(S.Current);
			const auto& Gear=Tool(S.Current);
			const float A=W-359;
			Cut(A,B,315,87,Slate,7);
			Emblem(I,A+15,B+9,3);
			Bold(Gear.Name,A+79,B+29,23,Text);
			Digits(S.Count(),2,A+191,B+12,5,S.Count()>0?Tools[I]:Gold);
			Type(FString::Printf(TEXT("/ %02d"),S.Capacity()),A+255,B+34,18,Dust);
			ChargeRail(A+18,B+63);
			if (S.Has(EPerk::Frenzy))
			{
				for (int32 IShot=0;IShot<4;++IShot) { Rect(A+80+IShot*15,B+47,11,4,IShot<S.FrenzyCount()?Coral:Lighter); }
			}
			const float Raise=DualReward()?37.f:0.f;
			if (S.bBarrierReady)
			{
				AwardIcon(FOwned{int32(EPerk::Barrier),1},L+183,B-80-Raise,32,true);
			}
			const int32 Recent=FMath::Min(S.Owned.Num(),2);
			for (int i=0;i<Recent;++i)
			{
				// Keep the chosen build in view beside the newest pickup.
				const int32 Build=S.Stats.BuildCard;
				const bool Pin=i==1 && Build!=INDEX_NONE && AwardAt(0).Id!=Build && S.BuildRank()>0;
				const auto Item=Pin?FOwned{Build,S.BuildRank()}:AwardAt(i);
				const float V=B-43-i*37;
				const C Tone=ToneFor(Item.Id);
				Cut(L,V,176,33,Slate,4);
				AwardIcon(Item,L+2,V+1,31);
				const FString Name=Item.Id==Build?FString::Printf(TEXT("%s   %d 级"),Card(Item.Id).Title,Item.Copies):
					FString(Card(Item.Id).Title);
				Type(Name,L+41,V+16,CardTextSize(Name,17,127),Tone);
			}

			if (const auto* Boss=S.Boss())
			{
				Cut(X-262,T,524,72,Slate,7);
				PrintSprite(ShiftLetterpress::Crown,X-246,T+11,2,Gold,Post);
				if (Boss==Assisted) { SelectionCorners(X,T+51,242,9); }
				Type(FString::Printf(TEXT("%d  /  %d"),FMath::CeilToInt(Boss->HP),FMath::CeilToInt(Boss->MaxHP)),X,T+23,19,Text,true);
				Rect(X-238,T+46,476,11,Lighter);
				Rect(X-238,T+46,476*Boss->Ratio(),11,Red);
				for (float Point : {.35f,.5f,.7f}) { Rect(X-238+476*Point,T+42,3,19,Text); }
			}
		}

		// All tests use the same 1600 x 900 design units as the fixed HUD. Lock the
		// reticle, captions and danger cues before placing transient labels.
		using FReservations=TArray<FBox2f,TInlineAllocator<64>>;
		FReservations Occupied;
		bool Book(float A,float B,float HalfW,float HalfH,bool bFixed=false)
		{
			const FVector2f Center(A,B), Extent(HalfW,HalfH);
			const FBox2f Area(Center-Extent,Center+Extent);
			if (!bFixed)
			{
				if (Area.Min.X<12 || Area.Min.Y<12 || Area.Max.X>W-12 || Area.Max.Y>H-12) { return false; }
				for (const auto& Other:Occupied) { if (Area.Intersect(Other)) { return false; } }
			}
			Occupied.Add(Area);
			return true;
		}


		// Keep the bearing in the horizontal plane even if the camera looks up.
		static FVector2f Bearing(const FInput& View,const FVector& Target)
		{
			const FVector Ahead=View.Ray.GetSafeNormal2D(UE_SMALL_NUMBER,FVector::ForwardVector);
			const FVector Delta=(Target-View.Hero).GetSafeNormal2D();
			return FVector2f(float(Delta.Dot(FVector(-Ahead.Y,Ahead.X,0))),float(-Delta.Dot(Ahead)));
		}

		// The red arc faces the imminent impact. It never suggests a safe route.
		// Overlapping drops share one clock, belonging to the earliest one inside.
		void DropWarning(bool bReloadVisible)
		{
			const FThreatMap Map(S.Input,S.Flights);
			if (Map.First==INDEX_NONE) { return; }
			const FVector2f To=Map.Areas[Map.First].Center;
			const bool Centered=To.SizeSquared()<.0025f;
			const float Angle=Centered?0.f:FMath::Atan2(To.Y,To.X);
			const float Width=(Centered?.16f:.27f)+.31f*Map.Remaining;
			float Radius=78.f;
			// A wide target in the foreground can cover the first arc. Slide
			// the same bearing out to the nearest clear band instead of losing it.
			int32 LeastBlocked=MAX_int32;
			for (float Ring:{78.f,102.f,128.f,58.f,154.f})
			{
				// Keep the rear warning on an inner arc above the reload timer.
				if (bReloadVisible && To.Y>0.f && Ring>90.f) { continue; }
				int32 Blocked=0;
				for (int32 I=-4;I<=4;++I)
				{
					const float A=Angle+I*Width*.25f;
					const FVector2f P(X+Ring*FMath::Cos(A),Y+Ring*FMath::Sin(A));
					if (OtherParcel(INDEX_NONE,FBox2f(P-FVector2f(5,5),P+FVector2f(5,5)))) { ++Blocked; }
				}
				if (Blocked<LeastBlocked) { Radius=Ring; LeastBlocked=Blocked; }
				if (!Blocked) { break; }
			}
			const C Tone=Map.Remaining<.42f?Red:Gold;
			for (int32 Side=0;Side<(Centered?2:1);++Side)
			{
				const float Start=Angle+PI*Side-Width;
				auto Point=[&](float A){ return FVector2f(X+Radius*FMath::Cos(A),Y+Radius*FMath::Sin(A)); };
				FVector2f Last=Point(Start);
				for (int32 I=1;I<=8;++I)
				{
					const FVector2f At=Point(Start+I*Width*.25f);
					const FBox2f Area(Last.ComponentMin(At)-FVector2f(5,5),Last.ComponentMax(At)+FVector2f(5,5));
					// Only this thin arc is protected; never mask a face or the reticle.
					if ((LeastBlocked>=8 || !OtherParcel(INDEX_NONE,Area)) && Book(Area.GetCenter().X,Area.GetCenter().Y,
						Area.GetExtent().X,Area.GetExtent().Y,true))
					{
						Stroke(Last.X,Last.Y,At.X,At.Y,7,Navy);
						Stroke(Last.X,Last.Y,At.X,At.Y,4,Tone);
					}
					Last=At;
				}
			}
		}

		TArray<FVector2f,TInlineAllocator<8>> AttackBearings;
		static FVector2f CueAnchor(FVector2f Mid,FVector2f Axis,bool bDanger,bool bLegend)
		{
			const FVector2f At=Mid+Axis*(Mid-FVector2f(68,205));
			const FBox2f Guard=LegendBounds().ExpandBy(bDanger?26.f:14.f);
			if (!bLegend || !Guard.IsInsideOrOn(At)) { return At; }
			// Move a left-edge cue towards the reticle without changing its bearing.
			return Mid+(At-Mid)*((Mid.X-Guard.Max.X-4.f)/(Mid.X-At.X));
		}

		void DirectionCue(const FParcel& P,bool bDanger)
		{
			const FVector2f Axis=Bearing(S.Input,P.Center());
			if (Axis.IsNearlyZero() || AttackBearings.ContainsByPredicate([&](const FVector2f& V)
				{ return (Axis-V).SizeSquared()<.016f; })) { return; }
			const float DX=Axis.X,DY=Axis.Y;
			const FVector2f Anchor=CueAnchor(FVector2f(X,Y),Axis,bDanger,S.Playing());
			float A=0,B=0;
			bool Placed=false;
			// A line on the floor must not swallow the only rear attack warning.
			for (const float Inset:{0.f,24.f,48.f,72.f,-24.f,-50.f})
			{
				A=Anchor.X-DX*Inset;
				B=Anchor.Y-DY*Inset;
				const float Half=bDanger?26.f:13.f;
				const FBox2f Area(FVector2f(A-14,B-Half),FVector2f(A+14,B+Half));
				if (!OtherParcel(INDEX_NONE,Area) && Book(A,B,14,Half)) { Placed=true; break; }
				if (!bDanger) { break; }
			}
			if (!Placed) { return; }
			if (bDanger) { AttackBearings.Add(Axis); }
			const C Color=bDanger?Red:Gold;
			for (int Pass=0;Pass<2;++Pass)
			{
				for (int Side:{-1,1})
				{
					Stroke(A+DX*6,B+DY*6,A-DX*3-Side*DY*7,B-DY*3+Side*DX*7,
						Pass?4:7,Pass?Color:Navy);
				}
			}
			if (bDanger)
			{
				// Two chevrons move toward the attacker. The single gold one
				// remains the neutral bearing of an off-screen opponent.
				const float Shift=12.f+3.f*FMath::Sin(S.Age*22.f);
				for (int Pass=0;Pass<2;++Pass)
				{
					for (int Side:{-1,1})
					{
						Stroke(A+DX*(7-Shift),B+DY*(7-Shift),A-DX*(4+Shift)-Side*DY*8,
							B-DY*(4+Shift)+Side*DX*8,Pass?4:8,Pass?Red:Navy);
					}
				}
			}
		}

		int32 FocusId=INDEX_NONE;

		struct FSilhouette
		{
			int32 Id;
			FBox2f Body;
			FBox2f Face;
			TOptional<FVector2f> SideSlot;
			bool CoversHead(const FBox2f& Area) const
			{
				const FBox2f Shoulders(Body.Min,FVector2f(Body.Max.X,Body.GetCenter().Y));
				return (Face.bIsValid && Face.Intersect(Area)) || Shoulders.Intersect(Area);
			}
		};
		TArray<FSilhouette,TInlineAllocator<12>> VisibleParcels;

		TArray<FBox2f,TInlineAllocator<8>> VisibleCrates;
		TArray<FBox2f,TInlineAllocator<4>> VisibleContainers;

		bool OverCrate(const FBox2f& Area) const
		{
			return VisibleCrates.ContainsByPredicate([&Area](const FBox2f& Box){ return Box.Intersect(Area); });
		}

		void SupplyPins()
		{
			// These are deliberately optional. Never displace a warning, enemy,
			// aiming cue or hit number to make room for a pickup.
			auto Pin=[&](ESupply Supply,const FVector& Roof)
			{
				if (Supply==ESupply::None || !S.ViewVisible(S.Input.View,Roof)) { return; }
				const FVector At=Canvas->Project(Roof);
				if (At.Z<=0) { return; }
				const float A=At.X/U,B=At.Y/U-26.f;
				const FBox2f Area(FVector2f(A-19,B-19),FVector2f(A+19,B+25));
				if (OtherParcel(INDEX_NONE,Area) || !Book(A,B+3,19,22)) { return; }
				const bool Life=Supply==ESupply::Health;
				const C Tint=Life?Mint:Supply==ESupply::Blast?C(255,136,41):Supply==ESupply::Pulse?C(170,139,255):Blue;
				Cut(A-15,B-15,30,30,Alpha(Navy,235),4);
				if (Life)
				{
					Rect(A-10,B-3,20,6,Tint);
					Rect(A-3,B-10,6,20,Tint);
				}
				else if (Supply==ESupply::Blast) { PrintSprite(SupplyBlast,A-11,B-11,2,Tint,Gold); }
				else if (Supply==ESupply::Pulse) { PrintSprite(SupplyPulse,A-11,B-11,2,Tint,Blue); }
				else { PrintSprite(ShiftLetterpress::Shield,A-11,B-11,2,Tint,C(12,135,190)); }
				Rect(A-6,B+14,12,3,Tint);
				Rect(A-3,B+17,6,3,Tint);
			};
			for (const auto& Drop:S.Supplies) { Pin(Drop.Kind,Drop.Pos+FVector(0,0,48)); }
			for (const auto& Box:S.Boxes)
			{
				if (Box.Active() && !Box.bCameraCut && Box.Supply!=ESupply::None)
				{
					Pin(Box.Supply,Box.Center+FVector(0,0,Box.Half.Z+5));
				}
			}
		}

		void ProjectParcels()
		{
			// Reserve only crates the camera actually draws. Gameplay collision
			// remains unchanged when a near crate is hidden by the camera.
			for (const auto& Block:S.Boxes)
			{
				if (!Block.Active() || Block.bCameraCut) { continue; }
				FBox2f Bounds(ForceInit);
				for (int Mask=0;Mask<8;++Mask)
				{
					const FVector Corner=Block.Center+Block.Half*FVector((Mask&1)?1:-1,(Mask&2)?1:-1,(Mask&4)?1:-1);
					const FVector At=Canvas->Project(Corner);
					if (At.Z>0) { Bounds+=FVector2f(At.X/U,At.Y/U); }
				}
				if (Bounds.bIsValid && Bounds.Max.X>0 && Bounds.Min.X<W && Bounds.Max.Y>0 && Bounds.Min.Y<H)
				{
					if (Block.Sealed()) { VisibleCrates.Add(Bounds.ExpandBy(4.f)); }
					else { VisibleContainers.Add(Bounds.ExpandBy(2.f)); }
				}
			}
			for (const auto& P:S.Mobs)
			{
				if (S.BetweenHeroAndCamera(P) || !S.ViewVisible(S.Input.View,P.Center())) { continue; }
				const FVector Top=Canvas->Project(P.Crown()), Bottom=Canvas->Project(P.Base());
				if (Top.Z<=0 || Bottom.Z<=0) { continue; }
				const auto& Shape=Kind(P.Type);
				const float Height=FMath::Abs(Bottom.Y-Top.Y)/U;
				const FVector2f Mid((Top.X+Bottom.X)*.5f/U,(Top.Y+Bottom.Y)*.5f/U);
				const FVector2f Radius(Height*Shape.Radius/(Shape.Height+18),Height*.5f);
				VisibleParcels.Add({P.Id,FBox2f(Mid-Radius,Mid+Radius),FaceDisplay(P),{}});
			}
		}

		const FSilhouette* OtherParcel(int32 Id,const FBox2f& Area) const
		{
			return VisibleParcels.FindByPredicate([Id,&Area](const FSilhouette& Other)
			{
				return Other.Id!=Id && (Area.Intersect(Other.Body) || (Other.Face.bIsValid && Area.Intersect(Other.Face)));
			});
		}

		bool TargetSlot(int32 Id,float A,float B,bool bDanger,bool bSlowed,FVector2f& Slot)
		{
			// Only an enemy winding up or charging needs the extra warning row.
			// Leave the space above an ordinary bar free for hit numbers.
			constexpr float Half=48.f;
			const float Above=bDanger?36.f:12.f;
			const float Below=bSlowed?13.f:10.f;
			const float HalfHeight=(Above+Below)*.5f;
			const float CenterOffset=HalfHeight-Above;
			const auto* Obstacle=OtherParcel(Id,FBox2f(FVector2f(A-Half,B-Above),FVector2f(A+Half,B+Below)));
			if (!Obstacle)
			{
				for (int Row=0;Row<4;++Row)
				{
					const float V=B-Row*(2.f*HalfHeight+2.f);
					const FBox2f Way(FVector2f(A-Half,V-Above),FVector2f(A+Half,B+Below));
					Obstacle=OtherParcel(Id,Way);
					if (Obstacle) { break; }
					const FBox2f Label(FVector2f(A-Half,V-Above),FVector2f(A+Half,V+Below));
					if (!OverCrate(Label) && Book(A,V+CenterOffset,Half,HalfHeight)) { Slot=FVector2f(A,V); return true; }
				}
			}
			const int Away=Obstacle && A>=Obstacle->Body.GetCenter().X?1:-1;
			// If the neighbour rules out the normal column, try the nearest
			// side, then the other one, then lift over the top edge of a crate.
			// The first four steps of SideLeader extend below the health bar.
			const float SideBelow=FMath::Max(14.f,Below);
			const float SideHeight=(Above+SideBelow)*.5f;
			for (bool Lift:{false,true})
			{
				for (int Side:{Away,-Away})
				{
					const float L=A+Side*112;
					float V=B;
					FBox2f Label(FVector2f(L-63,B-Above),FVector2f(L+63,B+SideBelow));
					if (Lift)
					{
						for (const auto& Box:VisibleCrates)
						{
							if (Box.Intersect(Label)) { V=FMath::Min(V,Box.Min.Y-SideBelow-4.f); }
						}
						if (V==B || V<B-104) { continue; }
						Label=FBox2f(FVector2f(L-63,V-Above),FVector2f(L+63,V+SideBelow));
					}
					if (OtherParcel(Id,Label) || OverCrate(Label) || !Book(L,V+SideHeight-Above,63,SideHeight)) { continue; }
					Slot=FVector2f(L,V);
					return true;
				}
			}
			return false;
		}

		void SideLeader(const FSilhouette& Owner,float L,float B,float Crown,float CrownY)
		{
			// The label already owns its first 63 units. Reserve only the extension,
			// stopping at the near edge of this crown if the reticle masks its centre.
			const float Dir=Crown>L?1.f:-1.f;
			const float Start=L+Dir*39,Join=L+Dir*64;
			const float Edge=FMath::Min(26.f,Owner.Body.GetExtent().X*.8f);
			float Tip=L+Dir*58;
			const float Lift=CrownY-B;
			for (float Back:{0.f,Edge*.5f,Edge})
			{
				const float End=Crown-Dir*Back,Stop=End+Dir*5;
				const FBox2f Route(FVector2f(FMath::Min(Join,Stop),B-4),FVector2f(FMath::Max(Join,Stop),B+14));
				if (OtherParcel(Owner.Id,Route) || OverCrate(Route) || (Owner.Face.bIsValid && Owner.Face.Intersect(Route))) { continue; }
				if (Lift>0)
				{
					const FBox2f Stem(FVector2f(End-5,B+4),FVector2f(End+5,CrownY+14));
					if (OtherParcel(Owner.Id,Stem) || OverCrate(Stem) || (Owner.Face.bIsValid && Owner.Face.Intersect(Stem))) { continue; }
					if (Stem.Min.X<12 || Stem.Max.X>W-12 || Stem.Max.Y>H-12 ||
						Occupied.ContainsByPredicate([&Stem](const FBox2f& Previous){ return Previous.Intersect(Stem); })) { continue; }
					if (!Book((Join+Stop)*.5f,B+5,FMath::Abs(Stop-Join)*.5f,9)) { continue; }
					Occupied.Add(Stem);
				}
				else if (!Book((Join+Stop)*.5f,B+5,FMath::Abs(Stop-Join)*.5f,9)) { continue; }
				Tip=End;
				break;
			}
			// Overlap each tread so it stays connected after rounding at 720p.
			// A blocked route keeps a short pointer without a false endpoint.
			const float Step=(Tip-Start)*.25f;
			for (int Pad:{2,0})
			{
				const C InkColor=Pad?Navy:Text;
				for (int I=0;I<4;++I)
				{
					const float Left=Start+Step*I+FMath::Min(0.f,Step);
					Rect(Left-1-Pad,B-2+3*I-Pad,FMath::Abs(Step)+2+2*Pad,3+2*Pad,InkColor);
				}
				if (FMath::Abs(Tip-L)>63)
				{
					if (Lift>0) { Rect(Tip-1.5f-Pad,B+7-Pad,3+2*Pad,Lift+2+2*Pad,InkColor); }
					Rect(Tip-3-Pad,CrownY+6-Pad,6+2*Pad,6+2*Pad,InkColor);
				}
			}
		}

		void Targets(const FPick& Aim)
		{
			for (int Pass=0;Pass<3;++Pass)
			{
				for (int32 Id=0;Id<S.Mobs.Num();++Id)
				{
					const auto& P=S.Mobs[Id];
					const bool bAttacking=P.Act==EAct::Tell || P.Act==EAct::Lunge;
					const bool bChosen=&P==Assisted;
					if (Pass!=(bAttacking?0:bChosen?1:2)) { continue; }
					const FVector At=Canvas->Project(P.Crown());
					const float Center=At.X/U, B=At.Y/U;
					auto* View=VisibleParcels.FindByPredicate([&P](const FSilhouette& Item){ return Item.Id==P.Id; });
					if (At.Z<=0 || Center<72 || Center>W-72 || B<58 || B>H-54 || !View)
					{
						DirectionCue(P,bAttacking);
						continue;
					}
					// The boss already has a fixed health bar.
					if (P.Type==EKind::Boss) { continue; }
					const bool bRushTarget=P.Type==EKind::Rush && RushBonus() && !S.bRushFirst && S.RushFirstAvailable();
					const bool Slowed=P.SlowLeft>0;
					const bool bShowBar=bChosen || bRushTarget || bAttacking || Aim.Mob==Id || Slowed || P.SinceHit<2.f;
					if (!bShowBar) { continue; }

					FVector2f Slot;
					if (TargetSlot(P.Id,Center,B,bAttacking,Slowed,Slot))
					{
						const float A=Slot.X, V=Slot.Y;
						if (FMath::Abs(A-Center)>1.f)
						{
							View->SideSlot=Slot;
							SideLeader(*View,A,V,Center,B);
						}
						if (bAttacking)
						{
							Cut(A-13,V-35,26,24,Navy,4);
							Cut(A-11,V-33,22,20,P.Act==EAct::Lunge?Red:Gold,3);
							Rect(A-2,V-30,4,8,Navy);
							Rect(A-2,V-20,4,4,Navy);
						}
						Rect(A-39,V-6,78,10,Alpha(Navy,218));
						Rect(A-36,V-3,72*P.Ratio(),4,P.Type==EKind::Rush?Red:Gold);
						if (bChosen) { SelectionCorners(A,V-1,44,8); }
						if (Slowed)
						{
							Rect(A-19,V+5,38,5,Navy);
							Rect(A-17,V+6,34,3,Blue);
						}
						if (Aim.Mob==Id) { FocusId=P.Id; }
					}
					else
					{
						if (bAttacking) { DirectionCue(P,true); }
						// When both side labels are blocked, four compact corners
						// can still identify the selected crown without a nameplate.
						if (bChosen)
						{
							for (int Side:{0,-1,1})
							{
								const float L=Center+Side*55;
								const FBox2f Area(FVector2f(L-28,B-33),FVector2f(L+28,B+1));
								if (OverCrate(Area) || OtherParcel(P.Id,Area) || !Book(L,B-16,28,17)) { continue; }
								SelectionCorners(L,B-16,24);
								break;
							}
						}
					}
				}
			}
		}

		FBox2f FaceDisplay(const FParcel& Parcel) const
		{
			FBox2f Screen(ForceInit);
			const auto* Rig=R.Rigs.Find(Parcel.Id);
			if (!Rig || !Rig->Root) { return Screen; }
			// Project the front panels in the actual posing transform.
			// The kiosk and crab have eyes above the white core in mascot_art.py.
			const auto& WorldFromRig=Rig->Root->GetComponentTransform();
			const auto& Shape=Kind(Parcel.Type);
			const bool Kiosk=Parcel.Type==EKind::Boss;
			const bool Crab=Parcel.Type==EKind::Crab;
			const float Outer=Kiosk?110:Crab?48:Shape.Radius*.7f;
			const float Front=Kiosk?123:Crab?68:Shape.Eye.X;
			const float Top=Kiosk?350:Crab?163:Shape.Eye.Z+Shape.Core;
			const float Low=Kiosk?169:Shape.Eye.Z-Shape.Core;
			for (int Side:{-1,1})
			{
				for (FVector Corner:{FVector(Front,Side*Outer,Top),FVector(Front,Side*Outer,Shape.Eye.Z),
					FVector(Shape.Eye.X,Side*Outer,Low)})
				{
					const FVector At=Canvas->Project(WorldFromRig.TransformPosition(Corner));
					if (At.Z<=0) { return FBox2f(ForceInit); }
					Screen+=FVector2f(At.X/U,At.Y/U);
				}
			}
			return Screen;
		}

		// Source determines ordering only. The signal supplies one total and one colour.
		static int32 DamagePriority(const FShiftLabel& N)
		{
			switch (N.PerkSource)
			{
				case EPerkSource::Thunder: return 3;
				case EPerkSource::Orbit: return 7;
				case EPerkSource::Drone: return 8;
				case EPerkSource::Turret: return 9;
				case EPerkSource::Trail: return 10;
				case EPerkSource::Thorns: return 11;
				default: break;
			}
			if (N.bVortexTick) { return 11; }
			if (N.bBounced || N.bPierced) { return 2; }
			if (N.bArc) { return 4; }
			if (N.bDeathBurst) { return 5; }
			if (N.Cause==EPulse::Burst) { return 6; }
			if (N.bSecondary) { return 12; }
			return N.Cause==EPulse::Core?0:1;
		}

		struct FFigure
		{
			const FShiftLabel* Note;
			float Half;
			int32 Priority;
			bool bDirect;
			float HalfHeight(bool BossHit) const { return BossHit || Note->Size>20?17.f:13.f; }
		};
		struct FColumn
		{
			static constexpr int32 Capacity=4;
			int32 Id=INDEX_NONE;
			int32 Order=INDEX_NONE;
			FVector LastContact=FVector::ZeroVector;
			FVector2f Anchor=FVector2f::ZeroVector;
			const FSilhouette* Owner=nullptr;
			TArray<FFigure,TInlineAllocator<4>> Rows;
			bool bImportant=false;

			// Notes arrive newest first. An older critical must never displace
			// a fresh ordinary hit. The signal already combined repeated hits.
			void Add(const FShiftLabel& Note)
			{
				const int32 Rank=DamagePriority(Note);
				const bool bMain=Rank<=1;
				int32 Slot=0;
				while (Slot<Rows.Num() && Rows[Slot].Priority<Rank) { ++Slot; }
				if (bMain && !Rows.IsEmpty() && Rows[0].Priority<=1) { return; }
				if (Slot<Rows.Num() && Rows[Slot].Priority==Rank)
				{
					// One muted tick line. Prefer main wind over a smaller side tick.
					if (!Note.bVortexTick || Note.bSecondary || !Rows[Slot].Note->bSecondary) { return; }
					Rows.RemoveAt(Slot);
				}
				if (Slot>=Capacity) { return; }
				if (Rows.Num()==Capacity) { Rows.Pop(EAllowShrinking::No); }
				const bool bDirect=Rank==1 && Note.Size>20;
				const float Half=(bDirect?8.f:6.f)+Note.Size*.39f*Note.Copy.Len();
				Rows.Insert(FFigure{&Note,Half,Rank,bDirect},Slot);
				bImportant|=Rank<=5;
			}

			bool MainHit() const { return !Rows.IsEmpty() && Rows[0].Priority<=1; }
		};

		void PrintFigure(const FFigure& Row,float L,float T)
		{
			const auto& N=*Row.Note;
			const float Q=FMath::Clamp(N.T/N.Duration,0.f,1.f);
			const int32 Opacity=FMath::RoundToInt((N.bVortexTick?190:255)*FMath::Min(1.f,(1-Q)*6));
			const bool Quiet=N.Cause==EPulse::Burst && !N.bArc && !N.bDeathBurst && N.PerkSource!=EPerkSource::Thunder;
			// Give plain white hits a short hold on bright scenery. Critical hits
			// remain larger and secondary effects keep their quieter timing.
			const float Pop=Row.bDirect?.25f*FMath::Clamp((.16f-N.T)/.11f,0.f,1.f):.16f*FMath::Max(0.f,1-Q*5);
			const float Size=N.bVortexTick || Quiet?N.Size:N.Size*(1+Pop);
			Type(N.Copy,L,T,Size,Alpha(N.Ink,Opacity),true,false,true,true);
		}

		// Keep projected floor markings visible behind health bars and hit numbers.
		TArray<FBox2f,TInlineAllocator<64>> FloorSignals;
		void ReserveFloorSignals()
		{
			// Match the floor geometry in RenderSignals. Use small projected
			// sections so a diagonal charge does not claim a whole screen corner.
			auto Section=[&](const auto&... Points)
			{
				FBox2f Bounds(ForceInit);
				for (const FVector& At:{Points...})
				{
					if (At.Z>0) { Bounds+=FVector2f(At.X/U,At.Y/U); }
				}
				if (Bounds.bIsValid && Bounds.Max.X>0 && Bounds.Min.X<W && Bounds.Max.Y>0 && Bounds.Min.Y<H)
				{
					FloorSignals.Add(Bounds.ExpandBy(6.f));
				}
			};
			for (const auto& Band:R.LowBands)
			{
				const FVector Delta=Band.B-Band.A;
				const FVector Side=FVector::CrossProduct(FVector::UpVector,Delta.GetSafeNormal2D())*(Band.Width*.5f);
				const FVector High=Band.Phase==FShiftLowBand::EPhase::Live?FVector(0,0,LowHeight-4.):FVector::ZeroVector;
				const int32 Parts=FMath::Max(1,FMath::CeilToInt(Delta.Size2D()/240.));
				for (int32 Step=0;Step<Parts;++Step)
				{
					const FVector A=Band.A+Delta*(double(Step)/Parts), B=Band.A+Delta*(double(Step+1)/Parts);
					Section(Canvas->Project(A-Side),Canvas->Project(A+Side),Canvas->Project(A+High),
						Canvas->Project(B-Side),Canvas->Project(B+Side),Canvas->Project(B+High));
				}
			}
			auto Circle=[&](const FVector& Center,float Radius)
			{
				// Keep the rim clear without hiding labels in the open centre.
				FVector Prev=Canvas->Project(Center+FVector(Radius,0,0));
				constexpr int32 Segments=20;
				for (int32 I=1;I<=Segments;++I)
				{
					const float Angle=I*(2.f*PI/Segments);
					const FVector Next=Canvas->Project(Center+FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*Radius);
					Section(Prev,Next);
					Prev=Next;
				}
			};
			for (const auto& P:S.Mobs)
			{
				if (P.Act!=EAct::Tell) { continue; }
				if (P.IsDropAttack())
				{
					for (const FVector& Target:P.DropTargets()) { Circle(FVector(Target.X,Target.Y,5),DangerRadius); }
					continue;
				}
				if (!P.IsCharger()) { continue; }
				const FVector Forward=P.Heading();
				FVector End=P.Target;
				for (const auto& Box:S.Boxes)
				{
					float Distance=0;
					if (FSimulation::TraceBlock(P.Pos,End,Box,Kind(P.Type).Radius*.83f,Distance))
					{
						End=P.Pos+Forward*Distance;
					}
				}
				const FVector Side=FVector::CrossProduct(FVector::UpVector,Forward)*P.ChargeRadius();
				const FVector Start=P.Pos+FVector(0,0,5);
				FVector Left=Canvas->Project(Start-Side),Right=Canvas->Project(Start+Side);
				for (int32 I=1;I<=8;++I)
				{
					const FVector At=Start+(End-P.Pos)*(I/8.);
					const FVector NextLeft=Canvas->Project(At-Side),NextRight=Canvas->Project(At+Side);
					Section(Left,Right,NextLeft,NextRight);
					Left=NextLeft;
					Right=NextRight;
				}
			}
			for (const auto& F:S.Flights)
			{
				if (F.Type!=EShot::Drop || F.Delay>0 || F.Life<=0) { continue; }
				Circle(F.Landing,DangerRadius);
				Circle(F.Landing+FVector(0,0,2),FMath::Max(7.f,258.f*(1.f-F.Progress())));
			}
			// After landing, the warning becomes an expanding impact ring.
			// Trail has already advanced the particle clock for this frame.
			for (const auto& B:R.Particles)
			{
				if (B.Form==FShiftBurst::EForm::CoinSplash)
				{
					for (int32 I=0;I+1<B.Path.Num();I+=2)
					{
						Section(Canvas->Project(B.Path[I]),Canvas->Project(B.Path[I+1]));
					}
					continue;
				}
				if (B.Form!=FShiftBurst::EForm::Ring || B.End<=0) { continue; }
				Circle(B.Pos,float(B.Scale.X*100.)*(1.f-FMath::Square(1.f-B.T/B.End)));
			}
		}

		struct FPlacement
		{
			FVector2f Head=FVector2f::ZeroVector;
			FBox2f Area=FBox2f(ForceInit);
			int32 Count=0;
			bool bUp=false;
		};

		// All rows share one column. Anchor the main number, not the varying
		// outline of the stack. Adding lightning cannot dislodge a direct hit.
		static constexpr float RowGap=6.f;
		static bool ChoosePlacement(const FColumn& Column,const FVector2f* Previous,bool BossHit,
			float Width,float Height,TFunctionRef<bool(const FBox2f&)> Clear,FPlacement& Out)
		{
			const auto* Owner=Column.Owner;
			const FVector2f Center=Owner?Owner->Body.GetCenter():Column.Anchor;
			const float Crown=Owner?Owner->Body.Min.Y:Center.Y;
			const bool SideCaption=Owner && Owner->SideSlot.IsSet();
			const FVector2f Tag=SideCaption?Owner->SideSlot.GetValue():FVector2f(Center.X,Crown);
			constexpr float Pad=6.f;
			const float HeadHalf=Column.Rows[0].HalfHeight(BossHit);
			// Try the last valid offset and small corrections first. A crowded
			// column can lose a secondary row before it can cross to a new side.
			for (int Pass=Previous?0:1;Pass<=1;++Pass)
			{
				for (int32 Count=Column.Rows.Num();Count>0;--Count)
				{
					float Left=Pad,Right=Pad,Span=-RowGap;
					for (int32 I=0;I<Count;++I)
					{
						const FFigure& Row=Column.Rows[I];
						Left=FMath::Max(Left,Pad+Row.Half);
						Right=FMath::Max(Right,Pad+Row.Half);
						Span+=2.f*Row.HalfHeight(BossHit)+RowGap;
					}
					auto Try=[&](float L,float T,bool Up)
					{
						const float Top=Up?T+HeadHalf-Span:T-HeadHalf;
						const FBox2f Area(FVector2f(L-Left,Top-Pad),FVector2f(L+Right,Top+Span+Pad));
						if (Area.Min.X<12.f || Area.Min.Y<12.f || Area.Max.X>Width-12.f || Area.Max.Y>Height-12.f) { return false; }
						if (Owner && Owner->CoversHead(Area)) { return false; }
						if (!Clear(Area)) { return false; }
						Out={FVector2f(L,T),Area,Count,Up};
						return true;
					};
					if (Pass==0)
					{
						const FVector2f Last=Column.Anchor+*Previous;
						const bool Up=Last.Y<Crown && (!BossHit || (Owner && Last.X>=Owner->Body.Min.X && Last.X<=Owner->Body.Max.X));
						// A displaced plate still identifies its owner. Do not
						// let its old numbers float over a neighbour instead.
						if (SideCaption && FMath::Abs(Last.X-Tag.X)>80.f) { continue; }
						if (Try(Last.X,Last.Y,Up)) { return true; }
						for (float Step:{12.f,26.f})
						{
							if (Try(Last.X,Last.Y-Step,Up) || Try(Last.X,Last.Y+Step,Up) ||
								Try(Last.X+Step,Last.Y,Up) || Try(Last.X-Step,Last.Y,Up)) { return true; }
						}
						continue;
					}
					if (BossHit && Owner)
					{
						// Near the camera the shoulders extend well beyond the face.
						const auto& Face=Owner->Face.bIsValid?Owner->Face:Owner->Body;
						const float Rhs=FMath::Max(Owner->Body.Max.X,Face.Max.X)+Left+12.f;
						const float Lhs=FMath::Min(Owner->Body.Min.X,Face.Min.X)-Right-12.f;
						const float Upper=FMath::Max(198.f,Crown+8.f);
						for (float L:{Rhs,Lhs})
						{
							for (float Step:{0.f,-36.f,36.f,72.f,-72.f})
							{
								if (Try(L,Upper+Step,false)) { return true; }
							}
						}
						for (float Shift:{0.f,96.f,-96.f})
						{
							if (Try(Center.X+Shift,Crown-HeadHalf-Pad-10.f,true)) { return true; }
						}
						continue;
					}
					const float Above=Tag.Y-(Owner?68.f:52.f);
					const float A=FMath::Clamp(Tag.X,12.f+Left,Width-12.f-Right);
					for (float Lift:{0.f,24.f,48.f})
					{
						if (Try(A,Above-Lift,true)) { return true; }
					}
					if (SideCaption && Try(A,Tag.Y+54.f,false)) { return true; }
					if (!SideCaption)
					{
						const float Edge=Owner?Owner->Body.GetExtent().X:20.f;
						for (float L:{Center.X+Edge+Left+8.f,Center.X-Edge-Right-8.f})
						{
							if (Try(L,Crown-24.f,false) || Try(L,Crown+18.f,false) || Try(L,Above,true)) { return true; }
						}
					}
					const float Foot=Owner?Owner->Body.Max.Y:Center.Y;
					if (Try(Center.X,Foot+32.f,false) || Try(Center.X,Foot+64.f,false)) { return true; }
				}
			}
			return false;
		}

		bool PlaceColumn(const FColumn& Column,bool BossHit)
		{
			const FVector2f* Previous=R.DamageOffsets.Find(Column.Id);
			const bool HasTrail=Column.Rows.ContainsByPredicate([](const FFigure& Row)
			{
				return Row.Note->PerkSource==EPerkSource::Trail;
			});
			bool RelaxShoulder=false;
			auto Clear=[&](const FBox2f& Area)
			{
				if (Occupied.ContainsByPredicate([&Area](const FBox2f& Box){ return Box.Intersect(Area); })) { return false; }
				if (OverCrate(Area)) { return false; }
				if ((!RelaxShoulder || HasTrail) &&
					VisibleContainers.ContainsByPredicate([&Area](const FBox2f& Box){ return Box.Intersect(Area); })) { return false; }
				if (VisibleParcels.ContainsByPredicate([&Area](const FSilhouette& Item)
					{ return Item.CoversHead(Area); })) { return false; }
				if (!RelaxShoulder && OtherParcel(Column.Id,Area)) { return false; }
				if (!Column.Owner)
				{
					// A final hit stays with the debris. Do not move a label
					// across a living enemy after its own target disappears.
					const FVector2f At=Column.Anchor,To=Area.GetCenter();
					const FBox2f Way(FVector2f(FMath::Min(At.X,To.X),FMath::Min(At.Y,To.Y)),
						FVector2f(FMath::Max(At.X,To.X),FMath::Max(At.Y,To.Y)));
					if (OtherParcel(Column.Id,Way)) { return false; }
				}
				return true;
			};
			FPlacement Place;
			if (!ChoosePlacement(Column,Previous,BossHit,W,H,Clear,Place))
			{
				if (!Column.bImportant) { return false; }
				RelaxShoulder=true;
				if (!ChoosePlacement(Column,Previous,BossHit,W,H,Clear,Place)) { return false; }
			}
			Occupied.Add(Place.Area);
			if (Column.Id!=INDEX_NONE) { R.DamageOffsets.Add(Column.Id,Place.Head-Column.Anchor); }
			const float Dir=Place.bUp?-1.f:1.f;
			float Cursor=Place.Head.Y-Dir*Column.Rows[0].HalfHeight(BossHit);
			for (int32 I=0;I<Place.Count;++I)
			{
				const auto& Row=Column.Rows[I];
				const float Half=Row.HalfHeight(BossHit);
				PrintFigure(Row,Place.Head.X,Cursor+Dir*Half);
				Cursor+=Dir*(2.f*Half+RowGap);
			}
			return true;
		}

		static FVector LabelPoint(const FParcel* Target,const FVector& LastContact)
		{
			return Target && Target->Alive()?Target->Center()+FVector(0,0,25):LastContact;
		}

		void ProtectPlayer()
		{
			// Read the same animated mesh used by the hand attachment. In a
			// shoulder camera the head is well away from screen centre.
			const auto* Body=R.HandMesh.Get();
			const FName HeadBone(TEXT("頭"));
			const FVector Head=Body && Body->GetBoneIndex(HeadBone)!=INDEX_NONE?
				Body->GetSocketLocation(HeadBone):S.Input.Hero+FVector(0,0,53);
			const FVector At=Canvas->Project(Head);
			const FVector Top=Canvas->Project(Head+FVector(0,0,24));
			if (At.Z<=0 || Top.Z<=0) { return; }
			const float Scale=FMath::Clamp(float(FMath::Abs(At.Y-Top.Y)/U),42.f,136.f);
			const float A=At.X/U,B=At.Y/U;
			Book(A,B-.27f*Scale,Scale*.90f+14.f,Scale*1.27f+10.f,true);
			Book(A,B+.81f*Scale,Scale*1.45f+10.f,Scale*.60f+10.f,true);
		}

		void HitNumbers()
		{
			if (R.Numbers.IsEmpty()) { R.DamageOffsets.Reset(); return; }
			ProtectPlayer();
			TArray<FColumn,TInlineAllocator<8>> Columns;
			const FParcel* Boss=S.Boss();
			for (int32 I=R.Numbers.Num()-1;I>=0;--I)
			{
				auto& N=R.Numbers[I];
				FColumn* Group=N.ParcelId==INDEX_NONE?nullptr:Columns.FindByPredicate([&N](const FColumn& Item){ return Item.Id==N.ParcelId; });
				if (!Group)
				{
					Group=&Columns.AddDefaulted_GetRef();
					Group->Id=N.ParcelId;
					Group->LastContact=N.Point;
				}
				// If a short-lived last hit fades first, the remaining notes must
				// still end at the same impact, even with the enemy already gone.
				N.Point=Group->LastContact;
				Group->Add(N);
			}
			for (auto It=R.DamageOffsets.CreateIterator();It;++It)
			{
				if (!Columns.ContainsByPredicate([&It](const FColumn& Item){ return Item.Id==It.Key(); })) { It.RemoveCurrent(); }
			}
			for (auto& Column:Columns)
			{
				const int32 Id=Column.Id;
				const FParcel* Target=S.Mobs.FindByPredicate([Id](const FParcel& P){ return P.Id==Id && P.Alive(); });
				Column.Owner=Target?VisibleParcels.FindByPredicate([Id](const FSilhouette& Item){ return Item.Id==Id; }):nullptr;
				if (Target && !Column.Owner) { continue; }
				// Follow the living recipient, including a running enemy on a
				// fire patch. On defeat freeze at the actual final hit in world space.
				const FVector Point=LabelPoint(Target,Column.LastContact);
				const FVector At=Canvas->Project(Point);
				if (At.Z<=0 || !S.ViewVisible(S.Input.View,Point) ||
					(!Target && !S.ViewVisible(S.Input.View,Point-FVector(0,0,25)))) { continue; }
				const float A=At.X/U,B=At.Y/U;
				if (A<0 || A>W || B<0 || B>H) { continue; }
				Column.Anchor=FVector2f(A,B);
				const bool Selected=(Boss && Boss->Id==Id) || (Assisted && Assisted->Id==Id) || (FocusId!=INDEX_NONE && FocusId==Id);
				Column.bImportant|=Selected;
				Column.Order=Column.MainHit() && Column.Rows[0].Note->T<.16f?0:Selected?1:Column.bImportant?2:3;
			}
			// New primary hits win ties. Otherwise settle by target ID so
			// a new tick cannot reorder every other recipient in a crowd.
			Columns.StableSort([](const FColumn& A,const FColumn& B)
			{
				if (A.Order!=B.Order) { return A.Order<B.Order; }
				return A.Order==0?A.Rows[0].Note->T<B.Rows[0].Note->T:A.Id<B.Id;
			});
			for (const auto& Column:Columns)
			{
				if (Column.Order!=INDEX_NONE) { PlaceColumn(Column,Boss && Boss->Id==Column.Id); }
			}
		}

		struct FLegendKey { const TCHAR* Key; const TCHAR* Action; bool bDodge=false; };
		inline static constexpr FLegendKey CombatKeys[]={
			{TEXT("鼠标"),TEXT("瞄准")},{TEXT("左键"),TEXT("射击")},{TEXT("WASD"),TEXT("移动")},
			{TEXT("空格"),TEXT("跳跃")},{TEXT("Shift"),TEXT("闪避"),true},{TEXT("R"),TEXT("换弹")}};
		static constexpr int32 ActionRows=UE_ARRAY_COUNT(CombatKeys);
		static constexpr int32 LegendRows=ActionRows+2;
		static constexpr float LegendPitch=36.f;
		static FBox2f LegendBounds()
		{
			return FBox2f(FVector2f(28,143),FVector2f(232,143+LegendPitch*LegendRows+3));
		}

		static void LayoutBattleKeys(const FSimulation& Run,FReservations& Reserved,TFunctionRef<void(int32,float,float)> DrawRow)
		{
			if (!Run.Playing()) { return; }
			// The entire legend is fixed HUD. Moving silhouettes and transient labels never remove rows.
			const FBox2f Box=LegendBounds();
			Reserved.Add(Box);
			for (int32 I=0;I<LegendRows;++I)
			{
				DrawRow(I,Box.Min.X,Box.Min.Y+17+I*LegendPitch);
			}
		}

		void BattleKeys()
		{
			LayoutBattleKeys(S,Occupied,[this](int32 I,float L,float B)
			{
				Cut(L,B-16,204,32,Alpha(Navy,188),3);
				if (I<ActionRows)
				{
					const bool Dodge=CombatKeys[I].bDodge;
					Cut(L+5,B-13,76,26,Dodge?Mint:Lighter,3);
					Type(CombatKeys[I].Key,L+43,B,16,Dodge?Navy:Mint,true);
					Type(CombatKeys[I].Action,L+100,B,17,Text);
				}
				else { Type(I==ActionRows?TEXT("打空自动换弹"):TEXT("击中白色弱点增伤"),L+15,B,17,I==ActionRows?Dust:Text); }
			});
		}

		void World()
		{
			ProjectParcels();
			Assisted=R.bAssist?S.AssistTarget(R.AssistId):nullptr;
			const auto Aim=S.Aim();
			const bool Tide=S.Current==ETool::Tide;
			const bool bReach=Aim.Mob>=0;
			const FParcel* Watched=Tide && S.Mobs.IsValidIndex(Aim.Mob)?&S.Mobs[Aim.Mob]:nullptr;
			if (Tide && !Watched && R.bAssist)
			{
				const FParcel* Target=Assisted?Assisted:S.Focus();
				if (Target && FVector::DotProduct((Target->Center()-S.Input.View).GetSafeNormal(),S.Input.Ray)>.996)
				{ Watched=Target; }
			}
			const bool bCannotHit=Watched && !S.CanSweep(*Watched);
			Book(190,78,155,49,true);
			Book(W-193,61,155,31,true);
			Book(198,H-140,170,119,true);
			if (R.SupplyTime>0)
			{
				const auto Notice=BannerBounds(W,H);
				const auto Mid=Notice.GetCenter(),Half=Notice.GetExtent();
				Book(Mid.X,Mid.Y,Half.X+5,Half.Y+5,true);
			}
			if (DualReward()) { Book(292,H-265,72,21,true); }
			Book(W-201,H-83,164,50,true);
			Book(X,Y,42,42,true);
			const bool bReloadVisible=S.Playing() && S.Refill>0.f;
			const FBox2f Reload=ReloadBounds(X,Y);
			if (bReloadVisible)
			{
				const FVector2f Half=Reload.GetExtent()+FVector2f(5,5);
				Book(Reload.GetCenter().X,Reload.GetCenter().Y,Half.X,Half.Y,true);
			}
			if (S.Boss()) { Book(X,72,270,44,true); }
			if (R.Ouch>0)
			{
				const float Amount=R.Ouch/.64f;
				for (int i=0;i<12;++i)
				{
					const C Color=Alpha(Red,Amount*(110-9*i));
					Rect(0,i*5,W,5,Color); Rect(0,H-(i+1)*5,W,5,Color);
					Rect(i*6,0,6,H,Color); Rect(W-(i+1)*6,0,6,H,Color);
				}
				const FRotator Angle=((S.LastSource-S.Input.Hero).Rotation()-S.Input.Ray.Rotation()).GetNormalized();
				const float Theta=FMath::DegreesToRadians(Angle.Yaw);
				const FVector2D D(FMath::Sin(Theta),-FMath::Cos(Theta));
				const double Radius=bReloadVisible && D.Y>.65?88.:138.;
				const FVector2D Side(-D.Y,D.X), P=FVector2D(X,Y)+D*Radius;
				Book(P.X,P.Y,39,39,true);
				Book(X,Y+172,46,18,true);
				for (int sign:{-1,1})
				{
					const auto Q=P+Side*(sign*32)-D*12;
					Stroke(P.X,P.Y,Q.X,Q.Y,7,Red);
				}
				if (R.Incoming>0)
				{
					Type(FString::FromInt(FMath::Max(1,FMath::RoundToInt(R.Incoming))),X,Y+172,
						23,Red,true,false,true,true);
				}
			}
			if (R.Flash>0) { Rect(0,0,W,H,Alpha(Blue,R.Flash*132)); }
			ReserveFloorSignals();
			Occupied.Append(FloorSignals);
			BattleKeys();
			DropWarning(bReloadVisible);
			Targets(Aim);
			HitNumbers();
			if (bReloadVisible) { ReloadMeter(Reload); }

			const C AimColor=bReach && !bCannotHit?Gold:Text;
			const float Gap=(Tide?13.f:8.f)+8.f*FMath::Max(0.f,1-S.LastFire/.14f);
			for (int Sign:{-1,1})
			{
				const float DX=Sign*(Gap+4);
				Rect(X+DX-6,Y-2,12,4,Navy); Rect(X+DX-5,Y-1,10,2,AimColor);
				Rect(X-2,Y+DX-6,4,12,Navy); Rect(X-1,Y+DX-5,2,10,AimColor);
				if (R.Reticle>0)
				{
					for (int V:{-1,1}) { Stroke(X+Sign*11,Y+V*11,X+Sign*19,Y+V*19,3,R.CrossColor); }
				}
			}
			Rect(X-3,Y-3,6,6,Navy);
			Rect(X-2,Y-2,4,4,AimColor);
			if (S.LastFilled<.24f && S.Playing())
			{
				const float T=S.LastFilled/.24f;
				for (int Side:{-1,1})
				{
					Rect(X+Side*(31-10*T)-2,Y-6,4,12,Alpha(Mint,255*(1-T)));
				}
			}
			SupplyPins();
		}

		void Draw()
		{
#if !UE_BUILD_SHIPPING
			if (S.GM.bActive && R.bGMPanel) { GMPanel(); return; }
#endif
			if (R.Intro.Active()) { FirstConnection(); }
			else if (R.bInspecting) { Shelf(); }
			else if (S.State==EState::Lobby) { Lobby(); }
			else if (!R.bPause && S.State==EState::Victory && R.Elapsed<.80f)
			{
				World(); Bars();
			}
			else if (R.bPause || S.WonOrLost()) { Recap(); }
			else if (S.State==EState::Choice) { Cards(); }
			else { World(); Bars(); }
		}
	};
}

void FPixelRun::Paint(UCanvas* Canvas)
{
	Viewport=FVector2D(Canvas->SizeX,Canvas->SizeY);
	if (Viewport.X<=0 || Viewport.Y<=0) { return; }
	Unit=FMath::Min(Viewport.X/1600.,Viewport.Y/900.);
	Layout=Viewport/Unit;
	ShiftHUD::FPress(*this,Canvas).Draw();
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftStoryLayout,"PixelShift.Feedback.StoryLayout",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftStoryLayout::RunTest(const FString&)
{
	using namespace ShiftStorySprites;
	for (const auto* Art:{&Siris,&Anka,&VR})
	{
		const bool bVisor=Art==&VR;
		const auto Pixels=FShiftStoryArt::FStorySprite::Decode(*Art);
		TestTrue(TEXT("complete portrait or visor grid"),Art->Width==(bVisor?24:96) && Art->Height==(bVisor?14:96) &&
			Pixels.Num()==Art->Width*Art->Height);
		TestTrue(TEXT("preserves opaque colours and cutout"),Pixels.ContainsByPredicate([](FColor C){return C.A==0;}) &&
			Pixels.ContainsByPredicate([](FColor C){return C.A==255;}));
	}
	for (int32 Page=0;Page<FShiftIntro::PageCount;++Page)
	{
		const auto& Speech=ShiftHUD::Conversation[Page];
		TestTrue(TEXT("dialogue fits two rows with the same speaker as the voice"),
			Speech.bAnka==(Page%2!=0) && *Speech.First && FCString::Strlen(Speech.First)<=35 && FCString::Strlen(Speech.Second)<=35);
	}
	for (const FVector2D Frame:{FVector2D(1280,720),FVector2D(1600,900),FVector2D(2560,1080),FVector2D(1280,1024),FVector2D(3840,2160)})
	{
		const FVector2D Layout=Frame/FMath::Min(Frame.X/1600.,Frame.Y/900.);
		const FBox2D Trial=FPixelRun::TrialBounds(Layout);
		const FBox2D Replay=FShiftIntro::ReplayBounds(Layout);
		const FBox2D Next=FShiftIntro::NextBounds(Layout);
		const FBox2D Skip=FShiftIntro::SkipBounds(Layout);
		TestTrue(TEXT("trial and replay do not share a click or touch weapon slots"),
			Trial.Min.X>0 && Trial.Min.Y>Layout.Y*.5+253 && Replay.Min.Y==Trial.Min.Y &&
			Trial.Max.X<Replay.Min.X && Replay.Max.X<Layout.X*.5-357);
		TestTrue(TEXT("skip and advance targets stay on screen and separate"),
			Skip.Min.Y>0 && Skip.Max.X<Layout.X && Skip.Max.Y<Next.Min.Y && Next.Max.Y<Layout.Y && Next.Max.X<Layout.X);
		using FHUD=ShiftHUD::FPress;
		const auto Legend=FHUD::LegendBounds();
		TestTrue(TEXT("jump, dodge, reload and both notes fit inside eight protected rows"),
			FHUD::LegendRows==8 && FString(FHUD::CombatKeys[3].Key)==TEXT("空格") &&
			FHUD::CombatKeys[4].bDodge && FString(FHUD::CombatKeys[4].Key)==TEXT("Shift") && FString(FHUD::CombatKeys[4].Action)==TEXT("闪避") &&
			FString(FHUD::CombatKeys[5].Key)==TEXT("R") && Legend.GetSize().Y>=7*FHUD::LegendPitch+34);
		TestTrue(TEXT("left legend avoids room panel, reticle and player vitals"),
			Legend.Min.X>0 && Legend.Min.Y>127 && Legend.Max.X<Layout.X*.5-280 && Legend.Max.Y<Layout.Y-286);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftBattleKeyLayout,"PixelShift.Feedback.BattleKeyOverlap",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftBattleKeyLayout::RunTest(const FString&)
{
	using FHUD=ShiftHUD::FPress;
	FSimulation Run;
	const auto Legend=FHUD::LegendBounds();
	FHUD::FReservations Reserved;
	for (EState State:{EState::Lobby,EState::Cleared,EState::Choice,EState::Defeat,EState::Victory,EState::Fight,EState::Between})
	{
		Run.State=State;
		const bool Visible=State==EState::Fight || State==EState::Between;
		Reserved.Reset();
		Reserved.Add(Legend.ExpandBy(10.f)); // A projected attack crossing all eight rows.
		int32 Rows=0;
		FHUD::LayoutBattleKeys(Run,Reserved,[&](int32 Index,float L,float B)
		{
			TestTrue(TEXT("each prompt keeps its original row"),Index==Rows && L==Legend.Min.X &&
				B==Legend.Min.Y+17+Rows*FHUD::LegendPitch);
			++Rows;
		});
		TestEqual(TEXT("combat and wave breaks keep all six bindings and both notes"),Rows,Visible?8:0);
		TestEqual(TEXT("only a visible legend reserves space"),Reserved.Num(),Visible?2:1);
	}
	Run.State=EState::Fight;
	Reserved.Reset();
	FHUD::LayoutBattleKeys(Run,Reserved,[](int32,float,float){});
	FHUD::FSilhouette Enemy{1,FBox2f(FVector2f(150,260),FVector2f(230,370)),FBox2f(ForceInit),{}};
	FHUD::FColumn Stack;
	Stack.Owner=&Enemy;
	Stack.Anchor=Enemy.Body.GetCenter();
	FShiftLabel Hit{};
	Hit.Size=30.f;
	Hit.Copy=TEXT("116");
	Stack.Add(Hit);
	const auto Clear=[&](const FBox2f& Area)
	{
		return !Reserved.ContainsByPredicate([&](const FBox2f& Box){ return Box.Intersect(Area); });
	};
	FHUD::FPlacement Place;
	TestTrue(TEXT("hit numbers move around the legend when a monster passes behind it"),
		!Clear(Enemy.Body) && FHUD::ChoosePlacement(Stack,nullptr,false,1600,900,Clear,Place) && !Legend.Intersect(Place.Area));
	const FVector2f Mid(800,450),Axis(-.8f,-.6f);
	for (bool Danger:{false,true})
	{
		const auto Original=FHUD::CueAnchor(Mid,Axis,Danger,false);
		const auto Moved=FHUD::CueAnchor(Mid,Axis,Danger,true);
		TestTrue(TEXT("left arrows clear the controls and keep their original bearing"),
			Legend.IsInsideOrOn(Original) && Moved.X>Legend.Max.X+(Danger?26.f:14.f) &&
			(Moved-Mid).GetSafeNormal().Equals((Original-Mid).GetSafeNormal(),.0001f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftNoticeLayout,"PixelShift.Feedback.NoticeLayout",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftNoticeLayout::RunTest(const FString&)
{
	using FHUD=ShiftHUD::FPress;
	for (FVector2f Frame:{FVector2f(1280,720),FVector2f(1600,900),FVector2f(2560,1080),FVector2f(1280,1024),FVector2f(3840,2160)})
	{
		const float Unit=FMath::Min(Frame.X/1600.f,Frame.Y/900.f);
		const FVector2f Layout=Frame/Unit;
		const FBox2f Area=FHUD::BannerBounds(Layout.X,Layout.Y);
		TestTrue(TEXT("centred above aim across display ratios"),(Area.GetCenter()*Unit).Equals(FVector2f(Frame.X*.5f,Frame.Y*.22f),.01f));
		TestTrue(TEXT("avoids boss bar, both corners and reticle"),Area.Min.Y>121 && Area.Max.Y<Layout.Y*.5f-47 &&
			Area.Min.X>345 && Area.Max.X<Layout.X-348 && Area.GetSize().Equals(FVector2f(400,96),.01f));
	}
	int32 Pixels=0;
	bool bFits=true;
	ShiftAnkaNotice::DrawPortrait([&](int32 Left,int32 Top,int32 Width,int32 Height,FColor Color)
	{
		bFits&=Left>=0 && Top>=0 && Width>0 && Height>0 && Left+Width<=ShiftAnkaNotice::Width &&
			Top+Height<=ShiftAnkaNotice::Height && Color.A!=0;
		Pixels+=Width*Height;
	});
	TestTrue(TEXT("portrait contains visible runs inside the shared frame"),bFits && Pixels>0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDamageReadout,"PixelShift.Feedback.DamageReadout",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftDamageReadout::RunTest(const FString&)
{
	using FHUD=ShiftHUD::FPress;
	// Simulate the numeric totals already supplied by the signal layer.
	FShiftLabel Core{},Ordinary{},Side{},Thunder{},Drone{},Tick{},SideTick{};
	Core.Cause=EPulse::Core;
	Core.Size=30.f;
	Core.Copy=TEXT("173");
	Ordinary.Size=21.f;
	Ordinary.Copy=TEXT("56");
	Side.bSecondary=true;
	Side.Size=17.f;
	Side.Copy=TEXT("39");
	Side.Hits=2;
	Thunder.PerkSource=EPerkSource::Thunder;
	Thunder.Cause=EPulse::Burst;
	Thunder.Copy=TEXT("35");
	Drone.PerkSource=EPerkSource::Drone;
	Drone.Cause=EPulse::Burst;
	Drone.Copy=TEXT("24");
	Tick.bVortexTick=true;
	Tick.Copy=TEXT("546");
	Tick.Hits=12;
	SideTick.bVortexTick=true;
	SideTick.bSecondary=true;
	SideTick.Copy=TEXT("13");
	FHUD::FColumn Stack;
	for (const auto* Note:{&Side,&SideTick,&Core,&Thunder,&Core,&Thunder,&Drone,&Tick}) { Stack.Add(*Note); }
	TestEqual(TEXT("eight contacts fit four lines"),Stack.Rows.Num(),4);
	if (Stack.Rows.Num()!=4) { return false; }
	TestTrue(TEXT("strongest row is actual primary"),Stack.Rows[0].Note==&Core && Stack.Rows[0].Note->Copy==TEXT("173"));
	TestTrue(TEXT("thunder and drone remain identifiable"),Stack.Rows[1].Note==&Thunder && Stack.Rows[2].Note==&Drone);
	TestTrue(TEXT("main tick retains its accumulated numeric total"),Stack.Rows[3].Note==&Tick && Stack.Rows[3].Note->Copy==TEXT("546"));
	for (const auto& Row:Stack.Rows)
	{
		TestTrue(TEXT("numeric totals have no prefixes or multipliers"),Row.Note->Copy.IsNumeric());
	}
	FHUD::FColumn Fresh;
	for (const auto* Note:{&Side,&Ordinary,&Core}) { Fresh.Add(*Note); }
	TestTrue(TEXT("new direct hit replaces old critical and precedes split"),Fresh.Rows.Num()==2 &&
		Fresh.Rows[0].Note==&Ordinary && Fresh.Rows[1].Note==&Side);
	const FVector Contact(630,117,64);
	FParcel Runner;
	Runner.Pos=FVector(630,117,0);
	const FVector Before=FHUD::LabelPoint(&Runner,Contact);
	Runner.Pos.Y+=106;
	TestTrue(TEXT("moving target carries patch readout"),FHUD::LabelPoint(&Runner,Contact).Equals(Before+FVector(0,106,0)));
	Runner.HP=0;
	TestTrue(TEXT("defeat and removal use final contact"),FHUD::LabelPoint(&Runner,Contact)==Contact &&
		FHUD::LabelPoint(nullptr,Contact)==Contact);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDamageLayout,"PixelShift.Feedback.DamageLayout",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftDamageLayout::RunTest(const FString&)
{
	using FHUD=ShiftHUD::FPress;
	const FBox2f Reload=FHUD::ReloadBounds(800.f,450.f);
	TestTrue(TEXT("reload stays under the sight and above incoming damage"),
		Reload.GetCenter()==FVector2f(800,570) && Reload.Min.Y>450+90 && Reload.Max.Y<450+154);
	TestTrue(TEXT("wide layouts follow the horizontal centre of the sight"),
		FHUD::ReloadBounds(1050.f,450.f).GetCenter()==FVector2f(1050,570));
	FInput View;
	View.Hero=FVector(160,320,92);
	View.Ray=FVector(0,.6,.8);
	TestTrue(TEXT("offscreen attack keeps its true rear bearing when aiming up"),
		FHUD::Bearing(View,View.Hero+FVector(0,-90,135)).Equals(FVector2f(0,1)));
	TestTrue(TEXT("front is always up and right is always right"),
		FHUD::Bearing(View,View.Hero+FVector(0,190,-70)).Equals(FVector2f(0,-1)) &&
		FHUD::Bearing(View,View.Hero+FVector(-92,0,0)).Equals(FVector2f(1,0)));
	TArray<FFlight> Drops;
	for (int32 I=0;I<3;++I)
	{
		auto& F=Drops.AddDefaulted_GetRef();
		F.Type=EShot::Drop;
		F.Span=1.f;
		F.Life=I==0?.7f:I==1?.2f:.1f;
		F.Landing=View.Hero+FVector(0,I==0?100:I==1?-80:300,-92);
	}
	const ShiftHUD::FThreatMap Overlap(View,Drops);
	TestEqual(TEXT("the arc uses the earliest overlapping strike, never an outside strike"),Overlap.First,1);
	TestTrue(TEXT("rear impact projects below the player"),Overlap.Areas.IsValidIndex(Overlap.First) &&
		Overlap.Areas[Overlap.First].Center.Y>0);
	// Remaining is 1 - (1 - Life / Span). One float ULP is lost at 0.2.
	TestTrue(TEXT("the earliest impact sets the remaining fraction"),
		FMath::IsNearlyEqual(Overlap.Remaining,.2f,1.e-6f));
	View.Hero.X+=500;
	TestEqual(TEXT("leaving all ranges hides the arc"),ShiftHUD::FThreatMap(View,Drops).First,INDEX_NONE);
	FHUD::FSilhouette Boss{42,FBox2f(FVector2f(656,258),FVector2f(944,582)),
		FBox2f(FVector2f(705,328),FVector2f(896,492)),{}};
	TestTrue(TEXT("the head exclusion extends beyond the face"),
		Boss.CoversHead(FBox2f(FVector2f(897,275),FVector2f(936,310))));
	FHUD::FColumn Stack;
	Stack.Anchor=FVector2f(800,430);
	Stack.Owner=&Boss;
	FShiftLabel Hit{},Zap{},Bot{},Tick{};
	Hit.Size=30.f;
	Hit.Cause=EPulse::Core;
	Hit.Copy=TEXT("116");
	Stack.Add(Hit);
	TArray<FBox2f> Blocked{
		FBox2f(FVector2f(530,28),FVector2f(1070,116)),
		FBox2f(FVector2f(565,124),FVector2f(1035,168)),
		FBox2f(FVector2f(758,408),FVector2f(842,492))};
	auto Clear=[&](const FBox2f& Area)
	{
		return !Blocked.ContainsByPredicate([&Area](const FBox2f& Box){ return Area.Intersect(Box); });
	};
	FHUD::FPlacement First,Next;
	if (!TestTrue(TEXT("initial hit fits beside boss"),FHUD::ChoosePlacement(Stack,nullptr,true,1600,900,Clear,First))) { return false; }
	TestTrue(TEXT("a primary number must clear the whole shoulder"),First.Area.Min.X>Boss.Body.Max.X);
	const FVector2f BadOffset=FVector2f(915,306)-Stack.Anchor;
	TestTrue(TEXT("a stale number on the head must be moved"),
		FHUD::ChoosePlacement(Stack,&BadOffset,true,1600,900,Clear,Next) && !Boss.CoversHead(Next.Area));
	auto MiddleOnly=[](const FBox2f& Area){ return Area.Min.X>650 && Area.Max.X<950; };
	TestTrue(TEXT("when both flanks are blocked the number fits above the head"),
		FHUD::ChoosePlacement(Stack,nullptr,true,1600,900,MiddleOnly,Next) && Next.bUp && Next.Area.Max.Y<Boss.Body.Min.Y);
	const FVector2f Offset=First.Head-Stack.Anchor;
	Zap.PerkSource=EPerkSource::Thunder;
	Zap.Copy=TEXT("35");
	Bot.PerkSource=EPerkSource::Drone;
	Bot.Copy=TEXT("24");
	Tick.bVortexTick=true;
	Tick.Copy=TEXT("46");
	Stack.Add(Zap);
	Stack.Add(Bot);
	Stack.Add(Tick);
	Stack.Anchor+=FVector2f(-3,2);
	if (!TestTrue(TEXT("stack fits after movement"),FHUD::ChoosePlacement(Stack,&Offset,true,1600,900,Clear,Next))) { return false; }
	TestTrue(TEXT("adding three sources preserves the main offset"),Next.Head-Stack.Anchor==Offset && Next.Count==4);
	TestTrue(TEXT("head, shoulders, reticle and boss health remain visible"),!Boss.CoversHead(Next.Area) && Clear(Next.Area));
	Blocked.Add(FBox2f(FVector2f(0,298),FVector2f(1600,900)));
	TestTrue(TEXT("floor warning trims the tail before changing sides"),
		FHUD::ChoosePlacement(Stack,&Offset,true,1600,900,Clear,Next) && Next.Count==1 &&
		Next.Head-Stack.Anchor==Offset && Clear(Next.Area));
	Blocked.Add(FBox2f(FVector2f(0,0),FVector2f(1600,300)));
	TestFalse(TEXT("never overwrite a protected surface"),FHUD::ChoosePlacement(Stack,&Offset,true,1600,900,Clear,Next));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSupplyAndRanks,"PixelShift.Feedback.SupplyAndRanks",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftSupplyAndRanks::RunTest(const FString&)
{
	using FHUD=ShiftHUD::FPress;
	TestTrue(TEXT("only effective gains are shown"),FHUD::GainText(ESupply::None,14).IsEmpty() &&
		FHUD::GainText(ESupply::Shield,0).IsEmpty() && FHUD::GainText(ESupply::Health,0).IsEmpty());
	TestTrue(TEXT("tactical radii are never displayed as recovery"),
		FHUD::GainText(ESupply::Blast,550).IsEmpty() && FHUD::GainText(ESupply::Pulse,800).IsEmpty());
	TestEqual(TEXT("health is capped by actual recovery"),FHUD::GainText(ESupply::Health,3.25f),FString(TEXT("+3.25")));
	TestEqual(TEXT("shield is capped by actual gain"),FHUD::GainText(ESupply::Shield,2),FString(TEXT("+2")));
	FSimulation Run;
	for (EPerk Perk:{EPerk::Drone,EPerk::Arc,EPerk::Turret})
	{
		const int32 Id=int32(Perk);
		const auto NewCard=FHUD::CardLines(Run,Id,true);
		TestTrue(TEXT("first pickup gives a unit"),NewCard.Second.Contains(TEXT("0 → 1")));
		Run.Owned.Add(Id);
		for (int32 Level=1;Level<=RankLimit(Id);++Level)
		{
			Run.ExtraRanks[Id]=Level-1;
			const auto Before=FHUD::CardLines(Run,Id,false);
			const auto After=FHUD::CardLines(Run,Id,true);
			const FString Delta=FString::Printf(TEXT("%d → %d"),Level,FMath::Min(Level+1,RankLimit(Id)));
			TestTrue(TEXT("owned effects never advertise unearned upgrades"),!Before.Second.Contains(TEXT("→")));
			TestTrue(TEXT("offer reflects actual next level and cap"),After.Second.Contains(Delta));
			TestEqual(TEXT("reading cards leaves gameplay untouched"),Run.Rank(Perk),Level);
		}
	}
	const int32 Thunder=int32(EPerk::Thunder);
	Run.Owned.Add(Thunder);
	const auto Up=FHUD::CardLines(Run,Thunder,true);
	TestTrue(TEXT("thunder shows both radius and damage changes"),Up.First.Contains(TEXT("→")) && Up.Second.Contains(TEXT("→")));
	Run.Room=CampaignRooms-1;
	Run.bBossDown=true;
	Run.Pending.Add(EKind::Skater);
	TestTrue(TEXT("pending guards still count in the remaining enemy total"),
		FHUD::GuardsRemain(Run) && FHUD::WaveCaption(Run)==TEXT("剩 1 个护卫"));
	Run.Pending.Reset();
	TestFalse(TEXT("clear the escort count once all are defeated"),FHUD::GuardsRemain(Run));
	FShiftLabel Main{},Arc{},Bot{},Turret{};
	Main.Copy=TEXT("56");
	Main.Size=21;
	Arc.bArc=true;
	Arc.Cause=Bot.Cause=Turret.Cause=EPulse::Burst;
	Arc.Copy=TEXT("28");
	Bot.PerkSource=EPerkSource::Drone;
	Bot.Copy=TEXT("24");
	Turret.PerkSource=EPerkSource::Turret;
	Turret.Copy=TEXT("28");
	FHUD::FColumn Stack;
	for (const auto* Note:{&Bot,&Turret,&Arc,&Main}) { Stack.Add(*Note); }
	TestTrue(TEXT("direct hit, lightning, drones and turret each own one visible line"),
		Stack.Rows.Num()==4 && Stack.Rows[0].Note==&Main && Stack.Rows[1].Note==&Arc &&
		Stack.Rows[2].Note==&Bot && Stack.Rows[3].Note==&Turret &&
		Stack.Rows[2].Priority!=Stack.Rows[3].Priority);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDraftReroll,"PixelShift.Feedback.DraftReroll",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftDraftReroll::RunTest(const FString&)
{
	using FHUD=ShiftHUD::FPress;
	for (const FVector2D Size:{FVector2D(1600,900),FVector2D(2100,900),FVector2D(1600,1200)})
	{
		const auto Area=FPixelRun::RerollBounds(Size);
		TestTrue(TEXT("the hit area fits below cards and to the left of G"),Area.Min.X>=0 &&
			Area.Min.Y>Size.Y*.5+153 && Area.Max.X<Size.X*.5+87 && Area.Max.Y<Size.Y);
	}
	for (int32 Page=0;Page<4;++Page)
	{
		FSimulation Run;
		Run.Seed=710045;
		Run.State=EState::Choice;
		Run.Room=Page==3?CampaignRooms:0;
		Run.Wave=Page==2?1:0;
		if (Page>0) { Run.Stats.OpeningCard=int32(EPerk::HeavyShot); }
		if (Page>1) { Run.Stats.BuildCard=int32(EPerk::Turret); }
		if (Page==1)
		{
			Run.Offer[0]=int32(EPerk::Drone);
			Run.Offer[1]=int32(EPerk::Arc);
			Run.Offer[2]=int32(EPerk::Turret);
			TestTrue(TEXT("only the original trio has starter tags"),Run.StarterPage() &&
				FHUD::CardTag(Run,Run.Offer[2])==TEXT("手动放置"));
		}
		Run.HP=11.25f;
		Run.Shield=37.f;
		Run.bRequest=Run.CanRequest();
		const bool Requested=Run.bRequest;
		TestTrue(TEXT("each decision starts with a visible free draw"),Run.CanReroll() &&
			FHUD::RerollLabel(Run).Contains(TEXT("免费")) && Requested==(Page==2));
		TestTrue(TEXT("Tab takes the free draw only"),FPixelRun::TryReroll(Run,EKeys::Tab,IE_Pressed,INDEX_NONE) &&
			Run.HP==11.25f && Run.Tickets==0 && Run.Rerolls==1 && FHUD::RerollLabel(Run).Contains(TEXT("10 点生命")));
		for (int32 Id:Run.Offer)
		{
			TestTrue(TEXT("ordinary cards never inherit starter labels"),!Run.StarterPage() && Id>=0 &&
				FHUD::CardTag(Run,Id)!=TEXT("手动放置"));
		}
		for (auto Event:{IE_Repeat,IE_Released,IE_DoubleClick})
		{
			TestFalse(TEXT("no Tab repeat charge"),FPixelRun::TryReroll(Run,EKeys::Tab,Event,INDEX_NONE));
			TestFalse(TEXT("no extra mouse charge"),FPixelRun::TryReroll(Run,EKeys::LeftMouseButton,Event,10));
		}
		TestFalse(TEXT("click outside button"),FPixelRun::TryReroll(Run,EKeys::LeftMouseButton,IE_Pressed,4));
		TestTrue(TEXT("mouse pays exactly 10 and shows the remaining fraction"),
			FPixelRun::TryReroll(Run,EKeys::LeftMouseButton,IE_Pressed,10) && Run.HP==1.25f &&
			FHUD::RerollLabel(Run).Contains(TEXT("0.25 点生命")));
		TestTrue(TEXT("last fraction goes to 1 HP, preserves G and shield"),
			FPixelRun::TryReroll(Run,EKeys::Tab,IE_Pressed,INDEX_NONE) && Run.HP==1.f &&
			Run.Shield==37.f && Run.bRequest==Requested && Run.Rerolls==3);
		TestTrue(TEXT("blocked at the floor"),!Run.CanReroll() && FHUD::RerollLabel(Run).Contains(TEXT("无法重抽")) &&
			!FPixelRun::TryReroll(Run,EKeys::Tab,IE_Pressed,INDEX_NONE));
		Run.HP=.75f;
		TestTrue(TEXT("a fractional life below one is never rounded up or charged"),
			FHUD::LifeText(Run.HP)==TEXT("0.75") && FHUD::RerollLabel(Run).Contains(TEXT("生命不足")) &&
			!FPixelRun::TryReroll(Run,EKeys::Tab,IE_Pressed,INDEX_NONE) && Run.HP==.75f);
		Run.HP=1.f;
		Run.Tickets=1;
		TestTrue(TEXT("free draw remains available at the floor"),FHUD::RerollLabel(Run).Contains(TEXT("免费")) &&
			FPixelRun::TryReroll(Run,EKeys::LeftMouseButton,IE_Pressed,10) && Run.HP==1.f);
	}
	for (int32 Room:{4,9,14})
	{
		FSimulation Run;
		Run.State=EState::Choice;
		Run.Room=Room;
		Run.BossPick=1;
		Run.bRequest=Run.CanRequest();
		TestTrue(TEXT("first reward offers its own redraw"),FHUD::RewardProgress(Run).Contains(TEXT("第 1/2 次")) &&
			Run.bRequest==(Room!=14) && FPixelRun::TryReroll(Run,EKeys::Tab,IE_Pressed,INDEX_NONE));
		TestTrue(TEXT("second reward stays in Choice with a new free roll and the same challenge flag"),
			Run.Choose(1) && Run.State==EState::Choice && Run.Tickets==1 && Run.Rerolls==0 &&
			FHUD::RewardProgress(Run).Contains(TEXT("第 2/2 次")) && Run.bRequest==(Room!=14) &&
			FPixelRun::TryReroll(Run,EKeys::LeftMouseButton,IE_Pressed,10));
		TestTrue(TEXT("only the second choice advances"),Run.Choose(0) && FHUD::RewardProgress(Run).IsEmpty() &&
			(Room==14?Run.CanStartEndless():Run.Room==Room+1));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDraftReadouts,"PixelShift.Feedback.DraftReadouts",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftDraftReadouts::RunTest(const FString&)
{
	using FHUD=ShiftHUD::FPress;
	FSimulation Run;
	auto Lines=[&Run](EPerk P,bool Offer){return FHUD::CardLines(Run,int32(P),Offer);};
	TestTrue(TEXT("placement key is visible on the turret card"),Lines(EPerk::Turret,true).First.Contains(TEXT("E")));
	for (ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
	{
		Run.Current=Device;
		const auto Heavy=Lines(EPerk::HeavyShot,true);
		TestTrue(TEXT("all weapons start at one and add half of base without increasing damage"),
			Heavy.First.Contains(TEXT("+50%")) && Heavy.First.Contains(TEXT("不增加伤害")) &&
			Heavy.Second.Contains(TEXT("100% → 150%")));
		TestTrue(TEXT("only Gemini previews primary coin splash"),
			Device==ETool::Gemini?Heavy.Detail.Contains(TEXT("主弹溅射半径  2.6 → 3.9 米")):Heavy.Detail.IsEmpty());
		const auto Split=Lines(EPerk::SplitShot,true);
		TestTrue(TEXT("split shape and side damage are visible"),Split.First.Contains(TEXT("画弧")) &&
			Split.First.Contains(TEXT("4 米后平行")) && Split.Second.Contains(TEXT("35%")) && Split.Second.Contains(TEXT("0 → 1 束")));
		const auto Seek=Lines(EPerk::SeekingShot,true);
		TestTrue(TEXT("homing explains all shots, manual weak point aim and the permanent tradeoff"),
			Seek.First.Contains(TEXT("全弹追踪")) && Seek.First.Contains(TEXT("瞄准弱点才追弱点")) &&
			Seek.Second.Contains(TEXT("70%")) && Seek.Second.Contains(TEXT("永久")) &&
			Lines(EPerk::SeekingShot,false).First==Seek.First);
	}
	const auto Trail=Lines(EPerk::Trail,true);
	TestTrue(TEXT("initial trail duration, radius and damage"),Trail.First.Contains(TEXT("3.0")) &&
		Trail.Second.Contains(TEXT("0.86")) && Trail.Second.Contains(TEXT("22")));
	for (EPerk P:{EPerk::SplitShot,EPerk::HeavyShot,EPerk::Pierce,EPerk::Bounce,EPerk::Orbit,EPerk::Trail,
		EPerk::Leech,EPerk::Frenzy,EPerk::Magazine,EPerk::Haste,EPerk::Thorns,EPerk::ShieldOrb,EPerk::Frost})
	{
		const int32 Id=int32(P);
		Run.Owned.Add(Id);
		for (int32 Rank=1;Rank<=RankLimit(Id);++Rank)
		{
			Run.ExtraRanks[Id]=Rank-1;
			const auto Current=Lines(P,false);
			TestTrue(TEXT("inventory only shows owned values"),!Current.First.Contains(TEXT("→")) &&
				!Current.Second.Contains(TEXT("→")));
			if (Rank==RankLimit(Id)) { continue; }
			const auto Upgrade=Lines(P,true);
			TestTrue(TEXT("next rank is shown before choosing"),Upgrade.Second.Contains(TEXT("→")));
		}
	}
	TestTrue(TEXT("size only at twenty ranks"),Lines(EPerk::HeavyShot,false).Second.Contains(TEXT("1100%")) &&
		Lines(EPerk::HeavyShot,false).First.Contains(TEXT("不增加伤害")));
	Run.Current=ETool::Gemini;
	const auto MaxCoin=Lines(EPerk::HeavyShot,false);
	TestTrue(TEXT("Gemini max rank inventory contains size and actual splash, with no extra upgrade"),
		MaxCoin.Second.Contains(TEXT("1100%")) && MaxCoin.Second.Contains(TEXT("28.6 米")) &&
		!MaxCoin.Second.Contains(TEXT("→")) && MaxCoin.Detail.IsEmpty() &&
		Lines(EPerk::Magazine,false).Second.Contains(TEXT("6 发")));
	for (int32 Level=MaxHeavy-1;Level>0;--Level)
	{
		Run.ExtraRanks[int32(EPerk::HeavyShot)]=Level-1;
		const auto Change=Lines(EPerk::HeavyShot,true);
		TestTrue(TEXT("Gemini draft matches both size and radius at each rank"),
			Change.Second.Contains(FString::Printf(TEXT("%d%% → %d%%"),100+Level*50,150+Level*50)) &&
			Change.Detail.Contains(FString::Printf(TEXT("%.1f → %.1f 米"),2.6+Level*1.3,3.9+Level*1.3)) &&
			FHUD::CardTextSize(Change.Detail,21,342)>=18.f);
	}
	Run.Current=ETool::Falcon;
	TestTrue(TEXT("same rank after weapon change"),Lines(EPerk::HeavyShot,true).Second.Contains(TEXT("150% → 200%")) &&
		Lines(EPerk::HeavyShot,true).Detail.IsEmpty() && !Lines(EPerk::HeavyShot,false).Second.Contains(TEXT("溅射")) &&
		Lines(EPerk::Magazine,false).Second.Contains(TEXT("54 发")));
	Run.ExtraRanks[int32(EPerk::HeavyShot)]=MaxHeavy-1;
	const auto Final=Lines(EPerk::Trail,false);
	TestTrue(TEXT("area boost applies once to a max rank trail"),Final.First.Contains(TEXT("5.0")) &&
		Final.Second.Contains(TEXT("2.13")) && Final.Second.Contains(TEXT("54")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDenseInventory,"PixelShift.Feedback.DenseInventory",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftDenseInventory::RunTest(const FString&)
{
	using FHUD=ShiftHUD::FPress;
	for (int32 Count=1;Count<=CardCount;++Count)
	{
		const auto Grid=FHUD::DraftGrid(Count);
		TArray<FBox2f> Cells;
		for (int32 Index=0;Index<Count;++Index)
		{
			const auto Min=Grid.Cell(Index);
			const FBox2f Area(Min,Min+FVector2f(Grid.Icon,Grid.Icon));
			TestTrue(TEXT("icons clear the count, tooltip, route and draft"),Min.X>108 && Min.Y>-35 &&
				Area.Max.X<897 && Area.Max.Y<50);
			TestFalse(TEXT("icon hover regions never overlap"),Cells.ContainsByPredicate(
				[&Area](const FBox2f& Cell){ return Cell.Intersect(Area); }));
			Cells.Add(Area);
		}
	}
	for (int32 Id=0;Id<CardCount;++Id)
	{
		const auto& Icon=ShiftHUD::Artwork(Id);
		TestTrue(TEXT("card artwork has exactly one complete tile"),Icon.Columns==17 && Icon.Rows==17 &&
			FCStringAnsi::Strlen(Icon.Data)==Icon.Columns*Icon.Rows);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftGradeText,"PixelShift.Feedback.DraftQuality",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FShiftGradeText::RunTest(const FString&)
{
	using FHUD=ShiftHUD::FPress;
	const TCHAR* Quality[]={TEXT("青铜"),TEXT("白银"),TEXT("黄金")};
	for (int32 Id=0;Id<CardCount;++Id)
	{
		const auto Perk=EPerk(Id);
		for (int32 Slot=0;Slot<3;++Slot)
		{
			for (int32 Before:{0,FMath::Min(19,RankLimit(Id)-1)})
			{
				FSimulation Run;
				Run.State=EState::Choice;
				if (Perk>=EPerk::SummonPower) { Run.Owned.Add(int32(EPerk::Drone)); }
				if (Before>0)
				{
					Run.Owned.Add(Id);
					Run.ExtraRanks[Id]=Before-1;
					if (Perk==EPerk::Night) { Run.HP=Run.MaxHP=120+35*Before; }
				}
				Run.Offer[Slot]=Id;
				Run.OfferRanks[Slot]=Stackable(Id)?Slot+1:1;
				const auto Print=FHUD::PrintOffer(Run,Slot);
				const int32 Expected=FMath::Min(Slot+1,RankLimit(Id)-Before);
				TestTrue(TEXT("badge preserves grade but prints effective gain"),
					Print.Gain==Expected && Print.Level==Before+Expected &&
					(Stackable(Id)?Print.Label()==FString::Printf(TEXT("%s  +%d"),Quality[Slot],Expected):Print.Label().IsEmpty()));
				const auto Offer=FHUD::CardLines(Run,Id,true,Print.Gain);
				TestTrue(TEXT("all offers fit the ticket text area"),
					FHUD::CardTextSize(Offer.First,22,342)>=15.f && FHUD::CardTextSize(Offer.Second,22,342)>=15.f &&
					FHUD::CardTextSize(Offer.Detail,21,342)>=15.f);
				TestTrue(TEXT("preview and actual choice agree without stacking one-offs"),
					Run.Rank(Perk)==Before && Run.Choose(Slot) && Run.Rank(Perk)==Print.Level);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftGradePreview,"PixelShift.Feedback.GradePreviews",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FShiftGradePreview::RunTest(const FString&)
{
	using FHUD=ShiftHUD::FPress;
	FSimulation Run;
	auto Gold=[&](EPerk Perk)
	{
		const int32 Id=int32(Perk);
		Run.Offer[1]=Id;
		Run.OfferRanks[1]=3;
		return FHUD::CardLines(Run,Id,true,FHUD::PrintOffer(Run,1).Gain);
	};
	TestTrue(TEXT("multi-rank life and recovery"),Gold(EPerk::Night).First.Contains(TEXT("105")) &&
		Gold(EPerk::Night).Second.Contains(TEXT("120 → 225")) && Gold(EPerk::Repair).Second.Contains(TEXT("0 → 18")));
	TestTrue(TEXT("multi-rank magazine"),Gold(EPerk::Magazine).First.Contains(TEXT("150%")) &&
		Gold(EPerk::Magazine).Second.Contains(TEXT("18 → 45")));
	TestTrue(TEXT("damage and explosion"),Gold(EPerk::Power).Second.Contains(TEXT("+45%")) &&
		Gold(EPerk::Precision).Second.Contains(TEXT("+105%")) && Gold(EPerk::DeathBurst).Second.Contains(TEXT("180")));
	TestTrue(TEXT("the first three levels of thunder and trail"),Gold(EPerk::Thunder).First.Contains(TEXT("3.35")) &&
		Gold(EPerk::Thunder).Second.Contains(TEXT("90%")) && Gold(EPerk::Trail).First.Contains(TEXT("4.0")) &&
		Gold(EPerk::Trail).Second.Contains(TEXT("38")));
	Run.Current=ETool::Gemini;
	TestTrue(TEXT("gold primary coin grows by three ranks"),Gold(EPerk::HeavyShot).Detail.Contains(TEXT("2.6 → 6.5")));
	for (auto Perk:{EPerk::Drone,EPerk::Turret,EPerk::Arc})
	{
		TestTrue(TEXT("three ranks on starter builds"),Gold(Perk).Second.Contains(TEXT("0 → 3")));
	}
	Run.Owned.Add(int32(EPerk::Drone));
	for (auto Perk:{EPerk::SummonPower,EPerk::SummonHaste,EPerk::SummonBounce})
	{
		const int32 Id=int32(Perk);
		TestTrue(TEXT("summon artwork is unique and tagged as offensive"),ShiftHUD::Family(Id)==1 &&
			&ShiftHUD::Artwork(Id)!=&ShiftHUD::Artwork(int32(EPerk::Drone)) &&
			&ShiftHUD::Artwork(Id)!=&ShiftHUD::Artwork(int32(EPerk::Turret)));
		const int32 PerLevel=Perk==EPerk::SummonPower?25:Perk==EPerk::SummonHaste?20:1;
		for (int32 Current=0;Current<RankLimit(Id);++Current)
		{
			if (Current==1) { Run.Owned.Add(Id); }
			Run.ExtraRanks[Id]=FMath::Max(0,Current-1);
			const int32 NewRank=FMath::Min(Current+3,RankLimit(Id));
			TestTrue(TEXT("actual summon upgrades use remaining room"),
				Gold(Perk).Second.Contains(FString::Printf(TEXT("%d → %d"),Current*PerLevel,NewRank*PerLevel)));
			const auto Owned=FHUD::CardLines(Run,Id,false);
			TestFalse(TEXT("inspecting a summon does not preview an upgrade"),Owned.Second.Contains(TEXT("→")));
		}
	}
	return true;
}

#endif
