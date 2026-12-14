#pragma once
#include "CoreMinimal.h"
class UMaterial;
class UPackage;

namespace PixelImport
{
	/** Build a complete material graph, including editable flash / light parameters. */
	UMaterial* Surface(UPackage* Package, FName ObjectName, FName Kind);
}
