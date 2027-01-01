#include "TeleportLogisticsSubsystem.h"
#include "TeleportLogisticsBuilding.h"
#include "TeleportLogisticsTravel.h"
#include "TeleportLogisticsSettings.h"
#include "Algo/Count.h"
#include "Subsystem/SubsystemActorManager.h"
#include "Misc/ScopeLock.h"
#include "TeleportLogisticsLog.h"
#include "Buildables/FGBuildableBlueprintDesigner.h"

#define LOCTEXT_NAMESPACE "TeleportLogistics"

namespace
{
// Per channel, not for the network: a snapshot carries one channel's routes, and 256 of them
// with long names come close to the 64 KB one RPC can carry. The RouteLimit text names it.
constexpr int32 MaxChannelRoutes = 256;
// The hubs that share a Blueprint Designer with Member. Designer contents are not in the
// network's directory, so the designer's own list is the only index of them.
TArray<ATeleportLogisticsHub *> DesignHubs(const ATeleportLogisticsBuilding *Member)
{
    TArray<ATeleportLogisticsHub *> Hubs;
    if (const auto *Designer = Member ? Member->GetBlueprintDesigner() : nullptr)
        for (AFGBuildable *Buildable : Designer->GetBuildablesInBlueprintDesigner())
            if (auto *Hub = Cast<ATeleportLogisticsHub>(Buildable); IsValid(Hub) && !Hub->GetIsDismantled())
                Hubs.Add(Hub);
    return Hubs;
}
ATeleportLogisticsHub *DesignHub(const ATeleportLogisticsBuilding *Member, FGuid Channel)
{
    if (!Channel.IsValid())
        return nullptr;
    for (auto *Hub : DesignHubs(Member))
        if (Hub->TeleporterId == Channel)
            return Hub;
    return nullptr;
}
FTeleportLogisticsRoute *DesignRoute(const ATeleportLogisticsBuilding *Member, FGuid Id, ATeleportLogisticsHub **Owner = nullptr)
{
    if (!Id.IsValid())
        return nullptr;
    for (auto *Hub : DesignHubs(Member))
        if (auto *Route = Hub->DesignRoutes.FindByPredicate([Id](const auto &R) { return R.Id == Id; }))
        {
            if (Owner)
                *Owner = Hub;
            return Route;
        }
    return nullptr;
}
// Names are the players' own; only the words around them are translated.
FText ChannelText(const FTeleportLogisticsChannel *Channel)
{
    return Channel ? FText::FromString(Channel->Name) : LOCTEXT("DefaultChannel", "Default");
}
FText RoutePathText(const FText &Channel, const FString &Route)
{
    return FText::Format(INVTEXT("{0} / {1}"), Channel, FText::FromString(Route));
}
bool SameText(const FText &A, const FText &B)
{
    return A.ToString().Equals(B.ToString(), ESearchCase::CaseSensitive);
}
FString DesignChannelName(const ATeleportLogisticsHub *Hub)
{
    return Hub->DesignChannel.IsEmpty() ? FString::Printf(TEXT("Hub %s"), *Hub->TeleporterId.ToString().Left(8))
                                        : Hub->DesignChannel;
}
TArray<ATeleportLogisticsEndpoint *> DesignEndpoints(const ATeleportLogisticsBuilding *Member)
{
    TArray<ATeleportLogisticsEndpoint *> Endpoints;
    if (const auto *Designer = Member ? Member->GetBlueprintDesigner() : nullptr)
        for (AFGBuildable *Buildable : Designer->GetBuildablesInBlueprintDesigner())
            if (auto *E = Cast<ATeleportLogisticsEndpoint>(Buildable); IsValid(E) && !E->GetIsDismantled())
                Endpoints.Add(E);
    return Endpoints;
}
} // namespace

FCriticalSection ATeleportLogisticsSubsystem::Mutex;
ATeleportLogisticsSubsystem::ATeleportLogisticsSubsystem()
{
    ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer;
    PrimaryActorTick.bCanEverTick = true;
    // Every frame: at 20 a second the 64-item buffers capped an endpoint at 76,800/min.
    PrimaryActorTick.TickInterval = 0.f;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}
ATeleportLogisticsSubsystem *ATeleportLogisticsSubsystem::Get(UWorld *World)
{
    auto *Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
    return Manager ? Manager->GetSubsystemActor<ATeleportLogisticsSubsystem>() : nullptr;
}
bool ATeleportLogisticsSubsystem::ValidName(const FString &Name)
{
    if (Name.IsEmpty() || Name.Len() > 64 || Name != Name.TrimStartAndEnd())
        return false;
    for (TCHAR C : Name)
        if (C < 32 || C == 127)
            return false;
    return true;
}
void ATeleportLogisticsSubsystem::Register(ATeleportLogisticsBuilding *Building)
{
    // Designer templates never join the live network; see BeginPlay.
    if (Building->IsBuildableInsideBlueprintDesigner())
        return;
    FScopeLock Lock(&Mutex);
    if (const auto *Existing = Buildings.Find(Building->TeleporterId))
    {
        if (Existing->IsValid() && Existing->Get() != Building)
        {
            const FGuid Displaced = Building->TeleporterId;
            Building->TeleporterId = FGuid::NewGuid();
            // A hub displaced by anything other than another hub takes its saved
            // channel and routes with it. Left behind, they key on an id no hub
            // owns, and no hub can rename, pause or delete them again.
            if (Cast<ATeleportLogisticsHub>(Building) && !Cast<ATeleportLogisticsHub>(Existing->Get()))
            {
                for (auto &Route : Routes)
                    if (Route.Channel == Displaced)
                        Route.Channel = Building->TeleporterId;
                for (auto &Channel : Channels)
                    if (Channel.Id == Displaced)
                        Channel.Id = Building->TeleporterId;
            }
        }
    }
    Buildings.Add(Building->TeleporterId, Building);
    // Before the first transport tick copies them, so a loaded input keeps its route's pin and pause.
    if (auto *E = Cast<ATeleportLogisticsEndpoint>(Building))
        if (const auto *Route = Routes.FindByPredicate([E](const auto &R) { return R.Id == E->RouteId; }))
        {
            E->RouteFluid = Route->Fluid;
            E->RoutePaused = Route->Paused;
        }
    if (auto *Hub = Cast<ATeleportLogisticsHub>(Building))
    {
        if (!Channels.ContainsByPredicate([&](const auto &C) { return C.Id == Hub->TeleporterId; }))
        {
            FTeleportLogisticsChannel Channel;
            Channel.Id = Hub->TeleporterId;
            Channel.Name = FString::Printf(TEXT("Hub %s"), *Hub->TeleporterId.ToString().Left(8));
            // A hub placed from a blueprint brings the name it was given in the designer.
            // Hub names are unique, so a second copy becomes "Name 2", and so on.
            if (!Hub->DesignChannel.IsEmpty())
            {
                const auto Taken = [this](const FString &Name) {
                    return Name.Equals(TEXT("Default"), ESearchCase::IgnoreCase) ||
                           Channels.ContainsByPredicate([&](const auto &C) { return C.Name.Equals(Name, ESearchCase::IgnoreCase); });
                };
                Channel.Name = Hub->DesignChannel;
                for (int32 N = 2; Taken(Channel.Name); ++N)
                    Channel.Name = FString::Printf(TEXT("%s %d"), *Hub->DesignChannel.Left(58), N);
                Hub->Label = Channel.Name;
            }
            Channels.Add(Channel);
        }
        // No limit check: Configure held these to one channel's limit in the designer, and the
        // endpoints placed with the hub already use their ids, so none may be left out.
        for (FTeleportLogisticsRoute Route : Hub->DesignRoutes)
        {
            // Only if AdoptBlueprint never ran: the endpoints cannot follow, but two hubs
            // must never share a route.
            if (Routes.ContainsByPredicate([&](const auto &R) { return R.Id == Route.Id; }))
                Route.Id = FGuid::NewGuid();
            Route.Channel = Hub->TeleporterId;
            Route.Fluid = nullptr;
            Routes.Add(Route);
        }
        if (!Hub->DesignChannel.IsEmpty() || !Hub->DesignRoutes.IsEmpty())
        {
            Hub->DesignChannel.Reset();
            Hub->DesignRoutes.Reset();
            Hub->ForceNetUpdate();
        }
    }
    Dirty = true;
    MapDirty = true;
}
void ATeleportLogisticsSubsystem::AdoptBlueprint(ATeleportLogisticsBuilding *Building)
{
    FScopeLock Lock(&Mutex);
    if (auto *Hub = Cast<ATeleportLogisticsHub>(Building))
    {
        // Every copy needs its own identity: a second placement, or two copies in one
        // designer, would otherwise share a channel and its routes.
        Hub->TeleporterId = FGuid::NewGuid();
        for (auto &Route : Hub->DesignRoutes)
        {
            const FGuid New = FGuid::NewGuid();
            BlueprintRouteIds.Add(Route.Id, New);
            Route.Id = New;
            Route.Channel = Hub->TeleporterId;
        }
        AwaitingBlueprintHub.RemoveAll([this](const TWeakObjectPtr<ATeleportLogisticsEndpoint> &Weak) {
            auto *E = Weak.Get();
            if (!E)
                return true;
            const FGuid *New = BlueprintRouteIds.Find(E->RouteId);
            if (New)
                E->RouteId = *New;
            return New != nullptr;
        });
        UE_LOG(LogTeleportLogistics, Verbose, TEXT("TeleportLogistics: blueprint hub %s adopted %d routes"), *Hub->GetName(),
               Hub->DesignRoutes.Num());
    }
    else if (auto *E = Cast<ATeleportLogisticsEndpoint>(Building); E && E->RouteId.IsValid())
    {
        // A live route (Default or a hub already in the world) stays as it is.
        if (Routes.ContainsByPredicate([E](const auto &R) { return R.Id == E->RouteId; }))
            return;
        if (const FGuid *New = BlueprintRouteIds.Find(E->RouteId))
            E->RouteId = *New;
        else
            AwaitingBlueprintHub.Add(E); // Its hub has not been placed yet.
    }
    if (Building->IsBuildableInsideBlueprintDesigner())
        RefreshDesignPaths(Building);
}
void ATeleportLogisticsSubsystem::RefreshDesignPaths(const ATeleportLogisticsBuilding *Member)
{
    const auto *Network = Member ? Get(Member->GetWorld()) : nullptr;
    for (auto *E : DesignEndpoints(Member))
    {
        FText Path;
        ATeleportLogisticsHub *Owner = nullptr;
        if (const auto *Route = DesignRoute(Member, E->RouteId, &Owner))
            Path = RoutePathText(FText::FromString(DesignChannelName(Owner)), Route->Name);
        else if (const auto *Live = Network ? Network->Routes.FindByPredicate([E](const auto &R) { return R.Id == E->RouteId; })
                                            : nullptr)
        {
            const auto *Channel = Network->Channels.FindByPredicate([Live](const auto &C) { return C.Id == Live->Channel; });
            Path = RoutePathText(ChannelText(Channel), Live->Name);
        }
        if (!SameText(E->RoutePath, Path))
        {
            E->RoutePath = Path;
            E->ForceNetUpdate();
        }
    }
}
void ATeleportLogisticsSubsystem::Unregister(ATeleportLogisticsBuilding *Building, bool Dismantled)
{
    // Nor may one unregister the real building whose identity it was copied from.
    if (Building->IsBuildableInsideBlueprintDesigner())
        return;
    FScopeLock Lock(&Mutex);
    Buildings.Remove(Building->TeleporterId);
    // Keep saved channel records during world teardown. Only dismantling removes them.
    if (Cast<ATeleportLogisticsHub>(Building) && (Dismantled || Building->GetIsDismantled()))
    {
        Routes.RemoveAll([&](const auto &R) { return R.Channel == Building->TeleporterId; });
        Channels.RemoveAll([&](const auto &C) { return C.Id == Building->TeleporterId; });
    }
    // A route outlives its last endpoint otherwise, and only a powered hub can delete one,
    // so a hubless network dismantling and rebuilding endpoints walked towards the 256
    // route ceiling with nothing to show for it. Same rule as the hub branch above: world
    // teardown keeps the record, dismantling reclaims it. Reindex checks whether anything
    // still uses the route: a pass over every building here, once per endpoint, made
    // dismantling a large blueprint cost endpoints x buildings in one frame.
    if (const auto *E = Cast<ATeleportLogisticsEndpoint>(Building);
        E && E->RouteId.IsValid() && (Dismantled || Building->GetIsDismantled()))
        OrphanCandidates.Add(E->RouteId);
    Dirty = true;
    MapDirty = true;
}
void ATeleportLogisticsSubsystem::Reindex()
{
    TSet<FGuid> Live;
    Live.Reserve(Routes.Num());
    for (const auto &Route : Routes)
        Live.Add(Route.Id);
    for (auto It = Index.CreateIterator(); It; ++It)
    {
        if (!Live.Contains(It.Key()))
        {
            It.RemoveCurrent();
            continue;
        }
        It.Value().Inputs.Reset();
        It.Value().Outputs.Reset();
    }
    for (auto &Pair : Buildings)
        if (auto *E = Cast<ATeleportLogisticsEndpoint>(Pair.Value.Get()); E && E->DirectoryActive())
        {
            // A route deleted under an endpoint leaves no runtime entry behind.
            if (!E->RouteId.IsValid() || !Live.Contains(E->RouteId))
                continue;
            auto &Runtime = Index.FindOrAdd(E->RouteId);
            (E->Input ? Runtime.Inputs : Runtime.Outputs).Add(E);
        }
    // Index now holds every active endpoint, so a dismantled endpoint's route with no
    // entry left is unused.
    for (const FGuid &Id : OrphanCandidates)
        if (const auto *Runtime = Index.Find(Id); !Runtime || (Runtime->Inputs.IsEmpty() && Runtime->Outputs.IsEmpty()))
        {
            Routes.RemoveAll([&](const auto &R) { return R.Id == Id; });
            Index.Remove(Id);
        }
    OrphanCandidates.Reset();
    for (auto &Pair : Index)
    {
        // Stable registration order is not guaranteed across save loads.
        auto Sort = [](const auto &A, const auto &B) {
            return A->TeleporterId < B->TeleporterId;
        };
        Pair.Value.Inputs.Sort(Sort);
        Pair.Value.Outputs.Sort(Sort);
        Pair.Value.InputBudgets.resize(Pair.Value.Inputs.Num());
        Pair.Value.OutputBudgets.resize(Pair.Value.Outputs.Num());
    }
    Dirty = false;
}
void ATeleportLogisticsSubsystem::RefreshMap()
{
    // A marker the map manager keeps refusing would otherwise rebuild every label every frame: retries wait a second.
    if (!MapDirty || GetWorld()->GetTimeSeconds() < MapRetryAt)
        return;
    TArray<TWeakObjectPtr<ATeleportLogisticsBuilding>> Remove;
    {
        FScopeLock Lock(&Mutex);
        MapDirty = false;
        TMap<FGuid, int32> RouteIndices, ChannelIndices;
        RouteIndices.Reserve(Routes.Num());
        for (int32 I = 0; I < Routes.Num(); ++I)
            RouteIndices.Add(Routes[I].Id, I);
        ChannelIndices.Reserve(Channels.Num());
        for (int32 I = 0; I < Channels.Num(); ++I)
            ChannelIndices.Add(Channels[I].Id, I);
        if (MapFilter && MapFilter->IsValid() && !ChannelIndices.Contains(*MapFilter))
            MapFilter.Reset(); // its hub was dismantled
        // Hubs first, then endpoints, each by id so the same ones stay when over the limit.
        TArray<FGuid> Chosen, Endpoints;
        for (const auto &Pair : Buildings)
        {
            const auto *Building = Pair.Value.Get();
            if (!Building || !Building->DirectoryActive())
                continue;
            if (const auto *Endpoint = Cast<ATeleportLogisticsEndpoint>(Building))
            {
                const int32 *RouteIndex = RouteIndices.Find(Endpoint->RouteId);
                if (MapPolicy.Endpoints && (!MapFilter || (RouteIndex && Routes[*RouteIndex].Channel == *MapFilter)))
                    Endpoints.Add(Pair.Key);
            }
            else if (MapPolicy.Hubs && (!MapFilter || Pair.Key == *MapFilter))
                Chosen.Add(Pair.Key);
        }
        MapWanted = Chosen.Num() + Endpoints.Num();
        MapShown = FMath::Min(MapWanted, MapPolicy.Limit);
        if (MapShown < MapWanted)
        {
            Chosen.Sort();
            Endpoints.Sort();
        }
        Chosen.Append(Endpoints);
        Chosen.SetNum(MapShown);
        const TSet<FGuid> Selected(Chosen);
        UE_LOG(LogTeleportLogistics, Verbose, TEXT("Map: %d of %d markers"), MapShown, MapWanted);
        // A hub cannot be dismantled while endpoints use its channel. Clients have no
        // subsystem to ask, so each hub carries the answer.
        TSet<FGuid> UsedChannels;
        for (const auto &Pair : Buildings)
            if (const auto *E = Cast<ATeleportLogisticsEndpoint>(Pair.Value.Get()); E && E->DirectoryActive())
                if (const int32 *RouteIndex = RouteIndices.Find(E->RouteId))
                    UsedChannels.Add(Routes[*RouteIndex].Channel);
        for (const auto &Pair : Buildings)
        {
            auto *Building = Pair.Value.Get();
            if (!Building)
                continue;
            if (auto *Hub = Cast<ATeleportLogisticsHub>(Building);
                Hub && Hub->ChannelInUse != UsedChannels.Contains(Hub->TeleporterId))
            {
                Hub->FlushNetDormancy();
                Hub->ChannelInUse = !Hub->ChannelInUse;
                Hub->ForceNetUpdate();
            }
            const bool Allowed = Selected.Contains(Pair.Key);
            Building->SetMapMarkerAllowed(Allowed);
            if (!Allowed && Building->HasRepresentation())
                Remove.Add(Building);
            FText Text;
            if (auto *Endpoint = Cast<ATeleportLogisticsEndpoint>(Building))
            {
                FText RoutePath;
                if (const int32 *RouteIndex = RouteIndices.Find(Endpoint->RouteId))
                {
                    const auto &Route = Routes[*RouteIndex];
                    const int32 *ChannelIndex = ChannelIndices.Find(Route.Channel);
                    // The look-at panel shows this without the medium and direction,
                    // which the building's own name already carries.
                    RoutePath = RoutePathText(ChannelText(ChannelIndex ? &Channels[*ChannelIndex] : nullptr), Route.Name);
                    if (Route.Paused)
                        RoutePath = FText::Format(LOCTEXT("PathPaused", "{0} [PAUSED]"), RoutePath);
                }
                const bool Items = Endpoint->Medium == ETeleportLogisticsMedium::Items;
                const FText Kind = Items ? (Endpoint->Input ? LOCTEXT("MapItemsInput", "Item Teleporter (In)") : LOCTEXT("MapItemsOutput", "Item Teleporter (Out)"))
                                         : (Endpoint->Input ? LOCTEXT("MapFluidInput", "Fluid Teleporter (In)") : LOCTEXT("MapFluidOutput", "Fluid Teleporter (Out)"));
                if (Allowed)
                    Text = FText::Format(Endpoint->Enabled ? INVTEXT("{0} / {1} / {2}") : LOCTEXT("MapDisabled", "{0} / {1} [DISABLED] / {2}"),
                                     RoutePath.IsEmpty() ? LOCTEXT("Unassigned", "Unassigned") : RoutePath, Kind,
                                     FText::FromString(Building->Label));
                // Replicated, and a rename or pause reaches here without anything else waking the endpoint.
                if (!SameText(RoutePath, Endpoint->RoutePath))
                {
                    Endpoint->FlushNetDormancy();
                    Endpoint->RoutePath = MoveTemp(RoutePath);
                    Endpoint->ForceNetUpdate();
                }
            }
            else if (Allowed)
            {
                Text = LOCTEXT("TitleHub", "Teleporter Hub");
                if (const int32 *ChannelIndex = ChannelIndices.Find(Building->TeleporterId))
                    Text = RoutePathText(Text, Channels[*ChannelIndex].Name);
            }
            if (!Allowed)
                continue;
            // Only markers whose text changed. Every placement, toggle and rename marks
            // the map, and updating every marker for each one cost a pass over the network.
            if (SameText(Text, Building->MapLabel) && Building->HasRepresentation())
                continue;
            Building->MapLabel = MoveTemp(Text);
            MapPending.Add(Building);
        }
    }
    // Manager callbacks must never run inside the transport lock. Retry if world setup is incomplete.
    ATeleportLogisticsTravelHub::RefreshHubNames(Channels);
    for (const auto &Weak : Remove)
        if (auto *Building = Weak.Get())
            Building->RemoveAsRepresentation();
    if (!ATeleportLogisticsTravelHub::RefreshMapMarkers(GetWorld(), MapPolicy.Personnel))
    {
        MapDirty = true;
        MapRetryAt = GetWorld()->GetTimeSeconds() + 1.0;
    }
}
void ATeleportLogisticsSubsystem::UpdateMarkers()
{
    // Spread over ticks: every marker is a widget on an open map, and a large network adds thousands on load.
    int32 Left = 100;
    for (auto It = MapPending.CreateIterator(); It && Left > 0; ++It, --Left)
    {
        auto *Building = It->Get();
        It.RemoveCurrent();
        // It may have been dismantled, or left out by a newer setting, since it was queued.
        if (!Building || !Building->IsMapMarkerAllowed() || !Building->DirectoryActive())
            continue;
        if (!Building->UpdateRepresentation())
        {
            // Cleared so the next pass retries this marker.
            Building->MapLabel = FText::GetEmpty();
            MapDirty = true;
            MapRetryAt = GetWorld()->GetTimeSeconds() + 1.0;
        }
    }
}
void ATeleportLogisticsSubsystem::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!HasAuthority())
        return;
    if (!BlueprintRouteIds.IsEmpty() || !AwaitingBlueprintHub.IsEmpty())
    {
        FScopeLock Lock(&Mutex);
        // An endpoint still waiting was built on a design route whose hub was left out of
        // the blueprint. Leave it unassigned rather than holding an id nothing owns.
        for (const auto &Weak : AwaitingBlueprintHub)
            if (auto *E = Weak.Get())
                E->RouteId.Invalidate();
        AwaitingBlueprintHub.Reset();
        BlueprintRouteIds.Reset();
    }
    ATeleportLogisticsEndpoint::LogThroughput = UTeleportLogisticsConfig::LogThroughput(this);
    if (GetWorld()->GetTimeSeconds() >= NextMapPolicyPoll)
    {
        NextMapPolicyPoll = GetWorld()->GetTimeSeconds() + 1.0;
        const auto Current = UTeleportLogisticsConfig::MapPolicy(this);
        if (!(Current == MapPolicy))
        {
            MapPolicy = Current;
            MapDirty = true;
            MapRetryAt = 0.0;
        }
    }
    RefreshMap();
    UpdateMarkers();
    FScopeLock Lock(&Mutex);
    if (Dirty)
        Reindex();
    // Each input keeps its route's pause and fluid pin, so its tick need not search the routes
    // for them. Copied after the transfers, which can pin the route, and under this lock.
    const auto CopyState = [](const FTeleportLogisticsRoute &Route, const FRouteRuntime &Runtime) {
        for (const auto &Input : Runtime.Inputs)
            if (auto *E = Input.Get())
            {
                E->RouteFluid = Route.Fluid;
                E->RoutePaused = Route.Paused;
            }
    };
    for (auto &Route : Routes)
    {
        auto *Runtime = Index.Find(Route.Id);
        if (Route.Paused || !Runtime)
        {
            Route.UnitsPerMinute = 0;
            if (Runtime)
                CopyState(Route, *Runtime);
            continue;
        }
        // No rate of its own: each tick an input may send what it holds and an output
        // may take what it has room for. A disabled, empty or full port gets nothing,
        // so the scheduler skips it.
        for (int32 I = 0; I < Runtime->Inputs.Num(); ++I)
        {
            auto *E = Runtime->Inputs[I].Get();
            Runtime->InputBudgets[I].credit = E && E->Enabled ? E->Buffered() : 0;
        }
        for (int32 I = 0; I < Runtime->Outputs.Num(); ++I)
        {
            auto *E = Runtime->Outputs[I].Get();
            Runtime->OutputBudgets[I].credit = E && E->Enabled ? FMath::Max(0, E->Capacity() - E->Buffered()) : 0;
        }
        const int64 Transferred = teleport_logistics::distribute(
            Runtime->InputBudgets, Runtime->OutputBudgets, Runtime->Cursor,
            // 16 items a call rather than one: the cursor keeps outputs taking turns across
            // frames, and a fast route made one call per item.
            Route.Medium == ETeleportLogisticsMedium::Items ? 16 : 1000,
            [&](std::size_t I, std::size_t O, int64 Requested) -> int64 {
                auto *Source = Runtime->Inputs[I].Get();
                auto *Dest = Runtime->Outputs[O].Get();
                if (!Source || !Dest || Source == Dest || Source->IsAboutToBeDismantled() ||
                    Dest->IsAboutToBeDismantled() || Source->Cargo.IsEmpty())
                    return 0;
                auto &Head = Source->Cargo[0];
                const auto Type = Head.Item.GetItemClass();
                if (Route.Medium == ETeleportLogisticsMedium::Fluid)
                {
                    if ((Route.Fluid && Route.Fluid != Type) ||
                        (!Dest->Cargo.IsEmpty() && Dest->Cargo[0].Item.GetItemClass() != Type))
                        return 0;
                }
                // Requested is already within Dest's room: its budget was set from it this
                // tick, and nothing else writes Dest->Cargo while the mutex is held.
                const int32 Amount = FMath::Min(static_cast<int32>(Requested), Head.NumItems);
                if (Amount <= 0)
                    return 0;
                FInventoryStack Moved = Head;
                Moved.NumItems = Amount;
                if (Route.Medium == ETeleportLogisticsMedium::Fluid)
                {
                    Route.Fluid = Type;
                    if (Dest->Cargo.IsEmpty())
                        Dest->Cargo.Add(Moved);
                    else
                        Dest->Cargo[0].NumItems += Amount;
                    Dest->CargoCount += Amount;
                }
                else
                    Dest->Stow(Moved);
                Head.NumItems -= Amount;
                Source->CargoCount -= Amount;
                if (Head.NumItems == 0)
                    Source->Cargo.RemoveAt(0);
                return Amount;
            });
        CopyState(Route, *Runtime);
        const double InstantRate = Dt > 0 ? Transferred * 60.0 / Dt : 0;
        Route.UnitsPerMinute = FMath::Lerp(Route.UnitsPerMinute, InstantRate, 1.0 - FMath::Exp(-Dt / 2.0));
    }
}
bool ATeleportLogisticsSubsystem::Managed(FGuid Channel) const
{
    const auto *Ref = Buildings.Find(Channel);
    const auto *Hub = Ref ? Cast<ATeleportLogisticsHub>(Ref->Get()) : nullptr;
    return Hub && Hub->ControlPowered();
}
bool ATeleportLogisticsSubsystem::ChannelEmpty(FGuid Channel) const
{
    TSet<FGuid> ChannelRoutes;
    for (const auto &Route : Routes)
        if (Route.Channel == Channel)
            ChannelRoutes.Add(Route.Id);
    if (ChannelRoutes.IsEmpty())
        return true;
    for (const auto &Pair : Buildings)
        if (const auto *E = Cast<ATeleportLogisticsEndpoint>(Pair.Value.Get()); E && E->DirectoryActive())
            if (ChannelRoutes.Contains(E->RouteId))
                return false;
    return true;
}
FText ATeleportLogisticsSubsystem::Configure(ATeleportLogisticsEndpoint *E, FGuid Channel, const FString &Name,
                                   const FString &Label)
{
    if (!E || !ValidName(Name) || !ValidName(Label))
        return LOCTEXT("BadName", "Use names of 1–64 characters without leading/trailing spaces.");
    if (E->IoInFlight)
        return LOCTEXT("EndpointTransferring", "Endpoint is transferring. Disable it, then change its route.");
    // A hub in the same designer keeps its routes on itself until the blueprint is placed.
    if (auto *Hub = E->IsBuildableInsideBlueprintDesigner() ? DesignHub(E, Channel) : nullptr)
    {
        auto *Route = Hub->DesignRoutes.FindByPredicate([&](const auto &R) { return R.Name.Equals(Name, ESearchCase::IgnoreCase); });
        if (Route && Route->Medium != E->Medium)
            return LOCTEXT("NameOtherType", "That name belongs to a different transport type. Choose another route.");
        if (!Route)
        {
            if (Hub->DesignRoutes.Num() >= MaxChannelRoutes)
                return LOCTEXT("RouteLimit", "Up to 256 routes are supported per channel. Remove unused routes at a hub.");
            FTeleportLogisticsRoute New;
            New.Id = FGuid::NewGuid();
            New.Channel = Hub->TeleporterId;
            New.Name = Name;
            New.Medium = E->Medium;
            Route = &Hub->DesignRoutes.Add_GetRef(New);
        }
        E->FlushNetDormancy();
        E->RouteId = Route->Id;
        E->Label = Label;
        RefreshDesignPaths(E);
        E->ForceNetUpdate();
        return TeleportLogisticsResult::EndpointSaved;
    }
    if (Channel.IsValid() && !Channels.ContainsByPredicate([&](const auto &C) { return C.Id == Channel; }))
        return LOCTEXT("ChannelGone", "Channel no longer exists.");
    FTeleportLogisticsRoute *Route = Routes.FindByPredicate(
        [&](const auto &R) { return R.Channel == Channel && R.Name.Equals(Name, ESearchCase::IgnoreCase); });
    if (Route && Route->Medium != E->Medium)
        return LOCTEXT("NameOtherType", "That name belongs to a different transport type. Choose another route.");
    if ((!Route || Route->Id != E->RouteId) && !E->Cargo.IsEmpty())
        return LOCTEXT("DrainFirst", "Drain the endpoint before changing its route.");
    if (!Route)
    {
        if (int32(Algo::CountIf(Routes, [&](const auto &R) { return R.Channel == Channel; })) >= MaxChannelRoutes)
            return LOCTEXT("RouteLimit", "Up to 256 routes are supported per channel. Remove unused routes at a hub.");
        FTeleportLogisticsRoute New;
        New.Id = FGuid::NewGuid();
        New.Channel = Channel;
        New.Name = Name;
        New.Medium = E->Medium;
        Route = &Routes.Add_GetRef(New);
    }
    E->FlushNetDormancy();
    E->RouteId = Route->Id;
    // Now rather than at the next transport tick, so the input never pulls in a fluid its
    // new route refuses, or anything while the route is paused.
    E->RouteFluid = Route->Fluid;
    E->RoutePaused = Route->Paused;
    E->Label = Label;
    if (E->IsBuildableInsideBlueprintDesigner())
        RefreshDesignPaths(E); // RefreshMap passes designer contents by.
    E->ForceNetUpdate();
    Dirty = true;
    MapDirty = true;
    return TeleportLogisticsResult::EndpointSaved;
}
FPersistentGlobalIconId ATeleportLogisticsSubsystem::NetworkIcon(FGuid Channel) const
{
    FScopeLock Lock(&Mutex);
    const auto *Found = Buildings.Find(Channel);
    const auto *Hub = Found ? Cast<ATeleportLogisticsHub>(Found->Get()) : nullptr;
    return Hub ? Hub->NetworkIcon : FPersistentGlobalIconId();
}
FText ATeleportLogisticsSubsystem::RenameHub(ATeleportLogisticsHub *Hub, const FString &Name)
{
    // Designers have no power, and the name only matters once the blueprint is placed,
    // where a clash is resolved with a number.
    if (Hub && Hub->IsBuildableInsideBlueprintDesigner())
    {
        if (!ValidName(Name) || Name.Equals(TEXT("Default"), ESearchCase::IgnoreCase))
            return LOCTEXT("BadHubName", "Choose a unique hub name (1–64 characters).");
        if (DesignHubs(Hub).ContainsByPredicate(
                [&](const auto *Other) { return Other != Hub && Other->DesignChannel.Equals(Name, ESearchCase::IgnoreCase); }))
            return LOCTEXT("HubNameUsed", "That hub name is already used.");
        Hub->FlushNetDormancy();
        Hub->DesignChannel = Name;
        Hub->Label = Name;
        RefreshDesignPaths(Hub);
        Hub->ForceNetUpdate();
        return TeleportLogisticsResult::HubRenamed;
    }
    if (!Hub || !Hub->ControlPowered())
        return LOCTEXT("PowerHubControls", "Power the hub to use its management controls.");
    if (!ValidName(Name) || Name.Equals(TEXT("Default"), ESearchCase::IgnoreCase))
        return LOCTEXT("BadHubName", "Choose a unique hub name (1–64 characters).");
    if (Channels.ContainsByPredicate([&](const auto &C) {
            return C.Id != Hub->TeleporterId && C.Name.Equals(Name, ESearchCase::IgnoreCase);
        }))
        return LOCTEXT("HubNameUsed", "That hub name is already used.");
    auto *Channel = Channels.FindByPredicate([&](const auto &C) { return C.Id == Hub->TeleporterId; });
    if (!Channel)
        return LOCTEXT("HubRegistering", "Hub is still registering. Try again.");
    Channel->Name = Name;
    MapDirty = true;
    Hub->FlushNetDormancy();
    Hub->Label = Name;
    Hub->ForceNetUpdate();
    return TeleportLogisticsResult::HubRenamed;
}
FText ATeleportLogisticsSubsystem::Control(ATeleportLogisticsHub *Hub, FGuid Id, const FString &Action, const FString &Name)
{
    if (Hub && Hub->IsBuildableInsideBlueprintDesigner())
    {
        auto *R = Hub->DesignRoutes.FindByPredicate([&](const auto &Route) { return Route.Id == Id; });
        if (!R)
            return LOCTEXT("DefaultRoutesInWorld", "Default routes are managed from a hub in the world, not in a blueprint.");
        if (Action == TEXT("pause"))
        {
            Hub->FlushNetDormancy(); // Not replicated, but the snapshot reads it.
            R->Paused = !R->Paused;
            return R->Paused ? TeleportLogisticsResult::RoutePaused : TeleportLogisticsResult::RouteResumed;
        }
        if (Action == TEXT("rename"))
        {
            if (!ValidName(Name))
                return LOCTEXT("BadRouteName", "Enter a valid route name.");
            if (Hub->DesignRoutes.ContainsByPredicate(
                    [&](const auto &Other) { return Other.Id != R->Id && Other.Name.Equals(Name, ESearchCase::IgnoreCase); }))
                return LOCTEXT("RouteNameUsed", "Route name is already used.");
            R->Name = Name;
            RefreshDesignPaths(Hub);
            return TeleportLogisticsResult::RouteRenamed;
        }
        if (Action == TEXT("reset-fluid"))
        {
            R->Fluid = nullptr; // Nothing flows in a designer, so there is nothing to drain.
            return TeleportLogisticsResult::FluidReset;
        }
        if (Action == TEXT("delete"))
        {
            if (DesignEndpoints(Hub).ContainsByPredicate([Id](const auto *E) { return E->RouteId == Id; }))
                return LOCTEXT("RouteHasEndpoints", "Move or dismantle attached endpoints before deleting a route.");
            Hub->DesignRoutes.RemoveAll([Id](const auto &Other) { return Other.Id == Id; });
            return TeleportLogisticsResult::RouteRemoved;
        }
        return LOCTEXT("UnknownAction", "Unknown action.");
    }
    if (!Hub || !Hub->ControlPowered())
        return LOCTEXT("PowerHubRoutes", "Power the hub to manage routes.");
    auto *R = Routes.FindByPredicate([&](const auto &Route) {
        return Route.Id == Id && (Route.Channel == Hub->TeleporterId || !Route.Channel.IsValid());
    });
    if (!R)
        return LOCTEXT("SelectOwnRoute", "Select a route belonging to this hub or Default.");
    if (Action == TEXT("pause"))
    {
        R->Paused = !R->Paused;
        MapDirty = true;
        return R->Paused ? TeleportLogisticsResult::RoutePaused : TeleportLogisticsResult::RouteResumed;
    }
    if (Action == TEXT("rename"))
    {
        if (!ValidName(Name))
            return LOCTEXT("BadRouteName", "Enter a valid route name.");
        if (Routes.ContainsByPredicate([&](const auto &Other) {
                return Other.Id != R->Id && Other.Channel == R->Channel &&
                       Other.Name.Equals(Name, ESearchCase::IgnoreCase);
            }))
            return LOCTEXT("RouteNameUsed", "Route name is already used.");
        R->Name = Name;
        MapDirty = true;
        return TeleportLogisticsResult::RouteRenamed;
    }
    if (Action == TEXT("move"))
    {
        // Name carries the channel's id. Endpoints hold only the route's id, so they follow it.
        FGuid Channel;
        if (!FGuid::Parse(Name, Channel) ||
            (Channel.IsValid() && !Channels.ContainsByPredicate([&](const auto &C) { return C.Id == Channel; })))
            return LOCTEXT("ChannelGone", "Channel no longer exists.");
        if (Channel == R->Channel)
            return TeleportLogisticsResult::RouteMoved;
        if (Routes.ContainsByPredicate([&](const auto &Other) {
                return Other.Channel == Channel && Other.Name.Equals(R->Name, ESearchCase::IgnoreCase);
            }))
            return LOCTEXT("MoveNameUsed", "That channel already has a route with this name. Rename one of them first.");
        if (int32(Algo::CountIf(Routes, [&](const auto &Other) { return Other.Channel == Channel; })) >= MaxChannelRoutes)
            return LOCTEXT("RouteLimit", "Up to 256 routes are supported per channel. Remove unused routes at a hub.");
        R->Channel = Channel;
        MapDirty = true;
        return TeleportLogisticsResult::RouteMoved;
    }
    if (Action == TEXT("clear"))
    {
        if (!R->Paused)
            return LOCTEXT("PauseBeforeClear", "Pause the route before clearing its buffers.");
        TArray<ATeleportLogisticsEndpoint *> Members;
        for (const auto &P : Buildings)
            if (auto *E = Cast<ATeleportLogisticsEndpoint>(P.Value.Get()); E && E->RouteId == Id)
            {
                // An output mid-push still counts on what it holds.
                if (E->IoInFlight)
                    return TeleportLogisticsResult::BufferBusy;
                Members.Add(E);
            }
        for (auto *E : Members)
        {
            E->Cargo.Reset();
            E->CargoCount = 0;
        }
        return TeleportLogisticsResult::RouteCleared;
    }
    if (Action == TEXT("reset-fluid"))
    {
        if (R->Medium != ETeleportLogisticsMedium::Fluid)
            return LOCTEXT("OnlyFluidReset", "Only fluid routes can reset their fluid type.");
        for (const auto &P : Buildings)
            if (auto *E = Cast<ATeleportLogisticsEndpoint>(P.Value.Get()))
                if (E->RouteId == Id && (E->Enabled || !E->Cargo.IsEmpty() || E->IoInFlight))
                    return LOCTEXT("DrainBeforeReset", "Disable and drain every endpoint before resetting the fluid type.");
        R->Fluid = nullptr;
        return TeleportLogisticsResult::FluidReset;
    }
    if (Action == TEXT("delete"))
    {
        for (const auto &P : Buildings)
            if (auto *E = Cast<ATeleportLogisticsEndpoint>(P.Value.Get()))
                if (E->RouteId == Id)
                    return LOCTEXT("RouteHasEndpoints", "Move or dismantle attached endpoints before deleting a route.");
        Routes.RemoveAll([&](const auto &Other) { return Other.Id == Id; });
        Dirty = true;
        MapDirty = true;
        return TeleportLogisticsResult::RouteRemoved;
    }
    return LOCTEXT("UnknownAction", "Unknown action.");
}
FTeleportLogisticsSnapshot ATeleportLogisticsSubsystem::Snapshot(const ATeleportLogisticsBuilding *Context, FGuid Channel,
                                                                  FGuid Route, int32 Page, int32 PortalPage) const
{
    FTeleportLogisticsSnapshot S;
    S.Channels = Channels;
    S.Channels.RemoveAll([this](const auto& C){const auto* B=Buildings.Find(C.Id);return !B || !B->IsValid() || !B->Get()->DirectoryActive();});
    // Only the routes the window can show: the chosen channel's, the context's own
    // channel's, its assigned route and the selected route.
    FGuid Home = Channel, AssignedId;
    if (const auto *E = Cast<ATeleportLogisticsEndpoint>(Context))
    {
        if (const auto *Assigned = Routes.FindByPredicate([E](const FTeleportLogisticsRoute &R) { return R.Id == E->RouteId; }))
        {
            Home = Assigned->Channel;
            AssignedId = Assigned->Id;
        }
    }
    else if (Context)
        Home = Context->TeleporterId;
    // The window's own channel is sent unasked only to save it a second request, so leave
    // it out where two channels' routes together could pass what one RPC can carry.
    if (int32(Algo::CountIf(Routes, [&](const auto &R) { return R.Channel == Channel || R.Channel == Home; })) > MaxChannelRoutes)
        Home = Channel;
    S.Channel = Channel;
    TMap<FGuid, int32> RouteIndices;
    for (const auto &Source : Routes)
        if (Source.Channel == Channel || Source.Channel == Home || Source.Id == Route || Source.Id == AssignedId)
        {
            RouteIndices.Add(Source.Id, S.Routes.Num());
            auto &R = S.Routes.Add_GetRef(Source);
            R.Fluid = nullptr; // The window never shows it, and a class reference sends its path.
            R.Inputs = R.Outputs = 0;
            R.CanResetFluid = R.Medium == ETeleportLogisticsMedium::Fluid;
        }
    for (const auto &Pair : Buildings)
        if (const auto *E = Cast<ATeleportLogisticsEndpoint>(Pair.Value.Get()); E && E->DirectoryActive())
            if (const auto *I = RouteIndices.Find(E->RouteId))
            {
                auto &R = S.Routes[*I];
                if (E->Input)
                    ++R.Inputs;
                else
                    ++R.Outputs;
                R.CanResetFluid &= !E->Enabled && E->Cargo.IsEmpty() && !E->IoInFlight;
                R.CanClear |= R.Paused && !E->Cargo.IsEmpty();
            }
    FTeleportLogisticsChannel Default;
    Default.Name = TEXT("Default");
    S.Channels.Insert(Default, 0);
    // Only a chosen route's endpoints are ever shown, and only a hub window shows them.
    // Building the whole directory regardless meant every endpoint panel paid for a pass
    // over every endpoint on the map, a linear channel search and a route-path string
    // each, and a sort that allocated two strings per comparison, all of it discarded by
    // the caller.
    TArray<FTeleportLogisticsEndpointView> All;
    if (Route.IsValid())
        for (const auto &Pair : Buildings)
            if (auto *E = Cast<ATeleportLogisticsEndpoint>(Pair.Value.Get());
                E && E->DirectoryActive() && E->RouteId == Route)
            {
                FTeleportLogisticsEndpointView V;
                V.Id = E->TeleporterId;
                V.Route = E->RouteId;
                V.Name = E->Label;
                V.Location = E->GetActorLocation();
                V.Input = E->Input;
                V.Medium = E->Medium;
                V.Enabled = E->Enabled;
                V.Buffered = E->Buffered();
                All.Add(V);
            }
    All.Sort([](const auto &A, const auto &B) { return A.Id < B.Id; });
    S.TotalEndpoints = All.Num();
    S.Page = FMath::Clamp(Page, 0, FMath::Max(0, (All.Num() - 1) / S.PageSize));
    for (int32 I = S.Page * S.PageSize; I < FMath::Min(All.Num(), (S.Page + 1) * S.PageSize); ++I)
        S.Endpoints.Add(All[I]);
    if (Cast<ATeleportLogisticsHub>(Context))
    {
        // Default lists those without a hub. One whose hub is gone has no HubNetwork.
        TArray<const ATeleportLogisticsTravelHub *> Portals;
        for (const auto &Entry : ATeleportLogisticsTravelHub::Live())
            if (const auto *Portal = Entry.Value.Get(); Portal && Portal->DirectoryActive() && Portal->GetWorld() == GetWorld() &&
                                                        (Portal->HubNetwork.IsEmpty() ? FGuid() : Portal->HubChannel) == Channel)
                Portals.Add(Portal);
        Portals.Sort([](const auto &A, const auto &B) {
            const int32 C = A.HubName.Compare(B.HubName, ESearchCase::IgnoreCase);
            return C == 0 ? A.HubId < B.HubId : C < 0;
        });
        S.PortalsListed = true;
        S.TotalPortals = Portals.Num();
        S.PortalPage = FMath::Clamp(PortalPage, 0, FMath::Max(0, (Portals.Num() - 1) / S.PageSize));
        for (int32 I = S.PortalPage * S.PageSize; I < FMath::Min(Portals.Num(), (S.PortalPage + 1) * S.PageSize); ++I)
            // Its network is the channel asked for, so it is left out to keep the reply small.
            S.Portals.Add_GetRef(Portals[I]->Describe()).Network.Empty();
    }
    // Default is synthetic, so the count reports the hubs that exist.
    S.Message = FText::Format(LOCTEXT("NetworkOnline", "Network online · Channels: {0} · Routes: {1}"), S.Channels.Num() - 1,
                              Routes.Num());
    return Context && Context->IsBuildableInsideBlueprintDesigner() ? DesignSnapshot(Context, Channel, Route, MoveTemp(S)) : S;
}
FTeleportLogisticsSnapshot ATeleportLogisticsSubsystem::DesignSnapshot(const ATeleportLogisticsBuilding *Context, FGuid Channel,
                                                                        FGuid Route, FTeleportLogisticsSnapshot S) const
{
    // The live network's channels stay listed, so a blueprint can still feed a route that
    // already exists in the world. The designer's own hubs are added after them.
    const TArray<ATeleportLogisticsHub *> Hubs = DesignHubs(Context);
    const TArray<ATeleportLogisticsEndpoint *> Members = DesignEndpoints(Context);
    FGuid Home = Cast<ATeleportLogisticsHub>(Context) ? Context->TeleporterId : FGuid();
    if (const auto *E = Cast<ATeleportLogisticsEndpoint>(Context))
        if (const auto *Assigned = DesignRoute(Context, E->RouteId))
            Home = Assigned->Channel;
    for (const auto *Hub : Hubs)
    {
        FTeleportLogisticsChannel C;
        C.Id = Hub->TeleporterId;
        C.Name = DesignChannelName(Hub);
        S.Channels.Add(C);
        if (Hub->TeleporterId != Channel && Hub->TeleporterId != Home &&
            !Hub->DesignRoutes.ContainsByPredicate([Route](const auto &R) { return R.Id == Route; }))
            continue;
        for (const auto &Source : Hub->DesignRoutes)
        {
            auto &R = S.Routes.Add_GetRef(Source);
            R.Fluid = nullptr;
            R.Channel = Hub->TeleporterId;
            R.Inputs = R.Outputs = 0;
            R.CanResetFluid = R.Medium == ETeleportLogisticsMedium::Fluid;
            for (const auto *E : Members)
                if (E->RouteId == R.Id)
                    ++(E->Input ? R.Inputs : R.Outputs);
        }
    }
    // A designer route's endpoints, for a hub window; a live route's are in the world.
    if (Route.IsValid() && DesignRoute(Context, Route))
    {
        S.Endpoints.Reset();
        for (const auto *E : Members)
            if (E->RouteId == Route)
            {
                FTeleportLogisticsEndpointView V;
                V.Id = E->TeleporterId;
                V.Route = E->RouteId;
                V.Name = E->Label;
                V.Location = E->GetActorLocation();
                V.Input = E->Input;
                V.Medium = E->Medium;
                V.Enabled = E->Enabled;
                S.Endpoints.Add(V);
            }
        S.TotalEndpoints = 0; // all of them are here, so there are no pages to turn
        S.Page = 0;
    }
    S.Message = LOCTEXT("BlueprintDesign",
                "Blueprint design. Hub names and routes set here are copied with the blueprint, and each placed copy gets a channel of its own.");
    return S;
}

#undef LOCTEXT_NAMESPACE
