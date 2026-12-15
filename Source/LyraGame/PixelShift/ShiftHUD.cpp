#include "PixelRun.h"
#include "PixelShiftPlayer.h"
#include "ShiftHUDIcons.h"
#include "ShiftThreatMap.h"

#include "CanvasItem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Styling/CoreStyle.h"

using namespace Shift;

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
	const TCHAR* GroupName[]={TEXT("联动"),TEXT("射击"),TEXT("生存")};
	const C ZoneColor[]={Mint,Blue,C(255,149,88),Violet};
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
	int32 Module(int32 Id) { return Id>=SpecialFirst && Id<SpecialFirst+SpecialCount ? Id-SpecialFirst : INDEX_NONE; }
	int32 ShotCard(int32 Id) { return Id>=int32(EPerk::SplitShot) && Id<SpecialFirst ? Id-int32(EPerk::SplitShot) : INDEX_NONE; }
	int32 Family(int32 Id)
	{
		const auto Perk=EPerk(Id);
		if (Perk==EPerk::Arc || Perk==EPerk::DeathBurst || Perk==EPerk::Orbit ||
			Perk==EPerk::Trail || Perk==EPerk::Thunder || Perk==EPerk::Drone) { return 0; }
		if (Perk==EPerk::Barrier || Perk==EPerk::Repair || Perk==EPerk::Foam || Perk==EPerk::Night || Perk==EPerk::Cover) { return 2; }
		return 1;
	}
	C ToneFor(int32 Id)
	{
		const int32 I=Module(Id),Shot=ShotCard(Id);
		return I>=0?Tools[I]:Shot>=0?Tools[Shot]:Groups[Family(Id)];
	}
	C SymbolTone(int32 Id)
	{
		switch (EPerk(Id))
		{
			case EPerk::DeathBurst: return Gold;
			case EPerk::Barrier: return Blue;
			case EPerk::Orbit: return C(88,255,223);
			case EPerk::Trail: return C(255,120,64);
			case EPerk::Thunder: return C(211,180,255);
			case EPerk::Drone: return Gold;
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
			&ShiftLetterpress::FalconPierce,&ShiftLetterpress::GeminiBounce,&ShiftLetterpress::TideStorm,
			&ShiftLetterpress::Arc,&ShiftLetterpress::DeathBurst,&ShiftLetterpress::Barrier,
			&ShiftLetterpress::Power,&ShiftLetterpress::Precision,&ShiftLetterpress::Repair,
			&ShiftLetterpress::Orbit,&ShiftLetterpress::Trail,&ShiftLetterpress::Thunder,&ShiftLetterpress::Drone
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
		void Type(const FString& Value,float L,float V,float Size,C Col,bool Center=false,bool Shadow=false,bool Heavy=true)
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
			Bold(TEXT("试用武器"),L+74,T+17,20,Navy,true);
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
			Type(FString::Printf(TEXT("/  %02d"),Data.Capacity),X+493,T+89,21,Text);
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
			auto SlotIndex=[SocketDelta](int32 I) { return SocketDelta>0?I:1-I; };
			const int GroupsCount=P.Current==ETool::Gemini?2:6;
			for(int i=0;i<GroupsCount;++i)
			{
				const int Index=Twin ? SlotIndex(i) : i;
				const float F=FMath::Clamp(float(P.Count()*GroupsCount)/Data.Capacity-Index,0.f,1.f);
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
					const bool bReady=P.Count()>SlotIndex(I);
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
			Type(TEXT("滚轮   缩放      右键   重置视角       实战只用腰射，开局后不能换武器"),L,Y+369,17,Dust,false,false,false);
			Type(TEXT("开局弹药全满"),X+154,Y+350,18,Dust);
			Cut(X+292,Y+321,275,67,Mix(Focus,Ink,.5f),6);
			Cut(X+292,Y+316,275,67,Hot==9?Text:Focus,6);
			Key(TEXT("Enter"),X+313,Y+334,67,Text,Ink);
			Bold(TEXT("用它开始"),X+401,Y+349,22,Navy);
			Arrow(X+523,Y+349,3,Navy);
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
			Type(TEXT("PIXEL  SHIFT"),L+218,Y-369,20,Text);
			for (int I=0;I<3;++I) { Rect(L+374+I*14,Y-373,7,7,Mint); }
			Rect(L+420,Y-371,118,3,Line);
			Wordmark(L,Y-325);
			Spark(L+553,Y-301+Bob,5,Mint);
			Spark(L+545,Y-272-Bob,2,Text);
			Spark(L-9,Y-306-Bob,3,Gold);

			Key(TEXT("左键"),L,Y-181,56,Text,Ink);
			Bold(TEXT("射击"),L+70,Y-166,22,Text);
			Rect(L+145,Y-178,2,24,Line);
			Type(TEXT("移动鼠标瞄准，实战只用腰射"),L+168,Y-166,20,Mint);
			Key(TEXT("R"),L,Y-132,56,Text,Ink);
			Bold(TEXT("换弹"),L+70,Y-117,22,Text);
			Rect(L+145,Y-129,2,24,Line);
			Type(TEXT("弹药用完自动换弹。打中白色弱点可增伤。"),L+168,Y-117,18,Text,false,false,false);
			Bold(TEXT("选一把武器开始"),L,Y-60,23,Text);
			Type(TEXT("本局只用这一把    15 关后可继续无尽"),L+235,Y-58,17,Dust,false,false,false);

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
			Key(TEXT("Enter"),L,B-16,67,Navy,Paper);
			Type(TEXT("用赤隼开始"),L+76,B,18,Text);
			Cut(L+178,B-26,156,50,Hover==8?Mint:Lighter);
			Key(TEXT("V"),L+190,B-16,37,Hover==8?Mint:Navy,Hover==8?Navy:Mint);
			Bold(TEXT("试用武器"),L+240,B,18,Hover==8?Navy:Text);
			SoundStatus(L+349,B);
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
		};
		FLines LinesFor(int32 Id) const
		{
			const auto& Data=Card(Id);
			if (S.Current==ETool::Tide)
			{
				switch (EPerk(Id))
				{
					case EPerk::SplitShot: return {TEXT("两侧各多一个小水龙卷"),TEXT("每个造成35%基础伤害")};
					case EPerk::HeavyShot: return {TEXT("水龙卷半径增大60%"),TEXT("主水龙卷伤害提高25%")};
					case EPerk::SeekingShot: return {TEXT("追向附近敌人"),TEXT("主风正面弱点额外+50%")};
					case EPerk::TideStorm: return {TEXT("主水龙卷多停留0.6秒"),TEXT("从1.05秒延长到1.65秒")};
					default: break;
				}
			}
			if (Id==int32(EPerk::HeavyShot)) { return {TEXT("子弹变大60%"),Data.SecondLine}; }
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

		// Reuse the heading while a collected item is under the pointer.
		// The offer and its hit regions stay put while comparing two effects.
		bool ChoiceStrip(float L,float V)
		{
			const int32 Shown=S.Owned.Num();
			// The route starts at L+897. At full inventory the final icon
			// ends at L+877, with the hint folded under the count.
			static_assert(CardCount-SpecialCount+1<=19);
			const bool Dense=Shown>15;
			const float Pitch=Dense?40.f:43.f;
			const auto Pointer=R.Mouse();
			int32 Hovered=INDEX_NONE;
			Type(FString::Printf(TEXT("已有 %d 项"),Shown),L,Dense?V-11:V,18,Dust);
			for (int32 K=0;K<Shown;++K)
			{
				const float A=L+120+K*Pitch;
				const bool On=Pointer.X>=A && Pointer.X<A+37 && Pointer.Y>=V-19 && Pointer.Y<V+18;
				if (On) { Hovered=K; }
				AwardIcon(AwardAt(K),A,V-19,37,On);
			}
			if (Shown==0) { return false; }
			Type(TEXT("悬停查看"),Dense?L:L+128+Shown*Pitch,Dense?V+11:V,16,Dust);
			if (Hovered==INDEX_NONE) { return false; }
			const auto Item=AwardAt(Hovered);
			const auto Lines=LinesFor(Item.Id);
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
			// Keep the full-size icons and three rows in endless mode. Move
			// the hint next to the run number to free two more columns.
			const int32 Count=S.Owned.Num();
			const bool Dense=Count>15;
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
				const float A=L+Start+K%Columns*Pitch;
				const float B=T+348+(K/Columns)*37;
				const bool On=Mouse.X>=A && Mouse.X<A+Width && Mouse.Y>=B && Mouse.Y<B+33;
				if (On) { Hovered=K; Cut(A,B,Width,33,Paper,3); }
				AwardIcon(Award,A+2,B+1,31,On);
				Type(Card(Award.Id).Title,A+39,B+16,16,On?Navy:ToneFor(Award.Id));
			}
			if (Hovered==INDEX_NONE) { return false; }
			const auto Item=AwardAt(Hovered);
			const auto& Info=Card(Item.Id);
			const auto Lines=LinesFor(Item.Id);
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

		void Ticket(float A,float B,int32 Id,int32 Slot,bool On)
		{
			const auto& Info=Card(Id);
			const auto Lines=LinesFor(Id);
			const bool Tide=S.Current==ETool::Tide;
			const int32 I=Module(Id),Group=Family(Id);
			const C Color=ToneFor(Id);
			const C Back=On?Text:Paper;
			const C Dye=I==0?C(157,48,39):I==1?Dyes[1]:I==2?Dyes[2]:Dyes[Group];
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
			const FString Tag=I>=0?FString(Tool(ETool(I)).Name)+TEXT("专属"):
				FString(GroupName[Group])+TEXT("强化");
			Bold(Tag,A+89,B+48,19,Print);
			Bold(Info.Title,A+32,B+105,FCString::Strlen(Info.Title)>5?30:36,Navy);
			Type(Lines.First,A+32,B+191,Lines.First.Len()>15?20:22,Print,false,false,false);
			Bold(Lines.Second,A+32,B+232,Lines.Second.Len()>15?20:22,Dye);
			Perforate(A+33,B+264,344,Trim,12);
			const TCHAR* Combo=S.ComboHint(Id);
			const bool HasCombo=Combo && *Combo;
			const int32 Rank=S.Rank(EPerk(Id));
			if (Rank>0)
			{
				Bold(FString::Printf(TEXT("升级    %d 级   到   %d 级"),Rank,Rank+1),A+33,B+286,17,Dye);
			}
			else if (HasCombo)
			{
				Spark(A+37,B+286,3,Dye);
				Bold(Combo,A+54,B+286,17,Dye);
			}
			else if (S.FirstWaveDraft())
			{
				const TCHAR* Use[]={TEXT("适合成群的敌人"),TEXT("适合高生命目标"),TEXT("适合移动的敌人")};
				const TCHAR* Wind[]={TEXT("封住更宽的路口"),TEXT("让更多敌人减速"),TEXT("追上移动的敌人")};
				Type(Tide?Wind[Slot]:Use[Slot],A+33,B+286,17,SoftPrint);
			}
			else if (I>=0)
			{
				Emblem(I,A+32,B+272,1.7f);
				Type(FString::Printf(TEXT("%s专属"),Tool(ETool(I)).Name),A+73,B+286,17,SoftPrint);
			}
			else { Type(TEXT("本局生效"),A+33,B+286,17,SoftPrint); }
			if (On)
			{
				Cut(A+302,B+271,76,30,Navy,4);
				Type(TEXT("选择"),A+329,B+285,17,Text,true);
				Arrow(A+356,B+286,2,Color);
			}
			else { Arrow(A+355,B+285,2.5f,Dye); }
		}

		FString ClearHealth() const
		{
			// The clear event has already restored HP in the previous screen.
			// Reconstruct the earlier reading before rounding fractional damage.
			const int32 Max=FMath::RoundToInt(S.MaxHP*100.f);
			const int32 After=FMath::Clamp(FMath::RoundToInt(S.HP*100.f),0,Max);
			const int32 Before=FMath::Clamp(FMath::RoundToInt((S.HP-R.HealthBonus)*100.f),0,After);
			if (Before==After)
			{
				return FString::Printf(TEXT("%s   %s / %s"),After==Max?TEXT("生命已满"):TEXT("生命"),*Points(After),*Points(Max));
			}
			return FString::Printf(TEXT("生命   %s  恢复到  %s / %s%s"),
				*Points(Before),*Points(After),*Points(Max),After==Max?TEXT("   已满"):TEXT(""));
		}

		void Cards()
		{
			const int Hover=R.Hover();
			const float L=X-645;
			const bool Available=S.CanSpecialize();
			const bool Special=R.bSpecialPage && Available;
			const bool Tide=S.Current==ETool::Tide;
			Rect(0,0,W,H,Alpha(Navy,214));
			if (S.FirstWaveDraft())
			{
				Type(FString::Printf(TEXT("%s   第 1 波已清空"),Zone(S.Room)),L,Y-311,21,Mint);
				Bold(Tide?TEXT("给水龙卷选一种效果"):TEXT("选一种射击效果"),L-3,Y-239,48,Text);
				for (int32 I=0;I<3;++I) { Ticket(L+I*430,Y-162,S.Offer[I],I,Hover==I); }
				Type(TEXT("点击卡片或按 1、2、3，开始第 2 波"),X,Y+237,22,Text,true);
				SoundStatus(X+520,Y+237);
				return;
			}
			Type(FString::Printf(TEXT("%s   %s已通过       %s"),*StageLabel(),Zone(S.Room),*ClearHealth()),L,Y-363,21,Mint);
			if (!ChoiceStrip(L,Y-218))
			{
				Bold(Special?FString::Printf(TEXT("%s专属强化"),Tool(S.Current).Name):FString(TEXT("选 1 项强化")),L-3,Y-297,48,Text);
			}
			const float Next=X+252;
			Type(S.IsEndless()?TEXT("下一波"):TEXT("下一关"),Next,Y-356,19,Dust);
			if (S.IsEndless())
			{
				Bold(FString::Printf(TEXT("无尽  %d    %s"),S.EndlessWave()+1,Zone(S.Room+1)),Next+85,Y-357,22,Text);
				Type(TEXT("敌人会越来越强"),Next,Y-307,19,Gold);
			}
			else
			{
				Bold(FString::Printf(TEXT("%02d   %s"),S.Room+2,Zone(S.Room+1)),Next+85,Y-357,24,Text);
				Route(Next,Y-304,353,S.Room+1);
			}
			Type(Available?FString(TEXT("专属和通用只能选一项")):FString::Printf(TEXT("本局武器    %s"),Tool(S.Current).Name),
				Next,Y-227,18,Available?Gold:Dust);

			if (Special)
			{
				const int32 Id=SpecialFirst+int32(S.Current);
				Ticket(L+430,Y-162,Id,0,Hover==0);
			}
			else
			{
				for (int32 i=0;i<3;++i)
				{
					const int32 Id=S.Offer[i];
					if (Id>=0) { Ticket(L+i*430,Y-162,Id,i,Hover==i); }
				}
			}

			const float B=Y+199;
			const bool SwitchHot=Available && Hover==3;
			Cut(L,B,429,84,SwitchHot?Paper:Ink,7);
			if (Available)
			{
				Key(TEXT("V"),L+21,B+26,45,SwitchHot?Mint:Navy,SwitchHot?Navy:Mint);
				Bold(Special?TEXT("返回通用强化"):TEXT("查看武器专属"),L+82,B+41,22,SwitchHot?Navy:Mint);
				Type(Special?TEXT("保留原选项"):Tool(S.Current).Name,L+245,B+42,18,SwitchHot?Print:Dust);
				Arrow(L+386,B+42,3,SwitchHot?Navy:Mint);
			}
			else
			{
				Emblem(int32(S.Current),L+23,B+22,2.5f);
				const int32 Picked=S.Specialization();
				Type(Picked>=0?FString::Printf(TEXT("%s    已选%s"),Tool(S.Current).Name,Card(Picked).Title):FString(Tool(S.Current).Name),L+86,B+41,20,Dust);
			}
			const bool Redraw=!Special && S.CanReroll();
			Cut(X-194,B,259,84,Hover==10 && Redraw?Lighter:Ink,7);
			Key(TEXT("Tab"),X-174,B+26,53,Redraw?Navy:Dust,Redraw?Text:Lighter);
			Type(Special?FString(TEXT("仅通用可重抽")):Redraw?FString::Printf(TEXT("重抽  剩 %d 次"),S.Tickets):FString(TEXT("重抽已用完")),
				X-103,B+41,20,Redraw?Text:Dust);
			if (S.CanRequest())
			{
				Cut(X+87,B,536,84,S.bRequest?Gold:Hover==4?Lighter:Ink,7);
				Key(TEXT("G"),X+108,B+26,42,S.bRequest?Text:Gold,S.bRequest?Navy:Lighter);
				Bold(S.bRequest?TEXT("已开启下关挑战   再按取消"):TEXT("开启下关挑战"),X+167,B+24,20,S.bRequest?Navy:Gold);
				Type(S.Room==1?TEXT("多 1 只红蜂   过关 +300 分   最先击败红蜂再加 200 分"):
					TEXT("多 1 只红蜂   过关 +300 分"),X+167,B+56,17,S.bRequest?Print:Text);
			}
			else
			{
				Type(Tide?TEXT("水龙卷能减速普通敌人，适合封住路口。"):TEXT("打破黄箱可以恢复护盾。"),X+349,B+41,18,Dust,true);
			}
			Type(FString::Printf(TEXT("%s，立即进入%s"),Special?TEXT("点击专属卡或按 1"):TEXT("点击强化或按 1、2、3 选择"),
				S.IsEndless()?TEXT("下一波"):TEXT("下一关")),X,Y+346,20,Dust,true);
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
			Bold(Paused?TEXT("操作说明"):TEXT("本局战绩"),L+129,T+51,19,Text,true);
			Type(FString::Printf(TEXT("本局编号   %06d"),S.Seed),L+223,T+51,19,SoftPrint);
			Bold(Paused?TEXT("游戏暂停"):Win?TEXT("主线通关！"):S.IsEndless()?TEXT("无尽挑战结束"):TEXT("挑战失败"),L+55,T+111,46,Navy);
			FString Caption=FString::Printf(TEXT("%s     %s     %s"),*StageLabel(),Zone(S.Room),Tool(S.Current).Name);
			if (!Paused && !Win) { Caption+=FString::Printf(TEXT("     被%s击败"),Kind(S.LastHurt).Name); }
			Type(Caption,L+59,T+165,20,!Paused && !Win?C(159,55,46):Print);
			if (Win)
			{
				PrintSprite(ShiftLetterpress::WingedMail,L+722,T+42,7,Gold,Coral);
				Spark(L+724,T+50,5,Post);
				Spark(L+884,T+145,3,Post);
			}
			else
			{
				PrintSprite(ShiftLetterpress::Courier,L+750,T+32,7,Gold,Coral);
				Spark(L+719,T+88,4,Post);
				Spark(L+902,T+42,3,Post);
			}

			const bool Inspect=InspectAwards(L,T);
			if (!Inspect && Paused)
			{
				Type(TEXT("WASD  移动    空格  跳跃    左键  射击    打破黄箱恢复护盾"),L+60,T+230,18,Text);
				Key(TEXT("R"),L+60,T+250,36,Navy,Mint);
				Bold(TEXT("换弹"),L+109,T+265,20,Mint);
				const FString ReloadInfo=S.Refill>0?
					FString::Printf(TEXT("%s    总长 %.2f 秒"),*ReloadCountdown(S.Refill),S.RefillSpan):
					FString::Printf(TEXT("总长 %.2f 秒"),S.RefillTime());
				Type(ReloadInfo+TEXT("    弹药用完自动换弹"),L+182,T+265,18,Text);
				const TCHAR* Advice=Tide?TEXT("水龙卷最远飞 11 米，命中后迅速停下并持续造成伤害。普通敌人会减速。"):
					S.Current==ETool::Gemini?TEXT("金币命中时击退敌人，波及周围目标。打出一枚就能按 R 补满。"):
					TEXT("按住左键连射，瞄准敌人正面的白色弱点可以造成更高伤害。");
				Type(Advice,L+60,T+306,17,Dust);
			}
			else if (!Inspect)
			{
				const FString Values[]={Number(Stats.Score),Clock(Stats.Time),Number(Stats.Kills),Number(Stats.Seals),
					Number(Tide?Stats.VortexShots:Stats.Criticals)};
				const TCHAR* Names[]={TEXT("得分"),TEXT("用时"),TEXT("击败敌人"),TEXT("打破黄箱"),Tide?TEXT("发射水龙卷"):TEXT("弱点命中")};
				for (int32 i=0;i<5;++i)
				{
					Type(Names[i],L+61+i*168,T+233,17,Dust);
					Type(Values[i],L+61+i*168,T+268,Values[i].Len()>7?26:32,i==0?Gold:Text);
				}
				Type(FString::Printf(TEXT("最高分  %d    %s%s"),R.Record,
					Win?TEXT("继续无尽会补满生命与弹药，保留武器、强化与得分。"):
						TEXT("重新挑战保留本局编号与武器，强化重新选。"),R.bAssisted?TEXT("   已用辅助"):TEXT("")),
					L+61,T+315,17,Dust);
			}
			if (S.Owned.IsEmpty())
			{
				Type(TEXT("尚未获得强化"),L+61,T+378,19,Text);
				Type(TEXT("打完第一波就能选择第一项强化。"),L+61,T+416,18,Dust);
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

		// Only committed charges light up. Lower notches resolve the three
		// shots or one vortex that share one physical lamp on the device.
		void ChargeRail(float L,float T)
		{
			const auto& Gear=Tool(S.Current);
			const C Tone=S.LastFilled<.14f?Text:Tools[int32(S.Current)];
			if (S.Current==ETool::Gemini)
			{
				for (int Lane=0;Lane<2;++Lane)
				{
					const bool Charged=S.Count()>=2-Lane;
					const float A=L+Lane*145;
					Type(Lane==0?TEXT("左"):TEXT("右"),A,T+4,16,Charged?Tone:Dust);
					Cut(A+22,T,111,10,Charged?Tone:Lighter,2);
					if (!Charged) { Perforate(A+29,T+4,101,Line,10); }
				}
				return;
			}
			constexpr int Segments=6;
			const int PerCell=Gear.Capacity/Segments;
			for (int Segment=0;Segment<Segments;++Segment)
			{
				const float Fraction=FMath::Clamp(float(S.Count()*Segments)/Gear.Capacity-Segment,0.f,1.f);
				const float A=L+Segment*47;
				Rect(A,T,43,10,Lighter);
				Rect(A,T,43*Fraction,10,Tone);
				for (int I=1;I<PerCell;++I) { Rect(A+43.f*I/PerCell,T+5,2,5,Navy); }
			}
		}

		bool RushBonus() const { return S.Room==2 && S.bExpress; }

		const FParcel* Assisted=nullptr;
		void SelectionCorners(float A,float B,float Half)
		{
			// Four folded ticket corners distinguish the chosen name even in
			// grayscale. Keep the reticle and the parcel's eyes unobstructed.
			for (int SX:{-1,1})
			{
				for (int SY:{-1,1})
				{
					const float Edge=A+Half*SX,Base=B+14*SY;
					Rect(Edge-(SX>0?8:1),Base-1,9,3,Blue);
					Rect(Edge-1,Base-(SY>0?7:1),3,8,Blue);
				}
			}
		}

		void RushTicket(float A,float B)
		{
			// Separate the amount already secured for clearing this room
			// from the bonus for defeating the red bee first.
			const bool Done=S.bRushFirst;
			const bool Open=!Done && S.RushFirstAvailable();
			const C Tone=Done?Mint:Open?Gold:Dust;
			Cut(A,B,262,30,Gold,4);
			Type(FString::Printf(TEXT("挑战   过关 +%d 分"),S.RushScore()),A+131,B+14,17,Navy,true);
			Cut(A,B+33,262,37,Alpha(Navy,235),4);
			Type(TEXT("最先击败红蜂"),A+11,B+51,16,Tone);
			Cut(A+197,B+37,60,29,Tone,4);
			Bold(Done?TEXT("达成"):Open?TEXT("+200"):TEXT("错过"),A+227,B+51,17,Navy,true);
		}

		void Bars()
		{
			const float L=44,T=36,B=H-126;
			const bool Endless=S.IsEndless();
			const bool BossRoom=IsBossRoom(S.Room);
			const C Accent=Endless?Gold:BossRoom?Violet:ZoneColor[ArenaIndex(S.Room)];
			const C Slate=Alpha(Navy,226);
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
			const FString Wave=Endless?FString::Printf(TEXT("剩 %d 个敌人"),S.Remaining()):
				FString::Printf(TEXT("%s %d/%d   剩 %d 个"),BossRoom?TEXT("阶段"):TEXT("波次"),S.Wave+1,WavesInRoom(S.Room),S.Remaining());
			Type(Wave,L+94,T+58,17,Accent);
			if (RushBonus()) { RushTicket(L,T+89); }
			else if (S.bExpress)
			{
				Cut(L,T+89,219,29,Gold,4);
				Type(FString::Printf(TEXT("挑战   过关 +%d 分"),S.RushScore()),L+17,T+103,17,Navy);
			}
			Cut(W-342,T,298,51,Slate,6);
			Type(Clock(S.Stats.Time),W-332,T+25,18,Dust);
			const FString Score=FString::Printf(TEXT("%06d"),S.Stats.Score);
			Type(Score,W-204,T+24,Score.Len()>8?16:Score.Len()>6?19:23,Text,true);
			Key(TEXT("P"),W-128,T+10,33,Dust);
			Type(TEXT("暂停"),W-86,T+25,17,Dust);
			if (R.bAssist || R.bAuto || R.bMuted)
			{
				const bool Cycling=R.bAssist && S.State==EState::Fight;
				const bool Missed=Cycling && R.NoAssistTime>0 && !R.NextAssist();
				FString Mode=R.bAssist?TEXT("F1 辅瞄"):TEXT("");
				if (Cycling) { Mode+=Missed?TEXT("  无其他目标"):TEXT("  Tab 换目标"); }
				if (R.bAuto) { Mode+=Mode.IsEmpty()?TEXT("J 自动"):TEXT("  J 自动"); }
				if (R.bMuted) { Mode+=Mode.IsEmpty()?TEXT("M 已静音"):TEXT("  M 已静音"); }
				const float Width=R.bAssist && R.bAuto && R.bMuted?320.f:R.bAssist?259.f:R.bAuto && R.bMuted?181.f:108.f;
				Cut(W-44-Width,T+54,Width,32,Missed?Gold:Slate,4);
				Type(Mode,W-44-Width*.5f,T+69,16,Missed?Navy:Gold,true);
			}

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
			// This is the amount actually restored after the cap. A partial
			// refill must not claim the full crate value. Keep it by the shield,
			// separate from damage and the three collected tickets on the left.
			if (R.ShieldTime>0 && R.ShieldGain>0)
			{
				const float Fade=FMath::Clamp(R.ShieldTime/.15f,0.f,1.f);
				const int32 Gain=FMath::RoundToInt(R.ShieldGain*100.f);
				const FString GainText=Points(Gain);
				const float Top=B-42-5*(1-Fade);
				Cut(L+188,Top,126,32,Alpha(Blue,int32(241*Fade)),4);
				Type(FString(TEXT("护盾 +"))+GainText,L+251,Top+15,18,Alpha(Navy,int32(255*Fade)),true);
			}
			Rect(L+17,B+52,280,11,Lighter);
			Rect(L+17,B+52,280*S.HP/S.MaxHP,11,Vital);
			Rect(L+17,B+68,280,6,Lighter);
			Rect(L+17,B+68,280*S.Shield/60,6,Blue);
			for (int V=20;V<S.MaxHP && S.MaxHP<400;V+=20) { Rect(L+17+280*V/S.MaxHP,B+57,2,6,Navy); }
			for (int V=1;V<3;++V) { Rect(L+17+280.f*V/3,B+68,2,6,Navy); }

			const int32 I=int32(S.Current);
			const auto& Gear=Tool(S.Current);
			const float A=W-359;
			Cut(A,B,315,87,Slate,7);
			Emblem(I,A+15,B+9,3);
			Bold(Gear.Name,A+79,B+29,23,Text);
			Type(TEXT("弹药"),A+135,B+30,17,Dust);
			Digits(S.Count(),2,A+191,B+12,5,S.Count()>0?Tools[I]:Gold);
			Type(FString::Printf(TEXT("/ %02d"),Gear.Capacity),A+255,B+34,18,Dust);
			ChargeRail(A+18,B+63);
			if (S.Current==ETool::Tide)
			{
				int32 Active=0;
				for (const auto& Flight:S.Flights)
				{
					if (Flight.Type==EShot::Wave && Flight.Life>0 && Flight.Delay<=0 && Flight.bStationary) { ++Active; }
				}
				if (Active>0)
				{
					Cut(A,B-43,124,36,Slate,4);
					Emblem(2,A+7,B-38,1.7f);
					Type(FString::Printf(TEXT("停驻 %d 个"),Active),A+39,B-26,16,Mint);
				}
			}
			if (S.Playing() && S.Refill>0)
			{
				const C Tint=S.Count()>0?Blue:Gold;
				Cut(A+130,B-43,185,36,Slate,4);
				Type(S.Count()>0?TEXT("换弹中"):TEXT("自动换弹"),A+141,B-29,17,Tint);
				Type(ReloadCountdown(S.Refill),A+263,B-29,17,Tint,true);
				Rect(A+134,B-13,177,5,Line);
				Rect(A+134,B-13,177*S.Progress(),5,Tint);
			}
			if (S.bBarrierReady)
			{
				Cut(L+183,B-80,131,33,Slate,4);
				AwardIcon(FOwned{int32(EPerk::Barrier),1},L+184,B-79,30);
				Type(TEXT("可挡一次"),L+223,B-64,17,Blue);
			}
			const int32 Recent=FMath::Min(S.Owned.Num(),2);
			for (int i=0;i<Recent;++i)
			{
				const auto Item=AwardAt(i);
				const float V=B-43-i*37;
				const C Tone=ToneFor(Item.Id);
				Cut(L,V,176,33,Slate,4);
				AwardIcon(Item,L+2,V+1,31);
				Type(Card(Item.Id).Title,L+41,V+16,17,Tone);
			}
			if (S.Owned.Num()>2)
			{
				const float Top=B-(S.bBarrierReady?117:80);
				Cut(L+183,Top,131,33,Slate,4);
				Type(FString::Printf(TEXT("P  共 %d 项"),S.Owned.Num()),L+248,Top+16,17,Dust,true);
			}

			if (const auto* Boss=S.Boss())
			{
				Cut(X-262,T,524,72,Slate,7);
				PrintSprite(ShiftLetterpress::Crown,X-246,T+11,2,Gold,Post);
				Type(S.BossFlags&2?TEXT("首领   狂暴"):TEXT("首领"),X-133,T+23,20,Text,true);
				if (Boss==Assisted) { SelectionCorners(X-133,T+23,74); }
				Type(FString::Printf(TEXT("%d  /  %d"),FMath::CeilToInt(Boss->HP),FMath::CeilToInt(Boss->MaxHP)),X+174,T+23,Boss->MaxHP>=10000?16:18,Dust,true);
				Rect(X-238,T+46,476,11,Lighter);
				Rect(X-238,T+46,476*Boss->Ratio(),11,Red);
				for (float Point : {.35f,.5f,.7f}) { Rect(X-238+476*Point,T+42,3,19,Text); }
			}
		}

		// All tests use the same 1600 x 900 design units as the fixed HUD. Lock the
		// reticle, captions and danger cues before placing transient labels.
		TArray<FBox2f,TInlineAllocator<64>> Occupied;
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


		void DirectionCue(const FParcel& P,bool bDanger)
		{
			// Direction is relative to the player. A contact between camera and
			// character needs a rear warning, even when it fills the viewport.
			const auto Delta=(P.Center()-S.Input.Hero).Rotation()-S.Input.Ray.Rotation();
			const float Angle=FMath::DegreesToRadians(Delta.GetNormalized().Yaw);
			const float DX=FMath::Sin(Angle),DY=-FMath::Cos(Angle);
			const float A=X+DX*(X-68),B=Y+DY*(Y-205);
			// Nearly coincident directions share one cue. Attacks are submitted first.
			if (!Book(A,B,14,bDanger?26:13)) { return; }
			const C Color=bDanger?Red:Gold;
			for (int Pass=0;Pass<2;++Pass)
			{
				for (int Side:{-1,1})
				{
					Stroke(A+DX*6,B+DY*6,A-DX*3-Side*DY*7,B-DY*3+Side*DX*7,
						Pass?4:7,Pass?Color:Navy);
				}
			}
			if (bDanger) { Type(TEXT("!"),A,B-19,18,Red,true,true); }
		}

		FVector2f FocusSlot=FVector2f::ZeroVector;
		int32 FocusId=INDEX_NONE;

		struct FSilhouette
		{
			int32 Id;
			FBox2f Body;
			FBox2f Face;
			TOptional<FVector2f> SideSlot;
		};
		TArray<FSilhouette,TInlineAllocator<12>> VisibleParcels;

		TArray<FBox2f,TInlineAllocator<8>> VisibleCrates;

		bool OverCrate(const FBox2f& Area) const
		{
			return VisibleCrates.ContainsByPredicate([&Area](const FBox2f& Box){ return Box.Intersect(Area); });
		}

		void ProjectParcels()
		{
			// Reserve only crates the camera actually draws. Gameplay collision
			// remains unchanged when a near crate is hidden by the camera.
			for (const auto& Block:S.Boxes)
			{
				if (!Block.Sealed() || Block.bCameraCut) { continue; }
				FBox2f Bounds(ForceInit);
				for (int Mask=0;Mask<8;++Mask)
				{
					const FVector Corner=Block.Center+Block.Half*FVector((Mask&1)?1:-1,(Mask&2)?1:-1,(Mask&4)?1:-1);
					const FVector At=Canvas->Project(Corner);
					if (At.Z>0) { Bounds+=FVector2f(At.X/U,At.Y/U); }
				}
				if (Bounds.bIsValid && Bounds.Max.X>0 && Bounds.Min.X<W && Bounds.Max.Y>0 && Bounds.Min.Y<H)
				{
					VisibleCrates.Add(Bounds.ExpandBy(4.f));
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

		bool TargetSlot(int32 Id,float A,float B,bool bName,bool bSlowed,FVector2f& Slot)
		{
			// A name that has hopped over a flying neighbour looks like its name.
			// Keep the original column until another parcel actually cuts it off.
			const float Half=bName?63:43;
			// The slow label reaches V+27. Use the same bounds for obstacle
			// checks, vertical spacing and the space reserved for hit numbers.
			const float Below=bSlowed?28.f:6.f;
			const float HalfHeight=(40.f+Below)*.5f;
			const float CenterOffset=HalfHeight-40.f;
			const auto* Obstacle=OtherParcel(Id,FBox2f(FVector2f(A-43,B-40),FVector2f(A+43,B+Below)));
			if (!Obstacle)
			{
				for (int Row=0;Row<4;++Row)
				{
					const float V=B-Row*(2.f*HalfHeight+2.f);
					const FBox2f Way(FVector2f(A-43,V-40),FVector2f(A+43,B+Below));
					Obstacle=OtherParcel(Id,Way);
					if (Obstacle) { break; }
					const FBox2f Label(FVector2f(A-Half,V-40),FVector2f(A+Half,V+Below));
					if (!OverCrate(Label) && Book(A,V+CenterOffset,Half,HalfHeight)) { Slot=FVector2f(A,V); return true; }
				}
			}
			const int Away=Obstacle && A>=Obstacle->Body.GetCenter().X?1:-1;
			// If the neighbour rules out the normal column, try the nearest
			// side, then the other one, then lift over the top edge of a crate.
			// The first four steps of SideLeader extend below the health bar.
			const float SideBelow=FMath::Max(14.f,Below);
			const float SideHeight=(40.f+SideBelow)*.5f;
			for (bool Lift:{false,true})
			{
				for (int Side:{Away,-Away})
				{
					const float L=A+Side*112;
					float V=B;
					FBox2f Label(FVector2f(L-63,B-40),FVector2f(L+63,B+SideBelow));
					if (Lift)
					{
						for (const auto& Box:VisibleCrates)
						{
							if (Box.Intersect(Label)) { V=FMath::Min(V,Box.Min.Y-SideBelow-4.f); }
						}
						if (V==B || V<B-104) { continue; }
						Label=FBox2f(FVector2f(L-63,V-40),FVector2f(L+63,V+SideBelow));
					}
					if (OtherParcel(Id,Label) || OverCrate(Label) || !Book(L,V+SideHeight-40,63,SideHeight)) { continue; }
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
					// The fixed boss bar already carries the name and health.
					if (P.Type==EKind::Boss) { continue; }
					const bool bRushTarget=P.Type==EKind::Rush && RushBonus() && !S.bRushFirst && S.RushFirstAvailable();
					const bool Slowed=P.SlowLeft>0 && S.Current==ETool::Tide;
					const bool bName=bChosen || bRushTarget || bAttacking || Aim.Mob==Id;
					if (!bName && !Slowed && P.SinceHit>=2.f) { continue; }

					FVector2f Slot;
					if (TargetSlot(P.Id,Center,B,bName,Slowed,Slot))
					{
						const float A=Slot.X, V=Slot.Y;
						if (FMath::Abs(A-Center)>1.f)
						{
							View->SideSlot=Slot;
							SideLeader(*View,A,V,Center,B);
						}
						if (bName)
						{
							const TCHAR* State=P.Type==EKind::Crab && P.Act==EAct::Rest ? TEXT("破绽") : Kind(P.Type).Name;
							const float Half=FCString::Strlen(State)*8.5f+(bAttacking?16:9);
							Cut(A-Half,V-36,Half*2,27,Alpha(Navy,223),4);
							if (bChosen) { SelectionCorners(A,V-23,Half+2); }
							Type(bAttacking?FString(TEXT("!  "))+State:State,A,V-24,17,bAttacking || bRushTarget?Gold:Text,true);
						}
						Rect(A-39,V-6,78,10,Alpha(Navy,218));
						Rect(A-36,V-3,72*P.Ratio(),4,P.Type==EKind::Rush?Red:Gold);
						if (Slowed)
						{
							Cut(A-25,V+5,50,22,Navy,3);
							Type(TEXT("减速"),A,V+15,15,Blue,true);
						}
						if (Aim.Mob==Id) { FocusSlot=Slot; FocusId=P.Id; }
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

		struct FDamageStyle
		{
			const TCHAR* Caption;
			const FSprite* Symbol;
			int32 Priority;
		};

		// Keep the caption, silhouette and ordering together. All four
		// distinct perks arrive as Burst, as does ordinary coin splash.
		static FDamageStyle DamageStyle(const FShiftLabel& N)
		{
			switch (N.PerkSource)
			{
				case EPerkSource::Thunder: return {TEXT("落雷"),&ShiftLetterpress::ThunderHit,3};
				case EPerkSource::Orbit: return {TEXT("护刃"),&ShiftLetterpress::OrbitHit,7};
				case EPerkSource::Drone: return {TEXT("支援"),&ShiftLetterpress::DroneHit,8};
				case EPerkSource::Trail: return {TEXT("脚印"),&ShiftLetterpress::TrailHit,9};
				default: break;
			}
			if (N.bVortexTick) { return {nullptr,nullptr,10}; }
			if (N.bBounced) { return {TEXT("弹跳"),&ShiftLetterpress::Bounce,2}; }
			if (N.bPierced) { return {TEXT("贯穿"),&ShiftLetterpress::Pierce,2}; }
			if (N.bArc) { return {TEXT("闪电"),&ShiftLetterpress::Lightning,4}; }
			if (N.bDeathBurst) { return {TEXT("爆炸"),&ShiftLetterpress::Blast,5}; }
			if (N.Cause==EPulse::Burst) { return {TEXT("溅射"),nullptr,6}; }
			if (N.Cause==EPulse::Core) { return {nullptr,&ShiftLetterpress::Critical,0}; }
			return {nullptr,nullptr,1};
		}

		struct FFigure
		{
			const FShiftLabel* Note;
			FString Copy;
			float Half;
			FDamageStyle Style;
			bool bDirect;

			float Prefix(bool Explain) const
			{
				return (Style.Symbol?24.f:0.f)+(Explain && Style.Caption?38.f:0.f);
			}
			float HalfHeight(bool BossHit) const { return BossHit || Note->Size>20?17.f:13.f; }
		};
		struct FColumn
		{
			int32 Id;
			FVector2f Anchor;
			TArray<FFigure,TInlineAllocator<4>> Rows;
			bool bImportant=false;
		};

		void PrintFigure(const FFigure& Row,float L,float T,bool BossHit,bool Explain)
		{
			const auto& N=*Row.Note;
			const float Q=FMath::Clamp(N.T/N.Duration,0.f,1.f);
			const int32 Opacity=FMath::RoundToInt((N.bVortexTick?190:255)*FMath::Min(1.f,(1-Q)*6));
			const bool Quiet=N.Cause==EPulse::Burst && !N.bArc && !N.bDeathBurst && N.PerkSource!=EPerkSource::Thunder;
			// Give plain white hits a short hold on bright scenery. Critical hits
			// remain larger and secondary effects keep their quieter timing.
			const float Pop=Row.bDirect?.25f*FMath::Clamp((.16f-N.T)/.11f,0.f,1.f):.16f*FMath::Max(0.f,1-Q*5);
			const float Size=N.bVortexTick || Quiet?N.Size:N.Size*(1+Pop);
			const float Half=Row.Half;
			const float Height=Row.HalfHeight(BossHit);
			const float Prefix=Row.Prefix(Explain);
			const float Left=L-Half-Prefix;
			const C Tone=Alpha(N.Ink,Opacity);
			// Keep the source and number on the same backing even over bright scenery.
			const float Backing=Explain || BossHit?.94f:.84f+(Row.bDirect?.4f*Pop:0.f);
			Cut(Left,T-Height,Half*2+Prefix,Height*2,Alpha(Navy,int32(Opacity*Backing)),3);
			if (Row.Style.Symbol)
			{
				PrintSprite(*Row.Style.Symbol,Left+4,T-9,2,Tone,Tone);
			}
			if (Explain && Row.Style.Caption) { Type(Row.Style.Caption,L-Half-17,T,16,Tone,true); }
			Type(Row.Copy,L,T,Size,Tone,true,true);
		}

		// Project once for both the warning panel and damage columns. The
		// floor outlines must not push enemy nameplates off their targets.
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
				if (P.Type==EKind::Whale || (P.Type==EKind::Boss && P.Shots%2))
				{
					Circle(FVector(P.Target.X,P.Target.Y,5),DangerRadius);
					continue;
				}
				if (P.Type!=EKind::Crab && P.Type!=EKind::Runner) { continue; }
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
				const FVector Side=FVector::CrossProduct(FVector::UpVector,Forward)*(P.Type==EKind::Crab?133:95);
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
				if (B.Form!=FShiftBurst::EForm::Ring || B.End<=0) { continue; }
				Circle(B.Pos,float(B.Scale.X*100.)*(1.f-FMath::Square(1.f-B.T/B.End)));
			}
		}

		bool PlaceColumn(const FColumn& Column,int32 First,int32 Count,bool BossHit,bool Explain)
		{
			constexpr float Gap=6.f,Pad=6.f;
			float Left=Pad,Right=Pad,Height=-Gap;
			for (int32 I=First;I<First+Count;++I)
			{
				const FFigure& Row=Column.Rows[I];
				Left=FMath::Max(Left,Pad+Row.Half+Row.Prefix(Explain));
				Right=FMath::Max(Right,Pad+Row.Half);
				Height+=2.f*Row.HalfHeight(BossHit)+Gap;
			}
			const auto& Lead=*Column.Rows[First].Note;
			const float A=FMath::Clamp(Column.Anchor.X,12+Left,W-12-Right),B=Column.Anchor.Y;
			const float Rise=FMath::Sqrt(FMath::Clamp(Lead.T/Lead.Duration,0.f,1.f))*42;
			const float Head=Column.Rows[First].HalfHeight(BossHit),Tail=Column.Rows[First+Count-1].HalfHeight(BossHit);
			const auto* Owner=VisibleParcels.FindByPredicate([&Column](const FSilhouette& Item){ return Item.Id==Column.Id; });
			const bool SideCaption=Owner && Owner->SideSlot.IsSet();
			bool AllowShoulder=false;
			auto Try=[&](float L,float Start,float Step,float Limit)
			{
				if (L<12+Left || L>W-12-Right) { return false; }
				const float Origin=SideCaption?Start:B;
				for (float T=Start;T>=31 && T<=H-31 && FMath::Abs(T-Origin)<=Limit;T+=Step)
				{
					// Search upwards from the bottom line, downwards from the top.
					// Reserve all rows at once so new hits cannot swap the order.
					const float Top=Step<0?T+Tail-Height:T-Head;
					const FBox2f Area(FVector2f(L-Left,Top-Pad),FVector2f(L+Right,Top+Height+Pad));
					if (Area.Min.Y<12 || Area.Max.Y>H-12) { break; }
					if (VisibleParcels.ContainsByPredicate([&Area](const FSilhouette& Item)
						{ return Item.Face.bIsValid && Area.Intersect(Item.Face); })) { continue; }
					if ((Column.Id!=INDEX_NONE && OverCrate(Area)) || (!AllowShoulder && OtherParcel(Column.Id,Area))) { continue; }
					// A number over a broken parcel must not cross a living one on
					// its way up. Prefer the debris side of the intervening body.
					if (!Owner)
					{
						const FBox2f Way(FVector2f(L-8,FMath::Min(B,T)),FVector2f(L+8,FMath::Max(B,T)));
						if (OtherParcel(Column.Id,Way)) { break; }
					}
					if (!Book(L+(Right-Left)*.5f,Top+Height*.5f,(Left+Right)*.5f,Pad+Height*.5f)) { continue; }
					float Cursor=Top;
					for (int32 I=First;I<First+Count;++I)
					{
						const auto& Row=Column.Rows[I];
						const float Half=Row.HalfHeight(BossHit);
						PrintFigure(Row,L,Cursor+Half,BossHit,Explain);
						Cursor+=2.f*Half+Gap;
					}
					return true;
				}
				return false;
			};
			if (SideCaption)
			{
				// The displaced tag belongs to this parcel even after the focus
				// moves to its neighbour. Bind the whole stack to that same tag,
				// never back to the column above the intervening parcel.
				const FVector2f Tag=Owner->SideSlot.GetValue();
				const float Foot=Owner->Body.Max.Y+22;
				auto BesideOrBelow=[&]()
				{
					if (Try(Tag.X,Tag.Y-64,-4.f,40.f)) { return true; }
					if (Try(Tag.X,Tag.Y+46,4.f,40.f)) { return true; }
					return Try(Owner->Body.GetCenter().X,Foot,4.f,56.f);
				};
				if (BesideOrBelow()) { return true; }
				AllowShoulder=Column.bImportant;
				return AllowShoulder && BesideOrBelow();
			}
			const float Start=FMath::Max(35.f,B-42-Rise);
			const float Above=FocusSlot.Y-64;
			const float Limit=BossHit?252.f:210.f;
			if (FocusId!=INDEX_NONE && Column.Id==FocusId && FMath::Abs(A-FocusSlot.X)<Right+45 &&
				Above<Start && Try(A,Above,-4.f,Limit)) { return true; }
			if (B>=54 && Try(A,Start,-4.f,Limit)) { return true; }
			if (BossHit && Owner && Owner->Face.bIsValid)
			{
				const auto& Face=Owner->Face;
				const float L=Face.Min.X-Right-10,Rhs=Face.Max.X+Left+10;
				const bool GoLeft=FMath::Abs(L-A)<FMath::Abs(Rhs-A);
				if (Try(GoLeft?L:Rhs,Start,-4.f,Limit) || Try(GoLeft?Rhs:L,Start,-4.f,Limit)) { return true; }
			}
			// Keep multi-source rows together above the fight before trying
			// the ground directly in front of the player.
			if (Count>1)
			{
				for (float Offset:{-68.f,68.f,-118.f,118.f,-170.f,170.f})
				{
					if (Try(A+Offset,Start,-4.f,Limit)) { return true; }
				}
			}
			const float Below=FMath::Min(H-35.f,B+(Owner?78:66)-Rise);
			if (B<=H-54 && Try(A,Below,4.f,148.f)) { return true; }
			// At the top edge or in a crowd, move the entire stack at once.
			for (float Offset:{68.f,118.f,170.f})
			{
				for (int Side:{-1,1})
				{
					const float L=A+Side*Offset;
					if ((Count==1 && Try(L,Start,-4.f,Limit)) || Try(L,Below,4.f,148.f)) { return true; }
				}
			}
			// Only critical feedback may touch a neighbour's shoulder. Its eyes,
			// the boss core and fixed UI reservations remain hard exclusions.
			if (Column.bImportant)
			{
				AllowShoulder=true;
				for (float Offset:{0.f,-90.f,90.f,-170.f,170.f,-242.f,242.f})
				{
					if (Try(A+Offset,Start,-4.f,280.f) || Try(A+Offset,Below,4.f,224.f)) { return true; }
				}
			}
			return false;
		}

		void HitNumbers()
		{
			if (R.Numbers.IsEmpty()) { return; }
			TArray<FColumn,TInlineAllocator<8>> Columns;
			const FParcel* Boss=S.Boss();
			for (int32 I=R.Numbers.Num()-1;I>=0;--I)
			{
				const auto& N=R.Numbers[I];
				const FVector At=Canvas->Project(N.Point);
				if (At.Z<=0 || !S.ViewVisible(S.Input.View,N.Point) || !S.ViewVisible(S.Input.View,N.Point-FVector(0,0,25))) { continue; }
				const float A=At.X/U, B=At.Y/U;
				if (A<0 || A>W || B<0 || B>H) { continue; }
				// The event stream owns each multiplier. Group only visible events
				// with the same recipient. Anonymous impacts stay independent.
				FColumn* Group=N.ParcelId==INDEX_NONE?nullptr:Columns.FindByPredicate([&N](const FColumn& Item){ return Item.Id==N.ParcelId; });
				if (!Group)
				{
					Group=&Columns.AddDefaulted_GetRef();
					Group->Id=N.ParcelId;
					Group->Anchor=FVector2f(A,B);
				}
				const FDamageStyle Style=DamageStyle(N);
				const bool Strong=Style.Symbol && (N.PerkSource==EPerkSource::None || N.PerkSource==EPerkSource::Thunder);
				Group->bImportant|=Strong || (Boss && Boss->Id==N.ParcelId) ||
					(Assisted && Assisted->Id==N.ParcelId) || (FocusId!=INDEX_NONE && FocusId==N.ParcelId);
				FString Copy=N.Hits>1?FString::Printf(TEXT("%s×%d"),*N.Copy,N.Hits):N.Copy;
				const bool bDirect=N.Cause==EPulse::Hit && !N.bVortexTick && !Style.Symbol && N.Size>20;
				const float Half=(bDirect?8.f:6.f)+N.Size*.39f*Copy.Len();
				// Source order is stable even when an arc lands before a bouncing coin.
				int32 Slot=0;
				while (Slot<Group->Rows.Num() && Group->Rows[Slot].Style.Priority<=Style.Priority) { ++Slot; }
				Group->Rows.Insert(FFigure{&N,MoveTemp(Copy),Half,Style,bDirect},Slot);
			}
			if (Columns.IsEmpty()) { return; }
			Occupied.Append(FloorSignals);
			if (R.Ouch>0) { Book(X,Y+90,110,54,true); }
			for (int Pass=0;Pass<2;++Pass)
			{
				for (const auto& Column:Columns)
				{
					if (Pass!=(Column.bImportant?0:1)) { continue; }
					const bool BossHit=Boss && Boss->Id==Column.Id;
					const bool Explain=Column.Rows[0].Note->PerkSource!=EPerkSource::None ||
						(Column.Rows.Num()>1 && Column.Rows.ContainsByPredicate([](const FFigure& Row){ return Row.Style.Caption!=nullptr; }));
					// A long chain can outgrow one free region. Exhaust smaller groups
					// before skipping a row. Never cover a face or the fixed HUD.
					for (int32 First=0;First<Column.Rows.Num();)
					{
						int32 Count=Column.Rows.Num()-First;
						while (Count>0)
						{
							if (PlaceColumn(Column,First,Count,BossHit,Explain)) { break; }
							if (Explain && PlaceColumn(Column,First,Count,BossHit,false)) { break; }
							--Count;
						}
						First+=FMath::Max(1,Count);
					}
				}
			}
		}

		void FloorWarning()
		{
			const FThreatMap Map(S.Input,S.Flights);
			if (Map.First!=INDEX_NONE || !R.Numbers.IsEmpty()) { ReserveFloorSignals(); }
			if (Map.First==INDEX_NONE) { return; }
			// Fixed world scale, up is the direction of the camera. The whole
			// union matters when two drops overlap. Only the time bar shrinks.
			const float L=X-99;
			float B=H-165,BestOverlap=TNumericLimits<float>::Max();
			// Prefer the normal position, then lift off a visible rim. If all
			// slots cross rings, expose as much of their boundary as possible.
			for (float Offset:{0.f,-52.f,-104.f,86.f})
			{
				const float V=H-165+Offset;
				const FBox2f Area(FVector2f(X-154,V-44),FVector2f(X+154,V+44));
				if (Occupied.ContainsByPredicate([&Area](const FBox2f& Other){ return Area.Intersect(Other); }) ||
					OtherParcel(INDEX_NONE,Area)) { continue; }
				float Overlap=0.f;
				for (const auto& Edge:FloorSignals)
				{
					if (!Area.Intersect(Edge)) { continue; }
					Overlap+=(FMath::Min(Area.Max.X,Edge.Max.X)-FMath::Max(Area.Min.X,Edge.Min.X))*
						(FMath::Min(Area.Max.Y,Edge.Max.Y)-FMath::Max(Area.Min.Y,Edge.Min.Y));
				}
				if (Overlap<BestOverlap) { BestOverlap=Overlap; B=V; }
				if (Overlap==0.f) { break; }
			}
			Book(X,B,154,44,true);
			Cut(X-147,B-42,294,84,Alpha(Navy,243),6);
			Rect(L-38,B-38,76,76,Ink);

			Rect(L-38,B-1,76,2,Lighter);
			Rect(L-1,B-38,2,76,Lighter);
			constexpr int32 Radius=8,Half=18;
			const C Palette[]={Navy,C(95,34,49),C(146,46,54),Red,C(255,170,105)};
			for (int32 YCell=-Half;YCell<=Half;++YCell)
			{
				int32 Start=-Half,Last=0;
				for (int32 XCell=-Half;XCell<=Half+1;++XCell)
				{
					int32 Tone=0;
					if (XCell<=Half)
					{
						const FVector2f Pt(float(XCell)/Radius,float(YCell)/Radius);
						for (int32 I=0;I<Map.Areas.Num();++I)
						{
							const float D2=(Pt-Map.Areas[I].Center).SizeSquared();
							if (D2>1.f) { continue; }
							const bool First=I==Map.First;
							const int32 Fill=(XCell+YCell)%4==0?2:1;
							const int32 Shade=D2>=(First?.60f:.75f)?(First?4:3):Fill;
							Tone=FMath::Max(Tone,Shade);
						}
					}
					if (Tone==Last) { continue; }
					if (Last) { Rect(L+Start*2-1,B+YCell*2-1,(XCell-Start)*2,2,Palette[Last]); }
					Last=Tone;
					Start=XCell;
				}
			}
			// Red hazard cells must never cover the camera-forward chevron.
			for (int Pad:{2,0})
			{
				for (int I=0;I<4;++I)
				{
					for (int Side:{-1,1})
					{
						Rect(L+I*3*Side-2-Pad,B-40+I*2-Pad,4+2*Pad,3+2*Pad,Pad?Navy:Text);
					}
				}
			}
			// A white pixel figure stays centred even if the floor is offscreen.
			for (int Pad:{2,0})
			{
				const C Tint=Pad?Navy:Text;
				Rect(L-3-Pad,B-8-Pad,6+2*Pad,5+2*Pad,Tint);
				Rect(L-5-Pad,B-1-Pad,10+2*Pad,4+2*Pad,Tint);
				for (int Side:{-1,1}) { Rect(L+Side*3-1.5f-Pad,B+2-Pad,3+2*Pad,6+2*Pad,Tint); }
			}
			Bold(TEXT("脚下危险，快移动"),X+40,B-9,21,Text,true);
			Rect(X-45,B+13,170,6,Lighter);
			Rect(X-45,B+13,170*Map.Remaining,6,Red);
		}

		bool FirstFight() const
		{
			return S.State==EState::Fight && S.Room==0 && S.Wave==0 && S.Age<8.f &&
				S.Refill<=0 && S.Count()>0 && S.Stats.Filled==0;
		}

		void OpeningControls()
		{
			if (!FirstFight()) { return; }
			const float B=H-79;
			if (OtherParcel(INDEX_NONE,FBox2f(FVector2f(X-207,B-27),FVector2f(X+207,B+27))) ||
				!Book(X,B,207,27)) { return; }
			Cut(X-207,B-27,414,54,Alpha(Navy,227),6);
			Key(TEXT("WASD"),X-190,B-15,64);
			Type(TEXT("移动"),X-115,B,17,Text);
			Key(TEXT("左键"),X-51,B-15,52);
			Type(TEXT("射击"),X+12,B,17,Text);
			Key(TEXT("R"),X+82,B-15,36,Navy,Mint);
			Type(TEXT("换弹"),X+129,B,17,Text);
		}

		const TCHAR* FightHint() const
		{
			if (S.State!=EState::Fight) { return nullptr; }
			if (S.Room==0)
			{
				if (!FirstFight()) { return nullptr; }
				if (S.Current==ETool::Tide)
				{
					return S.Stats.Fired[int32(ETool::Tide)]?TEXT("水龙卷命中后停下，普通敌人会减速"):
						TEXT("把水龙卷打在敌人前进的路上");
				}
				return S.Age<6.f?TEXT("击败两波敌人，瞄准脸上的白色弱点"):nullptr;
			}
			if (S.Age>=4.7f) { return nullptr; }
			if (S.Room==1) { return TEXT("看到黄圈就躲开，红圈会造成伤害"); }
			if (S.Room==2) { return TEXT("向侧面移动，躲开推车蟹的冲撞"); }
			if (IsBossRoom(S.Room)) { return S.Room+1==CampaignRooms?TEXT("击败首领就能通关"):TEXT("优先击败首领"); }
			return nullptr;
		}

		// Keep the impact and debris clear of wave notices. Reserve this space
		// from the first frame so existing damage labels never jump on reveal.
		static constexpr float NoticeY=82.f;
		static constexpr float RewardY=NoticeY+61.f;
		bool ClearNotice() const { return S.State==EState::Cleared || S.State==EState::Victory; }

		void World()
		{
			ProjectParcels();
			Assisted=R.bAssist?S.AssistTarget(R.AssistId):nullptr;
			const auto Aim=S.Aim();
			const bool BoxHint=S.CanReachBox(Aim);
			const bool Tide=S.Current==ETool::Tide;
			const bool bReach=Aim.Mob>=0;
			const FParcel* Watched=Tide && S.Mobs.IsValidIndex(Aim.Mob)?&S.Mobs[Aim.Mob]:nullptr;
			if (Tide && !Watched && R.bAssist && !BoxHint)
			{
				const FParcel* Target=Assisted?Assisted:S.Focus();
				if (Target && FVector::DotProduct((Target->Center()-S.Input.View).GetSafeNormal(),S.Input.Ray)>.996)
				{ Watched=Target; }
			}
			const bool bCannotHit=Watched && !S.CanSweep(*Watched);
			const double Range=SweepRange+VortexBaseRadius*(S.Has(EPerk::HeavyShot)?HeavyScale:1.f);
			const bool bTooFar=bCannotHit && FVector::Distance(Watched->Center(),S.Input.Origin)>Range+Kind(Watched->Type).Radius*.6;
			if (RushBonus()) { Book(190,115,155,89,true); }
			else { Book(190,96,155,68,true); }
			Book(W-204,84,168,56,true);
			Book(198,H-140,170,119,true);
			Book(W-197,H-105,170,82,true);
			Book(X,Y,42,42,true);
			if (S.Boss()) { Book(X,72,270,44,true); }
			if (ClearNotice())
			{
				Book(X,NoticeY,170,39,true);
				if (S.bExpress) { Book(X,RewardY,140,23,true); }
			}
			else if (S.State==EState::Between) { Book(X,NoticeY,110,23,true); }
			else if (R.Banner>0 || FightHint()) { Book(X,146,235,22,true); }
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
				const FVector2D Side(-D.Y,D.X), P=FVector2D(X,Y)+D*138;
				Book(P.X,P.Y,39,39,true);
				Book(X,Y+172,110,18,true);
				for (int sign:{-1,1})
				{
					const auto Q=P+Side*(sign*32)-D*12;
					Stroke(P.X,P.Y,Q.X,Q.Y,7,Red);
				}
				Type(FString::Printf(TEXT("-%d  %s"),FMath::RoundToInt(R.Incoming),Kind(S.LastHurt).Name),X,Y+172,19,Red,true,true);
			}
			if (R.Flash>0) { Rect(0,0,W,H,Alpha(Blue,R.Flash*132)); }
			FloorWarning();
			Targets(Aim);
			HitNumbers();
			OpeningControls();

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
			if (bCannotHit || BoxHint)
			{
				// Drop secondary tips before covering a face, danger cue or hit.
				const float B=Y+66;
				for (float A:{X,X+226,X-226})
				{
					const FBox2f Area(FVector2f(A-114,B-26),FVector2f(A+114,B+26));
					if (OtherParcel(INDEX_NONE,Area) || OverCrate(Area) || !Book(A,B,114,26)) { continue; }
					Cut(A-107,B-19,214,38,Alpha(Navy,232),5);
					const TCHAR* BoxText=S.Shield>=60?TEXT("黄箱   护盾已满"):TEXT("打破黄箱，补充护盾");
					Type(bTooFar?TEXT("向前走  ·  最远 11 米"):(bCannotHit?TEXT("绕开掩体，再瞄准"):BoxText),A,B-1,17,Gold,true);
					break;
				}
			}
		}

		void BannerLine(const FString& Value,float V,C Tone)
		{
			float Half=15;
			for (TCHAR Glyph:Value) { Half+=Glyph==' '?3.f:Glyph=='/'?5.f:11.f; }
			Cut(X-Half,V-19,Half*2,40,Alpha(Navy,215),5);
			Type(Value,X,V,22,Tone,true);
		}

		void Notices()
		{
			if (ClearNotice())
			{
				// The first wave opens its draft after only 0.45 seconds.
				if (R.Elapsed<(S.FirstWaveDraft()?.15f:.19f)) { return; }
				const TCHAR* Title=S.State==EState::Victory?TEXT("主线通关！"):
					S.FirstWaveDraft()?TEXT("第 1 波已清空"):S.IsEndless()?TEXT("本波通过"):TEXT("本关通过");
				Cut(X-162,NoticeY-33,324,66,Alpha(Navy,232),6);
				PrintSprite(ShiftLetterpress::WingedMail,X-137,NoticeY-21,3,Mint,C(23,148,172));
				Bold(Title,X+41,NoticeY,30,Mint,true);
				if (S.bExpress)
				{
					Cut(X-132,RewardY-19,264,38,Gold,5);
					Bold(FString::Printf(TEXT("挑战得分   +%d 分"),S.RushScore()),X,RewardY,20,Navy,true);
				}
			}
			else if (S.State==EState::Between)
			{
				if (R.Elapsed>=.19f) { BannerLine(TEXT("下一波即将出现"),NoticeY,Mint); }
			}
			else if (R.Banner>0)
			{
				BannerLine(R.Message,146,R.BannerColor);
			}
			else if (const TCHAR* Hint=FightHint())
			{
				BannerLine(Hint,146,Text);
			}
		}
		void Draw()
		{
			if (R.bInspecting) { Shelf(); }
			else if (S.State==EState::Lobby) { Lobby(); }
			else if (!R.bPause && S.State==EState::Victory && R.Elapsed<.80f)
			{
				World(); Bars(); Notices();
			}
			else if (R.bPause || S.WonOrLost()) { Recap(); }
			else if (S.State==EState::Choice) { Cards(); }
			else { World(); Bars(); Notices(); }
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
