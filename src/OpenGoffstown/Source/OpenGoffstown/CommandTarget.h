#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"

// Shared by chat suggestions and authoritative command handling.
struct FGoffCommandTarget
{
    APlayerState* Target=nullptr;
    bool Duplicate=false;
    FString Key;

    FGoffCommandTarget(UWorld* World,const FString& Query)
    {
        TArray<FString> Words;
        Query.ParseIntoArrayWS(Words);
        Key=FString::Join(Words,TEXT(" "));
        // Prefer the longest complete player name, including spaces.
        if (auto* State=World->GetGameState())
            for (APlayerState* Player : State->PlayerArray)
            {
                if (!Player) continue;
                const FString Name=Player->GetPlayerName();
                if (!Name.IsEmpty() && Key.StartsWith(Name+TEXT(" ")))
                {
                    if (Target && Name.Len()<Target->GetPlayerName().Len()) continue;
                    Duplicate=Target && Name.Len()==Target->GetPlayerName().Len();
                    Target=Player;
                }
            }
        if (Target) Key.RightChopInline(Target->GetPlayerName().Len()+1);
    }
};
