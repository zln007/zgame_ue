#include "Misc/AutomationTest.h"
#include "ZBattle.h"
#include "ZSunkenPass.h"
#include "ZBoardSurface.h"
#include "Misc/FileHelper.h"
#include "Materials/MaterialInterface.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZDesertVergeTest, "ZGame.Landscape.SunkenPassVerge",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZDesertVergeTest::RunTest(const FString&)
{
    using namespace ZGame;
    constexpr double Rear = (14. + .33) * 98. * .5;
    auto OutsideBoard = [=](const FSurface& S)
    {
        return !S.P.IsEmpty() && !S.P.ContainsByPredicate([=](FVector P)
            { return P.ContainsNaN() || P.X <= Rear || P.X > Rear + 82.; });
    };
    FSurface Decor, Shadows;
    SunkenPass::BuildVerge(Decor, Shadows, Rear);
    TestTrue(TEXT("Scenery outside the last row"), OutsideBoard(Decor) && OutsideBoard(Shadows));
    int32 DesktopVertices = 0;
    for (bool Compact : {false, true})
    {
        FSurface Wind, Held;
        SunkenPass::DrawWind(Wind, Rear, 10.f, Compact);
        SunkenPass::DrawWind(Held, Rear, 10.f, Compact);
        TestTrue(TEXT("Paused wind stays still"), Wind.P == Held.P && Wind.Colors == Held.Colors);
        if (Compact)
            TestTrue(TEXT("Reduced particle budget"), Wind.P.Num() < DesktopVertices);
        else
            DesktopVertices = Wind.P.Num();
        for (const float Seconds : {0.f, 10.05f, 83.2f, 179.99f})
        {
            FSurface Motion;
            SunkenPass::DrawWind(Motion, Rear, Seconds, Compact);
            TestTrue(TEXT("Moving dust stays on the apron"), OutsideBoard(Motion));
            TestTrue(TEXT("Reuses the same index buffer"), Motion.Indices == Wind.Indices && Motion.P != Wind.P);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZDesertSkyTest, "ZGame.Landscape.SunkenPassClouds",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZDesertSkyTest::RunTest(const FString&)
{
    using namespace ZGame::SunkenPass;
    const auto* Material = LoadObject<UMaterialInterface>(nullptr, SkyMaterial);
    if (!TestNotNull(TEXT("Desert sky material"), Material))
        return false;
    float InitialPhase = -1.f;
    TestTrue(TEXT("Phase parameter exposed"), Material->GetScalarParameterValue(
        FHashedMaterialParameterInfo(FName(TEXT("CloudPhase"))), InitialPhase));
    TestEqual(TEXT("Initial cloud placement"), InitialPhase, 0.f);
    TestEqual(TEXT("Half turn"), CloudPhase(90.f), .5f);
    TestEqual(TEXT("Seamless wrap"), CloudPhase(180.f), CloudPhase(0.f));
    TestTrue(TEXT("Sub-tick motion"), CloudPhase(12.03f) > CloudPhase(12.f));
    for (double Y : {-1.66, -.66, -.50, .50, .66, 1.66})
    {
        const int32 Byte = FMath::RoundToInt(WindCoordinate(Y) * 255);
        TestTrue(TEXT("Continuous wind across all panels"),
                 Byte >= 0 && Byte <= 255 && FMath::IsNearlyEqual((Byte - 128) / 50., Y));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSunkenPassTest, "ZGame.Landscape.SunkenPass",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZSunkenPassTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle Game;
    if (!TestTrue(TEXT("Landscape tables"), Game.Load()))
        return false;
    const int32 Pass = Game.Maps.IndexOfByPredicate([](const FRow& Row)
        { return Row->GetIntegerField(TEXT("id")) == SunkenPassId; });
    if (!TestTrue(TEXT("Pass in map list"), Pass != INDEX_NONE))
        return false;
    Game.Start(Pass, 312);
    TestTrue(TEXT("Full horizontal board"), Game.Horizontal && Game.Cols == 22 && Game.Rows == 14 &&
             Game.MapId == SunkenPassId && Game.Tiles.Num() == 308);
    TestTrue(TEXT("Both halves playable"), Game.Area(0) == 154 && Game.Area(1) == 154);
    for (bool Compact : {false, true})
    {
        const int32 Initial = Game.MapFor(Compact);
        TestTrue(TEXT("Platform default retained"), Initial != Pass && !Game.CanSelectMap(Game.MapFor(!Compact), Compact));
        TestTrue(TEXT("Pass available on this layout"), Game.CanSelectMap(Pass, Compact));
        TSet<int32> Seen;
        int32 Index = Initial;
        do
        {
            Seen.Add(Index);
            Index = Game.NextMap(Index, Compact);
        } while (!Seen.Contains(Index));
        TestTrue(TEXT("Quick switch visits every selectable map"), Index == Initial && Seen.Contains(Pass) &&
                 Seen.Num() == Game.Maps.Num()-1);
        const FVector2D Screen = Compact ? FVector2D(1334,750) : FVector2D(1920,1080);
        const FVector2D Area = Compact ? FVector2D(1334,580) : FVector2D(1559,840);
        for (const double Zoom : {.30, .62, 1., 1.62})
            for (const double Pan : {-1., 0., 1.})
            {
                const auto View = SunkenPass::Frame(Screen, Area, Screen.Y * .55, Pan, Zoom);
                TestTrue(TEXT("Pan and zoom keep backdrop past both visible edges"),
                         View.Width * .66 - FMath::Abs(View.Shift) >= Area.X * .5 &&
                         2 * View.Height >= Screen.Y * .55);
                TestTrue(TEXT("Distant layer tracks against pan"), View.Shift * Pan <= 0.);
                const auto Center = SunkenPass::Frame(Screen, Area, Screen.Y * .55, 0., Zoom);
                TestEqual(TEXT("Pan never resizes the ruins"), View.Width, Center.Width);
            }
    }
    for (const auto* Name : {TEXT("vista.png"), TEXT("sand.png"), TEXT("relics.png"), TEXT("ruins.png")})
    {
        const auto File = FPaths::ProjectContentDir() / TEXT("B/textures/sunken_pass") / Name;
        TestTrue(File, FPaths::FileExists(File));
    }
    Game.Start(Game.MapFor(false), 312);
    TestEqual(TEXT("Restored courtyard"), Game.MapId, 101);
    return true;
}
#endif
