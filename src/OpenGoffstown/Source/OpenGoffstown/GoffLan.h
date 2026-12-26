#pragma once

#include "CoreMinimal.h"

// Finds games on the local network. A listening server or host sends a small UDP
// announcement every two seconds; the Join screen listens and shows who answered.
namespace GoffLan
{
    struct FServer
    {
        FString Name, Version, Host;
        int32 Port = 7777, Players = 0, Max = 16;
        double Seen = 0;
    };
    // Called once a world is accepting players (the host or the headless server).
    void StartAnnouncing();
    // Used by the menu while it shows the server list.
    void StartListening();
    void StopListening();
    // Servers heard in the last few seconds.
    TArray<FServer> Servers();
}
