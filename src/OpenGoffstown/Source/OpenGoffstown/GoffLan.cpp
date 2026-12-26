#include "GoffLan.h"
#include "GoffNet.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

namespace
{
    constexpr int32 BeaconPort = 7778;
    FSocket* Sender = nullptr;
    FSocket* Receiver = nullptr;
    FTSTicker::FDelegateHandle SendTick, ReceiveTick;
    const FString InstanceId = FGuid::NewGuid().ToString().Left(8);   // so a game does not list itself
    TMap<FString,GoffLan::FServer> Heard;   // keyed by host:port

    FSocket* Make(bool bListen)
    {
        ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
        if (!Sockets) return nullptr;
        FSocket* S = Sockets->CreateSocket(NAME_DGram,TEXT("GoffLan"),false);
        if (!S) return nullptr;
        S->SetNonBlocking(true);
        S->SetBroadcast(true);
        S->SetReuseAddr(true);
        if (bListen)
        {
            TSharedRef<FInternetAddr> Any = Sockets->CreateInternetAddr();
            Any->SetAnyAddress(); Any->SetPort(BeaconPort);
            if (!S->Bind(*Any)) { Sockets->DestroySocket(S); return nullptr; }
        }
        return S;
    }

    UWorld* GameWorld()
    {
        if (GEngine) for (const FWorldContext& C : GEngine->GetWorldContexts()) if (C.World() && C.World()->IsGameWorld()) return C.World();
        return nullptr;
    }
}

namespace GoffLan
{
    void StartAnnouncing()
    {
        if (SendTick.IsValid()) return;
        Sender = Make(false);
        if (!Sender) return;
        SendTick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
        {
            UWorld* World = GameWorld();
            if (!World || !Sender || World->GetNetMode() == NM_Client || World->GetNetMode() == NM_Standalone) return true;
            const bool bHeadless = GoffNet::IsHeadlessHost();
            int32 Players = World->GetAuthGameMode() ? World->GetAuthGameMode()->GetNumPlayers() : 0;
            if (bHeadless) Players = FMath::Max(0,Players - 1);   // the server's own stand-in
            FString Name;
            if (!FParse::Value(FCommandLine::Get(),TEXT("ServerName="),Name))
                Name = bHeadless ? TEXT("Open Goffstown server") : GoffNet::LocalPlayerName() + TEXT("'s game");
            Name.ReplaceInline(TEXT("|"),TEXT("/"));
            const FString Text = FString::Printf(TEXT("GOFF1|%s|%s|%d|%d|%d|%s"),*GoffVersion(),*Name,Players,16,World->URL.Port,*InstanceId);
            FTCHARToUTF8 Bytes(*Text);
            TSharedRef<FInternetAddr> To = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
            To->SetBroadcastAddress(); To->SetPort(BeaconPort);
            int32 Sent = 0;
            Sender->SendTo((const uint8*)Bytes.Get(),Bytes.Length(),Sent,*To);
            return true;
        }),2.f);
    }

    void StartListening()
    {
        if (ReceiveTick.IsValid()) return;
        Receiver = Make(true);
        if (!Receiver) return;
        ReceiveTick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
        {
            if (!Receiver) return false;
            ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
            TSharedRef<FInternetAddr> From = Sockets->CreateInternetAddr();
            uint8 Buffer[512];
            int32 Read = 0;
            while (Receiver->RecvFrom(Buffer,sizeof(Buffer) - 1,Read,*From) && Read > 0)
            {
                Buffer[Read] = 0;
                TArray<FString> Parts;
                FString(UTF8_TO_TCHAR((const char*)Buffer)).ParseIntoArray(Parts,TEXT("|"),false);
                if (Parts.Num() < 7 || Parts[0] != TEXT("GOFF1") || Parts[6] == InstanceId) continue;
                FServer S;
                S.Version = Parts[1]; S.Name = Parts[2]; S.Players = FCString::Atoi(*Parts[3]); S.Max = FCString::Atoi(*Parts[4]);
                S.Port = FCString::Atoi(*Parts[5]); S.Host = From->ToString(false); S.Seen = FPlatformTime::Seconds();
                Heard.Add(FString::Printf(TEXT("%s:%d"),*S.Host,S.Port),S);
            }
            return true;
        }),.5f);
    }

    void StopListening()
    {
        FTSTicker::GetCoreTicker().RemoveTicker(ReceiveTick);
        ReceiveTick.Reset();
        if (Receiver) { ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(Receiver); Receiver = nullptr; }
        Heard.Reset();
    }

    TArray<FServer> Servers()
    {
        TArray<FServer> Out;
        const double Now = FPlatformTime::Seconds();
        for (const auto& Pair : Heard) if (Now - Pair.Value.Seen < 7.0) Out.Add(Pair.Value);
        return Out;
    }
}
