#include "ZTowerVisual.h"

namespace ZGame
{
void FTowerPaint::Roots(FVector Foot, int32 Serial, int32 AgeMs, int32 RemainingMs) const
{
    if (AgeMs < 0 || RemainingMs <= 0) return;

    // Follow the actual debuff clock, including short durations and extensions by another tower.
    const float Span = float(AgeMs + RemainingMs);
    const float Rise = FMath::Min(1.f, AgeMs / FMath::Min(370.f, Span * .42f));
    const float Hold = FMath::SmoothStep(0.f, FMath::Min(230.f, Span * .32f), float(RemainingMs));
    const float Phase = (Serial % 97) * 2.4f;
    const float Tension = 1.f - .08f * FMath::SmoothStep(.55f, 1.f, Rise) * Hold
                              + .016f * FMath::Sin(AgeMs * .007f + Phase);
    const float Sprout = FMath::SmoothStep(.02f, .46f, Rise) * Hold;
    const float Burst = FMath::Square(1.f - Rise) * Hold;
    const FVector RootRight = X * ((Serial & 1) ? 1.f : -1.f);
    using Color = FLinearColor;
    const Color Outline(.018f, .007f, .004f), Umber(.079f, .024f, .009f), Bark(.28f, .096f, .027f);
    const Color Amber(.62f, .255f, .063f), Moss(.031f, .17f, .009f), Bud(.46f, .84f, .050f);

    Ink.Disc(Foot, X * (36 * Sprout), Y * (8 * Sprout), Outline.CopyWithNewOpacity(.92f), Color::Transparent, 14);
    Glow.Disc(Foot + Y * 3, X * 36, Y * 18, Bud.CopyWithNewOpacity(.07f * Sprout + .33f * Burst),
              Color::Transparent, 14);

    // Knots are (horizontal offset, height, bark radius) in the unit's own frame.
    // Grow along the curve, taper the moving tip and draw a continuous ridged cross-section.
    auto Root = [&](TConstArrayView<FVector3f> Knots, float Growth)
    {
        if (Growth <= 0.f) return;
        const int32 Last = Knots.Num() - 1;
        const int32 Steps = Last * (Mobile ? 1 : 2);
        const float Length = Growth * Last;
        for (int32 I = 0; I <= Steps; ++I)
        {
            const float U = Length * I / Steps;
            const int32 K = FMath::Min(Last - 1, int32(U));
            const float T = U - K;
            const auto& A = Knots[K];
            const auto& B = Knots[K + 1];
            const auto M = (B - Knots[FMath::Max(K - 1, 0)]) * .5f;
            const auto N = (Knots[FMath::Min(K + 2, Last)] - A) * .5f;
            const auto C = (B - A)*3.f - M*2.f - N;
            const auto D = (A - B)*2.f + M + N;
            const auto P = A + (M + (C + D*T)*T)*T;
            const auto Tangent = M + (C*2.f + D*(3.f*T))*T;
            const FVector2f Normal = FVector2f(-Tangent.Y, Tangent.X).GetSafeNormal();
            const float Climb = FMath::SmoothStep(0.f, 16.f, P.Y);
            const float Width = FMath::Max(0.f, P.Z) * FMath::Min(1.f, Growth * 4) * FMath::Min(1.f, (Length - U)*1.45f);
            const FVector At = Foot + RootRight * (P.X * FMath::Lerp(1.f, Tension, Climb)) + Y * P.Y;
            const FVector Cross = (RootRight*Normal.X + Y*Normal.Y) * Width;
            // Bark has a broken ridge and a dark furrow. The grain stays on the wood as it coils.
            const float Grain = .19f * FMath::Sin(3.f*U + Phase);
            const float Light = .62f + .35f * FMath::Sin(U * 4.f);
            const int32 V = Ink.Add(At - Cross, Outline);
            Ink.Add(At - Cross*.76, Outline);
            Ink.Add(At - Cross*(.44f-Grain), Bark);
            Ink.Add(At + Cross*Grain, Umber);
            Ink.Add(At + Cross*(.38f+Grain), FMath::Lerp(Bark, Amber, Light));
            Ink.Add(At + Cross*.68, Bark);
            Ink.Add(At + Cross*.82, Outline);
            Ink.Add(At + Cross, Outline);
            if (!I) continue;
            for (int32 J = V; J < V + 7; ++J)
            {
                Ink.Face(J-8, J, J+1);
                Ink.Face(J-8, J+1, J-7);
            }
        }
    };

    // Woody spurs rise outside the boots, then the two main roots cross in front.
    static const FVector3f ForkL[] = {{-12,-2,0}, {-17,2,3}, {-25,7,4}, {-29,13,3}, {-27,22,2}, {-33,30,0}};
    static const FVector3f ForkR[] = {{13,-2,0}, {18,3,4}, {26,8,4}, {25,16,3}, {29,20,2}, {27,27,0}};
    static const FVector3f Left[] = {{-33,-1,0}, {-25,1,3}, {-19,6,5}, {-9,6,3}, {3,10,4},
                                     {16,13,4}, {21,21,3}, {17,28,2}, {18,35,0}};
    static const FVector3f RightRoot[] = {{31,-2,0}, {22,2,4}, {16,7,5}, {5,8,3}, {-5,13,4},
                                          {-15,16,4}, {-21,22,3}, {-18,27,2}, {-12,30,0}};
    static const FVector3f Tendril[] = {{-16,-4,0}, {-10,0,2}, {-3,2,3}, {3,1,2}, {11,5,2}, {14,12,0}};
    static const FVector3f SpurL[] = {{-27,10,0}, {-31,15,2}, {-36,17,1}, {-38,21,0}};
    static const FVector3f SpurR[] = {{18,18,0}, {21,23,2}, {24,28,1}, {23,34,0}};
    const auto Grow = [&](float Delay, float End)
    {
        return FMath::SmoothStep(Delay, End, Rise) * Hold;
    };
    Root(ForkL, Grow(0, .74f));
    Root(ForkR, Grow(.10f, .85f));
    Root(SpurL, Grow(.42f, .75f) * FMath::SmoothStep(.55f, .85f, Hold));
    Root(SpurR, Grow(.66f, .98f) * FMath::SmoothStep(.72f, .98f, Hold));
    Root(Left, Grow(.02f, .88f));
    Root(RightRoot, Grow(.14f, 1.f));
    Root(Tendril, Grow(.24f, .93f));

    // Two-tone leaf blades on the outer forks, with a restrained glint as the roots tighten.
    const float Unfurl = Grow(.68f, 1.f) * FMath::SmoothStep(.8f, 1.f, Hold);
    if (Unfurl > 0)
    {
        for (int32 Sign : {-1, 1})
        {
            const FVector Side = RootRight * Sign;
            const FVector Joint = Foot + Side * (27 * Tension) + Y * (Sign < 0 ? 20 : 18);
            const float Bend = FMath::Sin(AgeMs*.009f + Phase + Sign);
            auto Leaf = [&](float DX, float DY)
            {
                const FVector Axis = (Side * DX + Y * DY) * Unfurl;
                const FVector Edge = (Y * DX - Side * DY) * (.29f * Unfurl);
                const FVector Mid = Joint + Axis*.49;
                Ink.Quad(Joint, Mid + Edge, Joint + Axis, Mid - Edge, Outline, Outline);
                Ink.Quad(Joint + Axis*.08, Mid + Edge*.74, Joint + Axis*.88, Mid - Edge*.74, Moss, Bud);
            };
            Leaf(11.f, 5.f + Bend);
            Leaf(2.f + Bend, 10.f);
            Leaf(8.f, -3.f + Bend);
        }
    }

    // Break a few clods loose on impact. Short-lived sap motes drift up between the roots.
    for (int32 I = 0; I < (Mobile ? 5 : 9); ++I)
    {
        const float Seed = FMath::Frac((I + 1) * .618034f + (Serial % 31) * .093f);
        const FVector Side = RootRight * (I % 2 ? 1.f : -1.f);
        const FVector Dirt = Foot + Side * (14 + Seed*18) - Y * (Seed*3);
        const float R = (1.5f + Seed*1.6f) * Sprout;
        Ink.Quad(Dirt-X*(R*1.6), Dirt+Y*R, Dirt+X*R, Dirt-Y*(R*.5), Umber, Outline);
        const float T = FMath::Min(1.f, AgeMs / (280.f + 230.f * Seed));
        if (T < 1.f)
        {
            const FVector At = Foot + Side * (14 + T * (9 + 18*Seed)) + Y * (T*(1-T)*(38+50*Seed));
            const float S = (1.3f + Seed) * (1-T) * Hold;
            Ink.Quad(At - X*S, At + Y*(2*S), At + X*(1.6*S), At - Y*S, Bark, Outline);
        }
        const float U = FMath::Frac(AgeMs * (.0012f + .0008f*Seed) + Seed);
        const FVector At = Foot + Side * (21 + Seed*10 + 3*FMath::Sin(Phase + U*5)) + Y * (U*36);
        const float Light = FMath::Sin(PI * U) * (.42f * Sprout + .55f * Burst);
        Glow.Disc(At, X * 5, Y * 5, Bud.CopyWithNewOpacity(Light), Color::Transparent, 7);
        Glow.Disc(At, X * 1.2, Y * 1.8, Color::White.CopyWithNewOpacity(Light), Bud.CopyWithNewOpacity(0), 6);
    }
}
}
