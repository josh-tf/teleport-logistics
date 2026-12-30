#pragma once
#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "FGSaveInterface.h"
#include "TeleportLogisticsTypes.h"
#include "TeleportLogisticsSettings.h"
#include "Core/TeleportLogisticsScheduler.h"
#include "TeleportLogisticsSubsystem.generated.h"

class ATeleportLogisticsBuilding;
class ATeleportLogisticsEndpoint;
class ATeleportLogisticsHub;

// Success is decided by comparing these against what the subsystem returned, so both
// sides must name the same constant rather than repeat the prose.
namespace TeleportLogisticsResult
{
inline const FText BufferBusy = NSLOCTEXT("TeleportLogistics", "BufferBusy", "The endpoint is transferring. Try again.");
inline const FText BufferEmpty = NSLOCTEXT("TeleportLogistics", "BufferEmpty", "This endpoint is empty.");
inline const FText BufferCollected = NSLOCTEXT("TeleportLogistics", "BufferCollected", "Buffered items moved to your inventory.");
inline const FText BufferPartlyCollected = NSLOCTEXT("TeleportLogistics", "BufferPartlyCollected", "Your inventory filled up. Some items are still buffered.");
inline const FText BufferNotItems = NSLOCTEXT("TeleportLogistics", "BufferNotItems", "Only item endpoints can be emptied by hand.");
inline const FText FlushedFluid = NSLOCTEXT("TeleportLogistics", "FlushedFluid", "Local fluid buffer flushed. Attached pipes are unchanged.");
inline const FText FlushBlockedFluid = NSLOCTEXT("TeleportLogistics", "FlushBlockedFluid", "Disable the fluid endpoint before flushing its local buffer.");
inline const FText EndpointSaved = NSLOCTEXT("TeleportLogistics", "EndpointSaved", "Endpoint saved.");
inline const FText HubIconSaved = NSLOCTEXT("TeleportLogistics", "HubIconSaved", "Hub icon saved.");
inline const FText HubRenamed = NSLOCTEXT("TeleportLogistics", "HubRenamed", "Hub renamed. Connections are unchanged.");
inline const FText RoutePaused = NSLOCTEXT("TeleportLogistics", "RoutePaused", "Route paused; output buffers can drain.");
inline const FText RouteResumed = NSLOCTEXT("TeleportLogistics", "RouteResumed", "Route resumed.");
inline const FText RouteRenamed = NSLOCTEXT("TeleportLogistics", "RouteRenamed", "Route renamed without disconnecting endpoints.");
inline const FText RouteMoved = NSLOCTEXT("TeleportLogistics", "RouteMoved", "Route moved to the other channel. Its teleporters stay connected.");
inline const FText RouteCleared = NSLOCTEXT("TeleportLogistics", "RouteCleared", "Route buffers cleared. Attached belts and pipes are unchanged.");
inline const FText FluidReset = NSLOCTEXT("TeleportLogistics", "FluidReset", "Fluid type reset. Connected pipes must also contain the new fluid or be empty.");
inline const FText RouteRemoved = NSLOCTEXT("TeleportLogistics", "RouteRemoved", "Unused route removed.");
}

UCLASS()
class TELEPORTLOGISTICS_API ATeleportLogisticsSubsystem : public AModSubsystem, public IFGSaveInterface
{
    GENERATED_BODY()
  public:
    ATeleportLogisticsSubsystem();
    static ATeleportLogisticsSubsystem *Get(UWorld *World);
    static FCriticalSection Mutex;
    virtual void Tick(float Dt) override;
    virtual bool ShouldSave_Implementation() const override
    {
        return true;
    }
    virtual bool NeedTransform_Implementation() override
    {
        return false;
    }
    void Register(ATeleportLogisticsBuilding *Building);
    void Unregister(ATeleportLogisticsBuilding *Building, bool Dismantled = false);
    // These methods are called on the server game thread with Mutex held by RCO.
    FText Configure(ATeleportLogisticsEndpoint *Endpoint, FGuid Channel, const FString &RouteName,
                      const FString &Label);
    FText RenameHub(ATeleportLogisticsHub *Hub, const FString &Name);
    FText Control(ATeleportLogisticsHub *Hub, FGuid Route, const FString &Action, const FString &Name);
    FTeleportLogisticsSnapshot Snapshot(const ATeleportLogisticsBuilding *Context, FGuid Channel, FGuid Route,
                                        int32 Page, int32 PortalPage) const;
    /** The icon of the hub this channel belongs to; unset for Default, or a hub that is gone. */
    FPersistentGlobalIconId NetworkIcon(FGuid Channel) const;
    bool ChannelEmpty(FGuid Channel) const;
    bool Managed(FGuid Channel) const;
    void InvalidateMap()
    {
        MapDirty = true;
    }
    /** The one channel whose hub and endpoints are on the map, or unset for all. An invalid id is Default. The host's,
     *  for this session: it is not saved. */
    const TOptional<FGuid> &GetMapFilter() const { return MapFilter; }
    void SetMapFilter(const TOptional<FGuid> &Channel)
    {
        MapFilter = Channel;
        MapDirty = true;
    }
    /** Hubs and endpoints chosen for the map, and how many there would be without the limit. */
    int32 MapShown = 0;
    int32 MapWanted = 0;
    static bool ValidName(const FString &Name);
    /** Called as a blueprint is placed, in the world or in a designer. Each copy of a hub
     *  gets a new identity and new route ids, and the endpoints placed with it follow. */
    void AdoptBlueprint(ATeleportLogisticsBuilding *Building);
    /** Sets the look-at route text of every endpoint in this building's designer. */
    static void RefreshDesignPaths(const ATeleportLogisticsBuilding *Member);
    UPROPERTY(SaveGame)
    TArray<FTeleportLogisticsChannel> Channels;
    UPROPERTY(SaveGame)
    TArray<FTeleportLogisticsRoute> Routes;

  private:
    struct FRouteRuntime
    {
        TArray<TWeakObjectPtr<ATeleportLogisticsEndpoint>> Inputs;
        TArray<TWeakObjectPtr<ATeleportLogisticsEndpoint>> Outputs;
        teleport_logistics::Cursor Cursor;
        std::vector<teleport_logistics::Budget> InputBudgets, OutputBudgets;
    };
    TMap<FGuid, FRouteRuntime> Index;
    TMap<FGuid, TWeakObjectPtr<ATeleportLogisticsBuilding>> Buildings;
    // Routes of dismantled endpoints, removed in Reindex if nothing else uses them.
    TSet<FGuid> OrphanCandidates;
    // One blueprint placement's route ids, old to new. A placement spawns all its buildings
    // in one call, so Tick clears these before the next placement can begin.
    TMap<FGuid, FGuid> BlueprintRouteIds;
    TArray<TWeakObjectPtr<ATeleportLogisticsEndpoint>> AwaitingBlueprintHub;
    FTeleportLogisticsSnapshot DesignSnapshot(const ATeleportLogisticsBuilding *Context, FGuid Channel, FGuid Route,
                                              FTeleportLogisticsSnapshot S) const;
    bool Dirty = true;
    bool MapDirty = true;
    FTeleportLogisticsMapPolicy MapPolicy;
    double NextMapPolicyPoll = 0.0;
    TOptional<FGuid> MapFilter;
    /** Markers to add or rename, a few each tick. */
    TSet<TWeakObjectPtr<ATeleportLogisticsBuilding>> MapPending;
    double MapRetryAt = 0.0; // world time; set when a marker could not be added yet
    void RefreshMap();
    void UpdateMarkers();
    void Reindex();
};
