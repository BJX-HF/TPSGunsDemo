#include "PixelShiftMaterials.h"

#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "UObject/Package.h"

// Graph inputs come from the Blender palette. No texture downloads are required.
namespace PixelImport
{
	template<class T>
	T* AddNode(UMaterial* Mat, int X, int Y)
	{
		T* N = NewObject<T>(Mat);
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
			auto* Node = Code(Mat, TEXT("07 / midnight over the strait"), TEXT(R"(
float3 d = -normalize(Ray.xyz);
float h = max(0,d.z);
float3 sky = lerp(float3(0.082,0.212,0.44),float3(0.010,0.046,0.142),smoothstep(-.05,.37,h));
sky = lerp(sky,float3(.002,.008,.038),smoothstep(.18,.88,h));
float3 moon = normalize(float3(1.0,0.46,0.34));
float delta = length(d - moon);
float3 pix = floor(d*360+0.5)/360;
float md = length(pix-moon);
sky += float3(0.16,0.41,0.64)*exp(-delta*11);
sky += (md<.042 ? (md<.036 ? float3(2.05,2.36,2.24) : float3(.76,1.13,1.36)) : 0);
float2 uv = float2(atan2(d.y,d.x), asin(clamp(d.z,-1.,1.))) * 58;
float2 q = floor(uv);
float3 s = frac(q.xyx * float3(.1031,.1030,.0973));
s += dot(s,s.yzx+33.33);
float rnd = frac((s.x+s.y)*s.z);
float2 p = abs(frac(uv)-.5);
sky += smoothstep(.05,.2,h)*(rnd>.91 && max(p.x,p.y)<(rnd>.986?.085:.047) ? float3(.40,.62,.81) : 0);
float haze = 0;
[unroll] for(int n=0;n<4;n++){
  float2 f = floor(float2(atan2(d.y,d.x)*27,d.z*122)*exp2((float)n*.45));
  float3 k = frac(f.xyx*float3(.1031,.1030,.0973)); k+=dot(k,k.yzx+33.33);
  haze += frac((k.x+k.y)*k.z)*.25;
}
sky += max(0.,haze-.67)*.09*float3(.36,.48,1.)*smoothstep(.12,.35,h);
return sky;
)"),0);
			Wire(Node, TEXT("Ray"), AddNode<UMaterialExpressionCameraVectorWS>(Mat,-850,0));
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
			auto* Base = Code(Mat,TEXT("Blender palette"),bWater ? TEXT("return float3(.008,.052,.106);") :
				TEXT("return pow(saturate(Albedo.rgb),2.2);"),-300);
			Wire(Base,TEXT("Albedo"),Palette);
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
					TEXT("return .115+.045*sin(floor(P.y*.2)*5.4+sin(floor(P.x*.025)));") :
					TEXT(R"(
float2 pos=floor(P.xy*.32)*.011;
float val=0;
[unroll]for(int i=0;i<4;i++){
 float2 uv=floor(pos); float2 f=frac(pos); f=f*f*(3-2*f);
 float4 a=float4(uv.x,uv.x+1,uv.x,uv.x+1);
 float4 b=float4(uv.y,uv.y,uv.y+1,uv.y+1);
 float4 r=frac(52.982*frac(.06711*a+.005837*b));
 val+=lerp(lerp(r.x,r.y,f.x),lerp(r.z,r.w,f.x),f.y)*exp2(-i-1.);
 pos=pos*2.3+5.0;
}
return lerp(.13,.47,smoothstep(.32,.51,val));
)"),0,true);
				Wire(Wet,TEXT("P"),AddNode<UMaterialExpressionWorldPosition>(Mat,-900,460));
				Pins->Roughness.Connect(0,Wet);
			}
			else
			{
				auto* R = AddNode<UMaterialExpressionConstant>(Mat,-300,40);
				R->R = bProp ? .46f : .58f;
				Pins->Roughness.Connect(0,R);
			}
			auto* Metal = AddNode<UMaterialExpressionConstant>(Mat,-300,-100);
			Metal->R = bDeck ? .22f : .075f;
			Pins->Metallic.Connect(0,Metal);
		}
		Mat->PreEditChange(nullptr);
		Mat->PostEditChange();
		return Mat;
	}
}
