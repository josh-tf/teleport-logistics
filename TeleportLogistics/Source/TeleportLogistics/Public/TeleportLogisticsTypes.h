#pragma once
#include "CoreMinimal.h"
#include "TeleportLogisticsTypes.generated.h"

/** A number for display: the player's decimal mark, no digit grouping. */
inline FText TeleportLogisticsNumber(double Value, int32 Decimals = 0)
{
    FNumberFormattingOptions Options;
    Options.SetUseGrouping(false).SetMinimumFractionalDigits(Decimals).SetMaximumFractionalDigits(Decimals);
    return FText::AsNumber(Value, &Options);
}

UENUM(BlueprintType)
enum class ETeleportLogisticsMedium : uint8
{
    Items,
    Fluid
};

USTRUCT(BlueprintType)
struct FTeleportLogisticsChannel
{
    GENERATED_BODY()
    UPROPERTY(SaveGame, BlueprintReadOnly)
    FGuid Id;
    UPROPERTY(SaveGame, BlueprintReadOnly)
    FString Name;
};

USTRUCT(BlueprintType)
struct FTeleportLogisticsRoute
{
    GENERATED_BODY()
    UPROPERTY(SaveGame, BlueprintReadOnly)
    FGuid Id;
    UPROPERTY(SaveGame, BlueprintReadOnly)
    FGuid Channel;
    UPROPERTY(SaveGame, BlueprintReadOnly)
    FString Name;
    UPROPERTY(SaveGame, BlueprintReadOnly)
    ETeleportLogisticsMedium Medium = ETeleportLogisticsMedium::Items;
    UPROPERTY(SaveGame, BlueprintReadOnly)
    bool Paused = false;
    UPROPERTY(SaveGame)
    TSubclassOf<class UFGItemDescriptor> Fluid;
    UPROPERTY(BlueprintReadOnly)
    double UnitsPerMinute = 0;
    UPROPERTY(BlueprintReadOnly)
    int32 Inputs = 0;
    UPROPERTY(BlueprintReadOnly)
    int32 Outputs = 0;
    UPROPERTY(BlueprintReadOnly)
    bool CanResetFluid = false;
    UPROPERTY(BlueprintReadOnly)
    bool CanClear = false;
};

USTRUCT()
struct FTeleportLogisticsEndpointView
{
    GENERATED_BODY()
    UPROPERTY()
    FGuid Id;
    UPROPERTY()
    FGuid Route;
    UPROPERTY()
    FString Name;
    UPROPERTY()
    FVector Location = FVector::ZeroVector;
    UPROPERTY()
    bool Input = true;
    UPROPERTY()
    ETeleportLogisticsMedium Medium = ETeleportLogisticsMedium::Items;
    UPROPERTY()
    bool Enabled = true;
    UPROPERTY()
    int32 Buffered = 0;
};

USTRUCT()
struct FTeleportLogisticsTravelDestination
{
    GENERATED_BODY()
    UPROPERTY()
    FGuid Id;
    UPROPERTY()
    FString Name;
    UPROPERTY()
    FString Network;
    UPROPERTY()
    int32 IconId = INDEX_NONE;
    UPROPERTY()
    FVector Location = FVector::ZeroVector;
    UPROPERTY()
    bool Powered = false;
    UPROPERTY()
    bool Available = false;
};

USTRUCT()
struct FTeleportLogisticsSnapshot
{
    GENERATED_BODY()
    // Echoed by the owning player's RCO so a delayed reply cannot update a
    // different TeleportLogistics window that was opened in the meantime.
    UPROPERTY()
    FGuid Context;
    UPROPERTY()
    TObjectPtr<AActor> ContextActor = nullptr;
    UPROPERTY()
    uint32 RequestId = 0;
    UPROPERTY()
    TArray<FTeleportLogisticsChannel> Channels;
    // The channel these routes were asked for. Routes holds that channel's routes, the
    // context's own channel's (a hub's, or an endpoint's assigned route's) if both fit in one
    // channel's limit, the assigned route and the selected route, not the whole network.
    UPROPERTY()
    FGuid Channel;
    UPROPERTY()
    TArray<FTeleportLogisticsRoute> Routes;
    UPROPERTY()
    TArray<FTeleportLogisticsEndpointView> Endpoints;
    // For a hub window: the channel's Personnel Teleporters. PortalsListed tells an empty list
    // from one that was not asked for.
    UPROPERTY()
    TArray<FTeleportLogisticsTravelDestination> Portals;
    UPROPERTY()
    bool PortalsListed = false;
    UPROPERTY()
    int32 TotalPortals = 0;
    UPROPERTY()
    int32 PortalPage = 0;
    // Of endpoints and of Personnel Teleporters. A page of each and a full channel of routes,
    // all with long names, still fit the 64 KB one RPC can carry.
    static constexpr int32 PageSize = 32;
    UPROPERTY()
    int32 TotalEndpoints = 0;
    UPROPERTY()
    int32 Page = 0;
    UPROPERTY()
    FText Message;
    UPROPERTY()
    bool ContextAvailable = false;
    UPROPERTY()
    bool HubPowered = false;
    UPROPERTY()
    bool EndpointEnabled = false;
    UPROPERTY()
    int32 Buffered = 0;
    UPROPERTY()
    int32 Capacity = 0;
    UPROPERTY()
    FGuid AssignedRoute;
    UPROPERTY()
    FString ContextLabel;
    UPROPERTY()
    uint32 MutationRevision = 0;
    UPROPERTY()
    bool MutationSucceeded = false;
    // The last action's result. Apart from Message, so a window reopened later shows the
    // network status rather than an old result.
    UPROPERTY()
    FText MutationMessage;
};
