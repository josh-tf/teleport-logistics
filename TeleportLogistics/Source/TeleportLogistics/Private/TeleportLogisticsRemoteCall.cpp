#include "TeleportLogisticsRemoteCall.h"
#include "TeleportLogisticsLog.h"
#include "TeleportLogisticsBuilding.h"
#include "TeleportLogisticsSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Misc/ScopeLock.h"

#define LOCTEXT_NAMESPACE "TeleportLogistics"

void UTeleportLogisticsRemoteCall::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UTeleportLogisticsRemoteCall, Registered);
}
FText UTeleportLogisticsRemoteCall::ContextError(ATeleportLogisticsBuilding *Context) const
{
    if (!IsValid(Context))
        return LOCTEXT("WaitPlaced", "Waiting for the placed teleporter to reach the server…");
    const auto *Controller = GetOwnerPlayerController();
    const auto *Player = GetOwnerPlayerCharacter();
    if (!Player && Controller)
        Player = Cast<AFGCharacterPlayer>(Controller->GetPawn());
    if (!Player)
        return LOCTEXT("WaitPlayer", "Waiting for the player connection…");
    if (!Context->HasAuthority() || Context->GetWorld() != Player->GetWorld())
        return LOCTEXT("WaitInstance", "Waiting for the server's teleporter instance…");
    if (Context->IsAboutToBeDismantled() || Context->GetIsDismantled())
        return LOCTEXT("DismantledClose", "This teleporter is being dismantled. Close this window.");
    // Match reach to the visible building, not its placement pivot. Creative
    // camera/extended native use distance must not be mistaken for a bad RCO.
    const FBox Bounds = Context->GetComponentsBoundingBox(true);
    const FVector Position = Player->GetPawnViewLocation();
    const double DistanceSquared = Bounds.IsValid ? Bounds.ComputeSquaredDistanceToPoint(Position)
        : FVector::DistSquared(Position, Context->GetActorLocation());
    const double Reach = FMath::Max(1500.0, double(Player->GetUseDistance()) + 300.0);
    if (Position.ContainsNaN() || !FMath::IsFinite(DistanceSquared) || DistanceSquared > FMath::Square(Reach))
        return LOCTEXT("OutOfRange", "Outside interaction range. Move closer to the teleporter building.");
    return FText();
}
bool UTeleportLogisticsRemoteCall::RateLimit(bool Mutation)
{
    double &Previous = Mutation ? LastWrite : LastRead;
    const double Now = FPlatformTime::Seconds();
    if (Now - Previous < (Mutation ? 0.15 : 0.25))
        return false;
    Previous = Now;
    return true;
}
bool UTeleportLogisticsRemoteCall::WriteAllowed(ATeleportLogisticsBuilding *Context)
{
    if (!ValidateContext(Context))
        return false;
    if (RateLimit(true))
        return true;
    // Dropped silently, the window waited out its 8 s confirmation timeout and then
    // reported an error for what was only a quick second click.
    Result(Context, LOCTEXT("TooManyChanges", "Too many changes at once. Try again."), false);
    return false;
}
bool UTeleportLogisticsRemoteCall::ServerSnapshot_Validate(ATeleportLogisticsBuilding *, FGuid, FGuid, int32 Page, int32 PortalPage, uint32)
{
    return Page >= 0 && Page <= 16384 && PortalPage >= 0 && PortalPage <= 16384;
}
void UTeleportLogisticsRemoteCall::ServerSnapshot_Implementation(ATeleportLogisticsBuilding *Context, FGuid Channel, FGuid Route,
                                                     int32 Page, int32 PortalPage, uint32 RequestId)
{
    if (!RateLimit(false))
        return;
    FTeleportLogisticsSnapshot S;
    S.Context = IsValid(Context) ? Context->TeleporterId : FGuid();
    S.RequestId = RequestId;
    S.ContextActor = Context;
    const FText Error = ContextError(Context);
    if (!Error.IsEmpty())
    {
        S.Message = Error;
        UE_LOG(LogTeleportLogistics, Verbose, TEXT("TeleportLogistics snapshot rejected for %s: %s"), *GetNameSafe(Context), *Error.ToString());
        ClientSnapshot(S);
        return;
    }
    Context->EnsureNetworkRegistration();
    if (auto *Network = ATeleportLogisticsSubsystem::Get(Context->GetWorld()))
    {
        FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
        S = Network->Snapshot(Context, Channel, Route, Page, PortalPage);
        S.ContextAvailable = true;
        S.ContextLabel = Context->Label;
        if (auto *E = Cast<ATeleportLogisticsEndpoint>(Context))
        {
            S.AssignedRoute = E->RouteId;
            S.EndpointEnabled = E->Enabled;
            S.Buffered = E->Buffered();
            S.Capacity = E->Capacity();
        }
        if (auto *Hub = Cast<ATeleportLogisticsHub>(Context))
        {
            // A designer has no power, and its hub only edits what the blueprint will carry.
            S.HubPowered = Hub->IsBuildableInsideBlueprintDesigner() || Hub->ControlPowered();
            if (Hub->IsBuildableInsideBlueprintDesigner())
                S.ContextLabel = Hub->DesignChannel.IsEmpty() ? Hub->Label : Hub->DesignChannel;
            // The name the rest of the network shows for this hub. A new hub's label is
            // still the building's display name until the player renames it.
            if (const auto *Channel = Network->Channels.FindByPredicate(
                    [Hub](const FTeleportLogisticsChannel &C) { return C.Id == Hub->TeleporterId; }))
                S.ContextLabel = Channel->Name;
            if (!S.HubPowered)
            {
                S.Endpoints.Reset();
                S.Portals.Reset();
                S.TotalEndpoints = S.TotalPortals = 0;
                S.Message = LOCTEXT("HubNeedsPower",
                "Connect power to unlock the directory and route controls. Transport continues without hub power.");
            }
        }
        else
        {
            S.Endpoints.Reset();
            S.TotalEndpoints = 0;
        }
        if (MessageContext == Context->TeleporterId)
        {
            S.MutationRevision = MutationRevision;
            S.MutationSucceeded = MutationSucceeded;
            S.MutationMessage = LastMessage;
        }
    }
    else
        S.Message = LOCTEXT("NetworkLoading", "Teleporter network is still loading.");
    S.Context = IsValid(Context) ? Context->TeleporterId : FGuid();
    S.RequestId = RequestId;
    S.ContextActor = Context;
    ClientSnapshot(S);
}
bool UTeleportLogisticsRemoteCall::ServerConfigure_Validate(ATeleportLogisticsEndpoint *, FGuid, const FString &Route,
                                                const FString &Label)
{
    return Route.Len() <= 64 && Label.Len() <= 64;
}
void UTeleportLogisticsRemoteCall::ServerConfigure_Implementation(ATeleportLogisticsEndpoint *E, FGuid Channel, const FString &Route,
                                                      const FString &Label)
{
    if (!WriteAllowed(E))
        return;
    if (auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
    {
        FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
        const FText Message = Network->Configure(E, Channel, Route, Label);
        Result(E, Message, Message.EqualTo(TeleportLogisticsResult::EndpointSaved));
    }
}
bool UTeleportLogisticsRemoteCall::ServerToggle_Validate(ATeleportLogisticsEndpoint *)
{
    return true;
}
void UTeleportLogisticsRemoteCall::ServerToggle_Implementation(ATeleportLogisticsEndpoint *E)
{
    if (!WriteAllowed(E))
        return;
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    E->FlushNetDormancy();
    E->Enabled = !E->Enabled;
    E->ForceNetUpdate();
    if (auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
        Network->InvalidateMap();
    Result(E, E->Enabled ? LOCTEXT("EndpointEnabled", "Endpoint enabled.") : LOCTEXT("EndpointDisabled", "Endpoint disabled. Contents are retained."),
           true);
}
bool UTeleportLogisticsRemoteCall::ServerFlushFluid_Validate(ATeleportLogisticsEndpoint *)
{
    return true;
}
void UTeleportLogisticsRemoteCall::ServerFlushFluid_Implementation(ATeleportLogisticsEndpoint *E)
{
    if (!WriteAllowed(E))
        return;
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    if (E->Medium != ETeleportLogisticsMedium::Fluid || E->Enabled || E->IoInFlight)
    {
        Result(E, TeleportLogisticsResult::FlushBlockedFluid, false);
        return;
    }
    E->Cargo.Reset();
    E->CargoCount = 0;
    Result(E, TeleportLogisticsResult::FlushedFluid, true);
}
bool UTeleportLogisticsRemoteCall::ServerTakeBuffer_Validate(ATeleportLogisticsEndpoint *)
{
    return true;
}
void UTeleportLogisticsRemoteCall::ServerTakeBuffer_Implementation(ATeleportLogisticsEndpoint *E)
{
    if (!WriteAllowed(E))
        return;
    auto *Player = GetOwnerPlayerCharacter();
    if (!Player)
        if (const auto *Controller = GetOwnerPlayerController())
            Player = Cast<AFGCharacterPlayer>(Controller->GetPawn());
    auto *Inventory = Player ? Player->GetInventory() : nullptr;
    if (!Inventory)
        return;
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    if (E->Medium != ETeleportLogisticsMedium::Items)
    {
        Result(E, TeleportLogisticsResult::BufferNotItems, false);
        return;
    }
    if (E->IoInFlight)
    {
        Result(E, TeleportLogisticsResult::BufferBusy, false);
        return;
    }
    if (E->Cargo.IsEmpty())
    {
        Result(E, TeleportLogisticsResult::BufferEmpty, false);
        return;
    }
    // Move what fits and keep the remainder buffered, so a full inventory never
    // destroys items. The mutex makes this atomic against the transport tick.
    TArray<FInventoryStack> Remaining;
    for (const FInventoryStack &Stack : E->Cargo)
    {
        const int32 Added = Inventory->AddStack(Stack, true);
        if (Added < Stack.NumItems)
        {
            FInventoryStack Leftover = Stack;
            Leftover.NumItems = Stack.NumItems - FMath::Max(Added, 0);
            Remaining.Add(Leftover);
        }
    }
    const bool Complete = Remaining.IsEmpty();
    E->Cargo = MoveTemp(Remaining);
    E->CargoCount = E->CountCargo();
    Result(E, Complete ? TeleportLogisticsResult::BufferCollected
                       : TeleportLogisticsResult::BufferPartlyCollected, true);
}
bool UTeleportLogisticsRemoteCall::ServerRenameHub_Validate(ATeleportLogisticsHub *, const FString &Name)
{
    return Name.Len() <= 64;
}
void UTeleportLogisticsRemoteCall::ServerRenameHub_Implementation(ATeleportLogisticsHub *Hub, const FString &Name)
{
    if (!WriteAllowed(Hub))
        return;
    if (auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
    {
        FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
        const FText Message = Network->RenameHub(Hub, Name);
        Result(Hub, Message, Message.EqualTo(TeleportLogisticsResult::HubRenamed));
    }
}
bool UTeleportLogisticsRemoteCall::ServerSetHubIcon_Validate(ATeleportLogisticsHub *, int32 IconId)
{
    return IconId >= INDEX_NONE;
}
void UTeleportLogisticsRemoteCall::ServerSetHubIcon_Implementation(ATeleportLogisticsHub *Hub, int32 IconId)
{
    if (!WriteAllowed(Hub))
        return;
    if (!Hub->IsBuildableInsideBlueprintDesigner() && !Hub->ControlPowered())
    {
        Result(Hub, LOCTEXT("PowerHubControls", "Power the hub to use its management controls."), false);
        return;
    }
    FPersistentGlobalIconId Icon;
    if (!TeleportLogisticsIcons::Persistent(Hub->GetWorld(), IconId, Icon))
    {
        Result(Hub, LOCTEXT("TravelIconGone", "This icon is unavailable. Choose another sign icon."), false);
        return;
    }
    Hub->FlushNetDormancy();
    {
        FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
        Hub->NetworkIcon = Icon;
    }
    Hub->ForceNetUpdate();
    if (auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
        Network->InvalidateMap(); // the next pass hands it to the Personnel Teleporters
    Result(Hub, TeleportLogisticsResult::HubIconSaved, true);
}
bool UTeleportLogisticsRemoteCall::ServerControl_Validate(ATeleportLogisticsHub *, FGuid, const FString &Action, const FString &Name)
{
    return Action.Len() <= 32 && Name.Len() <= 64 &&
           (Action == TEXT("pause") || Action == TEXT("rename") || Action == TEXT("reset-fluid") ||
            Action == TEXT("move") || Action == TEXT("clear") || Action == TEXT("delete"));
}
void UTeleportLogisticsRemoteCall::ServerControl_Implementation(ATeleportLogisticsHub *Hub, FGuid Route, const FString &Action,
                                                    const FString &Name)
{
    if (!WriteAllowed(Hub) || Action.Len() > 32 || Name.Len() > 64)
        return;
    if (auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
    {
        FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
        const FText Message = Network->Control(Hub, Route, Action, Name);
        const bool Success =
            Message.EqualTo(TeleportLogisticsResult::RoutePaused) || Message.EqualTo(TeleportLogisticsResult::RouteResumed) ||
            Message.EqualTo(TeleportLogisticsResult::RouteRenamed) ||
            Message.EqualTo(TeleportLogisticsResult::RouteMoved) || Message.EqualTo(TeleportLogisticsResult::RouteCleared) ||
            Message.EqualTo(TeleportLogisticsResult::FluidReset) ||
            Message.EqualTo(TeleportLogisticsResult::RouteRemoved);
        Result(Hub, Message, Success);
    }
}
void UTeleportLogisticsRemoteCall::ClientSnapshot_Implementation(const FTeleportLogisticsSnapshot &Snapshot)
{
    OnSnapshot.Broadcast(Snapshot);
}

void UTeleportLogisticsRemoteCall::Result(ATeleportLogisticsBuilding *Context, const FText &Message, bool Succeeded)
{
    MessageContext = Context->TeleporterId;
    LastMessage = Message;
    MutationSucceeded = Succeeded;
    ++MutationRevision;
}

bool UTeleportLogisticsRemoteCall::ServerPasteRoute_Validate(ATeleportLogisticsEndpoint *, FGuid Route)
{
    return Route.IsValid();
}
void UTeleportLogisticsRemoteCall::ServerPasteRoute_Implementation(ATeleportLogisticsEndpoint *Endpoint, FGuid Route)
{
    if (WriteAllowed(Endpoint))
        PasteRoute(Endpoint, Route);
}
void UTeleportLogisticsRemoteCall::PasteRoute(ATeleportLogisticsEndpoint *Endpoint, FGuid Route)
{
    auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld());
    if (!Network)
        return;
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    const auto *Source = Network->Routes.FindByPredicate([Route](const FTeleportLogisticsRoute &R) { return R.Id == Route; });
    if (!Source || Source->Medium != Endpoint->Medium)
    {
        Result(Endpoint, LOCTEXT("PasteUnavailable", "Copied route is unavailable or uses a different transport type."), false);
        return;
    }
    const FText Error = Network->Configure(Endpoint, Source->Channel, Source->Name, Endpoint->Label);
    Result(Endpoint, Error.EqualTo(TeleportLogisticsResult::EndpointSaved) ? LOCTEXT("RoutePasted", "Route settings pasted.") : Error,
           Error.EqualTo(TeleportLogisticsResult::EndpointSaved));
}

#undef LOCTEXT_NAMESPACE
