#include "ZAngelVisual.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace ZGame
{
namespace
{
constexpr auto ShieldArt = TEXT("battleunits/angel/effect/holy_shield_source");
constexpr auto LightGround = TEXT("fx/angel_holy_light/ground");
constexpr auto LightAir = TEXT("fx/angel_holy_light/air");
constexpr auto ReviveGround = TEXT("fx/holy_revive/ground");
constexpr auto ReviveAir = TEXT("fx/holy_revive/air");
// The FX atlases encode floor depth at 55% of the horizontal scale (28.6 / 52).
constexpr double GroundSquash = .55;
constexpr double LightOriginY = 104, LightRadius = 52;

// Sockets are on the original untrimmed 76-unit body. The same EffectScale as the
// registered sprite maps guard and tip into world space, including the HD run track.
struct FBladeSockets
{
    struct FSegment { FVector2D Guard, Tip; };
    TMap<FString, TArray<FSegment>> Tracks;
    FBladeSockets()
    {
        FString Json;
        FRow Root;
        if (!FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("B/fx/holy_sword/manifest.json"))) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root))
        {
            UE_LOG(LogTemp, Error, TEXT("Missing holy sword sockets"));
            return;
        }
        for (const auto& Pair : Root->GetObjectField(TEXT("anchors"))->Values)
        {
            auto& Track = Tracks.Add(FString(*Pair.Key));
            const auto& Clip = Pair.Value->AsObject();
            const auto& O = Clip->GetArrayField(TEXT("canvasOrigin"));
            for (const auto& Frame : Clip->GetArrayField(TEXT("frames")))
            {
                auto Read = [&](const TCHAR* Key) -> FVector2D
                {
                    if (Frame->IsNull())
                        return FVector2D::ZeroVector;
                    const auto& V = Frame->AsObject()->GetArrayField(Key);
                    return {V[0]->AsNumber() + O[0]->AsNumber() - 38, 76 - O[1]->AsNumber() - V[1]->AsNumber()};
                };
                Track.Add({Read(TEXT("guard")), Read(TEXT("tip"))});
            }
        }
    }
};

// Both arcs must lie on the same plane. Undo the atlas foreshortening in UVs
// and let the battlefield camera project the circle, including during tilt changes.
void DrawLightRing(FSurface& Layer, const FAtlasRect& Frame, FVector Ground, FVector X)
{
    const FLinearColor Tint(1, 1, 1, .76f);
    const FVector2D Center = (Frame.Pixel + FVector2D(Frame.Size.X * .5, LightOriginY)) * Frame.Texel;
    // The baked halo reaches the rectangular frame edges. Fade only beyond the rune flourishes.
    constexpr int32 Segments = 20;
    constexpr double Inner = LightRadius + 6;
    const double Outer = (Frame.Size.X - 1) * .5;
    const int32 Hub = Layer.Add(Ground, Tint, Center);
    for (int32 I = 0; I < Segments; ++I)
    {
        double S, C;
        FMath::SinCos(&S, &C, 2. * UE_DOUBLE_PI * I / Segments);
        const FVector Axis = X * C - FVector::ForwardVector * S;
        const FVector2D UV = FVector2D(C, S * GroundSquash) * Frame.Texel;
        const int32 K = Layer.Add(Ground + Axis * Inner, Tint, Center + UV * Inner);
        Layer.Add(Ground + Axis * Outer, Tint.CopyWithNewOpacity(0), Center + UV * Outer);
        const int32 Next = I + 1 == Segments ? Hub + 1 : K + 2;
        Layer.Face(Hub, K, Next);
        Layer.Face(K, K + 1, Next + 1);
        Layer.Face(K, Next + 1, Next);
    }
}

// Fold the lower edge onto the actual floor. A vertical quad alone loses the near
// half of the circle below the terrace, especially at the 16.5 degree camera angle.
void DrawAngelLayer(FSurface& Layer, const FAtlasRect& Sheet, FVector Ground, FVector X, FVector Y,
                    double Origin, float Alpha)
{
    const FLinearColor Color(1, 1, 1, Alpha);
    const double Width = Sheet.Size.X;
    const double Depth = (Sheet.Size.Y - Origin) / GroundSquash;
    const auto Top = Sheet.Part(0, 0, Width, Origin);
    const auto Bottom = Sheet.Part(0, Origin, Width, Sheet.Size.Y - Origin);
    const FVector Rise = FVector::ForwardVector * Depth;
    Layer.Plate(Ground, X * Width, Y * Origin, Top, Color);
    Layer.Plate(Ground - Rise, X * Width, Rise, Bottom, Color);
}

FAtlasRect AngelFrame(const FAtlasRect& R, int32 Index, int32 Columns, int32 Rows)
{
    const double W = R.Size.X / Columns, H = R.Size.Y / Rows;
    return R.Part((Index % Columns) * W, (Index / Columns) * H, W, H);
}
}

void FAngelPaint::AddArt(TSet<FString>& Names)
{
    for (auto Name : {ShieldArt, LightGround, LightAir, ReviveGround, ReviveAir})
        Names.Add(Name);
}

int32 FAngelPaint::FieldFrame(int32 Age, int32 Left)
{
    if (Age < 0 || Left <= 0)
        return INDEX_NONE;
    return Age < 400 ? Age / 50 : Left <= 400 ? 47 - (Left - 1) / 50 : 8 + (Age - 400) / 50 % 32;
}

void FAngelPaint::Field(FVector Ground, int32 Age, int32 Left) const
{
    const int32 Index = FieldFrame(Age, Left);
    if (Index < 0)
        return;
    const auto Base = AngelFrame(Art.FindChecked(LightGround), Index, 8, 6);
    const auto Air = AngelFrame(Art.FindChecked(LightAir), Index, 8, 6);
    const float Pulse = 1.f - (Age % 1000) * .001f;
    DrawLightRing(Pages[Base.Page], Base, Ground, X);
    DrawAngelLayer(Pages[Air.Page], Air, Ground - Look * 4, X, Y, LightOriginY, .32f + .19f * Pulse);
    Glow.Disc(Ground, X * LightRadius, FVector::ForwardVector * LightRadius,
              {1, .62f, .06f, .22f * Pulse * FMath::Min(1.f, Left / 400.f)}, FLinearColor::Transparent);
}

void FAngelPaint::Revive(FVector Ground, int32 Age) const
{
    // Frame 10 is the return to life. Air starts at frame 7, and the last canvas is blank.
    if (Age < -450 || Age >= 700)
        return;
    const int32 Index = (Age + 450) / 50;
    const auto Base = AngelFrame(Art.FindChecked(ReviveGround), Index, 8, 3);
    DrawAngelLayer(Pages[Base.Page], Base, Ground + Look, X, Y, 158, .88f);
    if (Index >= 6)
    {
        const auto Air = AngelFrame(Art.FindChecked(ReviveAir), Index - 6, 8, 3);
        DrawAngelLayer(Pages[Air.Page], Air, Ground - Look * 4, X, Y, 183, .76f);
    }
}

void FAngelPaint::Shield(FVector Foot, float Scale, int32 Left) const
{
    const auto& R = Art.FindChecked(ShieldArt);
    const float Breath = .5f + .5f * FMath::Cos(NowMs * .005f);
    const float Fade = FMath::Clamp(Left / 350.f, 0.f, 1.f);
    const float W = Scale * 108;
    Pages[R.Page].Plate(Foot + Look * 6 - Y * (W * .13), X * W, Y * (W * R.Size.Y / R.Size.X), R,
                         {1, 1, 1, (.35f + .10f * Breath) * Fade});
    Glow.Disc(Foot + Y * (W * .73), X * (W * .16), Y * (W * .09),
              {1, .67f, .08f, (.42f + .55f * Breath) * Fade}, FLinearColor::Transparent);
}

void FAngelPaint::Charge(FVector Foot, float Scale, float Progress) const
{
    if (Progress < 0 || Progress > 1.28f)
        return;
    const float T = FMath::Min(1.f, Progress);
    const float A = T * FMath::Clamp((1.28f - Progress) / .28f, 0.f, 1.f);
    const FVector P = Foot + Y * ((47 + 22 * T) * Scale);
    Glow.Disc(P, X * (Scale * 21), Y * (Scale * 21), {1, .52f, .04f, A}, FLinearColor::Transparent);
    for (int32 I = 0; I < 6; ++I)
    {
        const float Angle = I * PI / 3 + T * 2;
        const FVector D = (X * FMath::Cos(Angle) + Y * FMath::Sin(Angle)) * Scale;
        const FVector Ray = P + D * (32 * (1 - T));
        const FLinearColor Color(1, .83, .34, A);
        Ink.Quad(Ray - X * (Scale * 1.8), Ray + D * 6, Ray + X * (Scale * 1.8), Ray - D * 6, Color, Color);
    }
    Glow.Disc(P, X * (A * Scale * 23), Y * (A * Scale * 2.5), {1, 1, .73f, A}, FLinearColor::Transparent);
    Glow.Disc(P, X * (A * Scale * 3), Y * (A * Scale * 22), {1, 1, .85f, A}, FLinearColor::Transparent);
}

void FAngelPaint::Vitality(FVector Foot, float Scale, float Progress) const
{
    const float A = FMath::Sin(Progress * PI);
    const FVector P = Foot + (Y * (27 + 30 * Progress) - X * 30) * Scale;
    const FVector W = X * Scale, H = Y * Scale;
    const FLinearColor Gold(1, .70f, .12f, A), Green(.04f, .52f, .32f, A), White(1, 1, .84f, A);
    auto Crest = [&](float K, const FLinearColor& C)
    {
        Ink.Quad(P + (H * 10 - W * 10) * K, P + (H * 10 + W * 10) * K, P + W * (9 * K) - H * (3 * K),
                 P - W * (9 * K) - H * (3 * K), C, C);
        Ink.Quad(P - W * (9 * K) - H * (3 * K), P + W * (9 * K) - H * (3 * K),
                 P - H * (13 * K), P - H * (13 * K), C, C);
    };
    Crest(1, Gold);
    Crest(.8f, Green);
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector B = W * (I ? 2 : 6), D = H * (I ? 6 : 2);
        Ink.Quad(P - B + D, P + B + D, P + B - D, P - B - D, White, White);
    }
}

// The buff timer controls the light. Pose and contact come from the same clip
// as the body so a pause, mirrored swing or interrupted cast cannot leave a trail.
void FAngelPaint::Sword(FVector Foot, float Scale, const FUnitSpec& Body, FUnitFrame Frame, bool Flip,
                        const FAngelCast& Cast, int32 SwingAge) const
{
    const int32 Windup = Body.Angel.ReleaseTicks * 100;
    const int32 Age = NowMs - Cast.Start * 100;
    const int32 Left = Cast.SwordUntil * 100 - NowMs;
    const bool Casting = Cast.Slot == FAngelSpell::Sword;
    const bool Charging = Casting && Age >= 0 && Age < Windup;
    const int32 Since = SwingAge - Body.ImpactMs;
    const bool Swing = Frame.Track == 2 && Frame.Strike && Since < 235;
    if (!Swing && !Charging && Left <= 0)
        return;
    static const FBladeSockets Sockets;
    const auto* Track = Sockets.Tracks.Find(Body.Action(Frame.Track));
    if (!Track || !Track->IsValidIndex(Frame.Index))
        return;
    const auto& S = (*Track)[Frame.Index];
    if (S.Guard.Equals(S.Tip))
        return;

    const FVector Across = X * (Flip ? -Scale : Scale), Up = Y * Scale;
    auto At = [&](FVector2D P) { return Foot + Across * P.X + Up * P.Y; };
    const FVector Guard = At(S.Guard), Tip = At(S.Tip), Blade = Tip - Guard;
    const FVector2D Axis = (S.Tip - S.Guard).GetSafeNormal();
    const FVector Along = Across * Axis.X + Up * Axis.Y, Side = Across * Axis.Y - Up * Axis.X;
    const float Power = Charging ? FMath::SmoothStep(0.f, float(Windup), float(Age)) :
                        FMath::Clamp(Left / 340.f, 0.f, 1.f);
    const float Ignite = Casting && !Charging ? FMath::Max(0.f, 1.f - (Age - Windup) / 310.f) : 0.f;
    const float Cycle = FMath::Frac(NowMs / 1050.f);
    const float Pulse = FMath::Square(FMath::Sin(PI * Cycle));
    const FLinearColor Amber(1, .32f, .018f), Gold(1, .71f, .085f), White(1, 1, .79f);
    const FLinearColor Blue(.025f, .23f, 1.f), Cyan(.12f, .79f, 1.f), Ice(.85f, .99f, 1.f);
    auto Star = [&](FVector P, float R, float Alpha, FLinearColor Tint)
    {
        const FVector A = Across * R, B = Up * R;
        const auto C = White.CopyWithNewOpacity(Alpha);
        Glow.Disc(P, A * 1.6, B * 1.6, Tint.CopyWithNewOpacity(.62f * Alpha), FLinearColor::Transparent, 8);
        Ink.Quad(P - A, P + B * .18, P + A, P - B * .18, C, C);
        Ink.Quad(P - B * 1.45, P + A * .14, P + B * 1.45, P - A * .14, C, C);
    };

    if (Power > 0)
    {
        // Keep both outside edges of the painted blade. A white filament runs
        // from the ruby to the point with a travelling specular glint.
        const float Fill = Charging ? Power : 1.f;
        const FVector End = Guard + Blade * Fill;
        const FVector Mid = Guard + (End - Guard) * .5;
        Glow.Disc(Mid, Side * (8 + 4 * Ignite), (End - Guard) * .66,
                  Amber.CopyWithNewOpacity(Power * (.48f + .18f * Pulse)), FLinearColor::Transparent);
        const auto Edge = Gold.CopyWithNewOpacity(Power * .88f);
        const auto Core = White.CopyWithNewOpacity(Power * (.84f + .16f * Pulse));
        Ink.Quad(Guard, Mid + Side * 2.8, End, Mid - Side * 2.8, Edge, Edge);
        Ink.Quad(Guard, Mid + Side * 1.45, End, Mid - Side * 1.45, Core, Core);
        Star(Charging ? End : Guard + Blade * Cycle, 2.8f + 2 * Pulse, Power * (Charging ? 1.f : Pulse), Gold);

        // Paired feather shapes open at the crossguard. During the windup the
        // motes converge on the hand. Only a successful release produces a flash.
        for (int32 Sign : {-1, 1})
        {
            const FVector Wing = Side * Sign;
            const float Spread = Power * (.86f + .14f * Pulse + .57f * Ignite);
            for (int32 J = 0; J < 3; ++J)
            {
                const FVector Root = Guard + Blade * (.07 + J * .085) + Wing * 1.7;
                const FVector Crest = Root + (Wing * (10 - J * 1.7) - Along * (5.5 - J * 2.8)) * Spread;
                const FVector Bend = Root + (Crest - Root) * .45 + Along * 1.3;
                const auto C = Gold.CopyWithNewOpacity(Power * (.92f - J * .12f));
                Ink.Quad(Root, Bend - Along * 1.2, Crest, Bend + Along * .8, C, C);
                Glow.Disc(Bend, Wing * 6, Along * 3.5, Amber.CopyWithNewOpacity(.32f * Power), FLinearColor::Transparent, 8);
            }
            const float T = Charging ? 1 - Power : FMath::Frac(Cycle + (Sign > 0 ? .5f : 0.f));
            const FVector Mote = Guard + Blade * (.12 + T * .83) + Wing * (5 + (Charging ? T * 18 : 3 * FMath::Sin(T * PI)));
            Star(Mote, 2.4f, Power * FMath::Sin(T * PI), Gold);
        }
        if (Ignite > 0)
        {
            Star(Tip, 4 + 9 * Ignite, Ignite, Gold);
            Glow.Disc(Guard, Across * 15, Up * 15, Gold.CopyWithNewOpacity(.6f * Ignite), FLinearColor::Transparent);
        }
    }

    // Sweep between the raised tip and the impact tip, using the actual clip
    // boundaries. The leading edge meets the sword on the first contact frame.
    if (!Swing)
        return;
    const auto& Ends = Body.Ends(2);
    const int32 Hit = Ends.IndexOfByKey(Body.ImpactMs) + 1;
    if (Hit < 1 || !Track->IsValidIndex(Hit) || Frame.Index < Hit - 1)
        return;
    const int32 Start = Hit >= 2 ? Ends[Hit - 2] : 0;
    const float Head = FMath::SmoothStep(float(Start), float(Body.ImpactMs), float(SwingAge));
    const float Life = FMath::Clamp(Since / 185.f, 0.f, 1.f);
    const float Strength = Head * (1 - Life);
    const FVector2D A = (*Track)[Hit - 1].Tip, B = (*Track)[Hit].Tip;
    const FVector2D Bow(A.Y - B.Y, B.X - A.X);
    const FVector2D Control = (A + B) * .5 + Bow * .79;
    auto Point = [&](float T)
    {
        return At(A * FMath::Square(1 - T) + Control * (2 * T * (1 - T)) + B * (T * T));
    };
    if (Strength > 0)
    {
        const float Tail = Life * Life;
        FVector Prev = Point(Tail), PreviousWidth = FVector::ZeroVector;
        for (int32 I = 1; I <= 20; ++I)
        {
            const float U = I / 20.f, T = FMath::Lerp(Tail, Head, U);
            const FVector P = Point(T);
            const FVector2D D = FMath::Lerp(Control - A, B - Control, T).GetSafeNormal();
            const FVector Width = (Across * -D.Y + Up * D.X) * (FMath::Sin(PI * U) * (1 - Life * .6f));
            auto Band = [&](float Outer, float Inner, FLinearColor Color, float Alpha)
            {
                const auto C = Color.CopyWithNewOpacity(Strength * Alpha);
                Ink.Quad(Prev + PreviousWidth * Outer, P + Width * Outer,
                         P + Width * Inner, Prev + PreviousWidth * Inner, C, C);
            };
            const auto Light = Blue.CopyWithNewOpacity(.74f * Strength);
            Glow.Quad(Prev, P, P - Width * 16, Prev - PreviousWidth * 16, Light, FLinearColor::Transparent);
            Glow.Quad(Prev, P, P + Width * 9, Prev + PreviousWidth * 9, Light, FLinearColor::Transparent);
            Band(0, -9, Blue, .65f);
            Band(0, -4.5f, Cyan, .96f);
            Band(.2f, -2.1f, Ice, 1.f);
            Band(3.7f, 2.6f, FMath::Lerp(Cyan, Gold, Power), .94f);
            Prev = P;
            PreviousWidth = Width;
        }
        Star(Point(FMath::Lerp(Tail, Head, .64f)), 4.8f * Strength, Strength, Cyan);
    }
    if (Since < 0)
        return;
    const float T = Since / 235.f, Alpha = 1 - T;
    const FVector Contact = At(B);
    Star(Contact, 12 - 8 * T, Alpha, Cyan);
    for (int32 I = 0; I < 6; ++I)
    {
        const float Angle = -.18f + I * .45f;
        const FVector Dir = Across * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
        const FVector P = Contact + Dir * ((I % 2 ? 20 : 30) * (2 - T) * T) - Up * (9 * T * T);
        const FVector W = (Across * -FMath::Sin(Angle) + Up * FMath::Cos(Angle)) * (1.1f * Alpha);
        const auto C = (I % 2 ? Ice : Cyan).CopyWithNewOpacity(Alpha);
        Ink.Quad(P - Dir * (6 * Alpha), P + W, P + Dir * 2, P - W, C, C);
    }
}
}
