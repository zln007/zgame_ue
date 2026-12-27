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
void DrawLightRing(FSurface& Layer, const FAtlasRect& Frame, FVector Ground, FVector X, double Scale)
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
        const FVector Axis = (X * C - FVector::ForwardVector * S) * Scale;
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

void FAngelPaint::Field(FVector Ground, int32 Age, int32 Left, float Radius) const
{
    const int32 Index = FieldFrame(Age, Left);
    if (Index < 0)
        return;
    const auto Base = AngelFrame(Art.FindChecked(LightGround), Index, 8, 6);
    const auto Air = AngelFrame(Art.FindChecked(LightAir), Index, 8, 6);
    const float Pulse = 1.f - (Age % 1000) * .001f;
    const double Scale = Radius / LightRadius;
    DrawLightRing(Pages[Base.Page], Base, Ground, X, Scale);
    DrawAngelLayer(Pages[Air.Page], Air, Ground - Look * 4, X*Scale, Y*FMath::Sqrt(Scale), LightOriginY, .32f + .19f * Pulse);
    Glow.Disc(Ground, X * Radius, FVector::ForwardVector * Radius,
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

void FAngelPaint::Shield(FVector Ground, FVector Eye, float Scale, float Lift, int32 Left) const
{
    const auto& R = Art.FindChecked(ShieldArt);
    const float Breath = .5f + .5f * FMath::Cos(NowMs * .005f);
    const float Fade = FMath::Clamp(Left / 350.f, 0.f, 1.f);
    const float W = Scale * 108;
    // The original 256px plate puts the seal centre on row 185. Preserve
    // the seal below row 140 and let only the dome rise with flying units.
    constexpr double Seal = 185. / 256., Rim = 140. / 256.;
    const FLinearColor Tint(1, 1, 1, (.35f + .10f * Breath) * Fade);
    auto& Layer = Pages[R.Page];
    const FVector2D UV0 = (R.Pixel + FVector2D(.5, .5)) * R.Texel;
    const FVector2D UV1 = (R.Pixel + R.Size - FVector2D(.5, .5)) * R.Texel;
    const int32 First = Layer.P.Num();
    auto Row = [&](double V, double Height)
    {
        const int32 I = Layer.P.Num();
        const double TexY = FMath::Lerp(UV0.Y, UV1.Y, V);
        for (int32 Side : {-1, 1})
        {
            FVector P = Ground + X * (W * .5 * Side) + Y * Height;
            // Slide the near lip along its camera ray to keep it out of the floor.
            // The other rows stay behind the character, including at low angles.
            if (Height < 0 && Eye.Z > Ground.Z)
                P += (Eye - P) * ((Ground.Z - P.Z) / (Eye.Z - P.Z));
            else
                P += Look * 2;
            Layer.Add(P, Tint, {Side < 0 ? UV0.X : UV1.X, TexY});
        }
        if (I > First)
        {
            Layer.Face(I - 2, I + 1, I);
            Layer.Face(I - 2, I - 1, I + 1);
        }
    };
    Row(0, W * .87 + Lift);
    Row(Rim, W * (Seal - Rim));
    Row(Seal, 0);
    Row(1, -W * (1 - Seal));
    Glow.Disc(Ground - Look * 4 + Y * (W * .73 + Lift), X * (W * .16), Y * (W * .09),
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
void FAngelPaint::Sword(FVector Foot, FVector Ground, FVector Eye, float Scale, const FUnitSpec& Body, FUnitFrame Frame, bool Flip,
                        const FAngelCast& Cast, int32 SwingAge, float WaveScale) const
{
    const int32 Windup = Body.Angel.ReleaseTicks * BattleTime::Ms;
    const int32 Age = NowMs - Cast.Start * BattleTime::Ms;
    const int32 Left = Cast.SwordUntil * BattleTime::Ms - NowMs;
    const bool Casting = Cast.Slot == FAngelSpell::Sword;
    const bool Charging = Casting && Age >= 0 && Age < Windup;
    constexpr int32 PulseMs = 235, WaveMs = 280;
    const int32 Since = SwingAge - Body.ImpactMs;
    const bool Enchanted = Left > 0;
    const bool Swing = Frame.Track == 2 && Frame.Strike && Since < (Enchanted ? WaveMs : PulseMs);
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

    // Both sweeps use the raised tip and the clip's first contact time.
    if (!Swing)
        return;
    const auto& Ends = Body.Ends(2);
    const int32 Hit = Ends.IndexOfByKey(Body.ImpactMs) + 1;
    if (Hit < 1 || !Track->IsValidIndex(Hit) || Frame.Index < Hit - 1)
        return;
    const float SweepScale = WaveScale > 0 ? WaveScale : Scale;
    const FVector WaveAcross = X * (Flip ? -SweepScale : SweepScale), WaveUp = Y * SweepScale;
    auto WaveStar = [&](FVector P, float R, float Alpha, FLinearColor Tint)
    {
        const FVector A = WaveAcross * R, B = WaveUp * R;
        const auto C = White.CopyWithNewOpacity(Alpha);
        Glow.Disc(P, A * 1.6, B * 1.6, Tint.CopyWithNewOpacity(.62f * Alpha), FLinearColor::Transparent, 8);
        Ink.Quad(P - A, P + B * .18, P + A, P - B * .18, C, C);
        Ink.Quad(P - B * 1.45, P + A * .14, P + B * 1.45, P - A * .14, C, C);
    };
    const FVector2D A = (*Track)[Hit - 1].Tip, B = (*Track)[Hit].Tip;
    if (Enchanted)
    {
        if (Since < 0)
            return;

        // Stand the crescent in a vertical plane. Only its lower horn skims
        // the tile. The impact flash stays where the sword first touched down.
        const FVector Depth = FVector::ForwardVector * SweepScale;
        const FVector Vertical = FVector::UpVector * SweepScale;
        const FVector Contact = Ground + WaveAcross * B.X;
        const float Travel = FMath::Min(Since / 220.f, 1.f);
        const float Advance = Travel * (2 - Travel);
        const float Alpha = 1 - FMath::SmoothStep(95.f, float(WaveMs), float(Since));
        const double Radius = 26 + 10 * Advance;
        const double HalfHeight = A.Y * .45;
        const FVector Lower = Contact + WaveAcross * (26 * Advance);
        const FVector Center = Lower + Vertical * HalfHeight;
        const FVector Front = Center + WaveAcross * Radius;
        const FLinearColor Highlight(1.f, .95f, .42f);
        const auto Edge = Gold.CopyWithNewOpacity(.96f * Alpha);
        const auto Core = White.CopyWithNewOpacity(Alpha);
        const auto Light = Amber.CopyWithNewOpacity(.76f * Alpha);
        constexpr int32 Steps = 32;
        constexpr double OuterGlow = 10;
        const int32 FirstEdge = Ink.P.Num();
        FVector Previous, PreviousWidth;
        for (int32 I = 0; I <= Steps; ++I)
        {
            double Sine, Cosine;
            FMath::SinCos(&Sine, &Cosine, UE_DOUBLE_PI * I / Steps);
            const FVector P = Center + WaveAcross * (Radius * Sine) + Vertical * (HalfHeight * Cosine);
            // Taper the normal at the tips so even the widest band stays
            // between the upper horn and the floor.
            const double Clearance = HalfHeight * (1 - FMath::Abs(Cosine));
            const double Rise = FMath::Min(.55 * Sine, Clearance / OuterGlow);
            const FVector Width = (WaveAcross * (Sine * Sine) + Vertical * (Rise * Cosine)) * (.58 + .42 * Alpha);
            if (I)
            {
                auto Band = [&](FSurface& Layer, double Outer, double Inner, FLinearColor From, FLinearColor To)
                {
                    Layer.Quad(Previous + PreviousWidth * Outer, P + Width * Outer,
                               P + Width * Inner, Previous + PreviousWidth * Inner, From, To);
                };
                Band(Glow, 0, OuterGlow, Light, FLinearColor::Transparent);
                Band(Glow, 0, -27, Light, FLinearColor::Transparent);
                Band(Ink, 0, -17, Edge, Amber.CopyWithNewOpacity(.48f * Alpha));
                Band(Ink, 0, -9, Core, Edge);
                Band(Ink, .2, -3, Core, Highlight.CopyWithNewOpacity(Alpha));
                Band(Ink, 4, 2.6, Edge, Edge);
                if (Since > 0)
                    Band(Glow, -9, -9 - 18 * Advance, Gold.CopyWithNewOpacity(.48f * Alpha), FLinearColor::Transparent);
            }
            Previous = P;
            PreviousWidth = Width;
        }
        // Keep the bright edge legible against the target without moving
        // either tip on screen or changing the position of the floor light.
        const double Bias = FMath::Min(.3, 12 * SweepScale / FMath::Max(1., FVector::Dist(Eye, Ground)));
        for (int32 I = FirstEdge; I < Ink.P.Num(); ++I)
            Ink.P[I] += (Eye - Ink.P[I]) * Bias;

        Glow.Disc(Front, WaveAcross * 11, Vertical * 22, Gold.CopyWithNewOpacity(.64f * Alpha), FLinearColor::Transparent);
        WaveStar(Front, 5 * Alpha, Alpha, Gold);
        Glow.Disc(Lower, WaveAcross * 16, Depth * 11, Gold.CopyWithNewOpacity(.84f * Alpha), FLinearColor::Transparent);
        Glow.Quad(Lower + Depth * 5, Lower - Depth * 5, Contact - Depth, Contact + Depth,
                  Highlight.CopyWithNewOpacity(.86f * Alpha), FLinearColor::Transparent);
        WaveStar(Lower, 4.5f * Alpha, Alpha, Highlight);
        if (Since >= PulseMs)
            return;
        const float T = float(Since) / PulseMs;
        const float Fade = 1 - T;
        const float Expand = T * (2 - T);
        WaveStar(Contact, 10 - 7 * T, Fade, Gold);
        Glow.Disc(Contact, WaveAcross * 21, Depth * 18,
                  Highlight.CopyWithNewOpacity(.8f * Fade), FLinearColor::Transparent);
        auto Radial = [&](int32 I)
        {
            const float Angle = I * PI / 12;
            return WaveAcross * FMath::Cos(Angle) + Depth * FMath::Sin(Angle);
        };
        const float Wave = 5 + 15 * Expand;
        const auto PulseColor = Gold.CopyWithNewOpacity(.76f * Fade);
        FVector Prev = Radial(0);
        for (int32 I = 1; I <= 24; ++I)
        {
            const FVector Next = Radial(I);
            if (I % 6 != 0)
            {
                const float Inner = Wave - (1 + 2 * Fade);
                Ink.Quad(Contact + Prev * Wave, Contact + Next * Wave,
                         Contact + Next * Inner, Contact + Prev * Inner, PulseColor, FLinearColor::Transparent);
            }
            Prev = Next;
        }
        for (int32 I = 0; I < 8; ++I)
        {
            const FVector Ray = Radial(I * 7 + 1);
            const float Rise = (6 + 3 * (I % 4)) * 4 * T * Fade;
            const FVector P = Contact + Ray * ((12 + 4 * (I % 5)) * Expand) + FVector::UpVector * (Rise * SweepScale);
            const FVector W = WaveAcross * (1.5f * Fade);
            const FVector H = (WaveUp * 3.5 + Ray * 2) * Fade;
            Ink.Quad(P - W, P + H, P + W, P - H, White.CopyWithNewOpacity(Fade), PulseColor);
        }
        return;
    }

    // Ordinary blue swings follow the blade in the sprite plane.
    const double Ratio = SweepScale / FMath::Max(double(KINDA_SMALL_NUMBER), double(Scale));
    const FVector SwingFoot = Eye + (Foot - Eye) * Ratio;
    auto SwingAt = [&](FVector2D P) { return SwingFoot + WaveAcross * P.X + WaveUp * P.Y; };
    const FLinearColor Trail(.025f, .23f, 1.f), Rim(.12f, .79f, 1.f), Highlight(.85f, .99f, 1.f);
    const int32 Start = Hit >= 2 ? Ends[Hit - 2] : 0;
    const float Head = FMath::SmoothStep(float(Start), float(Body.ImpactMs), float(SwingAge));
    const float Life = FMath::Clamp(Since / 185.f, 0.f, 1.f);
    const float Strength = Head * (1 - Life);
    const FVector2D Bow(A.Y - B.Y, B.X - A.X);
    const FVector2D Control = (A + B) * .5 + Bow * .79;
    auto Point = [&](float T)
    {
        return SwingAt(A * FMath::Square(1 - T) + Control * (2 * T * (1 - T)) + B * (T * T));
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
            const FVector Width = (WaveAcross * -D.Y + WaveUp * D.X) * (FMath::Sin(PI * U) * (1 - Life * .6f));
            auto Band = [&](float Outer, float Inner, FLinearColor Color, float Alpha)
            {
                const auto C = Color.CopyWithNewOpacity(Strength * Alpha);
                Ink.Quad(Prev + PreviousWidth * Outer, P + Width * Outer,
                         P + Width * Inner, Prev + PreviousWidth * Inner, C, C);
            };
            const auto Light = Trail.CopyWithNewOpacity(.74f * Strength);
            Glow.Quad(Prev, P, P - Width * 16, Prev - PreviousWidth * 16, Light, FLinearColor::Transparent);
            Glow.Quad(Prev, P, P + Width * 9, Prev + PreviousWidth * 9, Light, FLinearColor::Transparent);
            Band(0, -9, Trail, .65f);
            Band(0, -4.5f, Rim, .96f);
            Band(.2f, -2.1f, Highlight, 1.f);
            Band(3.7f, 2.6f, Rim, .94f);
            Prev = P;
            PreviousWidth = Width;
        }
        WaveStar(Point(FMath::Lerp(Tail, Head, .64f)), 4.8f * Strength, Strength, Rim);
    }
    if (Since < 0)
        return;
    const float T = Since / float(PulseMs), Alpha = 1 - T;
    const FVector Contact = SwingAt(B);
    WaveStar(Contact, 12 - 8 * T, Alpha, Rim);
    for (int32 I = 0; I < 6; ++I)
    {
        const float Angle = -.18f + I * .45f;
        const FVector Dir = WaveAcross * FMath::Cos(Angle) + WaveUp * FMath::Sin(Angle);
        const FVector P = Contact + Dir * ((I % 2 ? 20 : 30) * (2 - T) * T) - WaveUp * (9 * T * T);
        const FVector W = (WaveAcross * -FMath::Sin(Angle) + WaveUp * FMath::Cos(Angle)) * (1.1f * Alpha);
        const auto C = (I % 2 ? Highlight : Rim).CopyWithNewOpacity(Alpha);
        Ink.Quad(P - Dir * (6 * Alpha), P + W, P + Dir * 2, P - W, C, C);
    }
}
}
