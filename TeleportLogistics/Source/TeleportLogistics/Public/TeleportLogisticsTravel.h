#pragma once
#include "CoreMinimal.h"
#include "TeleportLogisticsMap.h"
#include "TeleportLogisticsTypes.h"
#include "Buildables/FGBuildablePortalBase.h"
#include "FGRemoteCallObject.h"
#include "FGIconLibrary.h"
#include "Hologram/FGFactoryHologram.h"
#include "UI/FGInteractWidget.h"
#include "TeleportLogisticsTravel.generated.h"

namespace TeleportLogisticsIcons
{
/** Server: the saved form of a sign icon a player picked; INDEX_NONE clears it. False if it cannot be used. */
bool Persistent(UWorld *World, int32 IconId, FPersistentGlobalIconId &Icon);
/** Fills Rows with the game's sign icons that match Query. Sorted keeps their order between calls; empty it to read them
 *  again. Returns how many match; only the first 400 are shown. Pick gets INDEX_NONE for the None button. */
int32 Fill(class SVerticalBox &Rows, UWorld *World, TArray<FIconData> &Sorted, const FString &Query, int32 Columns, const FText &None,
           TFunction<const FSlateBrush *(int32)> Brush, TFunction<bool()> Enabled, TFunction<void(int32)> Pick);
} // namespace TeleportLogisticsIcons

UCLASS()
class TELEPORTLOGISTICS_API ATeleportLogisticsTravelHub : public AFGBuildablePortalBase
{
    friend class FTeleportLogisticsTravelTest;
    GENERATED_BODY()
  public:
    ATeleportLogisticsTravelHub();
    /** Every hub that has begun play, so the directory and travel need not walk
     *  the whole actor list. Game thread only, and keyed once HubId has settled. */
    static TMap<FGuid, TWeakObjectPtr<ATeleportLogisticsTravelHub>> &Live();

    /** Rear pad snap target for the game's own wall signs. */
    UPROPERTY()
    TObjectPtr<class UFGAttachmentPointComponent> SignMount;
    /** Keeps this teleporter's surroundings resident while it is powered, so arriving
     *  does not make the engine block on streaming the destination in. The game's own
     *  portals get this by staying linked; ours are chosen at the moment of travel. */
    UPROPERTY()
    TObjectPtr<class UWorldPartitionStreamingSourceComponent> StreamingSource;

    /** Map and compass art, resolved on first ask. */
    UPROPERTY()
    TObjectPtr<UTexture2D> MapIcon;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> MapMaterial;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Factory_Tick(float Dt) override;
    virtual float GetMaximumPowerConsumption() const override
    {
        return 50.f;
    }
    virtual float GetProducingPowerConsumptionBase_ForPortal() const override
    {
        return 50.f;
    }
    virtual bool ShouldSave_Implementation() const override
    {
        return !GetIsDismantled();
    }
    virtual bool CanDismantle_Implementation() const override;
    virtual void Dismantle_Implementation() override;
    bool DirectoryActive() const
    {
        return !Removed && !GetIsDismantled() && !IsAboutToBeDismantled() && !IsActorBeingDestroyed();
    }
    virtual bool IsUseable_Implementation() const override
    {
        return true;
    }
    // See ATeleportLogisticsBuilding: 520140's default blocks interaction.
    virtual bool ShouldBlockInteraction_Implementation(AFGCharacterPlayer *, const FHitResult &) const override
    {
        return false;
    }
    virtual void UpdateUseState_Implementation(AFGCharacterPlayer *, const FVector &, UPrimitiveComponent *,
                                               FUseState &) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &Out) const override;
    virtual void GetPortalSurfaceTransform_Implementation(FTransform &Out) const override;
    virtual void OnPlayerTeleportBegin_Implementation(AFGCharacterPlayer *, AFGBuildablePortalBase *,
                                                      float) override
    {
    }
    virtual void OnPlayerTeleportComplete_Implementation(AFGCharacterPlayer *, AFGBuildablePortalBase *,
                                                         float) override;
    virtual UTexture2D *GetActorRepresentationTexture() override;
    virtual FLinearColor GetActorRepresentationColor() override
    {
        return FLinearColor::White;
    }
    virtual ERepresentationType GetActorRepresentationType() override
    {
        return TeleportLogisticsMap::Personnel();
    }
    virtual FVector GetRealActorLocation() override
    {
        return GetActorLocation();
    }
    virtual bool IsActorStatic() override
    {
        return true;
    }
    virtual UMaterialInterface *GetActorRepresentationCompassMaterial() override;
    virtual FText GetActorRepresentationText() override
    {
        return FText::FromString(HubNetwork.IsEmpty() ? HubName : HubNetwork + TEXT(" · ") + HubName);
    }
    virtual bool GetActorShouldShowOnMap() override;
    virtual bool AddAsRepresentation() override;
    virtual bool UpdateRepresentation() override;
    static bool RefreshMapMarkers(UWorld *World, bool Show);
    virtual bool GetActorShouldShowInCompass() override
    {
        return false;
    }
    bool Powered() const;
    bool Available() const;
    FVector StagingLocation(float CapsuleHalfHeight) const;
    UPROPERTY(SaveGame, Replicated)
    FGuid HubId;
    UPROPERTY(SaveGame, Replicated)
    FString HubName;
    UPROPERTY(SaveGame, Replicated)
    FPersistentGlobalIconId HubIcon;
    /** The Teleporter Hub this is listed under, by its TeleporterId. Unset: none. Travel works between hubs. */
    UPROPERTY(SaveGame, Replicated)
    FGuid HubChannel;
    /** That hub's name, kept by the subsystem. Empty without a hub, or once it is dismantled. */
    UPROPERTY(Replicated)
    FString HubNetwork;
    /** And its icon, kept the same way. */
    UPROPERTY(Replicated)
    FPersistentGlobalIconId NetworkIcon;
    /** As ATeleportLogisticsBuilding::GetMonitorIcon. */
    UFUNCTION()
    void GetMonitorIcon(FPersistentGlobalIconId &Icon) const { Icon = NetworkIcon; }
    /** As ATeleportLogisticsBuilding::GetMonitorLabel: its name, and its hub's. */
    UFUNCTION()
    void GetMonitorLabel(FText &Name, FText &Route) const;
    /** The name is shown on the top beam, once the teleporter has been given one. */
    UPROPERTY(SaveGame, Replicated)
    bool ShowName = true;
    /** "Personnel Teleporter 1A2B3C4D", as BeginPlay names a new one. */
    static bool IsDefaultName(const FString &Name);
    /** Server: gives every teleporter the present name of its hub. */
    static void RefreshHubNames(const TArray<FTeleportLogisticsChannel> &Channels);
    /** The same for this one only, as a copy in a blueprint designer is not in Live(). */
    void RefreshHubName(const TArray<FTeleportLogisticsChannel> &Channels);
    /** Server: its row in the Personnel Teleporter and Teleporter Hub windows. */
    FTeleportLogisticsTravelDestination Describe() const;
    double BusyUntil = 0;

  private:
    UPROPERTY()
    TObjectPtr<class UStaticMeshComponent> Mesh;
    UPROPERTY()
    TObjectPtr<class UFGPowerConnectionComponent> Power;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> Screen;
    /** Cached signal materials; the timer below must not load them per call. */
    UPROPERTY()
    TObjectPtr<class UMaterialInterface> PoweredSignal;
    UPROPERTY()
    TObjectPtr<class UMaterialInterface> UnpoweredSignal;
    FTimerHandle VisualTimer;
    bool Removed = false;
    bool HasVisualPower = false, LastVisualPower = false;
    void UpdateVisual();
    /** Front and rear of the top beam; made when a player first comes near. */
    UPROPERTY(Transient)
    TArray<TObjectPtr<class UTeleportLogisticsNameplate>> Nameplates;
    bool NameplatesNear = false;
    void UpdateNameplates(bool On);
};

USTRUCT()
struct FTeleportLogisticsTravelNetwork
{
    GENERATED_BODY()
    /** Empty: the teleporters without a hub. */
    UPROPERTY()
    FString Name;
    UPROPERTY()
    int32 Count = 0;
};
USTRUCT()
struct FTeleportLogisticsTravelDirectory
{
    GENERATED_BODY()
    UPROPERTY()
    TObjectPtr<ATeleportLogisticsTravelHub> Source;
    UPROPERTY()
    TArray<FTeleportLogisticsTravelDestination> Destinations;
    /** Every hub in use, whatever the search and filter, in list order. */
    UPROPERTY()
    TArray<FTeleportLogisticsTravelNetwork> Networks;
    /** The Teleporter Hubs to choose from. */
    UPROPERTY()
    TArray<FTeleportLogisticsChannel> Hubs;
    /** All destinations, whatever the search and filter. */
    UPROPERTY()
    int32 Everywhere = 0;
    static constexpr int32 PageSize = 32;
    /** Sorts, counts, filters and pages All into this. Own hub first, then the others by name, then those without one.
     *  EveryNetwork ignores Network. */
    void Fill(TArray<FTeleportLogisticsTravelDestination> All, const FString &Own, bool EveryNetwork, const FString &Network,
              const FString &Search, int32 AskedPage);
    UPROPERTY()
    uint32 Sequence = 0;
    UPROPERTY()
    int32 Total = 0;
    UPROPERTY()
    int32 Page = 0;
    UPROPERTY()
    bool Powered = false;
    UPROPERTY()
    FText Message;
};
DECLARE_MULTICAST_DELEGATE_OneParam(FTeleportLogisticsTravelDirectoryEvent, const FTeleportLogisticsTravelDirectory &);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FTeleportLogisticsTravelResultEvent, ATeleportLogisticsTravelHub *, bool, const FText &);
UCLASS()
class TELEPORTLOGISTICS_API UTeleportLogisticsTravelRemote : public UFGRemoteCallObject
{
    GENERATED_BODY()
  public:
    UPROPERTY(Replicated)
    bool Registered = true;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &Out) const override;
    UFUNCTION(Server, Reliable, WithValidation)
    void ServerDirectory(ATeleportLogisticsTravelHub *Source, const FString &Search, bool EveryNetwork,
                         const FString &Network, int32 Page, uint32 Sequence);
    UFUNCTION(Server, Reliable, WithValidation)
    void ServerTravel(ATeleportLogisticsTravelHub *Source, FGuid Destination);
    UFUNCTION(Server, Reliable, WithValidation)
    void ServerConfigure(ATeleportLogisticsTravelHub *Source, const FString &Name, FGuid Channel, bool ShowName);
    UFUNCTION(Server, Reliable, WithValidation)
    void ServerSetIcon(ATeleportLogisticsTravelHub *Source, int32 IconId);
    UFUNCTION(Client, Reliable)
    void ClientDirectory(const FTeleportLogisticsTravelDirectory &Data);
    UFUNCTION(Client, Reliable)
    void ClientResult(ATeleportLogisticsTravelHub *Source, bool Success, const FText &Message);
    FTeleportLogisticsTravelDirectoryEvent OnDirectory;
    FTeleportLogisticsTravelResultEvent OnResult;
    uint32 NextSequence()
    {
        return ++SequenceCounter;
    }

  private:
    FText CheckSource(ATeleportLogisticsTravelHub *Source) const;
    double LastRead = -100, LastWrite = -100;
    uint32 SequenceCounter = 0;
};

UCLASS()
class TELEPORTLOGISTICS_API UTeleportLogisticsTravelWidget : public UFGInteractWidget
{
    friend class FTeleportLogisticsTravelTest;
    friend class FTeleportLogisticsWikiCaptureTest;
    GENERATED_BODY()
  public:
    UTeleportLogisticsTravelWidget(const FObjectInitializer &Init);
    virtual void Init_Implementation() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void OnEscapePressed_Implementation() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry &, const FKeyEvent &) override;

  private:
    UPROPERTY()
    TObjectPtr<ATeleportLogisticsTravelHub> Source;
    UPROPERTY()
    TObjectPtr<UTeleportLogisticsTravelRemote> Remote;
    TSharedPtr<class SBox> Root;
    TSharedPtr<class SVerticalBox> Rows;
    TSharedPtr<class SVerticalBox> NetworkList;
    TSharedPtr<class SEditableTextBox> Search, Name;
    /** The hub choice, not yet saved. */
    FGuid Chosen;
    /** The Show name choice, not yet saved. */
    bool ShowName = true;
    /** The hub the list is narrowed to; unset for all of them. */
    TOptional<FString> Filter, RequestedFilter;
    TSharedPtr<class STextBlock> Status;
    FDelegateHandle DirectoryHandle, ResultHandle;
    FTimerHandle PollTimer;
    FTeleportLogisticsTravelDirectory Data;
    FGuid Selected;
    int32 Page = 0;
    bool Closing = false, Pending = false;
    double PendingSince = 0, FeedbackUntil = 0;
    FString LastList;
    uint32 DirectoryRequest = 0, DirectoryEpoch = 0;
    FString RequestedSearch;
    int32 RequestedPage = 0;
    double DirectoryRequestedAt = 0;
    bool PickingIcons = false;
    int32 IconTotal = 0;
    TMap<int32, TSharedPtr<FSlateBrush>> IconBrushes;
    UPROPERTY()
    TArray<TObjectPtr<UObject>> IconResources;
    /** Shown while the icon database has not yet produced a texture for a row. Held as a
     *  member so the pointer stays valid and the brush is never cached against an id. */
    FSlateBrush FallbackBrush;
    UPROPERTY()
    TObjectPtr<UTexture2D> FallbackTexture;
    /** The icon library, filtered and ordered once when the picker opens. */
    TArray<FIconData> IconsSorted;
    FTimerHandle IconSearchTimer;
    FSlateBrush PlateBrush;
    UPROPERTY()
    TObjectPtr<UTexture2D> PlateTexture;
    const FSlateBrush *IconBrush(int32 IconId);
    void ShowIcons();
    void ToggleIcons();
    void Start();
    void Poll();
    void Receive(const FTeleportLogisticsTravelDirectory &);
    void Result(ATeleportLogisticsTravelHub *ResultSource, bool Success, const FText &Message);
    FReply Close();
    FString TypedName() const;
    FText ChosenName() const;
    bool CanSave() const;
    FReply Save();
    void FilterBy(const TOptional<FString> &NewFilter);
    void TurnPage(int32 By);
    TSharedRef<SWidget> HubMenu();
    void RenderNetworks();
};

