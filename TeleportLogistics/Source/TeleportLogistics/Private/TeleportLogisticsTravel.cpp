#include "TeleportLogisticsTravel.h"
#include "TeleportLogisticsAsset.h"
#include "TeleportLogisticsNameplate.h"
#include "TeleportLogisticsSubsystem.h"
#include "TeleportLogisticsSettings.h"
#include "FGActorRepresentationManager.h"
#include "Engine/Engine.h"
#include "TeleportLogisticsLog.h"
#include "FGPowerConnectionComponent.h"
#include "FGIconDatabaseSubsystem.h"
#include "FGPowerInfoComponent.h"
#include "FGCharacterPlayer.h"
#include "FGHealthComponent.h"
#include "FGPlayerController.h"
#include "FGUseableInterface.h"
#include "Engine/Texture2D.h"
#include "Hologram/FGFactoryHologram.h"
#include "Engine/StaticMesh.h"
#include "FGAttachmentPointComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/WorldPartitionStreamingSourceComponent.h"
#include "WorldPartition/WorldPartitionSubsystem.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

#define LOCTEXT_NAMESPACE "TeleportLogistics"

TMap<FGuid, TWeakObjectPtr<ATeleportLogisticsTravelHub>> &ATeleportLogisticsTravelHub::Live()
{
    // Function-local so there is no static initialisation order to reason about.
    static TMap<FGuid, TWeakObjectPtr<ATeleportLogisticsTravelHub>> Registry;
    return Registry;
}
ATeleportLogisticsTravelHub::ATeleportLogisticsTravelHub()
{
    bReplicates = true;
    mIsUseable = true;
    mInteractWidgetSoftClass = UTeleportLogisticsTravelWidget::StaticClass();
    mHologramClass = AFGFactoryHologram::StaticClass();
    mDisplayName = NSLOCTEXT("TeleportLogistics", "PersonnelHub", "Personnel Teleporter");
    mDescription =
        NSLOCTEXT("TeleportLogistics", "PersonnelHubDesc",
                  "Travel between powered Personnel Teleporters. Open the destination directory with Use.");
    mAllowColoring = true;
    // Patterns render through MI_TeleporterFactory, a child of the game's own factory base,
    // so the Customizer applies to these the way it does to stock machines.
    mAllowPatterning = true;
    mShouldApplyCustomizationData = true;
    mPowerConsumption = 50;
    mFactoryTickFunction.bCanEverTick = true;
    // Matches ATeleportLogisticsBuilding::AddSignMount; this hub derives from the
    // native portal base instead, so it carries its own copy.
    {
        static ConstructorHelpers::FClassFinder<UFGAttachmentPointType> SignType(
            TEXT("/Game/FactoryGame/Buildable/-Shared/AttachmentPointTypes/Sign/APT_SignCenter"));
        auto *Point = CreateDefaultSubobject<UFGAttachmentPointComponent>(TEXT("SignMount"));
        Point->SetRelativeLocation(FVector(-59, 0, 416));
        Point->SetRelativeRotation(FRotator(0, 180, 0));
        // Buildable only; see ATeleportLogisticsBuilding::AddSignMount.
        Point->mUsage = EAttachmentPointUsage::EAPU_BuildableOnly;
        if (SignType.Succeeded())
            Point->mType = SignType.Class;
        else
            UE_LOG(LogTeleportLogistics, Error,
                   TEXT("TeleportLogistics: APT_SignCenter unavailable; signs will not snap"));
        SignMount = Point;
    }
    if (!RootComponent)
        SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("TravelRoot")));
    FFGClearanceData Clearance;
    Clearance.ClearanceBox = FBox(FVector(-310, -270, 0), FVector(290, 270, 450));
    mClearanceData = {Clearance};
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MainMesh"));
    Mesh->SetupAttachment(RootComponent);
    Mesh->SetStaticMesh(TeleportLogisticsAsset<UStaticMesh>(
        TEXT("/TeleportLogistics/Models/SM_TeleporterTravelHub.SM_TeleporterTravelHub")));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Mesh->SetMobility(EComponentMobility::Static);
    TeleportLogisticsLimitDrawing(Mesh);
    Power = CreateDefaultSubobject<UFGPowerConnectionComponent>(TEXT("PowerConnection"));
    Power->SetupAttachment(RootComponent);
    Power->SetRelativeLocation(FVector(-180, 220, 310));
    // All three resolved here rather than on demand. The map and compass ask for the
    // representation art mid-journey, exactly while the destination is streaming in,
    // and a blocking load at that moment flushes every package in flight: the log
    // showed one such flush hold a single frame for 2.3 seconds.
    MapIcon = TeleportLogisticsAsset<UTexture2D>(TEXT("/TeleportLogistics/Icons/M_TeleporterHub.M_TeleporterHub"));
    MapMaterial = TeleportLogisticsAsset<UMaterialInterface>(
        TEXT("/TeleportLogistics/Icons/MI_TeleporterMapHub.MI_TeleporterMapHub"));
    UnpoweredSignal = TeleportLogisticsAsset<UMaterialInterface>(
        TEXT("/TeleportLogistics/Models/M_TeleporterSignalOff.M_TeleporterSignalOff"));
    // Half the player's own streaming radius around each powered teleporter. Arriving
    // otherwise lands in cells that are not resident, the world partition declares
    // streaming critical, and the engine blocks the game thread until the whole queue
    // has drained: measured at 2.3 seconds in a single frame on a large save.
    StreamingSource = CreateDefaultSubobject<UWorldPartitionStreamingSourceComponent>(TEXT("StreamingSource"));
    StreamingSource->DisableStreamingSource();
    // Registered in BeginPlay, and only in a world with World Partition. A blueprint
    // hologram loads its buildings into a separate world without one, where the
    // component's OnRegister hits check(WorldPartitionSubsystem) and crashes the game.
    StreamingSource->bAutoRegister = false;
    {
        FStreamingSourceShape Shape;
        Shape.bUseGridLoadingRange = true;
        Shape.LoadingRangeScale = .5f;
        StreamingSource->Shapes.Add(Shape);
    }
    mPortalTravelTimeOverDistance = CreateDefaultSubobject<UCurveFloat>(TEXT("TravelTime"));
    mPortalTravelTimeOverDistance->FloatCurve.AddKey(0, 1.5f);
    mPortalTravelTimeOverDistance->FloatCurve.AddKey(10, 3.5f);
    mMaxPortalTravelTime = 25;
}
void ATeleportLogisticsTravelHub::BeginPlay()
{
    Super::BeginPlay();
    if (StreamingSource && !StreamingSource->IsRegistered() && GetWorld()->GetSubsystem<UWorldPartitionSubsystem>())
        StreamingSource->RegisterComponent();
    if (SignMount && SignMount->GetAttachParent() == nullptr)
        SignMount->SetupAttachment(RootComponent);
    if (mAttachmentPoints.IsEmpty())
        CreateAttachmentPointsFromComponents(mAttachmentPoints, this);
    // See ATeleportLogisticsHub::BeginPlay: bind only when needed.
    if (auto *Info = GetPowerInfo(); Info && Power && Power->GetPowerInfo() != Info)
        Power->SetPowerInfo(Info);
    else if (!Info)
        UE_LOG(LogTeleportLogistics, Warning, TEXT("Personnel Teleporter %s has no power info at BeginPlay"), *GetName());
    if (HasAuthority())
    {
        // Blueprint copies must not share a destination identity with a live hub.
        if (HubId.IsValid())
            if (const auto *Existing = Live().Find(HubId))
                if (Existing->IsValid() && Existing->Get() != this)
                    HubId.Invalidate();
        if (!HubId.IsValid())
            HubId = FGuid::NewGuid();
        if (HubName.IsEmpty())
            HubName = TEXT("Personnel Teleporter ") + HubId.ToString().Left(8);
        SetPortalName(FText::FromString(HubName));
        // A designer copy keeps its name for its own panel but is not a destination.
        const bool InDesigner = IsBuildableInsideBlueprintDesigner();
        if (!InDesigner)
            Live().Add(HubId, this);
        if (auto *Logistics = ATeleportLogisticsSubsystem::Get(GetWorld()); Logistics)
        {
            if (InDesigner && HubChannel.IsValid())
                RefreshHubName(Logistics->Channels); // it is not in Live()
            else
                Logistics->InvalidateMap(); // which gives this its hub's name
        }
        FlushNetDormancy();
        ForceNetUpdate();
    }
    if (GetNetMode() != NM_DedicatedServer)
        GetWorldTimerManager().SetTimer(VisualTimer, this, &ATeleportLogisticsTravelHub::UpdateVisual, .2f, true, .01f);
}
void ATeleportLogisticsTravelHub::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(VisualTimer);
    if (const auto *Registered = Live().Find(HubId); Registered && Registered->Get() == this)
        Live().Remove(HubId);
    Super::EndPlay(Reason);
}
void ATeleportLogisticsTravelHub::Factory_Tick(float)
{
    // No native pair linking, shared inventory or cross-grid power. Transport
    // uses the player's native portal state machine, not the paired factory loop.
    if (HasAuthority())
        if (auto *Info = GetPowerInfo())
        {
            // Only on change. These are constants, and writing them every frame
            // for every hub means touching the power circuit every frame for a
            // value that never moves.
            if (!FMath::IsNearlyEqual(Info->GetMaximumTargetConsumption(), 50.f))
                Info->SetMaximumTargetConsumption(50);
            if (!FMath::IsNearlyEqual(Info->GetTargetConsumption(), 50.f))
                Info->SetTargetConsumption(50);
        }
}
bool ATeleportLogisticsTravelHub::Powered() const
{
    return GetPowerInfo() && GetPowerInfo()->IsConnected() && GetPowerInfo()->HasPower() &&
           !GetPowerInfo()->IsFuseTriggered();
}
bool ATeleportLogisticsTravelHub::Available() const
{
    return Powered() && DirectoryActive() && GetWorld() && GetWorld()->GetTimeSeconds() >= BusyUntil;
}
bool ATeleportLogisticsTravelHub::CanDismantle_Implementation() const
{
    return GetWorld() && GetWorld()->GetTimeSeconds() >= BusyUntil && Super::CanDismantle_Implementation();
}
void ATeleportLogisticsTravelHub::UpdateUseState_Implementation(AFGCharacterPlayer *, const FVector &,
                                                    UPrimitiveComponent *, FUseState &State)
{
    State.SetUseState(UFGUseState_Valid::StaticClass());
}
void ATeleportLogisticsTravelHub::GetPortalSurfaceTransform_Implementation(FTransform &Out) const
{
    Out = FTransform(GetActorRotation(), GetActorTransform().TransformPosition(FVector(0, 0, 220)));
}
FVector ATeleportLogisticsTravelHub::StagingLocation(float HalfHeight) const
{
    return GetActorTransform().TransformPosition(FVector(140, 0, 32 + HalfHeight + 4));
}
void ATeleportLogisticsTravelHub::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ATeleportLogisticsTravelHub, HubId);
    DOREPLIFETIME(ATeleportLogisticsTravelHub, HubName);
    DOREPLIFETIME(ATeleportLogisticsTravelHub, HubIcon);
    DOREPLIFETIME(ATeleportLogisticsTravelHub, HubChannel);
    DOREPLIFETIME(ATeleportLogisticsTravelHub, HubNetwork);
    DOREPLIFETIME(ATeleportLogisticsTravelHub, NetworkIcon);
    DOREPLIFETIME(ATeleportLogisticsTravelHub, ShowName);
}
UTexture2D *ATeleportLogisticsTravelHub::GetActorRepresentationTexture()
{
    return MapIcon;
}
UMaterialInterface *ATeleportLogisticsTravelHub::GetActorRepresentationCompassMaterial()
{
    return MapMaterial;
}
void ATeleportLogisticsTravelHub::UpdateVisual()
{
    if (!IsInGameThread() || GetNetMode() == NM_DedicatedServer || !Mesh)
        return;
    const bool On = Powered();
    const int32 Signal = Mesh->GetMaterialIndex(TEXT("signal"));
    if (Signal != INDEX_NONE)
    {
        // This runs on a .2s timer, so cache rather than loading per call, and take
        // the powered material from the mesh asset's own slot. Naming it instead
        // means it never compares equal to whatever the import bound, so the timer
        // reassigns the material five times a second and churns the render state.
        if (!PoweredSignal)
            if (const UStaticMesh *Asset = Mesh->GetStaticMesh())
                PoweredSignal = Asset->GetMaterial(Signal);
        if (auto *Material = On ? PoweredSignal.Get() : UnpoweredSignal.Get())
            if (Mesh->GetMaterial(Signal) != Material)
                Mesh->SetMaterial(Signal, Material);
    }
    const int32 ScreenIndex = Mesh->GetMaterialIndex(TEXT("screen"));
    if (ScreenIndex != INDEX_NONE)
    {
        if (!Screen)
            Screen = Mesh->CreateAndSetMaterialInstanceDynamic(ScreenIndex);
        if (Screen)
        {
            // Painting can restore the mesh's original material even when the
            // power state is unchanged. Reattach the darkened dynamic screen.
            if (Mesh->GetMaterial(ScreenIndex) != Screen)
                Mesh->SetMaterial(ScreenIndex, Screen);
            if (!HasVisualPower || LastVisualPower != On)
                Screen->SetScalarParameterValue(TEXT("TeleporterPower"), On ? 1 : 0);
        }
    }
    if (StreamingSource && StreamingSource->IsStreamingSourceEnabled() != On)
    {
        if (On)
            StreamingSource->EnableStreamingSource();
        else
            StreamingSource->DisableStreamingSource();
    }
    HasVisualPower = true;
    LastVisualPower = On;
    UpdateNameplates(On);
}
bool ATeleportLogisticsTravelHub::IsDefaultName(const FString &Name)
{
    static const FString Prefix = TEXT("Personnel Teleporter ");
    if (!Name.StartsWith(Prefix, ESearchCase::CaseSensitive) || Name.Len() != Prefix.Len() + 8)
        return false;
    for (int32 I = Prefix.Len(); I < Name.Len(); ++I)
        if (!FChar::IsHexDigit(Name[I]))
            return false;
    return true;
}
void ATeleportLogisticsTravelHub::GetMonitorLabel(FText &Name, FText &Route) const
{
    Name = IsDefaultName(HubName) ? FText() : FText::FromString(HubName);
    Route = FText::FromString(HubNetwork);
}
void ATeleportLogisticsTravelHub::UpdateNameplates(bool On)
{
    const auto *World = GetWorld();
    if (!World || !World->IsGameWorld() || !HasActorBegunPlay())
        return;
    // Without a given name the beam keeps its plain FICSIT marking.
    bool Near = ShowName && !IsHidden() && !IsDefaultName(HubName);
    if (Near)
    {
        const auto *Player = GEngine->GetFirstLocalPlayerController(World);
        FVector Eye = FVector::ZeroVector;
        FRotator Look;
        if (Player)
            Player->GetPlayerViewPoint(Eye, Look);
        // 60 m, and a little slack so standing on the edge does not switch it on and off.
        Near = Player && FVector::DistSquared(Eye, GetActorLocation()) < FMath::Square(NameplatesNear ? 6600.0 : 6000.0);
    }
    NameplatesNear = Near;
    if (Near && Nameplates.IsEmpty())
    {
        // Just off the beam's front face, over its marking, and off the narrower sign pad at the rear.
        Nameplates.Add(UTeleportLogisticsNameplate::Make(this, FVector(57.5, 0, 420), 0, FVector2D(216, 22)));
        Nameplates.Add(UTeleportLogisticsNameplate::Make(this, FVector(-59.8, 0, 416), 180, FVector2D(146, 22)));
    }
    const auto Picture = [this, Near](const FPersistentGlobalIconId &Of) -> UTexture2D * {
        auto *Icons = Near ? AFGIconDatabaseSubsystem::Get(GetWorld()) : nullptr;
        const int32 Id = Icons && Icons->IsInitialized() ? Icons->ResolvePersistentGlobalIconId(Of) : INDEX_NONE;
        return Id != INDEX_NONE ? Cast<UTexture2D>(Icons->GetIconTextureFromIconID(Id)) : nullptr;
    };
    UTexture2D *Icon = Picture(HubIcon), *Shared = Picture(NetworkIcon);
    for (auto &Plate : Nameplates)
        if (Plate)
        {
            Plate->SetNear(Near);
            if (Near)
                Plate->Show(HubName, HubNetwork, Icon, Shared, On);
        }
}
void UTeleportLogisticsTravelRemote::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UTeleportLogisticsTravelRemote, Registered);
}
FText UTeleportLogisticsTravelRemote::CheckSource(ATeleportLogisticsTravelHub *Source) const
{
    auto *Player = GetOwnerPlayerCharacter();
    if (!IsValid(Source) || !Player || !Source->HasAuthority() || Source->GetWorld() != Player->GetWorld())
        return LOCTEXT("TravelWait", "Waiting for the teleporter and player to reach the server.");
    if (Player->GetHealthComponent() && Player->GetHealthComponent()->IsDead())
        return LOCTEXT("TravelDead", "Cannot travel while dead.");
    if (Source->GetIsDismantled() || Source->IsAboutToBeDismantled())
        return LOCTEXT("TravelDismantled", "This teleporter is being dismantled.");
    // Same reach as the logistics windows. The old 5 m check against the raw
    // bounds refused renames and directory reads while standing at the teleporter.
    const FBox Bounds = Source->GetComponentsBoundingBox(true);
    const FVector Position = Player->GetPawnViewLocation();
    const double DistanceSquared = Bounds.IsValid ? Bounds.ComputeSquaredDistanceToPoint(Position)
        : FVector::DistSquared(Position, Source->GetActorLocation());
    if (Position.ContainsNaN() || !FMath::IsFinite(DistanceSquared) ||
        DistanceSquared > FMath::Square(FMath::Max(1500.0, double(Player->GetUseDistance()) + 300.0)))
        return LOCTEXT("TravelOutOfRange", "Move closer to the Personnel Teleporter.");
    return {};
}
bool ATeleportLogisticsTravelHub::GetActorShouldShowOnMap()
{
    return !HasAuthority() || UTeleportLogisticsConfig::MapPolicy(this).Personnel;
}
bool ATeleportLogisticsTravelHub::AddAsRepresentation()
{
    if (HasAuthority() && (!GetActorShouldShowOnMap() || IsBuildableInsideBlueprintDesigner() || !DirectoryActive()))
        return false;
    return Super::AddAsRepresentation();
}
bool ATeleportLogisticsTravelHub::UpdateRepresentation()
{
    if (HasAuthority() && !GetActorShouldShowOnMap())
        return false;
    return Super::UpdateRepresentation();
}
bool ATeleportLogisticsTravelHub::RefreshMapMarkers(UWorld *World, bool Show)
{
    auto *Manager = AFGActorRepresentationManager::Get(World);
    if (!Manager)
        return false;
    bool Ready = true;
    for (const auto &Entry : Live())
        if (auto *Hub = Entry.Value.Get(); Hub && Hub->GetWorld() == World && Hub->HasAuthority() && Hub->DirectoryActive())
        {
            const bool Exists = Manager->FindActorRepresentation(Hub) != nullptr;
            if (Show && !Exists)
                Ready = Hub->AddAsRepresentation() && Ready;
            else if (!Show && Exists)
                Ready = Hub->RemoveAsRepresentation() && Ready;
        }
    return Ready;
}
void ATeleportLogisticsTravelHub::RefreshHubNames(const TArray<FTeleportLogisticsChannel> &Channels)
{
    for (const auto &Entry : Live())
        if (auto *Hub = Entry.Value.Get(); Hub && Hub->DirectoryActive())
            Hub->RefreshHubName(Channels);
}
void ATeleportLogisticsTravelHub::RefreshHubName(const TArray<FTeleportLogisticsChannel> &Channels)
{
    const auto *Channel = Channels.FindByPredicate([this](const auto &C) { return C.Id == HubChannel; });
    const FString Now = Channel ? Channel->Name : FString();
    const auto *Logistics = Channel ? ATeleportLogisticsSubsystem::Get(GetWorld()) : nullptr;
    const FPersistentGlobalIconId Icon = Logistics ? Logistics->NetworkIcon(HubChannel) : FPersistentGlobalIconId();
    if (HubNetwork.Equals(Now) && NetworkIcon.IconID == Icon.IconID && NetworkIcon.IconLibrary == Icon.IconLibrary)
        return;
    HubNetwork = Now;
    NetworkIcon = Icon;
    if (!HasActorBegunPlay())
        return;
    FlushNetDormancy();
    ForceNetUpdate();
    if (!IsBuildableInsideBlueprintDesigner()) // a copy in there is not a destination, so it has no place on the map
        UpdateRepresentation();
}
FTeleportLogisticsTravelDestination ATeleportLogisticsTravelHub::Describe() const
{
    FTeleportLogisticsTravelDestination Row;
    Row.Id = HubId;
    Row.Name = HubName;
    Row.Network = HubNetwork;
    if (auto *Icons = AFGIconDatabaseSubsystem::Get(GetWorld()))
        Row.IconId = Icons->ResolvePersistentGlobalIconId(HubIcon);
    Row.Location = GetActorLocation();
    Row.Powered = Powered();
    Row.Available = Available();
    return Row;
}
void FTeleportLogisticsTravelDirectory::Fill(TArray<FTeleportLogisticsTravelDestination> All, const FString &Own, bool EveryNetwork,
                                             const FString &Network, const FString &Search, int32 AskedPage)
{
    const auto Rank = [&Own](const FString &N) {
        return N.IsEmpty() ? 2 : N.Equals(Own, ESearchCase::IgnoreCase) ? 0 : 1;
    };
    All.Sort([&Rank](const auto &A, const auto &B) {
        if (const int32 Ranks = Rank(A.Network) - Rank(B.Network))
            return Ranks < 0;
        if (const int32 Nets = A.Network.Compare(B.Network, ESearchCase::IgnoreCase))
            return Nets < 0;
        const int32 C = A.Name.Compare(B.Name, ESearchCase::IgnoreCase);
        return C == 0 ? A.Id < B.Id : C < 0;
    });
    Everywhere = All.Num();
    Networks.Reset();
    for (const auto &Row : All)
    {
        if (Networks.IsEmpty() || !Networks.Last().Name.Equals(Row.Network, ESearchCase::IgnoreCase))
        {
            // ponytail: the sidebar stops at 200 networks to bound the reply; the rest are still in the list and the search.
            if (Networks.Num() >= 200)
                break;
            Networks.AddDefaulted_GetRef().Name = Row.Network;
        }
        ++Networks.Last().Count;
    }
    All.RemoveAll([&](const auto &Row) {
        return (!EveryNetwork && !Row.Network.Equals(Network, ESearchCase::IgnoreCase)) ||
               (!Search.IsEmpty() && !Row.Name.Contains(Search, ESearchCase::IgnoreCase) &&
                !Row.Network.Contains(Search, ESearchCase::IgnoreCase));
    });
    Total = All.Num();
    Page = FMath::Clamp(AskedPage, 0, FMath::Max(0, (Total - 1) / PageSize));
    Destinations.Reset();
    for (int32 I = Page * PageSize; I < FMath::Min(Total, (Page + 1) * PageSize); ++I)
        Destinations.Add(All[I]);
}
bool UTeleportLogisticsTravelRemote::ServerDirectory_Validate(ATeleportLogisticsTravelHub *, const FString &Search, bool,
                                                              const FString &Network, int32 Page, uint32)
{
    return Search.Len() <= 64 && Network.Len() <= 64 && Page >= 0 && Page <= 16384;
}
void UTeleportLogisticsTravelRemote::ServerDirectory_Implementation(ATeleportLogisticsTravelHub *Source, const FString &Search,
                                                                   bool EveryNetwork, const FString &Network, int32 Page, uint32 Seq)
{
    const double Now = FPlatformTime::Seconds();
    if (Now - LastRead < .4)
        return;
    LastRead = Now;
    FTeleportLogisticsTravelDirectory D;
    D.Source = Source;
    D.Sequence = Seq;
    D.Message = CheckSource(Source);
    if (!D.Message.IsEmpty())
    {
        ClientDirectory(D);
        return;
    }
    D.Powered = Source->Powered();
    TArray<FTeleportLogisticsTravelDestination> All;
    // Registered hubs only. This used to walk every actor in the world each time
    // the directory refreshed, which is the whole save on a large factory.
    for (const auto &Entry : ATeleportLogisticsTravelHub::Live())
    {
        auto *Hub = Entry.Value.Get();
        if (!Hub || Hub == Source || !Hub->DirectoryActive() || !Hub->HasActorBegunPlay() || Hub->IsTemplate() ||
            !Hub->HubId.IsValid())
            continue;
        All.Add(Hub->Describe());
    }
    D.Fill(MoveTemp(All), Source->HubNetwork, EveryNetwork, Network, Search, Page);
    if (const auto *Logistics = ATeleportLogisticsSubsystem::Get(Source->GetWorld()))
    {
        D.Hubs = Logistics->Channels;
        D.Hubs.Sort([](const auto &A, const auto &B) { return A.Name.Compare(B.Name, ESearchCase::IgnoreCase) < 0; });
        // ponytail: 200 hubs, to bound the reply. Give the menu pages if a save ever has more.
        D.Hubs.SetNum(FMath::Min(200, D.Hubs.Num()));
    }
    D.Message = D.Powered ? LOCTEXT("TravelPick", "Click a ready destination to travel. Both teleporters require 50 MW.")
                          : LOCTEXT("TravelNeedsPower", "Connect power to this teleporter to travel.");
    ClientDirectory(D);
}
bool UTeleportLogisticsTravelRemote::ServerConfigure_Validate(ATeleportLogisticsTravelHub *, const FString &Name, FGuid, bool)
{
    return Name.Len() <= 64;
}
void UTeleportLogisticsTravelRemote::ServerConfigure_Implementation(ATeleportLogisticsTravelHub *Source, const FString &Name,
                                                                   FGuid Channel, bool ShowName)
{
    FText Error = CheckSource(Source);
    const FString Trimmed = Name.TrimStartAndEnd();
    if (!Error.IsEmpty() || Trimmed.IsEmpty())
    {
        ClientResult(Source, false, Error.IsEmpty() ? LOCTEXT("TravelEnterName", "Enter a teleporter name.") : Error);
        return;
    }
    const double Now = FPlatformTime::Seconds();
    if (Now - LastWrite < .4)
    {
        ClientResult(Source, false, LOCTEXT("TravelSaveWait", "Please wait before saving again."));
        return;
    }
    LastWrite = Now;
    if (Trimmed.Contains(TEXT("\n")) || Trimmed.Contains(TEXT("\r")))
    {
        ClientResult(Source, false, LOCTEXT("TravelSingleLine", "Use a single-line name."));
        return;
    }
    auto *Logistics = ATeleportLogisticsSubsystem::Get(Source->GetWorld());
    if (Channel.IsValid() && (!Logistics || !Logistics->Channels.ContainsByPredicate([Channel](const auto &C) { return C.Id == Channel; })))
    {
        ClientResult(Source, false, LOCTEXT("TravelHubGone", "That hub is gone. Choose another."));
        return;
    }
    Source->HubName = Trimmed;
    Source->HubChannel = Channel;
    if (Logistics)
        Source->RefreshHubName(Logistics->Channels); // not RefreshHubNames: a designer copy is not in Live()
    Source->ShowName = ShowName;
    Source->SetPortalName(FText::FromString(Trimmed));
    Source->FlushNetDormancy();
    Source->ForceNetUpdate();
    Source->UpdateRepresentation();
    ClientResult(Source, false, LOCTEXT("TravelSaved", "Changes saved."));
}
bool UTeleportLogisticsTravelRemote::ServerTravel_Validate(ATeleportLogisticsTravelHub *, FGuid Id)
{
    return Id.IsValid();
}
void UTeleportLogisticsTravelRemote::ServerTravel_Implementation(ATeleportLogisticsTravelHub *Source, FGuid Id)
{
    const double Now = FPlatformTime::Seconds();
    if (Now - LastWrite < .4)
    {
        ClientResult(Source, false, LOCTEXT("TravelTryWait", "Please wait before trying again."));
        return;
    }
    LastWrite = Now;
    FText Error = CheckSource(Source);
    if (!Error.IsEmpty())
    {
        ClientResult(Source, false, Error);
        return;
    }
    auto *Player = GetOwnerPlayerCharacter();
    ATeleportLogisticsTravelHub *Destination = nullptr;
    if (const auto *Found = ATeleportLogisticsTravelHub::Live().Find(Id))
        if (auto *Hub = Found->Get(); Hub && Hub->DirectoryActive())
            Destination = Hub;
    if (!Destination || Destination == Source || !Source->Available() || !Destination->Available())
    {
        ClientResult(Source, false, LOCTEXT("TravelBothReady", "Both teleporters must be powered, idle and intact."));
        return;
    }
    if (Player->IsDrivingVehicle() || Player->IsInPortal())
    {
        ClientResult(Source, false, LOCTEXT("TravelVehicle", "Leave your vehicle or finish the current journey first."));
        return;
    }
    const auto *Capsule = Player->GetCapsuleComponent();
    const FVector Entry = Source->StagingLocation(Capsule->GetScaledCapsuleHalfHeight());
    FCollisionQueryParams Query(SCENE_QUERY_STAT(TeleportLogisticsTravelClearance), false, Player);
    const auto Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),
                                                    Capsule->GetScaledCapsuleHalfHeight());
    // Check both sides because native portal traversal mirrors the entry offset.
    for (const float Side : {-1.f, 1.f})
    {
        FVector Exit = Destination->GetActorTransform().TransformPosition(
            FVector(Side * 140, 0, 36 + Capsule->GetScaledCapsuleHalfHeight()));
        if (Source->GetWorld()->OverlapBlockingTestByChannel(Exit, Destination->GetActorQuat(), ECC_Pawn,
                                                             Shape, Query))
        {
            ClientResult(Source, false, LOCTEXT("TravelLandingBlocked", "Destination landing area is blocked."));
            return;
        }
    }
    const FTransform Before = Player->GetActorTransform();
    if (!Player->TeleportTo(Entry, Source->GetActorRotation(), false, false))
    {
        ClientResult(Source, false, LOCTEXT("TravelDepartureBlocked", "The departure platform is blocked."));
        return;
    }
    Player->GetCharacterMovement()->StopMovementImmediately();
    Source->BusyUntil = Destination->BusyUntil = Source->GetWorld()->GetTimeSeconds() + 30;
    UE_LOG(LogTeleportLogistics, Display, TEXT("TeleportLogistics Personnel: native travel requested %s -> %s"),
           *Source->HubId.ToString(), *Destination->HubId.ToString());
    Player->StartPortal(Source, Destination);
    if (!Player->IsInPortal())
    {
        UE_LOG(
            LogTeleportLogistics, Warning,
            TEXT(
                "TeleportLogistics Personnel: native portal state did not start; returning to departure position."));
        Source->BusyUntil = Destination->BusyUntil = 0;
        Player->TeleportTo(Before.GetLocation(), Before.Rotator(), false, false);
        ClientResult(Source, false, LOCTEXT("TravelNoPortal", "Native portal travel did not start. Please report this message."));
        return;
    }
    // A floor under the portal's own minimum, on the same scale as the curve: 1.5s
    // nearby rising to 3.5s at ten kilometres. Measured in game the curve does apply
    // (2.48s over 4.92 km, exactly what it should give), so this normally writes
    // nothing; it exists because a journey was once observed to complete instantly,
    // and the logged pair says which of the two produced the transit time.
    const double Km = FVector::Distance(Source->GetActorLocation(), Destination->GetActorLocation()) / 100000.0;
    const double Hold = FMath::Clamp(1.5 + Km * .2, 1.5, 3.5);
    UE_LOG(LogTeleportLogistics, Display,
           TEXT("TeleportLogistics Personnel: %.2f km, native minimum %.2fs, holding %.2fs"), Km,
           Player->mPortalData.MinPortalTime, Hold);
    if (Player->mPortalData.MinPortalTime < Hold)
    {
        Player->mPortalData.MinPortalTime = Hold;
        Player->ForceNetUpdate();
    }
    ClientResult(Source, true, LOCTEXT("Travelling", "Travelling…"));
}
void UTeleportLogisticsTravelRemote::ClientDirectory_Implementation(const FTeleportLogisticsTravelDirectory &D)
{
    OnDirectory.Broadcast(D);
}
void UTeleportLogisticsTravelRemote::ClientResult_Implementation(ATeleportLogisticsTravelHub *Source, bool Success,
                                                     const FText &Message)
{
    OnResult.Broadcast(Source, Success, Message);
}

bool TeleportLogisticsIcons::Persistent(UWorld *World, int32 IconId, FPersistentGlobalIconId &Icon)
{
    Icon = FPersistentGlobalIconId();
    if (IconId == INDEX_NONE)
        return true;
    auto *DB = AFGIconDatabaseSubsystem::Get(World);
    FIconData Data;
    if (!DB || !DB->IsInitialized() || !DB->GetIconDataForIconID(IconId, Data) || Data.Hidden || Data.Animated || Data.Texture.IsNull())
        return false;
    Icon = DB->ResolveLocalIconId(IconId);
    return true;
}
bool UTeleportLogisticsTravelRemote::ServerSetIcon_Validate(ATeleportLogisticsTravelHub *, int32 IconId)
{
    return IconId >= INDEX_NONE;
}
void UTeleportLogisticsTravelRemote::ServerSetIcon_Implementation(ATeleportLogisticsTravelHub *Source, int32 IconId)
{
    const FText Error = CheckSource(Source);
    if (!Error.IsEmpty())
    {
        ClientResult(Source, false, Error);
        return;
    }
    const double Now = FPlatformTime::Seconds();
    if (Now - LastWrite < .4)
    {
        ClientResult(Source, false, LOCTEXT("TravelIconWait", "Please wait before changing the icon again."));
        return;
    }
    LastWrite = Now;
    FPersistentGlobalIconId Persistent;
    if (!TeleportLogisticsIcons::Persistent(Source->GetWorld(), IconId, Persistent))
    {
        ClientResult(Source, false, LOCTEXT("TravelIconGone", "This icon is unavailable. Choose another sign icon."));
        return;
    }
    Source->HubIcon = Persistent;
    Source->FlushNetDormancy();
    Source->ForceNetUpdate();
    ClientResult(Source, false, LOCTEXT("TravelIconSaved", "Destination icon saved."));
}

void ATeleportLogisticsTravelHub::Dismantle_Implementation()
{
    Removed = true;
    RemoveAsRepresentation();
    Super::Dismantle_Implementation();
}
void ATeleportLogisticsTravelHub::OnPlayerTeleportComplete_Implementation(AFGCharacterPlayer *Player,
                                                              AFGBuildablePortalBase *, float)
{
    if (!HasAuthority() || !IsValid(Player))
        return;
    // Native travel has completed destination streaming. Normalize the short
    // final landing move to the marked +X exit, with collision checking again.
    Player->TeleportTo(StagingLocation(Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),
                       GetActorRotation(), false, false);
    const bool Front = GetActorTransform().InverseTransformPosition(Player->GetActorLocation()).X >= 0;
    const FRotator Facing(0, GetActorRotation().Yaw + (Front ? 0 : 180), 0);
    Player->SetActorRotation(Facing);
    Player->GetCharacterMovement()->StopMovementImmediately();
    GetWorldTimerManager().SetTimerForNextTick([Weak = TWeakObjectPtr<AFGCharacterPlayer>(Player), Facing] {
        if (auto *Arrived = Weak.Get())
            if (auto *Controller = Arrived->GetController())
            {
                Controller->SetControlRotation(Facing);
                Controller->ClientSetRotation(Facing, true);
            }
    });
}

#undef LOCTEXT_NAMESPACE
