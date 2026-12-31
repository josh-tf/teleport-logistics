#include "TeleportLogisticsBuilding.h"
#include "TeleportLogisticsAsset.h"
#include "UObject/ConstructorHelpers.h"
#include "TeleportLogisticsSettings.h"
#include "TeleportLogisticsLog.h"
#include "TeleportLogisticsRemoteCall.h"
#include "FGPlayerController.h"
#include "TeleportLogisticsSubsystem.h"
#include "FGActorRepresentationManager.h"
#include "Engine/Texture2D.h"
#include "TeleportLogisticsWidget.h"
#include "FGCharacterPlayer.h"
#include "FGFactoryConnectionComponent.h"
#include "FGGameState.h"
#include "FGPipeConnectionFactory.h"
#include "FGPowerConnectionComponent.h"
#include "FGPowerInfoComponent.h"
#include "Buildables/FGBuildableWire.h"
#include "UObject/UnrealType.h"
#include "Hologram/FGFactoryHologram.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "FGAttachmentPointComponent.h"
#include "Misc/ScopeLock.h"
#include "Net/UnrealNetwork.h"

#define LOCTEXT_NAMESPACE "TeleportLogistics"

ATeleportLogisticsBuilding::ATeleportLogisticsBuilding()
{
    bReplicates = true;
    mIsUseable = true;
    mInteractWidgetSoftClass = UTeleportLogisticsWidget::StaticClass();
    mHologramClass = AFGFactoryHologram::StaticClass();
    mPowerConsumption = 0;
    // TeleportLogistics's primary/secondary material slots read FactoryGame's native
    // customization primitive data, including paint-finish roughness/metallic.
    mAllowColoring = true;
    // Patterns render through MI_TeleporterFactory, a child of the game's own factory base,
    // so the Customizer applies to these the way it does to stock machines.
    mAllowPatterning = true;
    mShouldApplyCustomizationData = true;
    // Resolved here rather than on the visual timer, and through the shared cache so
    // that only the class default object's construction ever loads it.
    UnpoweredSignalMaterial = TeleportLogisticsAsset<UMaterialInterface>(
        TEXT("/TeleportLogistics/Models/M_TeleporterSignalOff.M_TeleporterSignalOff"));
    if (!RootComponent)
        SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("TeleporterRoot")));
    Part(TEXT("MainMesh"), TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(0, 0, 12), FVector(1.8, 1.8, 0.24));
}

void ATeleportLogisticsBuilding::Part(const TCHAR *Name, const TCHAR *Mesh, FVector Position, FVector Scale,
                          FRotator Rotation)
{
    auto *Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
    Component->SetupAttachment(RootComponent);
    Component->SetStaticMesh(TeleportLogisticsAsset<UStaticMesh>(Mesh));
    Component->SetRelativeLocation(Position);
    Component->SetRelativeScale3D(Scale);
    Component->SetRelativeRotation(Rotation);
    Component->SetCollisionProfileName(TEXT("BlockAll"));
    Component->SetMobility(EComponentMobility::Static);
    TeleportLogisticsLimitDrawing(Component);
}

void ATeleportLogisticsBuilding::AddSignMount(const FVector &At)
{
    // Every model has a flat rear-facing pad for exactly this. An attachment point is what makes the game offer it as a snap
    // target; without one the sign hologram just refuses to place.
    static ConstructorHelpers::FClassFinder<UFGAttachmentPointType> SignType(
        TEXT("/Game/FactoryGame/Buildable/-Shared/AttachmentPointTypes/Sign/APT_SignCenter"));
    auto *Point = CreateDefaultSubobject<UFGAttachmentPointComponent>(TEXT("SignMount"));
    Point->SetupAttachment(RootComponent);
    Point->SetRelativeLocation(At);
    // The pad faces -X, so the point's forward turns to match it.
    Point->SetRelativeRotation(FRotator(0, 180, 0));
    // Buildable only, never the hologram. The default creates the point on both, so
    // the machine being placed carries a sign point of its own and snaps itself to
    // sign areas on storage containers and the like. This pad is a target for signs,
    // not a way for the machine to attach to something else.
    Point->mUsage = EAttachmentPointUsage::EAPU_BuildableOnly;
    if (SignType.Succeeded())
        Point->mType = SignType.Class;
    else
        UE_LOG(LogTeleportLogistics, Error,
               TEXT("TeleportLogistics: APT_SignCenter unavailable; signs will not snap"));
}
void ATeleportLogisticsBuilding::Occupy(const FVector &Low, const FVector &High)
{
    FFGClearanceData Clearance;
    Clearance.ClearanceBox = FBox(Low, High);
    mClearanceData = {Clearance};
}
bool ATeleportLogisticsBuilding::UseModel(const TCHAR *AssetPath)
{
    auto *Mesh = TeleportLogisticsAsset<UStaticMesh>(AssetPath);
    auto *Main = Cast<UStaticMeshComponent>(GetDefaultSubobjectByName(TEXT("MainMesh")));
    if (!Mesh || !Main)
        return false;
    Main->SetStaticMesh(Mesh);
    Main->SetRelativeLocation(FVector::ZeroVector);
    Main->SetRelativeScale3D(FVector::OneVector);
    return true;
}
void ATeleportLogisticsBuilding::BeginPlay()
{
    Super::BeginPlay();
    // Only if the base class has not already gathered them, so a future engine
    // update that does this itself does not end up with the points twice.
    if (mAttachmentPoints.IsEmpty())
        CreateAttachmentPointsFromComponents(mAttachmentPoints, this);
    // A building inside a Blueprint Designer is a template, not a live machine. Letting
    // one register meant designer contents wrote channels into the save, moved real
    // cargo, and on clearing the designer unregistered the identity they were copied
    // from, taking the real building's channel and routes with them.
    if (HasAuthority() && !IsBuildableInsideBlueprintDesigner())
    {
        if (!TeleporterId.IsValid())
            TeleporterId = FGuid::NewGuid();
        if (Label.IsEmpty())
            Label = mDisplayName.ToString();
        EnsureNetworkRegistration();
        if (!NetworkRegistered)
            GetWorldTimerManager().SetTimer(RegistrationTimer, this,
                &ATeleportLogisticsBuilding::EnsureNetworkRegistration, 0.35f, true);
        FlushNetDormancy();
        ForceNetUpdate();
    }
    else if (HasAuthority())
    {
        // Still kept off the network, but a designer hub's channel and an endpoint's window
        // are keyed by this id. Placed copies get fresh ones (AdoptBlueprint, Register).
        if (!TeleporterId.IsValid())
            TeleporterId = FGuid::NewGuid();
        if (Label.IsEmpty())
            Label = mDisplayName.ToString();
        // After a load the designer may not list its contents yet, so wait a moment before
        // naming routes in the look-at panel.
        FTimerHandle Once;
        GetWorldTimerManager().SetTimer(Once, FTimerDelegate::CreateWeakLambda(this, [this] {
            ATeleportLogisticsSubsystem::RefreshDesignPaths(this);
        }), 1.f, false);
    }
}
void ATeleportLogisticsBuilding::EnsureNetworkRegistration()
{
    if (NetworkRegistered || !HasAuthority() || !DirectoryActive())
        return;
    if (auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
    {
        if (!TeleporterId.IsValid()) TeleporterId = FGuid::NewGuid();
        Network->Register(this);
        NetworkRegistered = true;
        GetWorldTimerManager().ClearTimer(RegistrationTimer);
        FlushNetDormancy();
        ForceNetUpdate();
    }
}
void ATeleportLogisticsBuilding::EndPlay(const EEndPlayReason::Type Reason)
{
    if (HasAuthority())
        if (auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
            Network->Unregister(this);
    GetWorldTimerManager().ClearTimer(RegistrationTimer);
    RemoveAsRepresentation();
    Super::EndPlay(Reason);
}
bool ATeleportLogisticsBuilding::AddAsRepresentation()
{
    if (!HasAuthority() || !MapMarkerAllowed || !DirectoryActive() || IsBuildableInsideBlueprintDesigner())
        return false;
    // Held rather than looked up. Both of the manager's by-actor calls walk every
    // representation in the world, so refreshing the map cost a pass over the whole
    // world's markers for each of our buildings, twice.
    if (Representation.IsValid())
        return true;
    if (auto *Manager = AFGActorRepresentationManager::Get(GetWorld()))
    {
        auto *Rep = Manager->FindActorRepresentation(this);
        if (!Rep)
            Rep = Manager->CreateAndAddNewRepresentation(this, false,
                                                         UTeleportLogisticsActorRepresentation::StaticClass());
        Representation = Rep;
        return Rep != nullptr;
    }
    return false;
}
bool ATeleportLogisticsBuilding::UpdateRepresentation()
{
    if (!AddAsRepresentation())
        return false;
    return AFGActorRepresentationManager::Get(GetWorld())->UpdateRepresentation(Representation.Get());
}
bool ATeleportLogisticsBuilding::RemoveAsRepresentation()
{
    if (!HasAuthority())
        return false;
    // By actor, though that walks every marker in the world: RemoveRepresentation leaves the marker on
    // the replicated list, so clients keep it and the manager refuses this building another.
    if (auto *Manager = AFGActorRepresentationManager::Get(GetWorld()); Manager && Representation.IsValid())
        Manager->RemoveRepresentationOfActor(this);
    // Without this a later add would update a marker that no longer exists.
    Representation.Reset();
    return true;
}
void ATeleportLogisticsBuilding::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ATeleportLogisticsBuilding, TeleporterId);
    DOREPLIFETIME(ATeleportLogisticsBuilding, Label);
}
void ATeleportLogisticsBuilding::UpdateUseState_Implementation(AFGCharacterPlayer *, const FVector &,
                                                   UPrimitiveComponent *, FUseState &State)
{
    State.SetUseState(UFGUseState_Valid::StaticClass());
}
void ATeleportLogisticsBuilding::OnUse_Implementation(AFGCharacterPlayer *Player, const FUseState &State)
{
    // Native use routes the registered widget through HUD::OpenInteractUI,
    // including the game's Blueprint UI stack and initialization lifecycle.
    UE_LOG(LogTeleportLogistics, Verbose, TEXT("TeleportLogistics: use %s, widget %s"), *GetName(),
           *GetNameSafe(GetInteractWidgetClass()));
    Super::OnUse_Implementation(Player, State);
}
FText ATeleportLogisticsBuilding::LookAtDetail() const
{
    // BeginPlay seeds Label from mDisplayName, which the panel header already
    // shows. Only a name the player actually chose is worth a line of its own.
    // A dedicated server seeds it in English, whatever this player's language.
    const FString *Source = FTextInspector::GetSourceString(mDisplayName);
    return Label == mDisplayName.ToString() || (Source && Label == *Source) ? FText() : FText::FromString(Label);
}
void ATeleportLogisticsBuilding::GetMonitorLabel(FText &Name, FText &) const
{
    Name = ATeleportLogisticsBuilding::LookAtDetail(); // empty until a player names it
}
FText ATeleportLogisticsBuilding::GetLookAtDecription_Implementation(AFGCharacterPlayer *Player,
                                                         const FUseState &State) const
{
    // The stock implementation injects the player's currently bound Use key as an
    // inline widget. That run only lays out correctly at the start of the block, so
    // our own lines follow it rather than precede it.
    const FText Prompt = Super::GetLookAtDecription_Implementation(Player, State);
    const FText Detail = LookAtDetail();
    if (Detail.IsEmpty())
        return Prompt;
    return FText::Format(INVTEXT("{0}\n{1}"), Prompt, Detail);
}

ATeleportLogisticsEndpoint::ATeleportLogisticsEndpoint()
{
    // Transport must accept belt items every factory tick, even when the
    // manufacturer's idle/significance heuristic considers us non-producing.
    mIsTickRateManaged = false;
    mFactoryTickFunction.TickInterval = 0;
    mFactoryTickFunction.bCanEverTick = true;
}
void ATeleportLogisticsEndpoint::ItemPort(bool IsInput)
{
    Input = IsInput;
    Medium = ETeleportLogisticsMedium::Items;
    MapIcon =
        TeleportLogisticsAsset<UTexture2D>(IsInput ? TEXT("/TeleportLogistics/Icons/M_TeleporterItemInput.M_TeleporterItemInput")
                                                : TEXT("/TeleportLogistics/Icons/M_TeleporterItemOutput.M_TeleporterItemOutput"));
    MapMaterial = TeleportLogisticsAsset<UMaterialInterface>(IsInput ? TEXT("/TeleportLogistics/Icons/MI_TeleporterMapItemInput.MI_TeleporterMapItemInput")
                         : TEXT("/TeleportLogistics/Icons/MI_TeleporterMapItemOutput.MI_TeleporterMapItemOutput"));
    Belt = CreateDefaultSubobject<UFGFactoryConnectionComponent>(TEXT("ConveyorAny0"));
    Belt->SetupAttachment(RootComponent);
    Belt->SetDirection(IsInput ? EFactoryConnectionDirection::FCD_INPUT
                               : EFactoryConnectionDirection::FCD_OUTPUT);
    Belt->SetRelativeLocation(FVector(160, 0, 100));
    Belt->SetRelativeRotation(FRotator::ZeroRotator);
    Belt->SetConnectorClearance(20);
    Belt->SetForwardPeekAndGrabToBuildable(true);
    // Fade the last 30cm of visible belt travel before the connection consumes
    // an item. Purely visual; never participates in collision or transport.
    // Both the mesh and its material belong to the base game. FObjectFinder is the
    // constructor-time loader: it resolves against mounted content the way the engine
    // expects during CDO construction, where a bare LoadObject can return null. The
    // material is bound explicitly rather than trusted to arrive on the mesh's slot 0.
    // The belt opening is 200 x 196, from z 84 to 280. Inset slightly so the plane
    // cannot poke through the surrounding shell.
    constexpr double FogWidth = 197, FogHeight = 193, FogCentreZ = 182;
    auto *Fog = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InputFog"));
    Fog->SetupAttachment(RootComponent);
    TeleportLogisticsLimitDrawing(Fog);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> FogMesh(
        TEXT("/Game/FactoryGame/Buildable/-Shared/Material/InputFogPlane.InputFogPlane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> FogMaterial(
        TEXT("/Game/FactoryGame/Buildable/-Shared/Material/InputFog.InputFog"));
    if (FogMesh.Succeeded())
        Fog->SetStaticMesh(FogMesh.Object);
    else
        UE_LOG(LogTeleportLogistics, Error, TEXT("TeleportLogistics: InputFogPlane mesh unavailable"));
    if (FogMaterial.Succeeded())
        Fog->SetMaterial(0, FogMaterial.Object);
    else
        UE_LOG(LogTeleportLogistics, Error, TEXT("TeleportLogistics: InputFog material unavailable"));
    // Size the plane to that aperture from the mesh's own bounds rather than a tuned
    // constant: the SDK ships this asset as a stub, so its extent cannot be read
    // offline, and a hardcoded scale would silently lie if the art ever changed.
    Fog->SetRelativeLocation(FVector(190, 0, FogCentreZ));
    // The quad is authored in its own XZ plane, so with no yaw it faces along Y and
    // a player looking into the connector sees it edge-on. Yawing puts its normal on
    // the belt axis, after which local X reads as width and local Z as height. The
    // material is single-sided: +90 aims the normal at -X, into the building, and the
    // fade is then only visible from behind it. -90 aims it out along the belt.
    Fog->SetRelativeRotation(FRotator(0, -90, 0));
    if (FogMesh.Succeeded())
    {
        const FVector Extent = FogMesh.Object->GetBounds().BoxExtent;
        const auto Fit = [](double Target, double HalfExtent) {
            return HalfExtent > UE_KINDA_SMALL_NUMBER ? Target / (2 * HalfExtent) : 1.0;
        };
        Fog->SetRelativeScale3D(FVector(Fit(FogWidth, Extent.X), 1, Fit(FogHeight, Extent.Z)));
        UE_LOG(LogTeleportLogistics, Verbose,
               TEXT("TeleportLogistics: fog plane extent %s, scale %s"), *Extent.ToString(),
               *Fog->GetRelativeScale3D().ToString());
    }
    Fog->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Fog->SetGenerateOverlapEvents(false);
    Fog->SetCastShadow(false);
    Fog->ComponentTags = {TEXT("HologramIgnore"), TEXT("BuildEffectIgnore")};
    AddSignMount(FVector(-143, 0, 240));
    Occupy(FVector(-200, -150, 0), FVector(300, 150, 400));
    mHasFactory_GrabOutput = true;
    mHasFactory_PeekOutput = true;
    if (UseModel(IsInput ? TEXT("/TeleportLogistics/Models/SM_TeleporterItemInput.SM_TeleporterItemInput")
                         : TEXT("/TeleportLogistics/Models/SM_TeleporterItemOutput.SM_TeleporterItemOutput")))
        return;
    Part(TEXT("LeftPier"), TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(0, -68, 92),
         FVector(1.1, 0.25, 1.6));
    Part(TEXT("RightPier"), TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(0, 68, 92),
         FVector(1.1, 0.25, 1.6));
    Part(TEXT("PortalCrown"), TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(0, 0, 172),
         FVector(1.1, 1.6, 0.22));
    Part(TEXT("BeltBed"), TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(0, 0, 63), FVector(1.8, 1.1, 0.14));
    // Raised direction marker: input points into the portal, output out of it.
    Part(TEXT("DirectionMarker"), TEXT("/Engine/BasicShapes/Cone.Cone"), FVector(0, 0, 180),
         FVector(0.24, 0.24, 0.45), FRotator(IsInput ? -90 : 90, 0, 0));
}
void ATeleportLogisticsEndpoint::FluidPort(bool IsInput)
{
    Input = IsInput;
    Medium = ETeleportLogisticsMedium::Fluid;
    MapIcon =
        TeleportLogisticsAsset<UTexture2D>(IsInput ? TEXT("/TeleportLogistics/Icons/M_TeleporterFluidInput.M_TeleporterFluidInput")
                                                : TEXT("/TeleportLogistics/Icons/M_TeleporterFluidOutput.M_TeleporterFluidOutput"));
    MapMaterial = TeleportLogisticsAsset<UMaterialInterface>(IsInput ? TEXT("/TeleportLogistics/Icons/MI_TeleporterMapFluidInput.MI_TeleporterMapFluidInput")
                         : TEXT("/TeleportLogistics/Icons/MI_TeleporterMapFluidOutput.MI_TeleporterMapFluidOutput"));
    Pipe = CreateDefaultSubobject<UFGPipeConnectionFactory>(TEXT("PipeConnection0"));
    Pipe->SetupAttachment(RootComponent);
    Pipe->SetPipeConnectionType(IsInput ? EPipeConnectionType::PCT_CONSUMER
                                        : EPipeConnectionType::PCT_PRODUCER);
    Pipe->SetRelativeLocation(FVector(160, 0, 175));
    Pipe->SetRelativeRotation(FRotator::ZeroRotator);
    Pipe->SetConnectorClearance(20);
    Pipe->SetInventoryAccessIndex(0);
    AddSignMount(FVector(-133, 0, 247));
    Occupy(FVector(-200, -150, 0), FVector(300, 150, 400));
    if (UseModel(IsInput ? TEXT("/TeleportLogistics/Models/SM_TeleporterFluidInput.SM_TeleporterFluidInput")
                         : TEXT("/TeleportLogistics/Models/SM_TeleporterFluidOutput.SM_TeleporterFluidOutput")))
        return;
    Part(TEXT("PressureVessel"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(0, 0, 110),
         FVector(1.15, 1.15, 1.7));
    Part(TEXT("LowerCollar"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(0, 0, 40),
         FVector(1.4, 1.4, 0.12));
    Part(TEXT("UpperCollar"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(0, 0, 185),
         FVector(1.4, 1.4, 0.12));
    Part(TEXT("PipeMouth"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(68, 0, 100),
         FVector(0.55, 0.55, 0.45), FRotator(90, 0, 0));
    Part(TEXT("DirectionMarker"), TEXT("/Engine/BasicShapes/Cone.Cone"), FVector(0, 0, 212),
         FVector(0.3, 0.3, 0.45), FRotator(IsInput ? -90 : 90, 0, 0));
}
ATeleportLogisticsItemInput::ATeleportLogisticsItemInput()
{
    ItemPort(true);
    mDisplayName = NSLOCTEXT("TeleportLogistics", "ItemInput", "Item (In)");
    mDescription =
        NSLOCTEXT("TeleportLogistics", "ItemInputDescription", "Sends everything its belt brings to the item outputs on the same route.");
}
ATeleportLogisticsItemOutput::ATeleportLogisticsItemOutput()
{
    ItemPort(false);
    mDisplayName = NSLOCTEXT("TeleportLogistics", "ItemOutput", "Item (Out)");
    mDescription = NSLOCTEXT("TeleportLogistics", "ItemOutputDescription",
                             "Puts items sent by the inputs on its route onto a belt.");
}
ATeleportLogisticsFluidInput::ATeleportLogisticsFluidInput()
{
    FluidPort(true);
    mDisplayName = NSLOCTEXT("TeleportLogistics", "FluidInput", "Fluid (In)");
    mDescription =
        NSLOCTEXT("TeleportLogistics", "FluidInputDescription", "Sends the fluid from its pipe to the fluid outputs on the same route. Each route carries one fluid.");
}
ATeleportLogisticsFluidOutput::ATeleportLogisticsFluidOutput()
{
    FluidPort(false);
    mDisplayName = NSLOCTEXT("TeleportLogistics", "FluidOutput", "Fluid (Out)");
    mDescription = NSLOCTEXT("TeleportLogistics", "FluidOutputDescription",
                             "Fills its pipe with the fluid sent by the inputs on its route.");
}
namespace
{
// m³/s: 60,000 m³/min, the fastest Hyperpipes tier, so the pipe sets the pace.
constexpr float PortFlowLimit = 1000.f;
// Factory_PullPipeInput and Factory_PushPipeOutput move at most
// FFluidBox::DEFAULT_FLOW_LIMIT × dt whatever the port's FlowLimit (measured: exactly
// 600 m³/min at every fps), so stretch dt to match the port limit.
constexpr float PipeDtScale = PortFlowLimit / FFluidBox::DEFAULT_FLOW_LIMIT;
// A fluid box passes only so much of its own volume per tick, so the port's vanilla 5 m³
// held a route on Hyperpipe Mk.6 to about 1,500 m³/min. A fixed 400 m³ port ran Mk.6 at
// the full 60,000 but slowed a Mk.2 route from 600 to 533 (30 Hz server, both ends on the
// same pipe), so the port follows what it is joined to: 0.4 s of that pipe's limit, as
// Hyperpipes sizes its own pipes, and never below vanilla.
constexpr float PortVolumePerLimit = 0.4f;
constexpr float VanillaPortVolume = 5.f;
} // namespace

void ATeleportLogisticsEndpoint::BeginPlay()
{
    Super::BeginPlay();
    // Native events need forwarding even when no Blueprint graph overrides them.
    mHasFactory_GrabOutput = mHasFactory_PeekOutput = true;
    // A factory pipe port's fluid box defaults to FFluidBox::DEFAULT_FLOW_LIMIT
    // (10 m³/s = 600 m³/min), which capped faster modded pipes. The header calls 0
    // unlimited, but a port at 0 moved no fluid at all in game, so use a ceiling
    // well above any pipe and let the pipe set the pace.
    if (FFluidBox *FluidBox = Pipe ? Pipe->GetFluidBox() : nullptr)
        FluidBox->FlowLimit = PortFlowLimit;
    RefreshConnectionVisual();
    ApplyPowerVisual(PortConnected);
    // Only the server samples, on the game thread. Clients repaint from the replicated
    // boolean and the material hooks rather than polling. A random first delay spreads
    // the timers: a save loads every endpoint in one frame, and in phase they all fired
    // together every fifth of a second.
    if (HasAuthority())
        GetWorldTimerManager().SetTimer(ConnectionVisualTimer, this,
            &ATeleportLogisticsEndpoint::RefreshConnectionVisual, 0.2f, true, FMath::FRand() * 0.2f);
}
void ATeleportLogisticsEndpoint::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(ConnectionVisualTimer);
    Super::EndPlay(Reason);
}
void ATeleportLogisticsEndpoint::OnRep_PortConnected()
{
    ApplyPowerVisual(PortConnected);
}
void ATeleportLogisticsEndpoint::RefreshConnectionVisual()
{
    if (!IsInGameThread() || !HasAuthority())
        return;
    SizePortVolume();
    const bool Connected = Medium == ETeleportLogisticsMedium::Items
        ? Belt && Belt->IsConnected() : Pipe && Pipe->IsConnected();
    if (PortConnected == Connected)
        return;
    PortConnected = Connected;
    FlushNetDormancy();
    ForceNetUpdate();
    // A listen server's host gets no OnRep for its own change. A dedicated server returns at once.
    ApplyPowerVisual(PortConnected);
}
void ATeleportLogisticsEndpoint::SizePortVolume()
{
    FFluidBox *Box = Pipe ? Pipe->GetFluidBox() : nullptr;
    if (!Box)
        return;
    // Only the server runs the pipe simulation. Checked with the connection visual, so a
    // pipe swapped for another tier, or a Flux run given a new limit, is followed within
    // a fifth of a second.
    float Limit = 0.f;
    if (auto *Other = Cast<UFGPipeConnectionComponent>(Pipe->GetConnection()))
        if (IFGFluidIntegrantInterface *Integrant = Other->GetFluidIntegrant())
            if (FFluidBox *OtherBox = Integrant->GetFluidBox())
                Limit = OtherBox->FlowLimit;
    Box->MaxContent = FMath::Max(VanillaPortVolume, FMath::Min(Limit, PortFlowLimit) * PortVolumePerLimit);
}
int32 ATeleportLogisticsEndpoint::CountCargo() const
{
    int32 Total = 0;
    for (const auto &Stack : Cargo)
        Total += Stack.NumItems;
    return Total;
}
void ATeleportLogisticsEndpoint::Serialize(FArchive &Ar)
{
    Super::Serialize(Ar);
    // Cargo arrives here from a save or a blueprint, so the count follows it. No lock: the
    // transport reaches an endpoint only once it registers in BeginPlay.
    if (Ar.IsLoading())
        CargoCount = CountCargo();
}
FText ATeleportLogisticsEndpoint::LookAtDetail() const
{
    const FText Name = Super::LookAtDetail();
    if (!UTeleportLogisticsConfig::ShowRouteInLookAt(this))
        return Name;
    const FText Path = RoutePath.IsEmpty() ? LOCTEXT("LookAtUnassigned", "unassigned") : RoutePath;
    const FText Route = FText::Format(Enabled ? LOCTEXT("LookAtRoute", "Route: {0}") : LOCTEXT("LookAtRouteDisabled", "Route: {0} (disabled)"), Path);
    return Name.IsEmpty() ? Route : FText::Format(INVTEXT("{0}\n{1}"), Name, Route);
}
void ATeleportLogisticsEndpoint::GetMonitorIcon(FPersistentGlobalIconId &Icon) const
{
    if (const auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
    {
        FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
        if (const auto *Route = Network->Routes.FindByPredicate([this](const FTeleportLogisticsRoute &R) { return R.Id == RouteId; }))
            Icon = Network->NetworkIcon(Route->Channel);
    }
}
void ATeleportLogisticsHub::GetMonitorIcon(FPersistentGlobalIconId &Icon) const
{
    Icon = NetworkIcon;
}
void ATeleportLogisticsEndpoint::GetMonitorLabel(FText &Name, FText &Route) const
{
    Super::GetMonitorLabel(Name, Route);
    Route = RoutePath.IsEmpty() ? LOCTEXT("LookAtUnassigned", "unassigned") : RoutePath;
}
void ATeleportLogisticsHub::GetMonitorLabel(FText &Name, FText &Route) const
{
    Super::GetMonitorLabel(Name, Route);
    if (const auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
    {
        FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
        if (const auto *Channel = Network->Channels.FindByPredicate([this](const FTeleportLogisticsChannel &C) { return C.Id == TeleporterId; }))
            Name = FText::FromString(Channel->Name);
    }
}
void ATeleportLogisticsEndpoint::GetFlowReading(double &Moved, float &Most, float &Content, float &MaxContent, bool &bFluid, bool &bOff, TSubclassOf<UFGItemDescriptor> &Item) const
{
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    bFluid = Medium == ETeleportLogisticsMedium::Fluid;
    const double Unit = bFluid ? 1000. : 1.; // litres
    Moved = PortTotal / Unit;
    Most = 0.f; // the belt or pipe sets the pace
    Content = float(CargoCount / Unit);
    MaxContent = float(Capacity() / Unit);
    bOff = !Enabled;
    Item = PortItem ? PortItem : Cargo.Num() ? Cargo[0].Item.GetItemClass() : RouteFluid;
}
void ATeleportLogisticsEndpoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ATeleportLogisticsEndpoint, RouteId);
    DOREPLIFETIME(ATeleportLogisticsEndpoint, RoutePath);
    DOREPLIFETIME(ATeleportLogisticsEndpoint, PortConnected);
    DOREPLIFETIME(ATeleportLogisticsEndpoint, Enabled);
}

std::atomic<bool> ATeleportLogisticsEndpoint::LogThroughput{false};

void ATeleportLogisticsEndpoint::LogStats(float Dt)
{
    Stats.Seconds += Dt;
    ++Stats.Frames;
    if (Stats.Seconds < 1.f)
        return;
    int32 Held, Grabs;
    {
        FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
        Held = Buffered();
#if !UE_BUILD_SHIPPING
        // A Cargo writer that forgets CargoCount shows up here within a second.
        const int32 Counted = CountCargo();
        ensureMsgf(Held == Counted, TEXT("TeleportLogistics: %s counts %d buffered, holds %d"), *GetName(), Held,
                   Counted);
#endif
        Grabs = OutputGrabs;
        OutputGrabs = 0;
    }
    if (LogThroughput)
    {
        const float PerMin = 60.f / Stats.Seconds;
        const float Fps = Stats.Frames / Stats.Seconds;
        // UE_LOG expands to a block, so each branch needs braces.
        if (Medium == ETeleportLogisticsMedium::Fluid)
        {
            UE_LOG(LogTeleportLogistics, Log, TEXT("Throughput %s [%s] fluid %s: %.0f m3/min at %.0f fps, buffer %.1f m3"),
                   *Label, *RoutePath.ToString(), Input ? TEXT("in") : TEXT("out"), Stats.Moved / 1000.f * PerMin, Fps,
                   Held / 1000.f);
        }
        else if (Input)
        {
            UE_LOG(LogTeleportLogistics, Log,
                   TEXT("Throughput %s [%s] item in: %.0f/min at %.0f fps, buffer %d/%d"),
                   *Label, *RoutePath.ToString(), Stats.Moved * PerMin, Fps, Held, Capacity());
        }
        else
        {
            UE_LOG(LogTeleportLogistics, Log, TEXT("Throughput %s [%s] item out: %.0f/min at %.0f fps, buffer %d/%d"),
                   *Label, *RoutePath.ToString(), Grabs * PerMin, Fps, Held, Capacity());
        }
    }
    Stats = {};
}
void ATeleportLogisticsEndpoint::Factory_Tick(float Dt)
{
    // Do not run manufacturer's production/input logic: these are transport endpoints.
    if (!HasAuthority())
        return;
    LogStats(Dt);
    // Belts take from an item output through Factory_GrabOutput, so it has nothing to do
    // here, and the two locks below were spent on every one of them every frame.
    if (!Input && Medium == ETeleportLogisticsMedium::Items)
        return;
    int32 Space;
    {
        FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
        if (!Enabled || (Input && RoutePaused) || !RouteId.IsValid() || IsAboutToBeDismantled())
            return;
        Space = Capacity() - Buffered();
        // A full input has nothing to take.
        if (Input && Space <= 0)
            return;
        IoInFlight = true;
    }
    // Never hold the network mutex while calling into another building/pipe network.
    if (Input && Medium == ETeleportLogisticsMedium::Items)
    {
        // Clears IoInFlight in the lock that stows what it took: two locks a tick, not three.
        GrabFromBelt(Space, true);
        return;
    }
    struct FFinishIo
    {
        ATeleportLogisticsEndpoint *Endpoint;
        ~FFinishIo()
        {
            FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
            Endpoint->IoInFlight = false;
        }
    } FinishIo{this};
    if (Input && Medium == ETeleportLogisticsMedium::Fluid && Pipe && Pipe->IsConnected() && Space > 0)
    {
        // Read before the lock, which every endpoint shares.
        const TSubclassOf<UFGItemDescriptor> PipeType = Pipe->GetFluidDescriptor();
        TSubclassOf<UFGItemDescriptor> Type;
        {
            FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
            Type = Cargo.IsEmpty() ? PipeType : Cargo[0].Item.GetItemClass();
            // The route refuses a fluid it is not pinned to, so taking it in would
            // strand the buffer and block reroute and reset. Let the pipe
            // back up instead.
            if (RouteFluid && RouteFluid != Type)
                return;
        }
        if (!Type)
            return;
        FInventoryStack Stack;
        if (Pipe->Factory_PullPipeInput(Dt * PipeDtScale, Stack, Type, Space) && Stack.HasItems())
        {
            Stats.Moved += Stack.NumItems;
            FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
            if (Cargo.IsEmpty())
                Cargo.Add(Stack);
            else
                Cargo[0].NumItems += Stack.NumItems;
            CargoCount += Stack.NumItems;
            CountPort(Type, Stack.NumItems);
        }
    }
    else if (!Input && Medium == ETeleportLogisticsMedium::Fluid && Pipe && Pipe->IsConnected())
    {
        FInventoryStack Stack;
        {
            FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
            if (Cargo.IsEmpty())
                return;
            Stack = Cargo[0];
        }
        if (Stack.NumItems <= 0)
            return;
        // Native pipe simulation determines capacity, compatibility, and pressure.
        const int32 Sent = Pipe->Factory_PushPipeOutput(Dt * PipeDtScale, Stack);
        if (Sent > 0)
        {
            Stats.Moved += Sent;
            FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
            Cargo[0].NumItems -= Sent;
            CargoCount -= Sent;
            CountPort(Stack.Item.GetItemClass(), Sent);
            if (!Cargo[0].NumItems)
                Cargo.RemoveAt(0);
        }
    }
}
void ATeleportLogisticsEndpoint::GrabFromBelt(int32 Space, bool FinishIo)
{
    // A belt only offers the item that has reached its end, so this usually takes one
    // and stops. Grab first, append under a single lock: the network mutex is one
    // static shared by every endpoint, and factory ticks run on parallel workers.
    TArray<FInventoryItem, TInlineAllocator<4>> Grabbed;
    if (Belt && Belt->IsConnected())
        for (int32 Count = 0; Count < Space; ++Count)
        {
            FInventoryItem Item;
            float Offset = 0;
            if (!Belt->Factory_GrabOutput(Item, Offset))
                break;
            Grabbed.Add(Item);
        }
    Stats.Moved += Grabbed.Num();
    if (Grabbed.IsEmpty() && !FinishIo)
        return;
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    for (const FInventoryItem &Item : Grabbed)
        Stow(FInventoryStack(Item)); // Keeps item state and arrival order.
    if (!Grabbed.IsEmpty())
        CountPort(Grabbed.Last().GetItemClass(), Grabbed.Num());
    // Cleared only once the items are in Cargo, so a route change, taking the buffer or
    // dismantling never catches items that have left the belt but not reached the buffer.
    if (FinishIo)
        IoInFlight = false;
}
// The factory tick takes one item a frame from a belt. Hyperbelt's fast pass calls
// this again for every belt step in the frame, on the game thread after the factory
// tick, so a fast belt can fill an input at its full speed.
void ATeleportLogisticsEndpoint::Factory_CollectInput_Implementation()
{
    if (!HasAuthority() || !Input || Medium != ETeleportLogisticsMedium::Items)
        return;
    int32 Space;
    {
        FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
        if (!Enabled || (Input && RoutePaused) || !RouteId.IsValid() || IsAboutToBeDismantled())
            return;
        Space = Capacity() - Buffered();
    }
    GrabFromBelt(Space);
}
void ATeleportLogisticsEndpoint::PostLoadGame_Implementation(int32 SaveVersion, int32 GameVersion)
{
    Super::PostLoadGame_Implementation(SaveVersion, GameVersion);
    // Items from a mod that has since been removed load with no class. The game drops
    // these from its own inventories; left here they went to belts and refunds. Order
    // is kept, unlike the game's SAVE_SANTIZE_ARRAY.
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    Cargo.RemoveAll([](const FInventoryStack &Stack) { return !Stack.Item.GetItemClass(); });
    CargoCount = CountCargo();
}
bool ATeleportLogisticsEndpoint::Factory_PeekOutput_Implementation(const UFGFactoryConnectionComponent *,
                                                       TArray<FInventoryItem> &Items,
                                                       TSubclassOf<UFGItemDescriptor> Type) const
{
    if (!HasAuthority())
        return false;
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    if (Input || !Enabled || Cargo.IsEmpty() || (Type && Cargo[0].Item.GetItemClass() != Type))
        return false;
    Items.Add(Cargo[0].Item);
    return true;
}
bool ATeleportLogisticsEndpoint::Factory_GrabOutput_Implementation(UFGFactoryConnectionComponent *, FInventoryItem &Item,
                                                       float &Offset, TSubclassOf<UFGItemDescriptor> Type)
{
    if (!HasAuthority())
        return false;
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    if (Input || !Enabled || Cargo.IsEmpty() || (Type && Cargo[0].Item.GetItemClass() != Type))
        return false;
    Item = Cargo[0].Item;
    Offset = 0;
    ++OutputGrabs;
    CountPort(Item.GetItemClass(), 1);
    --CargoCount;
    if (--Cargo[0].NumItems == 0)
        Cargo.RemoveAt(0);
    return true;
}
void ATeleportLogisticsEndpoint::GetDismantleRefund_Implementation(TArray<FInventoryStack> &Refund,
                                                       bool NoBuildCost) const
{
    Super::GetDismantleRefund_Implementation(Refund, NoBuildCost);
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    if (Medium == ETeleportLogisticsMedium::Items)
        for (FInventoryStack Stack : Cargo) // Stow merges plain items past a normal stack; refund normal stacks
        {
            const int32 Size = FMath::Max(1, UFGItemDescriptor::GetStackSize(Stack.Item.GetItemClass()));
            if (Stack.NumItems <= Size) // as it is, so an item with state keeps it
                Refund.Add(Stack);
            else
                for (; Stack.NumItems > 0; Stack.NumItems -= Size)
                    Refund.Add(FInventoryStack(FMath::Min(Stack.NumItems, Size), Stack.Item.GetItemClass()));
        }
}
void ATeleportLogisticsEndpoint::PreSerializedToBlueprint()
{
    Super::PreSerializedToBlueprint();
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    StashedCargo = MoveTemp(Cargo);
    Cargo.Reset();
    CargoCount = 0;
}
void ATeleportLogisticsEndpoint::PostSerializedToBlueprint()
{
    Super::PostSerializedToBlueprint();
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    Cargo = MoveTemp(StashedCargo);
    StashedCargo.Reset();
    CargoCount = CountCargo();
}
void ATeleportLogisticsEndpoint::PostSerializedFromBlueprint(bool IsBlueprintWorld)
{
    Super::PostSerializedFromBlueprint(IsBlueprintWorld);
    if (HasAuthority() && !IsBlueprintWorld)
        if (auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
            Network->AdoptBlueprint(this);
}
void ATeleportLogisticsHub::PostSerializedFromBlueprint(bool IsBlueprintWorld)
{
    Super::PostSerializedFromBlueprint(IsBlueprintWorld);
    if (HasAuthority() && !IsBlueprintWorld)
        if (auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld()))
            Network->AdoptBlueprint(this);
}
bool ATeleportLogisticsEndpoint::CanDismantle_Implementation() const
{
    // Fluid in the buffer is discarded on dismantle, like vanilla fluid buffers and pipes.
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    return !IoInFlight && Super::CanDismantle_Implementation();
}

ATeleportLogisticsHub::ATeleportLogisticsHub()
{
    MapIcon = TeleportLogisticsAsset<UTexture2D>(TEXT("/TeleportLogistics/Icons/M_TeleporterHub.M_TeleporterHub"));
    MapMaterial = TeleportLogisticsAsset<UMaterialInterface>(TEXT("/TeleportLogistics/Icons/MI_TeleporterMapHub.MI_TeleporterMapHub"));
    mDisplayName = NSLOCTEXT("TeleportLogistics", "Hub", "Teleporter Hub");
    mDescription = NSLOCTEXT("TeleportLogistics", "HubDescription",
                             "Adds a named channel of routes. With power, you can manage its routes and see every endpoint on them.");
    mPowerConsumption = 5;
    mFactoryTickFunction.bCanEverTick = true;
    Power = CreateDefaultSubobject<UFGPowerConnectionComponent>(TEXT("PowerConnection"));
    Power->SetupAttachment(RootComponent);
    // The mast cap: the OBJ import negates the file's Y.
    Power->SetRelativeLocation(FVector(-83.64, 52.5, 298.8));
    Power->SetRelativeRotation(FRotator(0, 180, 0));
    AddSignMount(FVector(-142.6, 52.5, 235));
    Occupy(FVector(-160, -300, 0), FVector(140, 300, 300));
    if (UseModel(TEXT("/TeleportLogistics/Models/SM_TeleporterHub.SM_TeleporterHub")))
        return;
    Part(TEXT("ConsoleStand"), TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(0, 0, 70),
         FVector(0.65, 1.1, 1.1));
    Part(TEXT("Console"), TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(0, 0, 140), FVector(0.3, 1.6, 0.85),
         FRotator(-20, 0, 0));
    Part(TEXT("Antenna"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(-55, 60, 190),
         FVector(0.08, 0.08, 1.5));
}
void ATeleportLogisticsHub::BeginPlay()
{
    Super::BeginPlay();
    // Saved component transforms must not restore the old socket below the roof.
    Power->SetRelativeTransform(GetDefault<ATeleportLogisticsHub>()->Power->GetRelativeTransform());
    // The base class usually binds the connection already; rebinding is redundant and a
    // missing power info must not be passed on.
    if (auto *Info = GetPowerInfo(); Info && Power->GetPowerInfo() != Info)
        Power->SetPowerInfo(Info);
    // Wires serialize their own endpoints; moving the component alone leaves
    // existing saves and replicated clients drawing the old floating cable.
    GetWorldTimerManager().SetTimer(WireAnchorTimer, this, &ATeleportLogisticsHub::RefreshWireAnchors, 1.0f, true);
    if (HasAuthority() && GetPowerInfo())
        GetPowerInfo()->SetTargetConsumption(5);
    if (GetNetMode() != NM_DedicatedServer)
    {
        RefreshPowerVisual();
        GetWorldTimerManager().SetTimer(PowerVisualTimer, this, &ATeleportLogisticsHub::RefreshPowerVisual, 0.1f, true,
                                        FMath::FRand() * 0.1f);
    }
}
void ATeleportLogisticsHub::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(PowerVisualTimer);
    GetWorldTimerManager().ClearTimer(WireAnchorTimer);
    Super::EndPlay(Reason);
}
bool ATeleportLogisticsHub::CanDismantle_Implementation() const
{
    if (!HasAuthority())
        return !ChannelInUse && Super::CanDismantle_Implementation();
    FScopeLock Lock(&ATeleportLogisticsSubsystem::Mutex);
    auto *Network = ATeleportLogisticsSubsystem::Get(GetWorld());
    return (!Network || Network->ChannelEmpty(TeleporterId)) && Super::CanDismantle_Implementation();
}
void ATeleportLogisticsHub::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ATeleportLogisticsHub, ChannelInUse);
    DOREPLIFETIME(ATeleportLogisticsHub, NetworkIcon);
}

void ATeleportLogisticsHub::Factory_Tick(float)
{
    // Factory ticks run on worker threads. Keep all material/scene access in
    // RefreshPowerVisual, which is driven by the game-thread timer manager.
    // Only on change. The draw is a constant, so writing it every tick touches the power
    // circuit for a value that never moves. The write stays rather than going away: the
    // base class may still push a different target on its own events.
    if (auto *Info = GetPowerInfo();
        HasAuthority() && Info && !FMath::IsNearlyEqual(Info->GetTargetConsumption(), 5.f))
        Info->SetTargetConsumption(5);
}
bool TeleportLogisticsPowered(const AFGBuildableFactory *Building)
{
    const auto *Info = Building->GetPowerInfo();
    if (!Info || Info->IsFuseTriggered())
        return false;
    // The game's No Power setting runs everything, power line or not.
    const UWorld *World = Building->GetWorld();
    const auto *State = World ? World->GetGameState<AFGGameState>() : nullptr;
    return (State && State->GetCheatNoPower()) || (Info->IsConnected() && Info->HasPower());
}
bool ATeleportLogisticsHub::ControlPowered() const
{
    return TeleportLogisticsPowered(this);
}
void ATeleportLogisticsHub::RefreshPowerVisual()
{
    ApplyPowerVisual(ControlPowered());
}
void ATeleportLogisticsBuilding::ApplyPowerVisual(bool HasPower)
{
    // A guard remains in Shipping, where check() may be compiled out. Neither
    // the cached state nor any UObject/material work is safe on factory workers.
    if (!IsInGameThread() || GetNetMode() == NM_DedicatedServer)
        return;
    if (!VisualSlotsFound)
    {
        VisualMesh = Cast<UStaticMeshComponent>(GetDefaultSubobjectByName(TEXT("MainMesh")));
        SignalSlot = VisualMesh ? VisualMesh->GetMaterialIndex(TEXT("signal")) : INDEX_NONE;
        ScreenSlot = VisualMesh ? VisualMesh->GetMaterialIndex(TEXT("screen")) : INDEX_NONE;
        VisualSlotsFound = VisualMesh != nullptr;
    }
    auto *Main = VisualMesh.Get();
    if (!Main)
        return;

    const int32 SignalIndex = SignalSlot;
    if (SignalIndex != INDEX_NONE)
    {
        // Read the powered material from the mesh asset's own slot rather than naming
        // it. A hardcoded path that disagrees with what the import bound never
        // compares equal below, so this timer called SetMaterial five times a second
        // for the life of every endpoint and churned their render state.
        if (!PoweredSignalMaterial)
            if (const UStaticMesh *Mesh = Main->GetStaticMesh())
                PoweredSignalMaterial = Mesh->GetMaterial(SignalIndex);
        if (auto *Signal = HasPower ? PoweredSignalMaterial.Get() : UnpoweredSignalMaterial.Get())
            if (Main->GetMaterial(SignalIndex) != Signal)
                Main->SetMaterial(SignalIndex, Signal);
    }

    const int32 ScreenIndex = ScreenSlot;
    if (ScreenIndex != INDEX_NONE)
    {
        if (!ScreenMaterial)
            ScreenMaterial = Main->CreateAndSetMaterialInstanceDynamic(ScreenIndex);
        if (ScreenMaterial)
        {
            // Customizer can restore the mesh material without changing power.
            if (Main->GetMaterial(ScreenIndex) != ScreenMaterial)
                Main->SetMaterial(ScreenIndex, ScreenMaterial);
            if (!VisualPowerInitialized || LastVisualPower != HasPower)
                ScreenMaterial->SetScalarParameterValue(TEXT("TeleporterPower"), HasPower ? 1.0f : 0.0f);
        }
    }
    LastVisualPower = HasPower;
    VisualPowerInitialized = true;
}
void ATeleportLogisticsBuilding::RepairVisual()
{
    VisualSlotsFound = false;
    if (VisualPowerInitialized)
        ApplyPowerVisual(LastVisualPower);
}
void ATeleportLogisticsBuilding::ApplyCustomizationData_Native(const FFactoryCustomizationData &Customization)
{
    Super::ApplyCustomizationData_Native(Customization);
    RepairVisual();
}
void ATeleportLogisticsBuilding::Native_OnMaterialInstancesUpdated()
{
    Super::Native_OnMaterialInstancesUpdated();
    RepairVisual();
}
void ATeleportLogisticsBuilding::OnBuildEffectFinished()
{
    Super::OnBuildEffectFinished();
    RepairVisual();
}
void ATeleportLogisticsBuilding::OnLegacyBuildEffectFinished()
{
    Super::OnLegacyBuildEffectFinished();
    RepairVisual();
}

void ATeleportLogisticsHub::RefreshWireAnchors()
{
    if (!IsInGameThread() || !IsValid(Power))
        return;
    TArray<AFGBuildableWire *> Wires;
    Power->GetWires(Wires);
    const FVector Target = Power->GetComponentLocation();
    for (auto *Wire : Wires)
    {
        if (!IsValid(Wire))
            continue;
        const int32 End = Wire->GetConnection(0) == Power   ? 0
                          : Wire->GetConnection(1) == Power ? 1
                                                            : INDEX_NONE;
        if (End == INDEX_NONE)
            continue;
        auto *InstancesProperty = FindFProperty<FArrayProperty>(Wire->GetClass(), TEXT("mWireInstances"));
        auto *LocationsProperty =
            FindFProperty<FStructProperty>(Wire->GetClass(), TEXT("mConnectionLocations"));
        auto *InstanceType =
            InstancesProperty ? CastField<FStructProperty>(InstancesProperty->Inner) : nullptr;
        if (!InstanceType || InstanceType->Struct != FWireInstance::StaticStruct() || !LocationsProperty ||
            LocationsProperty->ArrayDim != 2)
            continue;
        FScriptArrayHelper Instances(InstancesProperty,
                                     InstancesProperty->ContainerPtrToValuePtr<void>(Wire));
        bool Changed = false;
        for (int32 I = 0; I < Instances.Num(); ++I)
        {
            auto &Instance = *reinterpret_cast<FWireInstance *>(Instances.GetRawPtr(I));
            if (Instance.Locations[End].Equals(Target, .25f))
                continue;
            Instance.Locations[End] = Target;
            Instance.CachedRelativeLocations[End] =
                Wire->GetActorTransform().InverseTransformPosition(Target);
            if (GetNetMode() != NM_DedicatedServer && IsValid(Instance.WireMesh))
                AFGBuildableWire::UpdateWireInstanceMesh(Instance);
            Changed = true;
        }
        if (!Wire->GetConnectionLocation(End).Equals(Target, .25f))
        {
            *LocationsProperty->ContainerPtrToValuePtr<FVector>(Wire, End) = Target;
            Changed = true;
        }
        if (Changed)
        {
            if (auto *LengthProperty = FindFProperty<FFloatProperty>(Wire->GetClass(), TEXT("mCachedLength")))
                LengthProperty->SetPropertyValue_InContainer(
                    Wire, FVector::Distance(Wire->GetConnectionLocation(0), Wire->GetConnectionLocation(1)));
            if (Wire->HasAuthority())
            {
                Wire->FlushNetDormancy();
                Wire->ForceNetUpdate();
            }
            UE_LOG(LogTeleportLogistics, Verbose, TEXT("TeleportLogistics: aligned saved wire %s to hub mast %s"), *Wire->GetName(),
                   *Target.ToString());
        }
    }
}

TSubclassOf<UObject> ATeleportLogisticsEndpoint::GetClipboardMappingClass_Implementation()
{
    return UTeleportLogisticsClipboardSettings::StaticClass();
}
UFGFactoryClipboardSettings *ATeleportLogisticsEndpoint::CopySettings_Implementation()
{
    auto *Settings = NewObject<UTeleportLogisticsClipboardSettings>();
    Settings->RouteId = RouteId;
    Settings->Medium = Medium;
    return Settings;
}
bool ATeleportLogisticsEndpoint::PasteSettings_Implementation(UFGFactoryClipboardSettings *Settings,
                                                 AFGPlayerController *Player)
{
    const auto *TeleportLogisticsSettings = Cast<UTeleportLogisticsClipboardSettings>(Settings);
    if (!TeleportLogisticsSettings || TeleportLogisticsSettings->Medium != Medium || !TeleportLogisticsSettings->RouteId.IsValid() || !Player)
        return false;
    auto *Remote = Cast<UTeleportLogisticsRemoteCall>(Player->GetRemoteCallObjectOfClass(UTeleportLogisticsRemoteCall::StaticClass()));
    if (!Remote)
        return false;
    // The build gun pastes the sampled settings on the server, onto every building of a placement
    // in one frame. The write limit let only the first of a Smart! row through (issue 7).
    if (HasAuthority())
        Remote->PasteRoute(this, TeleportLogisticsSettings->RouteId);
    else
        Remote->ServerPasteRoute(this, TeleportLogisticsSettings->RouteId);
    return true; // Accepted for server validation; not an optimistic local mutation.
}

void ATeleportLogisticsBuilding::Dismantle_Implementation()
{
    RemovedFromNetwork=true;
    GetWorldTimerManager().ClearTimer(RegistrationTimer);
    if(HasAuthority())if(auto* Network=ATeleportLogisticsSubsystem::Get(GetWorld()))Network->Unregister(this,true);
    RemoveAsRepresentation();Super::Dismantle_Implementation();
}

#undef LOCTEXT_NAMESPACE
