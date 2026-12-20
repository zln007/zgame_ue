// Renderer-only coverage, sampled in the same world coordinates as StoneUV.
// Positive distances are inside the patch. The order matches Tools/shore.hlsl.
constexpr float ShoreSpacing = 4.f;
constexpr int32 ShoreReach = 36; // 144 world units, including a zero border for clamped UVs.

int32 ShoreChannel(int32 Terrain)
{
    switch (Terrain)
    {
    case 104: return 0; // ice
    case 103: return 1; // lava
    case 101: return 2; // marsh
    case 102: return 3; // damp stone next to the separate water mesh
    default: return INDEX_NONE;
    }
}

int32 GatherShoreDistances(const FBattle& Game, TConstArrayView<FVector> Points, TArray<FVector4f>& Bands)
{
    check(Game.Tiles.Num() == Points.Num());
    float Radius = 0;
    for (int32 I = 0; I < Points.Num(); ++I)
        if (ShoreChannel(Game.Tiles[I].Terrain) != INDEX_NONE)
            Radius = FMath::Max(Radius, float(FMath::Max(FMath::Abs(Points[I].X), FMath::Abs(Points[I].Y))));

    const int32 Side = Align(FMath::CeilToInt(2.f * (Radius / ShoreSpacing + ShoreReach)), 16);
    Bands.Init(FVector4f(-150, -150, -150, -150), Side * Side);
    for (int32 I = 0; I < Game.Tiles.Num(); ++I)
    {
        const int32 K = ShoreChannel(Game.Tiles[I].Terrain);
        if (K == INDEX_NONE) continue;
        const float CX = Side * .5f + Points[I].Y / ShoreSpacing;
        const float CY = Side * .5f - Points[I].X / ShoreSpacing;
        const float Join = K == 3 ? 7.f : 51.f;
        const int32 MaxX = FMath::Min(Side - 1, int32(CX) + ShoreReach);
        const int32 MaxY = FMath::Min(Side - 1, int32(CY) + ShoreReach);
        for (int32 Y = FMath::Max(0, int32(CY) - ShoreReach); Y <= MaxY; ++Y)
        {
            for (int32 X = FMath::Max(0, int32(CX) - ShoreReach); X <= MaxX; ++X)
            {
                const float DX = FMath::Abs((X + .5f - CX) * ShoreSpacing);
                const float DY = FMath::Abs((Y + .5f - CY) * ShoreSpacing);
                // Keep the six-sided bank aligned with ZWater. Round off dry terrain.
                const float HexDist = FMath::Max(DX, .86f * DY + .504f * DX);
                const float Radial = FMath::Sqrt(DX * DX + DY * DY);
                const float Field = K == 3 ? 56.f - HexDist : 51.2f - FMath::Lerp(HexDist, Radial, .74f);
                // Smooth union within a material, without fading out at shared edges.
                float& Prior = Bands[Y * Side + X][K];
                const float H = FMath::Max(0.f, 1.f - FMath::Abs(Prior - Field) / Join);
                Prior = FMath::Max(Field, Prior) + Join * .25f * H * H;
            }
        }
    }
    return Side;
}

UTexture2D* BuildShoreField(const FBattle& Game, TConstArrayView<FVector> Points)
{
    TArray<FVector4f> Bands;
    const int32 Side = GatherShoreDistances(Game, Points, Bands);
    UTexture2D* Mask = UTexture2D::CreateTransient(Side, Side, PF_B8G8R8A8);
    Mask->NeverStream = true;
    Mask->SRGB = true;
    Mask->Filter = TF_Bilinear;
    Mask->AddressX = Mask->AddressY = TA_Clamp;
    auto& Bulk = Mask->GetPlatformData()->Mips[0].BulkData;
    FColor* Pixels = static_cast<FColor*>(Bulk.Lock(LOCK_READ_WRITE));
    for (int32 I = 0; I < Bands.Num(); ++I)
    {
        auto& D = Bands[I];
        if (FMath::Max(FMath::Max(D.X, D.Y), FMath::Max(D.Z, D.W)) < -47.f)
        {
            Pixels[I] = FColor(0, 0, 0, 0);
            continue;
        }
        const FVector2D P((I % Side - Side / 2) * ShoreSpacing + .5, (I / Side - Side / 2) * ShoreSpacing + .5);
        const float Warp = 10.f * FMath::PerlinNoise2D(P / 29.) + 5.2f * FMath::PerlinNoise2D(P / 10.) +
                           2.4f * FMath::PerlinNoise2D(P / 5.4);
        // The color texture sampler decodes RGB from sRGB. Alpha stays linear.
        Pixels[I] = FLinearColor((D.X + Warp) / 96.f + .5f, (D.Y - Warp) / 96.f + .5f,
                                 (D.Z - Warp) / 96.f + .5f, (D.W + Warp * .38f) / 96.f + .5f).ToFColor(true);
    }
    Bulk.Unlock();
    Mask->UpdateResource();
    return Mask;
}
