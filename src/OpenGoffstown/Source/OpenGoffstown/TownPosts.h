#pragma once
#include "CoreMinimal.h"

struct FTownPost { const TCHAR* Number; double X,Y,Z,Yaw; const TCHAR* Street; };
inline constexpr FTownPost TownPosts[] = {
#include "NeighborhoodMail.inc"
};
