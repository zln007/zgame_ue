#include "ZSunkenPass.h"
#include "ZBoardSurface.h"

namespace ZGame::SunkenPass
{
namespace
{
const FVector X = FVector::ForwardVector, Y = FVector::RightVector, Z = FVector::UpVector;
constexpr double WheelY = -794., MarkerY = -164.;

FLinearColor Pigment(uint32 RGB)
{
    return FLinearColor::FromSRGBColor(FColor(RGB >> 16, (RGB >> 8) & 255, RGB & 255));
}

void Triangle(FSurface& S, FVector A, FVector B, FVector C, FLinearColor Ink)
{
    const int32 I = S.Add(A, Ink);
    S.Add(B, Ink);
    S.Add(C, Ink);
    S.Face(I, I+1, I+2);
}

void Contact(FSurface& S, FVector Foot, double Radius)
{
    const auto Umber = Pigment(0x62382c);
    S.Disc(Foot + Z*.55 + Y*(Radius*.16), Y*Radius, X*(Radius*.4),
           Umber.CopyWithNewOpacity(.69f), Umber.CopyWithNewOpacity(0), 10);
}

// Low chipped sandstone, with sun on the left shoulder and a cooler broken face.
void Shard(FSurface& S, FVector P, double R, double H)
{
    const auto A = P-Y*R, B = P-X*(R*.46)+Y*(R*.32), C = P+Y*R;
    const auto D = A+Y*(R*.34)+Z*H, E = B+Z*(H*.75), F = C-Y*(R*.2)+Z*(H*.61);
    S.Quad(D,E,B,A,Pigment(0xd69756),Pigment(0x905335));
    S.Quad(E,F,C,B,Pigment(0x965a44),Pigment(0x613c35));
    S.Quad(D, P+X*(R*.36)+Z*(H*1.06), F,E,Pigment(0xffdc91),Pigment(0xe6ab63));
}

// Each leaf has a folded centre ridge. Keep the base in shadow behind the stones.
void Tuft(FSurface& S, FVector P, double H, bool Succulent)
{
    const auto Light = Pigment(Succulent ? 0x9bb678 : 0xffda81);
    const auto Dark = Pigment(Succulent ? 0x33605a : 0xab692e);
    const auto Rim = Pigment(Succulent ? 0x353e36 : 0x794628);
    for (int32 K = 0; K < 9; ++K)
    {
        const double T = ((K*5)%9 - 4) * .25;
        const double Length = H * (1. - T*T*.54) * (1. - .095*(K%3));
        const double W = H * (Succulent ? .128 : .048);
        const auto Root = P + Y*(T*H*.26) - X*(K*.55);
        const auto Tip = Root + Y*((.13 + T*.64)*H) + Z*Length;
        const auto Fold = Root + (Tip-Root)*.43 + Z*(FMath::Abs(T)*H*.12);
        const auto Ridge = Fold - X*.4;
        const auto L = Fold-Y*W, R = Fold+Y*W;
        S.Quad(Tip+Z, R+Y*.85, Root, L-Y*.85, Rim, Rim);
        const auto End = Tip-X*.36, Base = Root-X*.36;
        S.Quad(End,Ridge,Base,L-X*.36,Light,Dark);
        S.Quad(End,R-X*.36,Base,Ridge,Dark,Rim);
    }
}

void Cartwheel(FSurface& S, FVector Foot)
{
    // Partially buried, tilted axle with a missing section of rim.
    const auto Hub = Foot+Z*10.;
    const auto Axis = Y*.96 + X*.25;
    const auto Iron = Pigment(0x573a31), Wood = Pigment(0xae6232), Edge = Pigment(0xf4b864);
    for (int32 K=0; K<24; ++K)
    {
        const double A = (K+.3)*UE_TWO_PI/24., B = (K+1.3)*UE_TWO_PI/24.;
        const auto U = Axis*FMath::Cos(A)+Z*FMath::Sin(A);
        const auto V = Axis*FMath::Cos(B)+Z*FMath::Sin(B);
        if (K%3 == 0)
        {
            const auto Side = (Axis*FMath::Sin(A)-Z*FMath::Cos(A))*1.55;
            S.Quad(Hub+U*21-Side,Hub+U*21+Side,Hub+Side,Hub-Side,Wood,Iron);
        }
        if (K==4 || K==5)
            continue;
        S.Quad(Hub+U*25,Hub+V*25,Hub+V*25+X*4,Hub+U*25+X*4,Edge,Wood);
        S.Quad(Hub+U*25-X,Hub+V*25-X,Hub+V*19-X,Hub+U*19-X,Iron,Iron);
        S.Quad(Hub+U*23-X*2,Hub+V*23-X*2,Hub+V*20-X*2,Hub+U*20-X*2,Edge,Wood);
    }
    S.Disc(Hub-X*3,Axis*6,Z*6,Wood,Iron,10);
    S.Disc(Hub-X*4,Axis*3,Z*3,Edge,Pigment(0xb48449),8);
}

FVector MarkerFoot(double Rear)
{
    return FVector(Rear+28, MarkerY, FloorZ);
}

void Waystone(FSurface& S, FVector P)
{
    const auto L=P-Y*14, R=P+Y*14, A=L+Z*52+Y*4, B=R+Z*45-Y*2;
    const auto Depth = X*14+Y*7;
    const auto Light=Pigment(0xffdb97), Sand=Pigment(0xd9985b), Shade=Pigment(0x774638);
    S.Quad(A,B,R,L,Sand,Pigment(0xa56641));
    S.Quad(B,B+Depth,R+Depth,R,Shade,Pigment(0x513533));
    S.Quad(A,A+Depth,B+Depth,B,Light,Light);
    S.Quad(A-X*.4,A+Y*2-X*.4,L+Y*2-X*.4,L-X*.4,Light,Sand);
    S.Quad(A-X*.6,B-X*.6,B-Z*2-X*.6,A-Z*2-X*.6,Light,Sand);
    // Chipped edge, scored base and a narrow recess beneath the wrap.
    Triangle(S,A-X*.8,A+Y*6-Z*1.8-X*.8,A+Y*3-Z*6-X*.8,Shade);
    S.Quad(P+Z*8-Y*13-X,P+Z*8+Y*13-X,P+Z*5+Y*13-X,P+Z*5-Y*13-X,Shade,Sand);
    S.Quad(P+Z*34-Y*11-X,P+Z*34+Y*12-X,P+Z*30+Y*12-X,P+Z*32-Y*11-X,Shade,Sand);
    const auto C=P+Z*20-X;
    S.Quad(C+Z*12,C+Y*10,C-Z*12,C-Y*10,Shade,Shade);
    const auto Gem=C-X;
    S.Quad(Gem+Z*10,Gem+Y*8,Gem-Z*10,Gem-Y*8,Pigment(0x58bbaf),Pigment(0x226375));
    S.Quad(Gem+Z*5-X,Gem+Y*3-X,Gem-Z*5-X,Gem-Y*3-X,Light,Sand);
    const auto Wrap=P+Z*37-X*2;
    S.Quad(Wrap-Y*12,Wrap+Y*13+Z*2,Wrap+Y*13-Z*5,Wrap-Y*12-Z*3,
           Pigment(0xdb5732),Pigment(0x872c27));
}
}

void BuildVerge(FSurface& Decor, FSurface& Shadows, double Rear)
{
    const FVector Wheel(Rear+20, WheelY, FloorZ);
    Cartwheel(Decor, Wheel);
    Contact(Shadows, Wheel, 36);
    Waystone(Decor, MarkerFoot(Rear));
    Contact(Shadows, MarkerFoot(Rear), 31);
    // Positions run along the map in world units, outside the last pickable row.
    struct FPatch { double Lateral, Depth, Height; bool Green; };
    constexpr FPatch Patches[] = {
        {-1092,19,18,false}, {-921,19,24,true}, {-830,17,16,false}, {-764,19,27,true},
        {-710,32,13,false}, {-491,47,18,false}, {-254,32,13,false}, {-197,20,29,true},
        {-136,17,17,false}, {-77,36,14,false}, {185,31,15,false}, {369,36,24,true},
        {413,19,13,false}, {699,42,16,false}, {805,18,24,true}, {954,31,17,false},
        {1105,16,18,true}, {1238,24,20,false}
    };
    FRandomStream Layout(103);
    for (const auto& Patch : Patches)
    {
        const FVector P(Rear+Patch.Depth,Patch.Lateral,FloorZ);
        Contact(Shadows, P, Patch.Height*1.28);
        Tuft(Decor, P, Patch.Height, Patch.Green);
        const int32 Count = Patch.Green ? 5 : 3;
        for (int32 I=0; I<Count; ++I)
        {
            const double Side = Patch.Lateral < 0 ? -1. : 1.;
            const double Offset = (I%2 ? Side : -Side) * (I*7 + Layout.FRandRange(1,6));
            const auto Chip = P + Y*Offset - X*Layout.FRandRange(4,9);
            const double R = I==1 && Patch.Green ? .50*Patch.Height : Layout.FRandRange(2,6);
            Shard(Decor, Chip, R, R*Layout.FRandRange(.55f,1.12f));
        }
    }
}

void DrawWind(FSurface& Wind, double Rear, float BattleSeconds, bool Mobile)
{
    const double T = BattleSeconds;
    // Fixed knot and two flexible ends. The breeze moves right, like the clouds.
    const auto Knot = MarkerFoot(Rear) + Z*36 + Y*12 - X*3;
    for (int32 Tail=0; Tail<2; ++Tail)
    {
        auto Last = Knot - Z*(Tail*3.);
        double LastWidth = 3.;
        for (int32 I=1; I<=9; ++I)
        {
            const double U=I/9., Wave=FMath::Sin(8*U-5*T+Tail*.6);
            const double W=U*(44.-Tail*13.+FMath::Sin(T*3.)*2.);
            const auto A=Knot+Y*W+Z*(U*(3.8*Wave+2.*FMath::Sin(T*2.-U)-8.-Tail*8.)-Tail*3.);
            const double Width=(1.-U)*3.5;
            const auto Red=Pigment(Tail ? 0xa53624 : 0xdc5033);
            const auto Lit = (Red*float(.86+.14*Wave)).CopyWithNewOpacity(1);
            if (I==9)
                Triangle(Wind,Last+Z*LastWidth,A,Last-Z*LastWidth,Lit);
            else
                Wind.Quad(Last+Z*LastWidth,A+Z*Width,A-Z*Width,Last-Z*LastWidth,Lit,Pigment(0x862c23));
            Last=A;
            LastWidth=Width;
        }
    }

    // Seeded, phase-offset gusts stay in the scenery strip. No per-grain actors,
    // world clock or gameplay random numbers. Fading both ends hides the reset.
    constexpr double Sources[] = {WheelY-84, MarkerY-102, 277, 754};
    const auto Sand=Pigment(0xffdc91), Ochre=Pigment(0x9f5930), Sunlit=Pigment(0xffedaf);
    for (int32 I=0; I<int32(UE_ARRAY_COUNT(Sources)); ++I)
    {
        const double Cycle=T*(.28+.019*I)+I*.37;
        for (int32 K=0; K<(Mobile ? 2 : 3); ++K)
        {
            const double Age=FMath::Frac(Cycle+K*.31);
            const double Lift=FMath::Sin(UE_DOUBLE_PI*Age);
            const FVector P(Rear+11+K*7, Sources[I]-68+Age*308, FloorZ+5+Lift*(8+K*4));
            for (int32 J=0; J<3; ++J)
            {
                const auto Q=P-Y*(J*27.)+Z*(Lift*FMath::Sin(T*3.-J)*3.);
                Wind.Disc(Q,Y*(51.-J*8.),Z*(7.+J*2.),Sand.CopyWithNewOpacity(.46f*Lift),
                          Sand.CopyWithNewOpacity(0),8);
            }
            // A narrow windward edge breaks into grains as each gust lifts off.
            const auto Start=P-X*2-Y*38;
            const auto Crest=P-X*2+Z*(3.*FMath::Sin(T*4.+I+K));
            const auto Tip=P-X*2+Y*29+Z*(2.+K);
            const auto Peak=Sunlit.CopyWithNewOpacity(.76f*Lift);
            const auto Thin=Sunlit.CopyWithNewOpacity(0);
            const auto Edge=Z*(1.5*Lift);
            Wind.Quad(Start+Z*.1,Start,Crest-Edge,Crest,Thin,Peak);
            Wind.Quad(Crest,Crest-Edge,Tip,Tip+Z*.1,Peak,Thin);
        }
        for (int32 J=0; J<(Mobile ? 12 : 24); ++J)
        {
            const double Seed=FMath::Frac(.618034*J+.313*I);
            const double Age=FMath::Frac(T*(.42+.38*Seed)+.371*J+I*.239);
            const double Lift=4*Age*(1-Age);
            const double H=12+38*FMath::Frac(J*.382+I*.175);
            const double Travel=138+Seed*90;
            const FVector P(Rear+13+J%6*6,Sources[I]+Travel*Age+Seed*92-64,FloorZ+4+H*Lift);
            const double Size=1.+Seed*1.25;
            const auto Color=(J%3 ? Sunlit : Ochre).CopyWithNewOpacity(float(Lift*.96));
            const FVector Axis=Y*(Size*1.70)+Z*((1.-2.*Age)*Size*.7);
            Triangle(Wind,P+Axis,P-Axis-Z*Size,P-Axis+Z*Size,Color);
        }
    }
}
}
