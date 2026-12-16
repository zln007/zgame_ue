#pragma once

#include "ZTable.h"
#include "ProceduralMeshComponent.h"

namespace ZGame
{
struct FSurface
{
    TArray<FVector> P, N;
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    TArray<FLinearColor> Colors;
    int32 Add(FVector Pos, FLinearColor Color, FVector2D Tex = FVector2D::ZeroVector,
              FVector Normal = FVector::UpVector)
    {
        N.Add(Normal);
        Colors.Add(Color);
        UV.Add(Tex);
        return P.Add(Pos);
    }
    void Face(int32 A, int32 B, int32 C) { Indices.Append({A, C, B}); }
    void Quad(FVector A, FVector B, FVector C, FVector D, FLinearColor Top, FLinearColor Bottom)
    {
        int32 I = Add(A, Top);
        Add(B, Top);
        Add(C, Bottom);
        Add(D, Bottom);
        Face(I, I + 1, I + 2);
        Face(I, I + 2, I + 3);
    }
    void Plate(FVector Base, FVector Axis, FVector Height, const FAtlasRect& R, FLinearColor Color, bool Mirror = false,
               TOptional<FLinearColor> Bottom = {})
    {
        FVector2D Start = (R.Pixel + FVector2D(.5, .5)) * R.Texel,
                  End = (R.Pixel + R.Size - FVector2D(.5, .5)) * R.Texel;
        // Mirroring UVs keeps the same index buffer for all frames and both teams.
        if (Mirror)
            Swap(Start.X, End.X);
        const FVector Normal = Height.Cross(Axis).GetSafeNormal();
        int32 I = Add(Base - Axis / 2 + Height, Color, Start, Normal);
        const FLinearColor Lower = Bottom.Get(Color);
        Add(Base - Axis / 2, Lower, {Start.X, End.Y}, Normal);
        Add(Base + Axis / 2, Lower, End, Normal);
        Add(Base + Axis / 2 + Height, Color, {End.X, Start.Y}, Normal);
        Face(I, I + 2, I + 1);
        Face(I, I + 3, I + 2);
    }
    void Disc(FVector Center, FVector RX, FVector RY, FLinearColor Inner, FLinearColor Outer, int32 Segments = 14)
    {
        int32 K = Add(Center, Inner);
        for (int32 I = 0; I < Segments; ++I)
        {
            float A = 2 * PI * I / Segments;
            Add(Center + RX * FMath::Cos(A) + RY * FMath::Sin(A), Outer);
            Face(K, K + 1 + I, K + 1 + (I + 1) % Segments);
        }
    }
    void Send(UProceduralMeshComponent* Mesh, int32 Slot, UMaterialInterface* Material, bool Dynamic = false)
    {
        if (P.IsEmpty())
        {
            const auto* Old = Mesh->GetProcMeshSection(Slot);
            if (Old && Old->ProcVertexBuffer.Num())
                Mesh->ClearMeshSection(Slot);
            return;
        }
        auto Section = Mesh->GetProcMeshSection(Slot);
        if (Dynamic && Section && Section->ProcVertexBuffer.Num() == P.Num() &&
            Section->ProcIndexBuffer.Num() == Indices.Num() &&
            !FMemory::Memcmp(Section->ProcIndexBuffer.GetData(), Indices.GetData(), Indices.Num() * sizeof(int32)))
            Mesh->UpdateMeshSection_LinearColor(Slot, P, N, UV, Colors, {}, false);
        else
            Mesh->CreateMeshSection_LinearColor(Slot, P, Indices, N, UV, Colors, {}, false, false);
        if (Mesh->GetMaterial(Slot) != Material)
            Mesh->SetMaterial(Slot, Material);
    }

    // A frame change can move a sprite between atlas pages. Reserve enough quads
    // per section to update vertices in place instead of rebuilding its scene proxy.
    void SendPlates(UProceduralMeshComponent* Mesh, int32 Slot, UMaterialInterface* Material)
    {
        const auto* Old = Mesh->GetProcMeshSection(Slot);
        const int32 Last = Old ? Old->ProcVertexBuffer.Num() : 0;
        const int32 Count = FMath::Max(Last, int32(Align(P.Num(), 32)));
        if (!Count)
            return;
        const int32 First = P.Num();
        P.AddZeroed(Count - First);
        UV.AddZeroed(Count - First);
        Colors.AddZeroed(Count - First);
        N.SetNum(Count);
        for (int32 I = First; I < Count; I += 4)
        {
            for (int32 J = 0; J < 4; ++J)
                N[I + J] = FVector::UpVector;
            Face(I, I + 2, I + 1);
            Face(I, I + 3, I + 2);
        }
        Send(Mesh, Slot, Material, true);
    }

    // Different particle and ribbon shapes can share a fixed triangle list.
    // This is only for the small effects stream, not the terrain or the army.
    void SendEffects(UProceduralMeshComponent* Mesh, int32 Slot, UMaterialInterface* Material)
    {
        const auto* Old = Mesh->GetProcMeshSection(Slot);
        const int32 Last = Old ? Old->ProcVertexBuffer.Num() : 0;
        const int32 Count = FMath::Max(Last, FMath::DivideAndRoundUp(Indices.Num(), 192) * 192);
        if (!Count)
            return;
        FSurface Stream;
        Stream.P.SetNumZeroed(Count);
        Stream.UV.SetNumZeroed(Count);
        Stream.N.Init(FVector::UpVector, Count);
        Stream.Colors.SetNumZeroed(Count);
        Stream.Indices.SetNumUninitialized(Count);
        for (int32 I = 0; I < Count; ++I)
            Stream.Indices[I] = I;
        for (int32 I = 0; I < Indices.Num(); ++I)
        {
            Stream.P[I] = P[Indices[I]];
            Stream.Colors[I] = Colors[Indices[I]];
        }
        Stream.Send(Mesh, Slot, Material, true);
    }
};
}
