#include "GoffNet.h"
#include "GoffSettings.h"
#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformProcess.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "Containers/Ticker.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDevice.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include <iostream>
#include <string>

#ifndef GOFF_VERSION
#define GOFF_VERSION "dev"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogGoffAdmin,Log,All);

FString GoffVersion() { return TEXT(GOFF_VERSION); }

// GameModeBase reads at most 20 characters from the login URL.
static bool ValidName(const FString& Name)
{
    if (Name.IsEmpty() || Name.Len()>20) return false;
    for (TCHAR C : Name)
        if (!FChar::IsAlnum(C) || C>127)
            if (C!='_' && C!='-') return false;
    return true;
}

static FString LocalName()
{
    if (ValidName(GoffSettings::PreferredName)) return GoffSettings::PreferredName;
    static const FString Fallback = []
    {
        FString Name;
        FParse::Value(FCommandLine::Get(),TEXT("PlayerName="),Name);
        Name = Name.Left(20).Replace(TEXT(" "),TEXT("_"));
        return ValidName(Name) ? Name : FString::Printf(TEXT("Player%04d"),FMath::RandRange(0,9999));
    }();
    return Fallback;
}

FString UGoffLocalPlayer::GetGameLoginOptions() const
{
    return FString::Printf(TEXT("?GoffVer=%s?Name=%s"),*GoffVersion(),*LocalName());
}

namespace
{
    // One line per ban: kind|value  (kind is ip or name).
    TArray<FString> Bans;
    FString BanFile() { return FPaths::ProjectSavedDir() / TEXT("Goff/bans.txt"); }
    void LoadBans() { Bans.Reset(); FString Text; if (FFileHelper::LoadFileToString(Text,*BanFile())) Text.ParseIntoArrayLines(Bans); }
    void SaveBans() { FFileHelper::SaveStringToFile(FString::Join(Bans,TEXT("\n")),*BanFile()); }
    bool IsBanned(const FString& Kind,const FString& Value) { return Bans.Contains(Kind + TEXT("|") + Value.ToLower()); }

    FString HostOf(const FString& Address) { int32 Colon; return Address.FindChar(':',Colon) ? Address.Left(Colon) : Address; }

    APlayerController* Find(UWorld* World,const FString& Name)
    {
        for (auto It = World->GetPlayerControllerIterator(); It; ++It)
            if (APlayerController* PC = It->Get(); PC && PC->PlayerState && PC->PlayerState->GetPlayerName().Equals(Name,ESearchCase::IgnoreCase))
                return PC;
        return nullptr;
    }

    FString AddressOf(APlayerController* PC)
    {
        return PC && PC->GetNetConnection() ? HostOf(PC->GetNetConnection()->LowLevelGetRemoteAddress()) : FString();
    }

    void Kick(UWorld* World,APlayerController* PC,const FString& Reason)
    {
        if (World->GetAuthGameMode() && World->GetAuthGameMode()->GameSession)
            World->GetAuthGameMode()->GameSession->KickPlayer(PC,FText::FromString(Reason));
    }

    // Typed into the server console, or into the ~ console of a hosting player.
    class FAdminCommands : public FSelfRegisteringExec
    {
    public:
        virtual bool Exec(UWorld* World,const TCHAR* Cmd,FOutputDevice& Ar) override
        {
            if (!World || World->GetNetMode() == NM_Client) return false;
            FString Word = FParse::Token(Cmd,false).ToLower();
            const FString Rest = FString(Cmd).TrimStartAndEnd();
            if (Word == TEXT("help"))
            {
                Ar.Log(TEXT("Commands: list, kick <name>, ban <name>, banip <ip>, unban <name|ip>, bans, say <text>, stop"));
                return true;
            }
            if (Word == TEXT("list"))
            {
                int32 N = 0;
                for (auto It = World->GetPlayerControllerIterator(); It; ++It)
                    if (APlayerController* PC = It->Get(); PC && PC->PlayerState && !(GoffNet::IsHeadlessHost() && PC->IsLocalController()))
                        Ar.Logf(TEXT("  %s  %s"),*PC->PlayerState->GetPlayerName(),*AddressOf(PC)),++N;
                Ar.Logf(TEXT("%d player(s)"),N);
                return true;
            }
            if (Word == TEXT("kick") || Word == TEXT("ban"))
            {
                APlayerController* PC = Find(World,Rest);
                if (!PC) { Ar.Logf(TEXT("No player named '%s'"),*Rest); return true; }
                if (Word == TEXT("ban"))
                {
                    Bans.AddUnique(TEXT("name|") + Rest.ToLower());
                    if (FString Ip = AddressOf(PC); !Ip.IsEmpty()) Bans.AddUnique(TEXT("ip|") + Ip.ToLower());
                    SaveBans();
                }
                Kick(World,PC,Word == TEXT("ban") ? TEXT("You are banned from this server.") : TEXT("You were kicked."));
                Ar.Logf(TEXT("%s %s"),Word == TEXT("ban") ? TEXT("Banned") : TEXT("Kicked"),*Rest);
                return true;
            }
            if (Word == TEXT("banip")) { Bans.AddUnique(TEXT("ip|") + Rest.ToLower()); SaveBans(); Ar.Logf(TEXT("Banned %s"),*Rest); return true; }
            if (Word == TEXT("unban"))
            {
                const int32 Gone = Bans.RemoveAll([&](const FString& B){ return B.EndsWith(TEXT("|") + Rest.ToLower()); });
                SaveBans();
                if (Gone) Ar.Logf(TEXT("Unbanned %s"),*Rest); else Ar.Logf(TEXT("%s was not banned"),*Rest);
                return true;
            }
            if (Word == TEXT("bans")) { for (const FString& B : Bans) Ar.Log(*B); Ar.Logf(TEXT("%d ban(s)"),Bans.Num()); return true; }
            if (Word == TEXT("say"))
            {
                for (auto It = World->GetPlayerControllerIterator(); It; ++It)
                    if (APlayerController* PC = It->Get()) PC->ClientMessage(FString::Printf(TEXT("[Server] %s"),*Rest));
                Ar.Logf(TEXT("[Server] %s"),*Rest);
                return true;
            }
            if (Word == TEXT("stop") && (IsRunningDedicatedServer() || FParse::Param(FCommandLine::Get(),TEXT("goffserver")))) { FPlatformMisc::RequestExit(false); return true; }
            return false;
        }
    };
    FAdminCommands* Commands = nullptr;

    // Reads lines from the server's console window and runs them as commands.
    class FStdinReader : public FRunnable
    {
    public:
        TQueue<FString,EQueueMode::Mpsc> Lines;
        FRunnableThread* Thread = nullptr;
        std::atomic<bool> bStop{false};
        virtual uint32 Run() override
        {
            std::string Line;
            while (!bStop && std::getline(std::cin,Line)) Lines.Enqueue(FString(UTF8_TO_TCHAR(Line.c_str())));
            return 0;
        }
        virtual void Stop() override { bStop = true; }
    };
    FStdinReader* Reader = nullptr;
}

namespace GoffNet
{
    bool CanRename(const FString& Name)
    {
        return ValidName(Name) && !IsBanned(TEXT("name"),Name);
    }

    bool SavePlayerName(FString Name,FString& Message,APlayerController* PC)
    {
        Name.TrimStartAndEndInline();
        Name.ReplaceInline(TEXT(" "),TEXT("_"));
        if (!ValidName(Name))
        {
            Message = TEXT("Use 1-20 letters (A-Z), numbers, _ or -");
            return false;
        }
        const FString Previous = GoffSettings::PreferredName;
        GoffSettings::PreferredName = Name;
        if (!GoffSettings::Save())
        {
            GoffSettings::PreferredName = Previous;
            Message = TEXT("Could not write settings.ini.");
            return false;
        }
        if (PC && PC->PlayerState) PC->SetName(Name);
        Message = TEXT("Saved locally as ") + Name;
        return true;
    }

    FString LocalPlayerName() { return LocalName(); }
    bool IsHeadlessHost() { return IsRunningDedicatedServer() || FParse::Param(FCommandLine::Get(),TEXT("goffserver")); }

    FString CheckJoin(const FString& Options,const FString& Address)
    {
        if (Bans.Num() == 0 && !Commands) LoadBans();
        FString Version = UGameplayStatics::ParseOption(Options,TEXT("GoffVer"));
        if (Version != GoffVersion())
            return FString::Printf(TEXT("Update required: this server runs %s, you have %s."),*GoffVersion(),Version.IsEmpty() ? TEXT("an unknown version") : *Version);
        if (IsBanned(TEXT("ip"),HostOf(Address)) || IsBanned(TEXT("name"),UGameplayStatics::ParseOption(Options,TEXT("Name"))))
            return TEXT("You are banned from this server.");
        return FString();
    }

    void StartAdmin()
    {
        if (Commands) return;
        LoadBans();
        Commands = new FAdminCommands();
        if (!IsRunningDedicatedServer() && !FParse::Param(FCommandLine::Get(),TEXT("goffserver"))) return;
        Reader = new FStdinReader();
        Reader->Thread = FRunnableThread::Create(Reader,TEXT("GoffStdin"));
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
        {
            FString Line;
            while (Reader->Lines.Dequeue(Line))
                if (GEngine) GEngine->Exec(GEngine->GetWorldContexts().Num() ? GEngine->GetWorldContexts()[0].World() : nullptr,*Line);
            return true;
        }),.2f);
        UE_LOG(LogGoffAdmin,Display,TEXT("Open Goffstown server %s. Type 'help' for admin commands."),*GoffVersion());
    }
}

#if WITH_EDITOR
// Exercise the same save and login paths across separate game processes.
static FAutoConsoleCommandWithWorldAndArgs CheckPreferredName(
    TEXT("GoffCheckPreferredName"),TEXT("Check isolated player preferences"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
    {
        FString Path;
        if (!World || !FParse::Value(FCommandLine::Get(),TEXT("GoffPreferences="),Path) || FPaths::IsRelative(Path)) return;
        auto* PC = World->GetFirstPlayerController();
        if (!PC || !PC->PlayerState) return;
        FString Message;
        if (Args.Num() && !GoffNet::SavePlayerName(Args[0],Message,PC)) return;
        const FString Name = GoffNet::LocalPlayerName();
        if (GoffNet::SavePlayerName(TEXT("?Name=Bad"),Message,PC) || GoffNet::SavePlayerName(TEXT("  "),Message,PC)) return;
        if (PC->PlayerState->GetPlayerName()==Name && PC->GetLocalPlayer() &&
            PC->GetLocalPlayer()->GetGameLoginOptions().EndsWith(TEXT("?Name=")+Name))
            UE_LOG(LogTemp,Display,TEXT("PreferredNameCheck passed %s"),*Name);
    }));
#endif
