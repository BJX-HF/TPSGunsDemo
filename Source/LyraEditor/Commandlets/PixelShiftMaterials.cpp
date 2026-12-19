#include "PixelShiftMaterials.h"

#include "Engine/Texture.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "PixelShift/ShiftHarbour.h"
#include "PixelShift/PixelShiftDepot.h"
#include "PixelShift/ShiftPortrait.h"
#include "UObject/Package.h"

// Graph inputs come from the Blender palette. No texture downloads are required.
namespace PixelImport
{
	template<class T>
	T* AddNode(UMaterial* Mat, int X, int Y)
	{
		T* N = NewObject<T>(Mat);
		N->Material = Mat;
		N->MaterialExpressionEditorX = X;
		N->MaterialExpressionEditorY = Y;
		Mat->GetExpressionCollection().AddExpression(N);
		return N;
	}

	UMaterialExpressionCustom* Code(UMaterial* M, const TCHAR* Title, const TCHAR* HLSL, int Y, bool bScalar=false)
	{
		UMaterialExpressionCustom* C = AddNode<UMaterialExpressionCustom>(M,-470,Y);
		C->Inputs.Reset();
		C->Description = Title;
		C->Code = HLSL;
		C->OutputType = bScalar ? CMOT_Float1 : CMOT_Float3;
		return C;
	}

	void Wire(UMaterialExpressionCustom* CodeBlock, FName Name, UMaterialExpression* Expr, int Index=0)
	{
		auto& Pin = CodeBlock->Inputs.AddDefaulted_GetRef();
		Pin.InputName = Name;
		Pin.Input.Connect(Index, Expr);
	}

	UMaterial* PortraitSurface(UPackage* Package,FName Name,UTexture* Texture,const FShiftPortraitFinish& Finish,
		const FString& Lighting,float Clip)
	{
		auto* Mat=NewObject<UMaterial>(Package,Name,RF_Public|RF_Standalone|RF_Transactional);
		Mat->SetShadingModel(MSM_DefaultLit);
		Mat->BlendMode=BLEND_Masked;
		Mat->TwoSided=true;
		Mat->OpacityMaskClipValue=Clip;
		Mat->SetUsageByFlag(MATUSAGE_SkeletalMesh,true);
		Mat->SetUsageByFlag(MATUSAGE_MorphTargets,true);

		auto* Pins=Mat->GetEditorOnlyData();
		auto* UV=AddNode<UMaterialExpressionTextureCoordinate>(Mat,-1520,-490);
		UV->CoordinateIndex=0;
		auto* Sample=AddNode<UMaterialExpressionTextureSampleParameter2D>(Mat,-1180,-490);
		Sample->ParameterName=Shift::Portrait::TextureParameter;
		Sample->Texture=Texture;
		Sample->AutoSetSampleType();
		Sample->Coordinates.Connect(0,UV);
		Pins->OpacityMask.Connect(4,Sample);

		auto Scalar=[Mat](FName Key,float Value,int Y)
		{
			auto* Param=AddNode<UMaterialExpressionScalarParameter>(Mat,-670,Y);
			Param->ParameterName=Key;
			Param->DefaultValue=Value;
			return Param;
		};
		auto* Base=AddNode<UMaterialExpressionMultiply>(Mat,-320,-550);
		Base->A.Connect(0,Sample);
		Base->B.Connect(0,Scalar(TEXT("Diffuse"),Finish.Diffuse,-610));
		Pins->BaseColor.Connect(0,Base);
		Pins->Roughness.Connect(0,Scalar(TEXT("Roughness"),Finish.Roughness,-425));
		Pins->Specular.Connect(0,Scalar(TEXT("Specular"),Finish.Specular,-255));
		Pins->Metallic.Connect(0,Scalar(TEXT("Metallic"),Finish.Metallic,-85));

		// The V axis follows the painted hair strands, including mirrored islands.
		auto* Axis=AddNode<UMaterialExpressionConstant3Vector>(Mat,-1450,375);
		Axis->Constant=FLinearColor(0,1,0);
		auto* Strand=AddNode<UMaterialExpressionTransform>(Mat,-1100,375);
		Strand->TransformSourceType=TRANSFORMSOURCE_Tangent;
		Strand->TransformType=TRANSFORM_World;
		Strand->Input.Connect(0,Axis);
		auto* Light=Code(Mat,TEXT("07 / portrait fill"),*Lighting,350);
		Wire(Light,TEXT("Albedo"),Sample);
		Wire(Light,TEXT("UV"),UV);
		Wire(Light,TEXT("N"),AddNode<UMaterialExpressionPixelNormalWS>(Mat,-1100,60));
		Wire(Light,TEXT("V"),AddNode<UMaterialExpressionCameraVectorWS>(Mat,-1100,210));
		Wire(Light,TEXT("Strand"),Strand);
		auto Vector=[Mat,Light](FName Key,FLinearColor Value,int Y)
		{
			auto* Param=AddNode<UMaterialExpressionVectorParameter>(Mat,-1030,Y);
			Param->ParameterName=Key;
			Param->DefaultValue=Value;
			Wire(Light,Key,Param,5); // RGBA, including the fourth control value.
		};
		Vector(TEXT("StyleA"),Finish.StyleA,570);
		Vector(TEXT("StyleB"),Finish.StyleB,780);
		Vector(TEXT("StyleC"),Finish.StyleC,990);
		Vector(TEXT("StyleD"),Finish.StyleD,1200);
		Pins->EmissiveColor.Connect(0,Light);
		Mat->PreEditChange(nullptr);
		Mat->PostEditChange();
		return Mat;
	}

	UMaterial* Surface(UPackage* Package, FName ObjectName, FName Kind)
	{
		UMaterial* Mat = NewObject<UMaterial>(Package, ObjectName, RF_Public | RF_Standalone | RF_Transactional);
		auto* Pins = Mat->GetEditorOnlyData();
		const bool bDeck = Kind == TEXT("Deck");
		const bool bSky = Kind == TEXT("Sky");
		const bool bWater = Kind == TEXT("Water");
		const bool bInk = Kind == TEXT("Ink");
		if (bSky || bInk)
		{
			Mat->SetShadingModel(MSM_Unlit);
			Mat->TwoSided = true;
		}
		if (bSky)
		{
			Mat->bIsSky = true;
			auto* Node = Code(Mat, TEXT("07 / sky over the strait"), TEXT(R"(
float3 d = -normalize(Ray.xyz);
float h = max(0,d.z);
float3 sky = lerp(SkyHorizon,SkyMid,smoothstep(.0,.36,h));
sky = lerp(sky,SkyZenith,smoothstep(.21,.88,h));
float3 moon = normalize(float3(1.0,0.46,0.34));
float delta = length(d - moon);
float3 pix = floor(d*360+0.5)/360;
float md = length(pix-moon);
sky += SkyGlow*exp(-delta*11);
sky += (md<.042 ? (md<.036 ? float3(2.05,2.36,2.24) : float3(.76,1.13,1.36)) : 0);
float az = atan2(d.y,d.x);
float2 uv = float2(az, asin(clamp(d.z,-1.,1.))) * 58;
float2 q = floor(uv);
float3 s = frac(q.xyx * float3(.1031,.1030,.0973));
s += dot(s,s.yzx+33.33);
float rnd = frac((s.x+s.y)*s.z);
float2 p = abs(frac(uv)-.5);
sky += smoothstep(.05,.2,h)*(rnd>.91 && max(p.x,p.y)<(rnd>.986?.085:.047) ? float3(.40,.62,.81) : 0);
// Two broken, stepped bands. Integer frequencies meet at the azimuth seam.
float a = floor(az*81.48733+.5)*.012271846;
float z = floor(h*168+.5)/168;
float drift = .041*sin(a*3)+.014*sin(a*7+1.3);
float ribbons = saturate(1-abs(z-.285-drift)*28)
              + .54*saturate(1-abs(z-.355-drift*1.45)*48);
float gaps = smoothstep(-.31,.73,sin(a*5+.76)+.48*sin(a*13));
sky += SkyBands*(floor(ribbons*5)*.2)*gaps*smoothstep(.05,.16,delta);
return sky;
)"),0);
			Wire(Node, TEXT("Ray"), AddNode<UMaterialExpressionCameraVectorWS>(Mat,-850,0));
			int Y=160;
			for (const auto& Pin:Shift::Harbour::SkyPins)
			{
				auto* Color=AddNode<UMaterialExpressionVectorParameter>(Mat,-850,Y);
				Color->ParameterName=Pin.Name;
				Color->DefaultValue=Shift::Harbour::Palettes[0].*Pin.Value;
				Wire(Node,Pin.Name,Color);
				Y+=190;
			}
			Pins->EmissiveColor.Connect(0, Node);
		}
		else if (bInk)
		{
			auto* Color = AddNode<UMaterialExpressionVectorParameter>(Mat,-380,100);
			Color->ParameterName = TEXT("Ink");
			Color->DefaultValue = FLinearColor::White;
			Pins->EmissiveColor.Connect(0,Color);
		}
		else
		{
			auto* Palette = AddNode<UMaterialExpressionVertexColor>(Mat,-980,-60);
			auto* Base = Code(Mat,TEXT("Blender palette"),bWater ? TEXT(R"(
float2 cell = floor(P.xy*float2(.012,.057));
float3 w = frac(cell.xyx*float3(.1031,.1030,.0973));
w += dot(w,w.yzx+33.33);
float glint = smoothstep(.82,.99,frac((w.x+w.y)*w.z));
return float3(.008,.048,.096)+float3(.016,.037,.043)*glint;
)") :
				TEXT("return pow(saturate(Albedo.rgb),2.2);"),-300);
			if (bWater) { Wire(Base,TEXT("P"),AddNode<UMaterialExpressionWorldPosition>(Mat,-900,-320)); }
			else { Wire(Base,TEXT("Albedo"),Palette); }
			Pins->BaseColor.Connect(0,Base);
			auto* Flash = AddNode<UMaterialExpressionScalarParameter>(Mat,-930,250);
			Flash->ParameterName = TEXT("Flash");
			Flash->DefaultValue = 0;
			const bool bProp = Kind == TEXT("Prop");
			auto* Glow = Code(Mat,TEXT("LED strips / contact flash"),
				bWater ? TEXT("return Tint * .20;") :
				bProp ? TEXT("return Tint*(.23+Glow*5.8)+Burst*float3(4.5,4.95,5.2);") :
					TEXT("return Tint*(.055+Glow*5.8)+Burst*float3(4.5,4.95,5.2);"),230);
			Wire(Glow,TEXT("Tint"),Base);
			Wire(Glow,TEXT("Glow"),Palette,4);
			Wire(Glow,TEXT("Burst"),Flash);
			Pins->EmissiveColor.Connect(0,Glow);
			if (bDeck || bWater)
			{
				auto* Wet = Code(Mat,TEXT("Wet aggregate and shallow patches"),bWater ?
					TEXT("return .31-.09*saturate((Tint.b-.096)/.043);") :
					TEXT(R"(
float2 pos=floor(P.xy*.32)*.011;
float val=0;
[unroll]for(int i=0;i<2;i++){
 float2 uv=floor(pos); float2 f=frac(pos); f=f*f*(3-2*f);
 float4 a=float4(uv.x,uv.x+1,uv.x,uv.x+1);
 float4 b=float4(uv.y,uv.y,uv.y+1,uv.y+1);
 float4 r=frac(52.982*frac(.06711*a+.005837*b));
 val+=lerp(lerp(r.x,r.y,f.x),lerp(r.z,r.w,f.x),f.y)*exp2(-i-1.);
 pos=pos*2.3+5.0;
}
return lerp(.26,.56,smoothstep(.20,.46,val));
)"),0,true);
				if (bWater) { Wire(Wet,TEXT("Tint"),Base); }
				else { Wire(Wet,TEXT("P"),AddNode<UMaterialExpressionWorldPosition>(Mat,-900,460)); }
				Pins->Roughness.Connect(0,Wet);
			}
			else
			{
				auto* R = AddNode<UMaterialExpressionConstant>(Mat,-300,40);
				R->R = bProp ? .46f : .58f;
				Pins->Roughness.Connect(0,R);
			}
			auto* Metal = AddNode<UMaterialExpressionConstant>(Mat,-300,-100);
			Metal->R = bDeck ? .12f : .075f;
			Pins->Metallic.Connect(0,Metal);
		}
		Mat->PreEditChange(nullptr);
		Mat->PostEditChange();
		return Mat;
	}
}
