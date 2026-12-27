#pragma once

#include "CoreMinimal.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundWave.h"

namespace ZGame
{
struct FBattleAudioEntry
{
    FString Folder;
    FString Sound;
    float Volume = 0.f;
};

inline bool IsAllowedBattleAudioFolder(const FString& Folder)
{
    return Folder == TEXT("battle_sfx") ||
           Folder == TEXT("buildings/CommonWav") ||
           Folder == TEXT("ui/sfx") ||
           Folder == TEXT("music");
}

inline bool IsValidBattleAudioName(const FString& Name)
{
    if (Name.IsEmpty() || Name.Len() > 64)
        return false;
    for (TCHAR Ch : Name)
        if (!FChar::IsAlnum(Ch) && Ch != TEXT('_'))
            return false;
    return true;
}

inline TMap<FString, FBattleAudioEntry> ParseBattleAudioRules(const FString& Json)
{
    TMap<FString, FBattleAudioEntry> Result;
    TSharedPtr<FJsonObject> Root;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root)
        return Result;
    for (const auto& Pair : Root->Values)
    {
        const TSharedPtr<FJsonObject>* Row = nullptr;
        if (!Pair.Value || !Pair.Value->TryGetObject(Row) || !Row || !(*Row))
            continue;
        FString Folder;
        FString Sound;
        double Volume = 0.0;
        if (!(*Row)->TryGetStringField(TEXT("folder"), Folder) ||
            !(*Row)->TryGetStringField(TEXT("sound"), Sound) ||
            !(*Row)->TryGetNumberField(TEXT("volume"), Volume) ||
            !FMath::IsFinite(Volume) || Volume < 0.0 || Volume > 100.0 || Volume != int32(Volume))
            continue;
        const FString EventKey(*Pair.Key);
        // Empty sound or zero volume is an intentional mute rule.
        if (Sound.IsEmpty() || Volume == 0.0)
        {
            Result.Add(EventKey, FBattleAudioEntry{});
            continue;
        }
        if (!IsAllowedBattleAudioFolder(Folder) || !IsValidBattleAudioName(Sound))
            continue;
        Result.Add(EventKey, FBattleAudioEntry{Folder, Sound, float(Volume / 100.0)});
    }
    return Result;
}

inline TMap<FString, FBattleAudioEntry> LoadBattleAudioRules()
{
    FString Json;
    const FString Path = FPaths::ProjectContentDir() / TEXT("B/config/BattleAudio.rules");
    if (!FFileHelper::LoadFileToString(Json, *Path))
    {
        UE_LOG(LogTemp, Warning, TEXT("Missing BattleAudio.rules: %s"), *Path);
        return {};
    }
    return ParseBattleAudioRules(Json);
}

inline USoundWave* LoadBattleAudioWave(const FBattleAudioEntry& Entry, bool bExpectLoop, bool bAllowStereo = false)
{
    if (Entry.Sound.IsEmpty() || Entry.Volume <= 0.f)
        return nullptr;
    if (!IsAllowedBattleAudioFolder(Entry.Folder) || !IsValidBattleAudioName(Entry.Sound))
        return nullptr;
    const FString Package = FString(TEXT("/Game/B")) / Entry.Folder / Entry.Sound;
    if (!FPackageName::DoesPackageExist(Package))
    {
        UE_LOG(LogTemp, Warning, TEXT("Missing battle audio package: %s"), *Package);
        return nullptr;
    }
    const FString ObjectPath = Package + TEXT(".") + Entry.Sound;
    auto* Wave = LoadObject<USoundWave>(nullptr, *ObjectPath);
    const bool bValidChannels = bAllowStereo ? (Wave && Wave->NumChannels >= 1 && Wave->NumChannels <= 2)
                                             : (Wave && Wave->NumChannels == 1);
    if (Wave && Wave->bLooping == bExpectLoop && bValidChannels && Wave->GetDuration() > 0)
        return Wave;
    UE_LOG(LogTemp, Warning, TEXT("Invalid battle audio asset: %s (expectLoop=%d allowStereo=%d)"),
           *ObjectPath, bExpectLoop ? 1 : 0, bAllowStereo ? 1 : 0);
    return nullptr;
}
}
