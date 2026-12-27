#pragma once

#include "CoreMinimal.h"

namespace ZGame
{
// Signed decimal battle quantities. Keep enough headroom to rescale even the
// largest numerator, including rounding, on targets without a 128-bit integer.
class FFixed
{
public:
    static constexpr int64 Scale = 10000;
    static constexpr int64 Limit = 900000000000000LL; // 90 billion game units
    static_assert(Limit <= MAX_int64 / (Scale + 1));

    constexpr FFixed() = default;
    constexpr FFixed(int32 N) : Units(int64(N) * Scale) {}
    // JSON and authored literals enter here. Never implicitly convert back to
    // float, even in expressions mixing fixed quantities and numeric literals.
    constexpr FFixed(double N)
    {
        if (N != N) return;
        if (N >= double(Limit / Scale)) Units = Limit;
        else if (N <= -double(Limit / Scale)) Units = -Limit;
        else
        {
            // A single floating multiply at import. Do the half-step rounding
            // in integer space so contraction into a fused multiply-add is impossible.
            const int64 Twice = int64(N * (2 * Scale));
            Units = (Twice + (Twice < 0 ? -1 : 1)) / 2;
        }
    }

    static constexpr FFixed FromRaw(int64 N)
    {
        FFixed V;
        V.Units = N > Limit ? Limit : N < -Limit ? -Limit : N;
        return V;
    }
    static constexpr FFixed Percent(int32 N) { return FromRaw(int64(N) * (Scale / 100)); }
    constexpr int64 Raw() const { return Units; }
    explicit constexpr operator int32() const { return Narrow(Units / Scale); }
    explicit constexpr operator bool() const { return Units != 0; }
    explicit constexpr operator float() const { return float(double(Units) / Scale); }
    explicit constexpr operator double() const { return double(Units) / Scale; }
    constexpr int32 Ceil() const { return Narrow(Units / Scale + (Units % Scale > 0)); }
    constexpr int32 Round() const { return Narrow((Units + (Units < 0 ? -Scale / 2 : Scale / 2)) / Scale); }

    friend constexpr bool operator==(FFixed A, FFixed B) { return A.Units == B.Units; }
    friend constexpr bool operator<(FFixed A, FFixed B) { return A.Units < B.Units; }
    friend constexpr bool operator>(FFixed A, FFixed B) { return B < A; }
    friend constexpr bool operator<=(FFixed A, FFixed B) { return !(B < A); }
    friend constexpr bool operator>=(FFixed A, FFixed B) { return !(A < B); }
    constexpr FFixed operator-() const { return FromRaw(-Units); }
    friend constexpr FFixed operator+(FFixed A, FFixed B) { return FromRaw(A.Units + B.Units); }
    friend constexpr FFixed operator-(FFixed A, FFixed B) { return FromRaw(A.Units - B.Units); }

    // Round to nearest, ties away from zero. Saturate before any signed
    // overflow. Splitting the product is only necessary for very large values.
    friend constexpr FFixed operator*(FFixed A, FFixed B)
    {
        const int64 X = A.Magnitude(), Y = B.Magnitude();
        int64 Product;
        if (X <= MAX_int32 && Y <= MAX_int32)
            Product = (X * Y + Scale / 2) / Scale;
        else if (Y && X / Scale > Limit / Y)
            Product = Limit;
        else
            Product = (X / Scale) * Y + ((X % Scale) * Y + Scale / 2) / Scale;
        return FromRaw((A.Units < 0) != (B.Units < 0) ? -Product : Product);
    }
    friend constexpr FFixed operator/(FFixed A, FFixed B)
    {
        if (!B.Units)
        {
            ensureMsgf(false, TEXT("Zero divisor in battle calculation"));
            return {};
        }
        const int64 Y = B.Magnitude();
        const int64 Q = (A.Magnitude() * Scale + Y / 2) / Y;
        return FromRaw((A.Units < 0) != (B.Units < 0) ? -Q : Q);
    }
    constexpr FFixed& operator+=(FFixed B) { return *this = *this + B; }
    constexpr FFixed& operator-=(FFixed B) { return *this = *this - B; }
    constexpr FFixed& operator*=(FFixed B) { return *this = *this * B; }
    constexpr FFixed& operator/=(FFixed B) { return *this = *this / B; }

private:
    static constexpr int32 Narrow(int64 N)
    {
        return N > MAX_int32 ? MAX_int32 : N < MIN_int32 ? MIN_int32 : int32(N);
    }
    constexpr int64 Magnitude() const { return Units < 0 ? -Units : Units; }
    int64 Units = 0;
};

// Use the same stream and one draw per choice. Scaling the upper bits with
// integers avoids FRand/RandHelper's float multiply at bucket boundaries.
namespace BattleRandom
{
inline int32 Index(const FRandomStream& Stream, int32 Count)
{
    return Count > 0 ? int32((uint64(Stream.GetUnsignedInt()) * uint32(Count)) >> 32) : 0;
}
inline int32 Range(const FRandomStream& Stream, int32 First, int32 Last)
{
    return First + Index(Stream, Last - First + 1);
}
inline bool Roll(const FRandomStream& Stream, FFixed Chance)
{
    return Index(Stream, FFixed::Scale) < Chance.Raw();
}
}

// Integer hypotenuse, including on mobile and replay hosts.
inline int32 GroundLength(int32 X, int32 Y)
{
    uint64 N = uint64(int64(X)*X + int64(Y)*Y);
    if (!N) return 0;
    uint64 Root = uint64(1) << ((FMath::FloorLog2_64(N) + 2) / 2);
    for (;;)
    {
        const uint64 Next = (Root + N / Root) / 2;
        if (Next >= Root) return int32(Root);
        Root = Next;
    }
}
struct FBattlePosition
{
    FFixed X, Y, Z;
    explicit FBattlePosition(FIntVector V) : X(V.X), Y(V.Y), Z(V.Z) {}
    FBattlePosition(FFixed InX, FFixed InY, FFixed InZ) : X(InX), Y(InY), Z(InZ) {}
    FBattlePosition operator-(const FBattlePosition& B) const { return {X - B.X, Y - B.Y, Z - B.Z}; }
    FFixed Length() const { return FFixed::FromRaw(GroundLength(int32(X.Raw()), int32(Y.Raw()))); }
    FFixed GetAbsMax() const
    {
        return FMath::Max3(X < 0 ? -X : X, Y < 0 ? -Y : Y, Z < 0 ? -Z : Z);
    }
};
}
