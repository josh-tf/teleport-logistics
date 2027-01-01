#pragma once
#include "CoreMinimal.h"
#include "UI/FGInteractWidget.h"
#include "TeleportLogisticsTypes.h"
#include "Styling/SlateBrush.h"
#include "FGIconLibrary.h"
#include "TeleportLogisticsWidget.generated.h"

/** The close keys as the game draws a key in its prompts: Esc, and E when "Close windows
 *  with E" is on. Shared by the endpoint, hub and Personnel Teleporter windows. */
TELEPORTLOGISTICS_API TSharedRef<class SWidget> TeleportLogisticsCloseKeys(const UObject *Context, float Size);

class SVerticalBox;
class SEditableTextBox;
class STextBlock;
class SBox;
class ATeleportLogisticsBuilding;
class AFGCharacterPlayer;
class UTeleportLogisticsRemoteCall;

UCLASS()
class TELEPORTLOGISTICS_API UTeleportLogisticsWidget : public UFGInteractWidget
{
    GENERATED_BODY()
#if WITH_DEV_AUTOMATION_TESTS
    friend class FTeleportLogisticsInteractionCloseTest;
    friend class FTeleportLogisticsUIDesignTest;
    friend class FTeleportLogisticsWikiCaptureTest;
#endif
  public:
    UTeleportLogisticsWidget(const FObjectInitializer &ObjectInitializer);
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void Init_Implementation() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry &Geometry, const FKeyEvent &Key) override;
    virtual FReply NativeOnKeyDown(const FGeometry &Geometry, const FKeyEvent &Key) override;
    virtual void OnEscapePressed_Implementation() override;
    virtual void ReleaseSlateResources(bool ReleaseChildren) override;

  private:
    UPROPERTY()
    TObjectPtr<ATeleportLogisticsBuilding> Context;
    UPROPERTY()
    TObjectPtr<UTeleportLogisticsRemoteCall> Remote;
    FTeleportLogisticsSnapshot Data;
    FGuid SelectedChannel;
    TMap<FGuid, int32> RouteIndices;
    FGuid SelectedRoute;
    FTimerHandle RefreshTimer, IconSearchTimer;
    FDelegateHandle SnapshotHandle;
    TSharedPtr<SVerticalBox> RoutesBox, Directory;
    TSharedPtr<SBox> ContentRoot;
    TSharedPtr<SEditableTextBox> NameField, RouteField, SearchField;
    TSharedPtr<STextBlock> Status;
    bool Closing = false;
    bool InitializedSelection = false;
    bool Pending = false;
    bool Dirty = false;
    bool SyncingFields = false;
    bool LastActionFailed = false;
    double PendingSince = 0;
    FString PendingAction;
    FString Confirmation;
    FGuid ConfirmationRoute;
    /** Where the confirmed "move" takes the route. */
    FGuid MoveChannel;
    FString LastListKey, LastDirectoryKey, LastEndpointsKey;
    /** The last action's result, shown until the next action. Empty in a new window. */
    FText ActionMessage;
    /** A hub's one list: what opens under its selected route, its folded sections, and the icon picker that takes its place. */
    TSharedPtr<SWidget> RouteDetail, HubList;
    TSharedPtr<SVerticalBox> EndpointsBox, IconRows;
    TSharedPtr<class SScrollBox> ListScroll;
    TSharedPtr<SBox> ListHost;
    bool RoutesFolded = false, PortalsFolded = false, PickingIcon = false;
    int32 PickedIcon = INDEX_NONE;
    TArray<FIconData> IconsSorted;
    double SelectedAt = -100;
    TSharedPtr<SBox> ConfirmationHost;
    UPROPERTY(Transient)
    FSlateBrush PlateBrush;
    UPROPERTY(Transient)
    FSlateBrush MeterBrush;
    UPROPERTY(Transient)
    FSlateBrush BuildingBrush;
    /** The Personnel Teleporters' sign icons, and the building's own until one is known. */
    TMap<int32, TSharedPtr<FSlateBrush>> PortalIcons;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UObject>> PortalIconResources;
    UPROPERTY(Transient)
    FSlateBrush PortalBrush;
    const FSlateBrush *PortalIcon(int32 Id);
    void RenderPortals(const FString &Filter);
    void RenderEndpoints();
    void PickIcon(bool Open);
    void ShowIcons();
    void LoadPresentation();
    TSharedRef<SWidget> Frame(const TSharedRef<SWidget> &Body, const FText &Title);
    TSharedRef<SWidget> Action(
        const FText &Label, TFunction<FReply()> Callback, TFunction<bool()> Enabled = [] { return true; },
        bool Primary = false, const FText &Hint = FText());
    TSharedRef<SWidget> Plate(const TSharedRef<SWidget> &Body);
    TSharedRef<SWidget> BuildEndpoint();
    TSharedRef<SWidget> BuildHub();
    TSharedRef<SWidget> BuildRoutes();
    TSharedRef<SWidget> BuildRouteDetail();
    TSharedRef<SWidget> Pager(int32 &Current, const int32 &Total);
    void Section(const TSharedRef<SVerticalBox> &List, const FText &Title, TFunction<int32()> Count, bool &Folded, const TSharedRef<SWidget> &Body);
    TSharedRef<SWidget> BuildMetrics();
    TSharedRef<SWidget> ChannelPicker();
    /** The channels as buttons, after "All hubs" (unset) if OfferAll. */
    TSharedRef<SWidget> ChannelList(bool OfferAll, TOptional<FGuid> Chosen, TFunction<void(TOptional<FGuid>)> Pick);
    TSharedRef<SWidget> MapOptions();
    TSharedRef<SWidget> MapMenu();
    /** The subsystem, if this player is the one who decides what the map shows; otherwise null. */
    class ATeleportLogisticsSubsystem *MapHost() const;
    const FTeleportLogisticsRoute *FindRoute(FGuid Id) const;
    const FTeleportLogisticsRoute *Selected() const;
    const FTeleportLogisticsRoute *PreviewRoute() const;
    FText ChannelName(FGuid Id) const;
    FText RoutePath(FGuid Id) const;
    /** Whether the snapshot carries Channel's routes; it lists only some channels. */
    bool RoutesListed(FGuid Channel) const;
    void StageChanges();
    void SelectRoute(FGuid Id);
    void BeginAction(const FString &Action);
    void ConfirmAction(const FString &Action);
    void UpdateConfirmation();
    bool CanManage() const;
    bool CanAct() const;
    bool NameTooLong() const;
    bool CanApply() const;
    int32 Page = 0;
    /** The page the last snapshot was asked for, so a stale answer cannot move the view. */
    int32 RequestedPage = 0;
    /** What the last snapshot was asked for, so a change is requested without the idle wait. */
    FGuid RequestedChannel, RequestedRoute;
    /** The user's refresh interval: the gap between idle polls. */
    double PollSeconds = 1;
    int32 PortalPage = 0, RequestedPortalPage = 0;
    int32 VisibleRouteCount = 0;
    double LastPollSent = -100;
    uint32 NextRequestId = 0;
    uint32 LastReceivedRequestId = 0;
    TSharedRef<SWidget> BuildPanel();
    void InitializeInteraction();
    void Refresh();
    void Receive(const FTeleportLogisticsSnapshot &Snapshot);
    void RenderLists();
    void StopPolling();
    FReply Close();
};
