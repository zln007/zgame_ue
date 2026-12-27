#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Water is drawn in projected hull widths (impact radii for the burst).
// A negative horizontal axis mirrors the wake without reversing the flow of time.
struct FShipWater
{
    using C = FLinearColor;
    FSurface& Ink;
    FSurface& Light;
    FVector Origin, X, Y;
    bool Mobile;
    float Alpha = 1.f;

    FVector At(float S, float H) const { return Origin + X*S + Y*H; }
    static float Pulse(float T) { return FMath::Max(0.f, 4*T*(1-T)); }
    static float Seed(int32 I) { return FMath::Frac(17.17f * FMath::Sin(I * 78.233f + 1.117f)) * .5f + .5f; }

    // A bright, broken foam rim follows the ballistic edge of the wave.
    void Breaker(float S, float H, float Run, float Lift, float Phase, float A) const
    {
        const int32 Steps = Mobile ? 9 : 16;
        const float Op = Alpha*A;
        const float Tip = .76f+.105f*FMath::Sin(Phase*.56f);
        auto Curve = [&](float T)
        {
            const float U = T/Tip;
            const float Curl = T*(.52f+.48f*T);
            const float Fray = .047f*FMath::Sin(Phase+21*T) + .041f*FMath::Sin(Phase*.7f+12*T);
            return At(S+Run*Curl, H+Lift*(U*(2-U)+Fray*T));
        };
        FVector Last, Band, Inside;
        for (int32 J=0; J<=Steps; ++J)
        {
            const float T = float(J)/Steps, Thickness = 1-T*T;
            const float LipAlpha = Op*FMath::SmoothStep(0.f,.24f,T);
            const float Ruffle = 1.f+.45f*FMath::Sin(Phase+T*24)+.22f*FMath::Cos(T*41-Phase);
            const FVector Lip = Curve(T);
            const FVector Rim = Lip + (X*(Run*.062f)-Y*(Lift*.105f))*Ruffle*(.65f+.35f*T)*Thickness;
            const FVector Wall = Lip + X*(Run*.32f*Thickness) - Y*(Lift*(.06f+T*.61f)*Thickness);
            if (J)
            {
                Ink.Quad(Band,Rim,Wall,Inside,C(.105f,.66f,.7f,.91f*LipAlpha),C(.003f,.17f,.29f,.07f*LipAlpha));
                Ink.Quad(Last,Lip,Rim,Band,C(.86f,1,1,LipAlpha),C(.39f,.91f,.94f,.72f*LipAlpha));
            }
            Last=Lip; Band=Rim; Inside=Wall;
        }
        for (int32 J=0; J<(Mobile ? 10 : 21); ++J)
        {
            const float T = FMath::Frac(Phase*.087f + J*.618034f + 8.f);
            const float R = Lift*(.028f+.066f*Seed(J+41))*Pulse(T);
            const FVector P = Curve(T) + Y*(R*(Seed(J+96)*2.4f-.9f));
            Ink.Disc(P, X*(1.25f*R), Y*(.93f*R), C(1,1,1,Op),C(.74f,.97f,1,.52f*Op),7);
            if (!Mobile && J%2)
                Ink.Disc(P+Y*(2*R)+X*(.017f*Run),X*(.38f*R),Y*(.45f*R),C(1,1,1,Op),C(.6f,.9f,1,.33f*Op),6);
        }
    }

    // Taper a droplet along its velocity. Gravity turns the spray back down.
    void Spray(float S, float H, float DX, float Lift, float T, float Size, float A) const
    {
        const float U = Pulse(T);
        if (U<=0) return;
        const FVector P = At(S+DX*T,H+Lift*U);
        const FVector V = (X*DX + Y*(4*Lift*(1-2*T))).GetSafeNormal();
        const FVector Axis = V * (Size*X.Size()*U);
        const FVector Edge = Axis.Cross((X.Cross(Y)).GetSafeNormal());
        const float B = Alpha*A;
        Ink.Disc(P, Axis*(1.25f+2.4f*FMath::Abs(1-2*T)), Edge,
                 C(.97f,1,1,B), C(.48f,.89f,.99f,.48f*B), 6);
    }

    // A thin aerated layer at the point where water folds back on itself.
    void Froth(float S, float H, float W, float Lift, float Time, float A) const
    {
        const float Op = Alpha*A;
        Ink.Disc(At(S,H), X*W, Y*Lift, C(.05f,.60f,.70f,.87f*Op), C::Transparent,14);
        for (int32 I=0; I<(Mobile ? 17 : 39); ++I)
        {
            const float K = Seed(I+19), T = FMath::Frac(Time*(.8f+.39f*K)+.75488f*I+2);
            const float Spread = (2*Seed(I+117)-1)*(.56f+.7f*T);
            const float V = (1-Spread*Spread)*Pulse(T);
            if (V<=0) continue;
            const FVector P = At(S+W*Spread, H+Lift*((K+.65f)*V-.48f));
            const float R = Lift*(.12f+.24f*Seed(I+317))*V;
            Ink.Disc(P, X*R*1.93f, Y*R, C(.96f,1,1,Op),C(.51f,.91f,.94f,.2f*Op),7);
        }
    }

    void Wake(float Clock, float Age, bool Wreck) const
    {
        // The stern trail survives contact. Let it dissipate independently
        // while the bow wave coasts outward and collapses against the hull.
        const float Flow = Age<0 ? 1.f : 1-FMath::SmoothStep(0.f,.63f,Age);
        const float Trail = Wreck ? Flow : 1.f;
        const float Speed = Age<0 ? 1.f : 1-FMath::SmoothStep(.03f,.46f,Age);
        const float Length = .47f*Flow;
        const float Chop = .56f*Trail + .44f*Speed;
        if (Chop<=0) return;
        const float Coast = Age<0 ? Clock : Clock-Age+.26f*(1-FMath::Exp(-Age*3.846f));
        const float Drift = Clock*1.82f + 10.7f*Coast;
        const C Clear = C::Transparent;
        const float A = Alpha*Chop;
        // Overlapping swells give the underside depth without a hard oval perimeter.
        for (int32 I=0; I<9; ++I)
        {
            const float K = I*.125f;
            const float H = -.003f + .009f*FMath::Sin(Drift*.42f+31*K);
            const float D = (.044f+.043f*Speed)*(.68f+.32f*FMath::Sin(PI*K));
            Ink.Disc(At(-.414f-Length*.82f+(.82f+Length*.82f)*K,H), X*(.17f+.06f*Flow), Y*D,
                     C(.004f,.043f,.084f,A*.86f),Clear,12);
        }
        // Different wavelengths, speeds and phases keep the ridges from moving in lockstep.
        const bool Rest = Speed<=0 && Flow<=0;
        const int32 Layers = Mobile || Rest ? 2 : 3;
        const int32 Segments = Rest ? (Mobile ? 28 : 48) : (Mobile ? 42 : 92);
        for (int32 Row=0; Row<Layers; ++Row)
        {
            const float Z = float(Row)/(Layers-1);
            FVector LastLip,LastMid,LastLow;
            for (int32 J=0; J<=Segments; ++J)
            {
                const float T = float(J)/Segments;
                const float S = -.51f-Length+T*(1.01f+Length)-Z*.052f;
                const float F = S*(19+8*Z)+Drift*(1-.27f*Z)+Row*4.4f;
                const float B = FMath::Sin(F*.61f+Row)+.52f*FMath::Sin(F*1.53f)+.15f*FMath::Sin(F*3.3f);
                const float Crest = FMath::Square(.5f+.5f*FMath::Cos(F+.63f*B));
                const float Bow = FMath::Exp(-FMath::Square((S-.376f+Z*.06f)*12.f));
                const float Edge = FMath::SmoothStep(0.f,.28f,T)*(1-FMath::SmoothStep(.91f,1.f,T));
                const float H = (.010f+.007f*Chop-(.021f+.026f*T)*Z*Chop + (.008f*B+.015f*Crest)*Chop
                               + Bow*(.005f+.052f*Speed)) * Edge;
                const float W = (.002f+.009f*Crest+.004f*Bow)*Edge*Chop;
                const FVector Lip=At(S,H), Mid=At(S-.005f*Chop,H-W);
                const FVector Low=At(S-.008f,H-(.030f+.019f*Speed+.004f*B)*Edge);
                if (J)
                {
                    const float Depth = A*Edge*(1-.36f*Z);
                    Ink.Quad(LastMid,Mid,Low,LastLow,C(.009f,.22f+.19f*Crest,.32f+.19f*Crest,.87f*Depth),
                             C(.003f,.10f,.18f,.05f*Depth));
                    Ink.Quad(LastLip,Lip,Mid,LastMid,C(.77f,1,1,Depth*(.35f+.65f*Crest)),C(.065f,.55f,.64f,.78f*Depth));
                }
                LastLip=Lip; LastMid=Mid; LastLow=Low;
            }
        }
        if (Speed>.001f)
        {
            const float Bow = .099f+.019f*FMath::Sin(Drift*1.23f);
            Breaker(.385f,.003f,.118f,Bow*Speed,Drift,Speed);
            Breaker(.381f,.015f,-.180f,Bow*.49f*Speed,Drift+3.2f,Speed);
            Froth(.394f,.048f,.071f,.048f,Drift*.24f,Speed);
            Breaker(-.30f,.002f,-.178f,Bow*.52f*Speed,Drift+1.6f,Speed*.84f);
            Light.Disc(At(.39f,.021f),X*.128,Y*.084,C(.025f,.5f,.48f,.31f*A*Speed),Clear,14);
        }
        // Aft streaks are staggered in depth and follow the divergence of the wake.
        const int32 Count = Rest ? (Mobile ? 12 : 24) : (Mobile ? 30 : 72);
        for (int32 I=0; I<Count; ++I)
        {
            const float K = Seed(I+2), L = Seed(I+128);
            const float T = FMath::Frac(Drift*(.066f+.042f*K)+I*.381966f);
            const float S = .44f-T*(.94f+Length);
            const float H = (.023f-L*(.045f+.055f*T*Flow)+.009f*FMath::Sin(19*T+I))*Chop;
            const float D = (.009f+.052f*K)*Pulse(T)*Chop;
            const float V = A*(.64f+.36f*L);
            Ink.Disc(At(S,H),X*D+Y*(.002f*FMath::Cos(13*T)),Y*(.001f+.0025f*L),C(.84f,1,1,V),Clear,7);
            if (I%3==0) Ink.Disc(At(S-D,H+.008f),X*(.42f*D),Y*.0025f,C(.34f,.91f,.97f,V),Clear,6);
            if (Speed<=.001f) continue;
            // White water tumbles along the side in small, non-repeating clusters.
            const float F = .8f*L+.2f*FMath::Sin(Clock*13+I);
            const float R = (.004f+.010f*K)*Pulse(T)*Speed;
            const FVector Foam = At(S, .013f+.012f*FMath::Sin(S*21+Drift)+F*.02f-.009f*T);
            Ink.Disc(Foam,X*(2.3f*R),Y*(.61f*R),C(.94f,1,1,V),C(.23f,.82f,.88f,.19f*V),7);
            if (!Mobile) Ink.Disc(Foam+Y*(1.43f*R)-X*R,X*(.51f*R),Y*(.36f*R),C(.91f,1,1,V),Clear,6);
            const bool Front = I%4!=0;
            const float U = FMath::Frac(Clock*(1.45f+1.72f*K) + I*.718f);
            const float Start = Front ? .358f+.043f*L : -.34f;
            const float Reach = Front && I%3==0 ? .09f+.075f*L : -.09f-.18f*L;
            Spray(Start,.018f,Reach,(Front ? .145f : .085f)*(.34f+.77f*K)*Speed,U,.0015f+.0046f*L,Speed);
        }
    }

    void Impact(float Age) const
    {
        const float Flash = 1-FMath::SmoothStep(.018f,.185f,Age);
        if (Flash>0)
        {
            Light.Disc(Origin,X*.85,Y*.45,C(.33f,.87f,1,Flash),C::Transparent,18);
            Light.Disc(Origin,X*.92,Y*.08,C(.83f,1,1,Flash),C::Transparent,12);
            Ink.Disc(Origin,X*.33,Y*.19,C(.94f,1,1,Flash),C(.18f,.94f,1,0),16);
        }
        // Water piles up against the prow and breaks out to either side.
        // The tallest, nearest lobes crest first and fall as the outer ones spread.
        for (int32 Sign : {-1,1})
        {
            const int32 Count = Mobile ? 2 : 3;
            for (int32 J=0; J<Count; ++J)
            {
                const float P = Seed(17+J*7+Sign*5);
                const float T = (Age-.030f*J-.042f*P)/(.415f+.075f*J+.105f*P);
                const float Envelope = Pulse(T);
                if (Envelope<=0) continue;
                const float Travel = 1-FMath::Square(1-T);
                const float S = Sign*(.04f + Travel*(.20f+J*.12f));
                const float Reach = Sign*(.15f+.56f*Travel+.055f*J+.18f*P);
                const float Rise = Envelope*(1.18f-.50f*T)*(.53f-.134f*J+.21f*P);
                Breaker(S,-.15f+.035f*P,Reach,Rise,T*12+P*8,Envelope);
            }
        }
        const float Crest = Pulse(Age/.69f);
        if (Crest>0)
        {
            const float Width = .24f+.78f*(1-FMath::Square(1-Age/.69f));
            Ink.Disc(At(0,-.13f),X*Width,Y*(.19f*Crest),C(.007f,.3f,.46f,.69f*Crest),C::Transparent,20);
            Froth(0,-.13f,Width,.16f*Crest,Age*3.2f,Crest);
            for (int32 Sign : {-1,1})
                Froth(Sign*.65f*Width,-.092f,.34f*Width,.18f*Crest,4.7f*Age+Sign,Crest);
        }
        // Spray at the falling edges, with a handful of timber chips from the collision.
        for (int32 I=0; I<(Mobile ? 34 : 82); ++I)
        {
            const float K = Seed(I+294), L = Seed(I+97);
            const float T = (Age-.075f*L)/(.375f+.33f*K);
            const float Power = Pulse(T);
            if (Power<=0) continue;
            const float DX = (I%2 ? -1.f : 1.f)*(.15f+L);
            const float Rise = .075f+.60f*K;
            if (I%14)
            {
                Spray(.145f*DX,-.077f,DX,Rise,T,.0035f+.009f*L,1);
                continue;
            }
            const FVector Pos = At(DX*(.12f+.91f*T),Rise*Power-.04f);
            const float A = 11*T+I;
            const FVector End = (X*FMath::Cos(A)+Y*FMath::Sin(A))*(.051f*Power);
            const FVector Edge = (Y*FMath::Cos(A)-X*FMath::Sin(A))*(.014f*Power);
            Ink.Quad(Pos-End+Edge,Pos+End,Pos+End*.65-Edge,Pos-End-Edge,C(.64f,.35f,.12f),C(.085f,.037f,.024f));
        }
    }
};
} // namespace ZGame
