#pragma once
#include "CoreMinimal.h"
#include "TeleportLogisticsMap.h"
#include "Buildables/FGBuildableFactory.h"
#include "FGInventoryComponent.h"
#include "FGActorRepresentationInterface.h"
#include "TeleportLogisticsTypes.h"
#include "FGIconLibrary.h"
#include "Core/TeleportLogisticsScheduler.h"
#include "TimerManager.h"
#include <atomic>
#include "TeleportLogisticsBuilding.generated.h"

/** Has power: from a power line, or from the game's No Power setting without one. */
bool TeleportLogisticsPowered(const AFGBuildableFactory *Building);

UCLASS()
class TELEPORTLOGISTICS_API UTeleportLogisticsActorRepresentation : public UFGActorRepresentation
{
    GENERATED_BODY()
  public:
    virtual bool GetScaleWithMap() const override
    {
        return false;
    }
    virtual float GetScaleOnMap() const override
    {
        return 0.72f;
    }
};

UCLASS(Abstract)
class TELEPORTLOGISTICS_API ATeleportLogisticsBuilding : public AFGBuildableFactory, public IFGActorRepresentationInterface
{
    GENERATED_BODY()
  public:
    ATeleportLogisticsBuilding();
    virtual bool ShouldSave_Implementation() const override { return !GetIsDismantled(); }
    virtual void BeginPlay() override;
    void EnsureNetworkRegistration();
    virtual void Dismantle_Implementation() override;
    bool DirectoryActive() const { return !RemovedFromNetwork && !GetIsDismantled() && !IsAboutToBeDismantled() && !IsActorBeingDestroyed(); }
    bool RemovedFromNetwork = false;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const override;
    virtual void UpdateUseState_Implementation(AFGCharacterPlayer *Player, const FVector &At,
                                               UPrimitiveComponent *Hit, FUseState &State) override;
    virtual void OnUse_Implementation(AFGCharacterPlayer *Player, const FUseState &State) override;
    virtual bool IsUseable_Implementation() const override
    {
        return true;
    }
    // Game build 520140's default blocks interaction with these buildings, which removes
    // the highlight and the E prompt. Never block, as the interface documents by default.
    virtual bool ShouldBlockInteraction_Implementation(AFGCharacterPlayer *, const FHitResult &) const override
    {
        return false;
    }
    virtual FText GetLookAtDecription_Implementation(AFGCharacterPlayer *Player,
                                                     const FUseState &State) const override;
    /** For Hypermonitors, which finds it by this name and shape: the icon of the network it is on. Server only. */
    UFUNCTION()
    virtual void GetMonitorIcon(FPersistentGlobalIconId &Icon) const {}
    /** For Hypermonitors, which finds it by this name and shape (its docs/design.md, "Other mods"): the name a player
     *  gave it, and the route or network it is on. */
    UFUNCTION()
    virtual void GetMonitorLabel(FText &Name, FText &Route) const;
    // Appended above the stock use prompt in the look-at panel.
    virtual FText LookAtDetail() const;
    virtual bool AddAsRepresentation() override;
    virtual bool UpdateRepresentation() override;
    virtual bool RemoveAsRepresentation() override;
    bool HasRepresentation() const { return Representation.IsValid(); }
    void SetMapMarkerAllowed(bool Allowed) { MapMarkerAllowed = Allowed; }
    bool IsMapMarkerAllowed() const { return MapMarkerAllowed; }
    // The game resets mesh materials when it applies paint, a skin or shared material
    // instances, which drops the signal and screen overrides. These put them back.
    virtual void ApplyCustomizationData_Native(const FFactoryCustomizationData &Customization) override;
    virtual void Native_OnMaterialInstancesUpdated() override;
    virtual FVector GetRealActorLocation() override
    {
        return GetActorLocation();
    }
    virtual UTexture2D *GetActorRepresentationTexture() override
    {
        return MapIcon;
    }
    virtual UMaterialInterface *GetActorRepresentationCompassMaterial() override
    {
        return MapMaterial;
    }
    virtual FText GetActorRepresentationText() override
    {
        return MapLabel.IsEmpty() ? FText::FromString(Label) : MapLabel;
    }
    virtual FLinearColor GetActorRepresentationColor() override
    {
        return FLinearColor::White;
    }
    virtual ERepresentationType GetActorRepresentationType() override
    {
        return TeleportLogisticsMap::Logistics();
    }
    virtual bool GetActorShouldShowInCompass() override
    {
        return false;
    }
    virtual bool GetActorShouldShowOnMap() override
    {
        return !HasAuthority() || MapMarkerAllowed;
    }
    // Server cache; the representation manager replicates text independently of actor relevancy.
    UPROPERTY(Transient)
    FText MapLabel;
    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> MapIcon;
    // Persistent asset references replicate with the native representation, even
    // when the building actor is outside client relevancy. Never replicate MIDs.
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInterface> MapMaterial;
    UPROPERTY(SaveGame, Replicated)
    FGuid TeleporterId;
    UPROPERTY(SaveGame, Replicated)
    FString Label;

  private:
    FTimerHandle RegistrationTimer;
    bool NetworkRegistered = false;
    bool MapMarkerAllowed = false; // set by the subsystem's RefreshMap; no marker before then
  protected:
    void ApplyPowerVisual(bool HasPower);
    /** Re-applies the last visual state with freshly looked-up material slots. */
    void RepairVisual();
    // The build effect restores the mesh's own materials when it ends.
    virtual void OnBuildEffectFinished() override;
    virtual void OnLegacyBuildEffectFinished() override;
    // MainMesh and its signal and screen slots, looked up once rather than on every
    // visual refresh. RepairVisual looks again, since a skin can swap the mesh.
    UPROPERTY(Transient)
    TObjectPtr<class UStaticMeshComponent> VisualMesh;
    int32 SignalSlot = INDEX_NONE;
    int32 ScreenSlot = INDEX_NONE;
    bool VisualSlotsFound = false;
    UPROPERTY(Transient)
    /** This building's map marker, held so refreshes need not search the world for it. */
    TWeakObjectPtr<class UFGActorRepresentation> Representation;
    TObjectPtr<class UMaterialInterface> PoweredSignalMaterial;
    UPROPERTY(Transient)
    TObjectPtr<class UMaterialInterface> UnpoweredSignalMaterial;
    UPROPERTY(Transient)
    TObjectPtr<class UMaterialInstanceDynamic> ScreenMaterial;
    bool VisualPowerInitialized = false;
    bool LastVisualPower = false;
    bool UseModel(const TCHAR *AssetPath);
    // The room it takes: nothing else can be built inside this box.
    void Occupy(const FVector &Low, const FVector &High);
    /** Make the rear pad a snap target for the game's own wall signs. */
    void AddSignMount(const FVector &At);
    void Part(const TCHAR *Name, const TCHAR *Mesh, FVector Position, FVector Scale,
              FRotator Rotation = FRotator::ZeroRotator);
};

UCLASS()
class TELEPORTLOGISTICS_API UTeleportLogisticsClipboardSettings : public UFGFactoryClipboardSettings
{
    GENERATED_BODY()
  public:
    UPROPERTY()
    FGuid RouteId;
    UPROPERTY()
    ETeleportLogisticsMedium Medium = ETeleportLogisticsMedium::Items;
};

UCLASS(Abstract)
class TELEPORTLOGISTICS_API ATeleportLogisticsEndpoint : public ATeleportLogisticsBuilding
{
    GENERATED_BODY()
#if WITH_DEV_AUTOMATION_TESTS
    friend class FTeleportLogisticsEndpointConnectionVisualTest;
#endif
  public:
    ATeleportLogisticsEndpoint();
    virtual bool CanUseFactoryClipboard_Implementation() override { return true; }
    virtual TSubclassOf<UObject> GetClipboardMappingClass_Implementation() override;
    virtual UFGFactoryClipboardSettings *CopySettings_Implementation() override;
    virtual bool PasteSettings_Implementation(UFGFactoryClipboardSettings *Settings,
                                             AFGPlayerController *Player) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Factory_Tick(float Dt) override;
    virtual void Factory_CollectInput_Implementation() override;
    virtual void PostLoadGame_Implementation(int32 SaveVersion, int32 GameVersion) override;
    /** Buffered cargo is not part of a design. Without these a blueprint saved over a
     *  full endpoint carries its contents and mints them again at every placement. */
    virtual void PreSerializedToBlueprint() override;
    virtual void PostSerializedToBlueprint() override;
    /** Follows its hub's routes to the fresh ids a placed blueprint gives them. */
    virtual void PostSerializedFromBlueprint(bool IsBlueprintWorld) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const override;
    virtual void GetDismantleRefund_Implementation(TArray<FInventoryStack> &Refund,
                                                   bool NoBuildCost) const override;
    virtual bool CanDismantle_Implementation() const override;
    virtual FText LookAtDetail() const override;
    virtual void GetMonitorIcon(FPersistentGlobalIconId &Icon) const override;
    virtual void GetMonitorLabel(FText &Name, FText &Route) const override;
    /** Also for Hypermonitors: all it ever moved (items, or m³), and what waits in its buffer. */
    UFUNCTION()
    void GetFlowReading(double &Moved, float &Most, float &Content, float &MaxContent, bool &bFluid, bool &bOff, TSubclassOf<UFGItemDescriptor> &Item) const;
    UPROPERTY(SaveGame, Replicated)
    FGuid RouteId;
    UPROPERTY(SaveGame, Replicated)
    bool Enabled = true;
    // Channel and route names resolved server-side in RefreshMap. Replicated because the
    // look-at panel is built on the client and cannot wait for a snapshot round trip.
    UPROPERTY(Replicated)
    FText RoutePath;
    UPROPERTY(EditDefaultsOnly)
    ETeleportLogisticsMedium Medium = ETeleportLogisticsMedium::Items;
    UPROPERTY(EditDefaultsOnly)
    bool Input = true;
    UPROPERTY(SaveGame)
    TArray<FInventoryStack> Cargo;
    /** Held across blueprint serialisation only; never saved and never replicated. */
    TArray<FInventoryStack> StashedCargo;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<class UFGFactoryConnectionComponent> Belt;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<class UFGPipeConnectionFactory> Pipe;
    // All Cargo reads/writes and topology changes use ATeleportLogisticsSubsystem::Mutex.
    // Every Cargo writer keeps CargoCount, so the transport tick reads the total without
    // summing the stacks. LogStats checks it against CountCargo once a second.
    int32 Buffered() const
    {
        return CargoCount;
    }
    int32 CargoCount = 0;
    int32 CountCargo() const;
    virtual void Serialize(FArchive &Ar) override;
    // The fluid this endpoint's route is pinned to, or null. Written by the subsystem
    // under the Mutex and read under it by a fluid input's tick.
    TSubclassOf<class UFGItemDescriptor> RouteFluid;
    // Whether this endpoint's route is paused, kept the same way. An input stops taking cargo in.
    bool RoutePaused = false;
    /** Take up to Space items from the belt into Cargo. Call without the network mutex.
     *  FinishIo clears IoInFlight in the same lock that stows the items. */
    void GrabFromBelt(int32 Space, bool FinishIo = false);
    // There is no rate limit. The connected belt or pipe sets the pace, and this
    // buffer bounds what one tick can move.
    // Routes move items once a frame, so an endpoint's buffer is a route's ceiling per frame: 256 is 460,000 a
    // minute on a 30 Hz server, enough for a 240,000 Hyperbelt Flux.
    int32 Capacity() const
    {
        return Medium == ETeleportLogisticsMedium::Items ? 256 : 50000;
    }
    // Appends items under the network mutex. Plain items of the same kind join the last stack, so a belt of one item
    // keeps the buffer a few stacks long and taking from its front never shifts hundreds of entries. Items with state
    // keep their own.
    void Stow(const FInventoryStack &Stack)
    {
        if (FInventoryStack *Last = Cargo.IsEmpty() ? nullptr : &Cargo.Last();
            Last && !Last->Item.HasState() && !Stack.Item.HasState() && Last->Item.GetItemClass() == Stack.Item.GetItemClass())
            Last->NumItems += Stack.NumItems;
        else
            Cargo.Add(Stack);
        CargoCount += Stack.NumItems;
    }
    bool IoInFlight = false;
    // Per-second counters behind the "Log endpoint throughput" setting.
    struct FThroughputStats
    {
        float Seconds = 0;
        int32 Frames = 0, Moved = 0;
    } Stats;
    int32 OutputGrabs = 0; // Under the Mutex: belts grab on their own workers.
    // Under the Mutex, for GetFlowReading: units (litres of fluid) through the port since it loaded, and the last kind.
    int64 PortTotal = 0;
    UPROPERTY(Transient)
    TSubclassOf<UFGItemDescriptor> PortItem;
    void CountPort(TSubclassOf<UFGItemDescriptor> Item, int32 Units)
    {
        PortTotal += Units;
        PortItem = Item;
    }
    void LogStats(float Dt);
    // Copied from the setting on the game thread; read by parallel factory ticks.
    static std::atomic<bool> LogThroughput;

  protected:
    UPROPERTY(ReplicatedUsing = OnRep_PortConnected)
    bool PortConnected = false;
    UFUNCTION()
    void OnRep_PortConnected();
    void RefreshConnectionVisual();
    // Sizes the pipe port's fluid box for the pipe it is joined to.
    void SizePortVolume();
    FTimerHandle ConnectionVisualTimer;
    void ItemPort(bool IsInput);
    void FluidPort(bool IsInput);
    virtual bool Factory_PeekOutput_Implementation(const UFGFactoryConnectionComponent *Connection,
                                                   TArray<FInventoryItem> &Items,
                                                   TSubclassOf<UFGItemDescriptor> Type) const override;
    virtual bool Factory_GrabOutput_Implementation(UFGFactoryConnectionComponent *Connection,
                                                   FInventoryItem &Item, float &Offset,
                                                   TSubclassOf<UFGItemDescriptor> Type) override;
};

UCLASS()
class TELEPORTLOGISTICS_API ATeleportLogisticsItemInput : public ATeleportLogisticsEndpoint
{
    GENERATED_BODY()
  public:
    ATeleportLogisticsItemInput();
};
UCLASS()
class TELEPORTLOGISTICS_API ATeleportLogisticsItemOutput : public ATeleportLogisticsEndpoint
{
    GENERATED_BODY()
  public:
    ATeleportLogisticsItemOutput();
};
UCLASS()
class TELEPORTLOGISTICS_API ATeleportLogisticsFluidInput : public ATeleportLogisticsEndpoint
{
    GENERATED_BODY()
  public:
    ATeleportLogisticsFluidInput();
};
UCLASS()
class TELEPORTLOGISTICS_API ATeleportLogisticsFluidOutput : public ATeleportLogisticsEndpoint
{
    GENERATED_BODY()
  public:
    ATeleportLogisticsFluidOutput();
};
UCLASS()
class TELEPORTLOGISTICS_API ATeleportLogisticsHub : public ATeleportLogisticsBuilding
{
    GENERATED_BODY()
#if WITH_DEV_AUTOMATION_TESTS
    friend class FTeleportLogisticsHubPowerVisualWorkerTest;
#endif
  public:
    ATeleportLogisticsHub();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual bool CanDismantle_Implementation() const override;
    /** Its channel's name. */
    virtual void GetMonitorLabel(FText &Name, FText &Route) const override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const override;
    virtual void Factory_Tick(float Dt) override;
    bool ControlPowered() const;
    /** Gives a placed copy its own identity and route ids; see DesignRoutes. */
    virtual void PostSerializedFromBlueprint(bool IsBlueprintWorld) override;
    // A hub inside a Blueprint Designer never joins the network (see BeginPlay), so it keeps
    // its channel name and routes here instead, and they are saved into the blueprint. A
    // placed copy turns them into a live channel of its own when it registers, then clears them.
    UPROPERTY(SaveGame)
    FString DesignChannel;
    /** Its network's icon, for the Personnel Teleporters' arches and Hypermonitors. Blueprints carry it. */
    UPROPERTY(SaveGame, Replicated)
    FPersistentGlobalIconId NetworkIcon;
    virtual void GetMonitorIcon(FPersistentGlobalIconId &Icon) const override;
    UPROPERTY(SaveGame)
    TArray<FTeleportLogisticsRoute> DesignRoutes;
    // Set by the subsystem in RefreshMap. The subsystem exists only on the server, so a
    // client's dismantle check reads this instead.
    UPROPERTY(Replicated)
    bool ChannelInUse = false;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<class UFGPowerConnectionComponent> Power;

  protected:
    // Only the world timer manager (game thread) updates rendering state.
    void RefreshPowerVisual();
    void RefreshWireAnchors();
    FTimerHandle WireAnchorTimer;
    FTimerHandle PowerVisualTimer;


};
