#pragma once
#include "CoreMinimal.h"

class UTexture2D;
namespace ZGame
{
UTexture2D* BoardTexture(const TArray<uint8>& Bytes, bool Tiling, bool Mirror = false, bool Grayscale = false);
}
