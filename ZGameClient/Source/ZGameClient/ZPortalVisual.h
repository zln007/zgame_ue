#pragma once
#include "ZBoardSurface.h"

namespace ZGame
{
// Local axes are one pixel of the registered 256px facade, or one world unit at an exit.
struct FPortalPaint
{
    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;
    bool Reduced;

    void Spark(FVector P, float Size, FLinearColor Tint) const
    {
        Glow.Disc(P, X*Size*1.65, Y*Size*1.65, Tint.CopyWithNewOpacity(Tint.A*.46f), FLinearColor::Transparent, 8);
        const auto W = X*Size, H = Y*Size;
        Glow.Quad(P+H, P+W*.21, P-H, P-W*.21, Tint, Tint);
        Glow.Quad(P+W*.77, P+H*.19, P-W*.77, P-H*.19, Tint, Tint);
    }

    // Joined strips for the cooldown and arrival rings.
    void Arc(FSurface& Surface, FVector P, float Rx, float Ry, float Width, float Start, float Sweep,
             FLinearColor Color, float Tail = 1.f) const
    {
        const int32 N = Reduced ? 14 : 28;
        for (int32 I = 0; I <= N; ++I)
        {
            const float T = float(I)/N, A = Start + T*Sweep;
            float S, C;
            FMath::SinCos(&S, &C, A);
            const float R = FMath::Lerp(Tail, 1.f, T), W = Width*.5f*R;
            const FVector V = P + X*(Rx*R*C) + Y*(Ry*R*S);
            const FVector D = X*(C*W) + Y*(S*W);
            const auto Tint = Color.CopyWithNewOpacity(Color.A*R);
            const int32 K = Surface.Add(V+D, Tint);
            Surface.Add(V-D, Tint);
            if (I) { Surface.Face(K-2, K-1, K); Surface.Face(K, K-1, K+1); }
        }
    }

    struct FAperture
    {
        FVector2D Core;
        float Radius, Period;
        // Right half of the opening, in the original 256px plate. The axis is at x=127.
        FVector2D Edge[12];
    };

    static const FAperture& Opening(int32 Id)
    {
        static const FAperture Forms[] = {
            {{121,150}, 45, 3.2f, {{0,73},{23,76},{38,86},{50,101},{57,118},{56,139},{56,159},{55,177},{50,184},{50,200},{27,200},{0,200}}},
            {{121,144}, 41, 3.f, {{0,71},{22,76},{36,86},{46,101},{50,118},{50,142},{50,160},{51,173},{51,192},{49,203},{25,203},{0,203}}},
            {{121,159}, 34, 2.8f, {{0,100},{19,104},{32,114},{41,128},{44,142},{43,150},{41,157},{43,173},{43,190},{40,207},{21,207},{0,207}}},
            {{119,149}, 38, 2.4f, {{0,81},{22,86},{37,96},{47,110},{52,124},{48,133},{52,146},{55,163},{55,181},{48,208},{26,208},{0,208}}},
            {{123,182}, 27, 2.6f, {{0,134},{14,137},{25,146},{32,155},{34,163},{34,179},{35,189},{34,201},{30,206},{30,215},{16,215},{0,215}}}
        };
        return Forms[Id == 610 ? 0 : Id == 620 ? 1 : Id == 630 ? 2 : Id == 641 ? 3 : 4];
    }

    // Draw the plate once. The border has fixed UVs. The original coloured spiral rotates as a
    // disc in the centre, extending to the arch with a ring of triangles clipped to the jambs.
    static void Plate(FSurface& Layer, const FAtlasRect& Art, FVector Base, FVector Across, FVector Height,
                      FLinearColor Top, FLinearColor Bottom, bool Mirror, int32 Id, float Time, bool Reduced)
    {
        const auto& Form = Opening(Id);
        const FVector2D Hub = Form.Core;
        const FVector Normal = Height.Cross(Across).GetSafeNormal();
        auto Point = [&](FVector2D Pos, FVector2D Sample)
        {
            const FVector2D UV = (Art.Pixel + FVector2D(.5,.5) + (Art.Size - FVector2D(1,1))*(Sample/256.))*Art.Texel;
            const FVector P = Base + Across*((Mirror ? -1 : 1)*(Pos.X/256.-.5)) + Height*(1.-Pos.Y/256.);
            return Layer.Add(P, FMath::Lerp(Top, Bottom, float(Pos.Y/256.)), UV, Normal);
        };
        auto Tri = [&](int32 A, int32 B, int32 C)
        {
            if (Mirror) Layer.Face(A,B,C);
            else Layer.Face(A,C,B);
        };
        constexpr int32 Half = 11, Steps = 2*Half;
        FVector2D Rim[Steps+1], Border[Steps+1];
        for (int32 I = 0; I <= Steps; ++I)
        {
            const int32 K = I <= Half ? I : Steps - I;
            const int32 Sign = I <= Half ? 1 : -1;
            Rim[I] = {127 + Sign*Form.Edge[K].X, Form.Edge[K].Y};
            Border[I] = {128. + Sign*64.*FMath::Min3(K, 2, Half-K),
                         256.*FMath::Clamp((K-2)/7., 0., 1.)};
        }
        // Sample the same relative depth along the incoming ray, without ever reading masonry.
        auto EdgeOnRay = [&](FVector2D Dir)
        {
            for (int32 J=0; J<Steps; ++J)
            {
                const FVector2D V = Rim[J]-Hub, W = Rim[J+1]-Hub;
                const double A = V^Dir, B = Dir^W;
                if (A >= 0 && B >= 0 && A+B > UE_SMALL_NUMBER)
                    return FMath::Lerp(Rim[J], Rim[J+1], A/(A+B));
            }
            return Hub + Dir*Form.Radius;
        };
        float S,C;
        FMath::SinCos(&S, &C, -2*PI*FMath::Frac(Time/Form.Period));
        const int32 Center = Point(Hub, Hub), Sub = Reduced ? 2 : 4;
        int32 LastIn = 0, LastOut = 0;
        for (int32 I=0; I<Steps; ++I)
        {
            const int32 A = Point(Rim[I], Rim[I]), B = Point(Border[I], Border[I]);
            const int32 D = Point(Rim[I+1], Rim[I+1]), E = Point(Border[I+1], Border[I+1]);
            Tri(A,B,E);
            Tri(A,E,D);
            for (int32 K=I ? 1 : 0; K<=Sub; ++K)
            {
                const FVector2D P = FMath::Lerp(Rim[I], Rim[I+1], double(K)/Sub);
                const FVector2D Dir = (P-Hub).GetSafeNormal();
                const FVector2D Rotated(Dir.X*C-Dir.Y*S, Dir.X*S+Dir.Y*C);
                const int32 In = Point(Hub+Dir*Form.Radius, Hub+Rotated*Form.Radius);
                const int32 Out = Point(P, EdgeOnRay(Rotated));
                if (I || K)
                {
                    Tri(Center, LastIn, In);
                    Tri(LastIn, LastOut, Out);
                    Tri(LastIn, Out, In);
                }
                LastIn = In;
                LastOut = Out;
            }
        }
    }

    void Gate(FVector Head, int32 Id, float Time, float Alpha, float Remaining, float Flash) const
    {
        const bool Dimension = Id == 641, Beacon = Id == 642;
        // Centre and clear aperture taken from each plate. The stone, crown and steps stay still.
        const auto& Form = Opening(Id);
        const float Radius = Form.Radius;
        const FVector Center = Head + X*(Form.Core.X-128) - Y*Form.Core.Y;
        const float Phase = Time*(2*PI/Form.Period);
        const float Pulse = .5f + .5f*FMath::Sin(Time*4);
        const bool Cooling = Remaining > 0;
        const FLinearColor Ice(.24f, 1, .85f), Violet(.9f, .37f, 1), Gold(1, .58f, .09f);
        const auto Mana = Dimension ? Violet : Ice;
        const auto Gem = Beacon ? Gold : Mana;
        const float Bright = Alpha*(Cooling ? .28f : .76f+.2f*Pulse);
        const float R = Radius*(.89f+.04f*Pulse);
        Glow.Disc(Center, X*R, Y*R, Mana.CopyWithNewOpacity(Bright*(.10f+Flash)), FLinearColor::Transparent);
        for (int32 I : {0,1})
        {
            const float A = -Phase+I*PI;
            const FVector Tip = Center+(X*FMath::Cos(A)+Y*FMath::Sin(A))*R;
            Spark(Tip, (I ? 4.f : 6.f) + Flash*6, FLinearColor(1,1,1,Bright));
        }
        if (Cooling)
        {
            Ink.Disc(Center, X*Radius, Y*Radius, FLinearColor(.012f,.016f,.08f,.93f*Alpha),
                     FLinearColor(.03f,.02f,.11f,.54f*Alpha), 24);
            Arc(Glow, Center, R, R, 5, PI*.5f, -2*PI*(1-Remaining), Gold.CopyWithNewOpacity(Alpha));
        }
        const FVector Jewel = Head - Y*(Beacon ? 50 : Dimension ? 46 : 40);
        Spark(Jewel + (X-Y)*(5*FMath::Sin(Phase)), 8+Pulse*12, Gem.CopyWithNewOpacity(Bright));
        if (Beacon)
        {
            Arc(Glow, Jewel, 48, 14, 4, Phase, 4.3f, Gold.CopyWithNewOpacity(Bright));
            Spark(Jewel+X*(48*FMath::Cos(Phase))+Y*(14*FMath::Sin(Phase)), 10, Gold.CopyWithNewOpacity(Bright));
        }
        if (Dimension)
            for (int Sign : {-1,1})
                Spark(Head+X*(Sign*(82+16*Pulse))-Y*(77-35*Pulse), 6+Pulse*8, Gold.CopyWithNewOpacity(Bright));
        const int32 Motes = Reduced ? 3 : Id == 610 ? 4 : Id == 620 ? 6 : 9;
        for (int32 I=0; I<Motes; ++I)
        {
            const float T = FMath::Frac(Time*.58f+I*.618f);
            const auto P = Center+X*((I%2 ? 1 : -1)*(Radius+21+9*FMath::Sin(Phase+I)))+Y*(158*T-32);
            Spark(P, 3.f+I%3*2, Gem.CopyWithNewOpacity(Bright*FMath::Sin(PI*T)));
        }
        if (Flash > 0)
        {
            const float Size = Radius*(1.9f-Flash);
            Arc(Glow, Center, Size, Size, 8, 0, 2*PI, Gem.CopyWithNewOpacity(Alpha*Flash));
            Spark(Center, Radius*.82f, FLinearColor(1,1,1,Alpha*Flash));
        }
    }

    // Two rings and a fountain of streaks for arrivals. The source runs in reverse for a tower move.
    void Exit(FVector Foot, int32 Age, int32 Id, bool MovingTower, bool Departing) const
    {
        const float T = Age/(MovingTower ? 950.f : 730.f);
        if (T < 0 || T >= 1) return;
        const float A = FMath::SmoothStep(0.f,.09f,T)*(1-FMath::SmoothStep(.4f,1.f,T));
        const float K = Departing ? 1-T : T;
        const float R = (MovingTower ? 49.f : 30.f)*(.3f+.7f*FMath::Sqrt(K));
        const float H = MovingTower ? 110.f : 68.f;
        const FLinearColor Tint = MovingTower ? FLinearColor(1,.53f,.065f) :
            Id==641 ? FLinearColor(.75f,.28f,1) : FLinearColor(.05f,.92f,1);
        Glow.Disc(Foot, X*R*1.3, Y*R*.62, Tint.CopyWithNewOpacity(.62f*A), FLinearColor::Transparent);
        Arc(Glow, Foot, R, R*.42f, 3.2f, 0, 2*PI, Tint.CopyWithNewOpacity(A));
        const auto Crest = Foot+Y*(K*H);
        Arc(Glow, Crest, R*.92f, R*.34f, 2, 6*K, 5.f, Tint.CopyWithNewOpacity(.78f*A));
        const int32 Count = Reduced ? 6 : 12;
        for (int32 I=0; I<Count; ++I)
        {
            const float Angle = 2*PI*I/Count + K*1.4f;
            const FVector P = Foot + (X*FMath::Cos(Angle)+Y*(.42f*FMath::Sin(Angle)))*R;
            const FVector Top = P + Y*(H*(.4f+.6f*K)*(.64f+.18f*(I%3)));
            Glow.Quad(Top-X, Top+X, P+X*2, P-X*2, FLinearColor::Transparent, Tint.CopyWithNewOpacity(.78f*A));
            Spark(Top, 3+I%4, Tint.CopyWithNewOpacity(A));
        }
        Spark(Foot+Y*(K*H*.62f), (1-T)*R, FLinearColor(.94f,1,1,A));
    }
};
}
