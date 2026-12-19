#pragma once
#include "CoreMinimal.h"
class UMaterial;
class UPackage;
class UTexture;
struct FShiftPortraitFinish;

namespace PixelImport
{
	/** Build a complete material graph, including editable flash / light parameters. */
	UMaterial* Surface(UPackage* Package, FName ObjectName, FName Kind);
	UMaterial* PortraitSurface(UPackage* Package,FName Name,UTexture* Texture,const FShiftPortraitFinish& Finish,
		const FString& Lighting,float Clip);
}
