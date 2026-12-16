#include "ZBoardTexture.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "TextureResource.h"

// Raw PNGs do not go through UE's texture cooker. Supply an alpha-weighted
// mip chain for the oblique stone floor, the scenery and the card art.
UTexture2D* ZGame::BoardTexture(const TArray<uint8>& Bytes, bool Tiling, bool Mirror, bool Grayscale)
{
    FImage Image;
    if (!FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
        return nullptr;
    Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
    // Desaturate the decoded copy once, before generating its alpha-weighted mips.
    if (Grayscale)
        for (FColor& Pixel : Image.AsBGRA8())
        {
            const uint8 Gray = (77 * Pixel.R + 150 * Pixel.G + 29 * Pixel.B + 128) >> 8;
            Pixel.R = Pixel.G = Pixel.B = Gray;
        }
    int32 W = Image.SizeX, H = Image.SizeY;
    auto* Texture = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
    if (!Texture)
        return nullptr;
    Texture->Filter = Tiling ? TF_Default : TF_Trilinear;
    Texture->AddressX = Texture->AddressY = Mirror ? TA_Mirror : (Tiling ? TA_Wrap : TA_Clamp);
    Texture->NeverStream = true;
    auto& Mips = Texture->GetPlatformData()->Mips;
    auto* Pixels = Image.AsBGRA8().GetData();
    auto* Level = &Mips[0];
    for (;;)
    {
        Level->BulkData.Lock(LOCK_READ_WRITE);
        const int64 Size = int64(W) * H * sizeof(FColor);
        FMemory::Memcpy(Level->BulkData.Realloc(Size), Pixels, Size);
        Level->BulkData.Unlock();
        if (W < 2 || H < 2)
            break;

        // Reuse the decoded buffer. Each destination precedes all unread source texels.
        const int32 NextW = W / 2, NextH = H / 2;
        for (int32 Y = 0; Y < NextH; ++Y)
            for (int32 X = 0; X < NextW; ++X)
            {
                int32 Alpha = 0, R = 0, G = 0, B = 0;
                const FColor* Block = Pixels + (Y * W + X) * 2;
                for (int32 Offset : {0, 1, W, W + 1})
                {
                    const FColor& Sample = Block[Offset];
                    Alpha += Sample.A;
                    R += Sample.R * Sample.A;
                    G += Sample.G * Sample.A;
                    B += Sample.B * Sample.A;
                }
                Pixels[Y * NextW + X] = Alpha ? FColor((R + Alpha / 2) / Alpha, (G + Alpha / 2) / Alpha,
                                                       (B + Alpha / 2) / Alpha, (Alpha + 2) / 4)
                                              : FColor::Transparent;
            }
        W = NextW;
        H = NextH;
        Level = new FTexture2DMipMap(W, H, 1);
        Mips.Add(Level);
    }
    Texture->UpdateResource();
    return Texture;
}
