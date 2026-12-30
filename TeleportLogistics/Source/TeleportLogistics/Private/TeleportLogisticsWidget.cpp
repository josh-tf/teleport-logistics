#include "TeleportLogisticsWidget.h"
#include "TeleportLogisticsAsset.h"
#include "TeleportLogisticsSettings.h"
#include "TeleportLogisticsLog.h"
#include "TeleportLogisticsBuilding.h"
#include "TeleportLogisticsRemoteCall.h"
#include "FGCharacterPlayer.h"
#include "FGHUD.h"
#include "FGPlayerController.h"
#include "FGIconDatabaseSubsystem.h"
#include "TeleportLogisticsTravel.h"
#include "UI/FGGameUI.h"
#include "TimerManager.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "UObject/StrongObjectPtr.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Engine/World.h"
#include "TeleportLogisticsSubsystem.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Input/Reply.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "InputCoreTypes.h"
#include "Misc/ComparisonUtility.h"
#include "Framework/Application/SlateApplication.h"

#define LOCTEXT_NAMESPACE "TeleportLogistics"

namespace
{
FLinearColor Hex(const TCHAR *Value)
{
    return FLinearColor(FColor::FromHex(Value));
}
const FLinearColor TextPrimary = Hex(TEXT("E8E8E8"));
const FLinearColor TextMuted = Hex(TEXT("ADADAD"));
const FLinearColor FicsitOrange = Hex(TEXT("E8963C"));
const FLinearColor Cyan = Hex(TEXT("4FC3E8"));
const FLinearColor Green = Hex(TEXT("7FC05F"));
const FLinearColor Warning = Hex(TEXT("E8C33C"));
const FLinearColor ErrorColor = Hex(TEXT("D1705E"));
const FLinearColor Panel = Hex(TEXT("202021"));
const FLinearColor PanelRaised = Hex(TEXT("333333"));
const FLinearColor PanelSelected = Hex(TEXT("3A2F22"));
FSlateFontInfo Font(float Size, bool Bold = false)
{
    Size *= .9f; // Compact typography leaves room for fields at the game UI scale.
    // FontFace assets are not Slate font providers. Use the native composite
    // font so Heebo weights and the game's language fallbacks resolve correctly.
    static TStrongObjectPtr<UFont> Family(
        LoadObject<UFont>(nullptr, TEXT("/Game/FactoryGame/Interface/Font/DescriptionText.DescriptionText")));
    return Family.IsValid() ? FSlateFontInfo(Family.Get(), Size, Bold ? TEXT("Bold") : TEXT("Regular"))
                            : FCoreStyle::GetDefaultFontStyle(Bold ? TEXT("Bold") : TEXT("Regular"), Size);
}
TSharedRef<STextBlock> Text(const FText &Value, float Size = 15, FLinearColor Color = TextPrimary,
                            bool Bold = false)
{
    return SNew(STextBlock)
        .Text(Value)
        .Font(Font(Size, Bold))
        .ColorAndOpacity(Color)
        .AutoWrapText(true);
}
TSharedRef<SWidget> KeyCap(const FText &Key, float Size)
{
    // The orange key of the game's "Press E to ..." prompts.
    static const FSlateRoundedBoxBrush Cap(FLinearColor::FromSRGBColor(FColor(0xE5, 0x8C, 0x3A)), 3.f);
    return SNew(SBorder)
        .BorderImage(&Cap)
        .Padding(FMargin(5, 0))
        .VAlign(VAlign_Center)[SNew(STextBlock)
                                   .Text(Key)
                                   .Font(Font(Size, true))
                                   .ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(0x1E, 0x1E, 0x1E)))];
}
TSharedRef<SWidget> Sized(const TSharedRef<SWidget> &Button, float Width = 186)
{
    // Both action rows use one width so the column reads as a pair, not a stack of
    // differently sized buttons.
    return SNew(SBox).MinDesiredWidth(Width).HAlign(HAlign_Fill)[Button];
}
TSharedRef<STextBlock> Live(TFunction<FText()> Value, float Size = 15, FLinearColor Color = TextPrimary,
                            bool Bold = false)
{
    return SNew(STextBlock)
        .Text_Lambda([Value] { return Value(); })
        .Font(Font(Size, Bold))
        .ColorAndOpacity(Color)
        .AutoWrapText(true);
}
TSharedRef<STextBlock> Line(const FText &Value, float Size = 15, FLinearColor Color = TextPrimary)
{
    return SNew(STextBlock)
        .Text(Value)
        .ToolTipText(Value)
        .Font(Font(Size))
        .ColorAndOpacity(Color)
        .OverflowPolicy(ETextOverflowPolicy::Ellipsis);
}
const FButtonStyle &ButtonStyle()
{
    static FButtonStyle Style = [] {
        FButtonStyle V;
        V.SetNormal(FSlateColorBrush(PanelRaised));
        V.SetHovered(FSlateColorBrush(Hex(TEXT("505050"))));
        V.SetPressed(FSlateColorBrush(FicsitOrange));
        V.SetDisabled(FSlateColorBrush(Hex(TEXT("242424"))));
        V.SetNormalPadding(FMargin(10, 5));
        V.SetPressedPadding(FMargin(10, 5));
        return V;
    }();
    return Style;
}
const FEditableTextBoxStyle &InputStyle()
{
    static FEditableTextBoxStyle Style = [] {
        auto V = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(TEXT("NormalEditableTextBox"));
        V.SetFont(Font(14))
            .SetForegroundColor(TextPrimary)
            .SetFocusedForegroundColor(TextPrimary)
            .SetBackgroundColor(FLinearColor::White)
            .SetPadding(FMargin(9, 5));
        V.SetBackgroundImageNormal(FSlateColorBrush(Hex(TEXT("141414"))));
        V.SetBackgroundImageHovered(FSlateColorBrush(Hex(TEXT("202020"))));
        // A subtle amber well makes focus visible without washing out the text.
        V.SetBackgroundImageFocused(FSlateColorBrush(Hex(TEXT("3A2F22"))));
        V.SetBackgroundImageReadOnly(FSlateColorBrush(Hex(TEXT("242424"))));
        return V;
    }();
    return Style;
}
TSharedRef<SWidget> Surface(const TSharedRef<SWidget> &Body, FLinearColor Color = Panel,
                            FMargin Padding = FMargin(12))
{
    return SNew(SBorder)
        .BorderImage(FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox")))
        .BorderBackgroundColor(Color)
        .Padding(Padding)[Body];
}
void Group(const TSharedRef<SVerticalBox> &Box, const FText &Label, const TSharedRef<SWidget> &Body)
{
    Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(Label, 12, TextMuted, true)];
    Box->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[Body];
}
TSharedRef<SWidget> Place(const FVector &At)
{
    auto Shown = Text(FText::Format(INVTEXT("X {0}  Y {1}  Z {2}"), TeleportLogisticsNumber(At.X / 100), TeleportLogisticsNumber(At.Y / 100),
                                    TeleportLogisticsNumber(At.Z / 100)), 11, TextMuted);
    Shown->SetToolTipText(LOCTEXT("HeadPosition", "POSITION (m)"));
    return Shown;
}
FText Rate(const FTeleportLogisticsRoute *R)
{
    if (!R)
        return INVTEXT("—");
    return R->Medium == ETeleportLogisticsMedium::Items
               ? FText::Format(LOCTEXT("RateItems", "{0} items/min"), TeleportLogisticsNumber(R->UnitsPerMinute))
               : FText::Format(LOCTEXT("RateFluid", "{0} m³/min"), TeleportLogisticsNumber(R->UnitsPerMinute / 1000.0, 1));
}
} // namespace
TSharedRef<SWidget> TeleportLogisticsCloseKeys(const UObject *Context, float Size)
{
    auto Keys = SNew(SHorizontalBox);
    Keys->AddSlot().AutoWidth().VAlign(VAlign_Center)[KeyCap(LOCTEXT("KeyEsc", "Esc"), Size)];
    if (UTeleportLogisticsConfig::CloseWithE(Context))
        Keys->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[KeyCap(INVTEXT("E"), Size)];
    return Keys;
}
UTeleportLogisticsWidget::UTeleportLogisticsWidget(const FObjectInitializer &ObjectInitializer) : Super(ObjectInitializer)
{
    mSupportsCaching = false;
    mSupportsStacking = false;
    SetIsFocusable(true);
    mUseKeyboard = true;
    mUseMouse = true;
    mCaptureInput = true;
    mDisablePlayerActions = true;
    mDisableBuildGunActions = true;
    mDisablePlayerEquipmentManagement = true;
    mFlushMouseKeysOnOpen = true;
    mDesiredHorizontalAlignment = HAlign_Fill;
    mDesiredVerticalAlignment = VAlign_Fill;
    mDesiredAlignmentSize = FSlateChildSize(ESlateSizeRule::Fill);
}
void UTeleportLogisticsWidget::Init_Implementation()
{
    Super::Init_Implementation();
    InitializeInteraction();
}
void UTeleportLogisticsWidget::NativeConstruct()
{
    Super::NativeConstruct();
    UE_LOG(LogTeleportLogistics, Verbose, TEXT("TeleportLogistics: interaction widget constructed for %s"),
           *GetNameSafe(mInteractObject));
    InitializeInteraction();
}
void UTeleportLogisticsWidget::InitializeInteraction()
{
    auto *Building = Cast<ATeleportLogisticsBuilding>(mInteractObject);
    if (Closing || IsRunningDedicatedServer() || !IsValid(Building))
        return;
    if (Context != Building)
    {
        if (Remote)
            Remote->OnSnapshot.Remove(SnapshotHandle);
        Remote = nullptr;
        Context = Building;
        Data = FTeleportLogisticsSnapshot();
        RouteIndices.Reset();
        SelectedChannel.Invalidate();
        SelectedRoute.Invalidate();
        InitializedSelection = false;
        Dirty = Pending = LastActionFailed = false;
        Confirmation.Empty();
        ActionMessage = FText::GetEmpty();
        LastListKey.Empty();
        Page = RequestedPage = PortalPage = RequestedPortalPage = 0;
        PickingIcon = false;
        RequestedChannel.Invalidate();
        RequestedRoute.Invalidate();
        LastPollSent = -100;
        LastReceivedRequestId = 0;
        if (ContentRoot)
            ContentRoot->SetContent(BuildPanel());
    }
    // The timer only checks; Refresh decides when a request goes. A short period lets a
    // pending action, page or new route answer quickly while idle polls keep the user's pace.
    PollSeconds = UTeleportLogisticsConfig::RefreshSeconds(this);
    if (GetWorld())
        GetWorld()->GetTimerManager().SetTimer(RefreshTimer, this, &UTeleportLogisticsWidget::Refresh, 0.1f, true,
                                               0.01f);
}
TSharedRef<SWidget> UTeleportLogisticsWidget::RebuildWidget()
{
    SAssignNew(ContentRoot, SBox);
    Context = Cast<ATeleportLogisticsBuilding>(mInteractObject);
    ContentRoot->SetContent(BuildPanel());
    return ContentRoot.ToSharedRef();
}
void UTeleportLogisticsWidget::LoadPresentation()
{
    auto LoadBrush = [](FSlateBrush &Brush, const TCHAR *Path, float Margin) {
        if (auto *Texture = TeleportLogisticsAsset<UTexture2D>(Path))
        {
            Brush.SetResourceObject(Texture);
            Brush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
            Brush.DrawAs = ESlateBrushDrawType::Box;
            Brush.Margin = FMargin(Margin);
        }
    };
    LoadBrush(PlateBrush, TEXT("/TeleportLogistics/UI/T_TeleporterUI_Plate.T_TeleporterUI_Plate"), .10f);
    LoadBrush(MeterBrush, TEXT("/TeleportLogistics/UI/T_TeleporterUI_Meter.T_TeleporterUI_Meter"), .12f);
    const auto *E = Cast<ATeleportLogisticsEndpoint>(Context);
    const FString Kind = !E ? TEXT("Hub")
                            : FString(E->Medium == ETeleportLogisticsMedium::Items ? TEXT("Item") : TEXT("Fluid")) +
                                  (E->Input ? TEXT("Input") : TEXT("Output"));
    LoadBrush(BuildingBrush, *FString::Printf(TEXT("/TeleportLogistics/Icons/T_Teleporter%s_256.T_Teleporter%s_256"), *Kind, *Kind),
              0);
    BuildingBrush.DrawAs = ESlateBrushDrawType::Image;
    LoadBrush(PortalBrush, TEXT("/TeleportLogistics/Icons/T_TeleporterTravelHub_256.T_TeleporterTravelHub_256"), 0);
    PortalBrush.DrawAs = ESlateBrushDrawType::Image;
}
TSharedRef<SWidget> UTeleportLogisticsWidget::Plate(const TSharedRef<SWidget> &Body)
{
    return SNew(SBorder)
        .BorderImage(&PlateBrush)
        .BorderBackgroundColor(FLinearColor(.38f, .38f, .38f, 1.f))
        // The plate art carries a dark band across its bottom edge, drawn un-stretched
        // Margin.Bottom * ImageSize.Y deep. Content has to clear it or the bottom-most
        // row sits on the band, which is what clipped the confirmation buttons. The
        // other three edges are plain art, so they keep their original spacing.
        .Padding(FMargin(20, 20, 20, PlateBrush.Margin.Bottom * PlateBrush.ImageSize.Y + 12))[Body];
}
TSharedRef<SWidget> UTeleportLogisticsWidget::Action(const FText &Label, TFunction<FReply()> Callback,
                                         TFunction<bool()> Enabled, bool Primary, const FText &Hint)
{
    // One Slate layout path in the game and tests; Blueprint button internals
    // impose independent minimum sizes that cannot fit these compact rows.
    return SNew(SButton)
        .ButtonStyle(&ButtonStyle())
        .ContentPadding(FMargin(10, 5))
        .IsEnabled_Lambda([Enabled] { return Enabled(); })
        .ToolTipText(Hint)
        .ButtonColorAndOpacity(Primary ? FicsitOrange : FLinearColor::White)
        .OnClicked_Lambda([this, Callback, Enabled] {
            return !Closing && Enabled() ? Callback() : FReply::Handled();
        })[Line(Label, 14, TextPrimary)];
}
TSharedRef<SWidget> UTeleportLogisticsWidget::Frame(const TSharedRef<SWidget> &Body, const FText &Title)
{
    // Own the frame geometry while FGInteractWidget owns focus/close lifetime.
    return SNew(SVerticalBox) +
           SVerticalBox::Slot().AutoHeight()[Surface(
               SNew(SHorizontalBox) +
                   SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(16, 0)[Text(Title, 18)] +
                   SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[TeleportLogisticsCloseKeys(this, 12)] +
                   SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(54).HeightOverride(42)[Action(
                       INVTEXT("×"), [this] { return Close(); }, [] { return true; }, false,
                       LOCTEXT("Close", "Close"))]],
               Hex(TEXT("3E3E3E")), FMargin(0))] +
           SVerticalBox::Slot().FillHeight(1)[Body];
}
const FTeleportLogisticsRoute *UTeleportLogisticsWidget::FindRoute(FGuid Id) const
{
    const int32 *Index = RouteIndices.Find(Id);
    return Index && Data.Routes.IsValidIndex(*Index) ? &Data.Routes[*Index] : nullptr;
}
const FTeleportLogisticsRoute *UTeleportLogisticsWidget::Selected() const
{
    return FindRoute(SelectedRoute);
}
const FTeleportLogisticsRoute *UTeleportLogisticsWidget::PreviewRoute() const
{
    const auto *Endpoint = Cast<ATeleportLogisticsEndpoint>(Context);
    if (!Endpoint || !RouteField) return Selected();
    const FString Name = RouteField->GetText().ToString().TrimStartAndEnd();
    return Data.Routes.FindByPredicate([this, Endpoint, &Name](const FTeleportLogisticsRoute &Route) {
        return Route.Channel == SelectedChannel && Route.Medium == Endpoint->Medium &&
            Route.Name.Equals(Name, ESearchCase::IgnoreCase);
    });
}
FText UTeleportLogisticsWidget::ChannelName(FGuid Id) const
{
    if (!Id.IsValid())
        return LOCTEXT("DefaultChannel", "Default");
    const auto *C = Data.Channels.FindByPredicate([Id](const auto &V) { return V.Id == Id; });
    return C ? FText::FromString(C->Name) : LOCTEXT("ChannelUnavailable", "Unavailable channel");
}
FText UTeleportLogisticsWidget::RoutePath(FGuid Id) const
{
    const auto *R = FindRoute(Id);
    return R ? FText::Format(INVTEXT("{0} / {1}"), ChannelName(R->Channel), FText::FromString(R->Name)) : LOCTEXT("Unassigned", "Unassigned");
}
bool UTeleportLogisticsWidget::RoutesListed(FGuid Channel) const
{
    // Mirrors Snapshot: the channel asked for and the context's own. Any other channel's
    // routes are still on their way.
    if (Channel == Data.Channel || (Cast<ATeleportLogisticsHub>(Context) && Channel == Data.Context))
        return true;
    const auto *Assigned = FindRoute(Data.AssignedRoute);
    return Assigned && Assigned->Channel == Channel;
}
bool UTeleportLogisticsWidget::CanAct() const
{
    return !Closing && !Pending && Data.ContextAvailable && Remote && !NameTooLong();
}
bool UTeleportLogisticsWidget::NameTooLong() const
{
    const auto Over = [](const TSharedPtr<SEditableTextBox> &Field) {
        return Field && Field->GetText().ToString().TrimStartAndEnd().Len() > 64;
    };
    return Over(NameField) || Over(RouteField);
}
bool UTeleportLogisticsWidget::CanManage() const
{
    const auto *R = Selected();
    return CanAct() && Data.HubPowered && R && Context &&
           (R->Channel == Data.Context || !R->Channel.IsValid());
}
bool UTeleportLogisticsWidget::CanApply() const
{
    if (!CanAct() || !Dirty || !NameField || NameField->GetText().ToString().TrimStartAndEnd().IsEmpty())
        return false;
    return Cast<ATeleportLogisticsHub>(Context)
               ? Data.HubPowered
               : RouteField && !RouteField->GetText().ToString().TrimStartAndEnd().IsEmpty();
}
void UTeleportLogisticsWidget::StageChanges()
{
    if (!SyncingFields)
    {
        Dirty = true;
        if (Cast<ATeleportLogisticsEndpoint>(Context) && RouteField)
        {
            const FString Draft = RouteField->GetText().ToString().TrimStartAndEnd();
            const auto *Route = Data.Routes.FindByPredicate([this, &Draft](const auto &R) {
                return R.Channel == SelectedChannel && R.Name.Equals(Draft, ESearchCase::IgnoreCase);
            });
            SelectedRoute = Route ? Route->Id : FGuid();
        }
        Confirmation.Empty();
        UpdateConfirmation();
    }
}
void UTeleportLogisticsWidget::SelectRoute(FGuid Id)
{
    SelectedRoute = Id;
    SelectedAt = FPlatformTime::Seconds();
    Page = 0;
    Confirmation.Empty();
    UpdateConfirmation();
    if (const auto *R = Selected())
    {
        SelectedChannel = R->Channel;
        RouteField->SetText(FText::FromString(R->Name));
    }
    LastListKey.Empty();
    RenderLists();
    Refresh();
}
TSharedRef<SWidget> UTeleportLogisticsWidget::ChannelList(bool OfferAll, TOptional<FGuid> Chosen, TFunction<void(TOptional<FGuid>)> Pick)
{
    auto List = SNew(SVerticalBox);
    const auto Add = [&](const TOptional<FGuid> &Id, const FText &Name) {
        List->AddSlot().AutoHeight()
            [SNew(SButton)
                 .ButtonStyle(&ButtonStyle())
                 .ContentPadding(FMargin(10, 5))
                 .OnClicked_Lambda([Pick, Id] {
                     Pick(Id);
                     return FReply::Handled();
                 })[Line(Name, 15, Chosen == Id ? FicsitOrange : TextPrimary)]];
    };
    if (OfferAll)
        Add({}, LOCTEXT("TravelAllHubs", "All hubs"));
    for (const auto &C : Data.Channels)
        Add(C.Id, ChannelName(C.Id));
    if (Data.Channels.IsEmpty())
        List->AddSlot().AutoHeight()[Text(LOCTEXT("Connecting", "Connecting…"))];
    return SNew(SBox).WidthOverride(310).MaxDesiredHeight(
        300)[SNew(SScrollBox) + SScrollBox::Slot()[List]];
}
TSharedRef<SWidget> UTeleportLogisticsWidget::ChannelPicker()
{
    return SNew(SComboButton)
        .ButtonStyle(&ButtonStyle())
        .ContentPadding(FMargin(9, 4))
        .IsEnabled_Lambda([this] { return !Pending && Data.ContextAvailable; })
        .OnGetMenuContent_Lambda([this] {
            return ChannelList(false, SelectedChannel, [this](TOptional<FGuid> Id) {
                SelectedChannel = Id.Get(FGuid());
                SelectedRoute.Invalidate();
                Page = PortalPage = 0;
                RouteField->SetText(FText::GetEmpty());
                StageChanges();
                LastListKey.Empty();
                RenderLists();
                Refresh();
                FSlateApplication::Get().DismissAllMenus();
            });
        })
        .ButtonContent()[Live([this] { return ChannelName(SelectedChannel); })];
}
ATeleportLogisticsSubsystem *UTeleportLogisticsWidget::MapHost() const
{
    // The host makes the markers for everyone, so only its own player can change them: in single player, or when
    // hosting. The subsystem exists on the server alone.
    const auto *World = GetWorld();
    return World && World->GetNetMode() != NM_Client ? ATeleportLogisticsSubsystem::Get(GetWorld()) : nullptr;
}
TSharedRef<SWidget> UTeleportLogisticsWidget::MapOptions()
{
    return SNew(SComboButton)
        .ButtonStyle(&ButtonStyle())
        .ContentPadding(FMargin(10, 5))
        .Visibility_Lambda([this] { return MapHost() ? EVisibility::Visible : EVisibility::Collapsed; })
        .OnGetMenuContent_Lambda([this] { return MapMenu(); })
        .ButtonContent()[Text(LOCTEXT("MapMarkers", "Map markers"), 14)];
}
TSharedRef<SWidget> UTeleportLogisticsWidget::MapMenu()
{
    struct FDraft
    {
        FTeleportLogisticsMapPolicy Policy;
        TOptional<FGuid> Filter;
    };
    auto Draft = MakeShared<FDraft>();
    Draft->Policy = UTeleportLogisticsConfig::MapPolicy(this);
    if (const auto *Host = MapHost())
        Draft->Filter = Host->GetMapFilter();
    auto List = SNew(SVerticalBox);
    const auto AddToggle = [&](const FText &Name, bool FTeleportLogisticsMapPolicy::*Member) {
        List->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
            [SNew(SCheckBox)
                 .IsChecked_Lambda([Draft, Member] { return Draft->Policy.*Member ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                 .OnCheckStateChanged_Lambda([Draft, Member](ECheckBoxState State) { Draft->Policy.*Member = State == ECheckBoxState::Checked; })
                 .Padding(FMargin(8, 0, 0, 0))[Text(Name, 14)]];
    };
    AddToggle(LOCTEXT("MapShowEndpoints", "Item and Fluid Teleporters"), &FTeleportLogisticsMapPolicy::Endpoints);
    AddToggle(LOCTEXT("MapShowHubs", "Teleporter Hubs"), &FTeleportLogisticsMapPolicy::Hubs);
    AddToggle(LOCTEXT("MapShowPersonnel", "Personnel Teleporters"), &FTeleportLogisticsMapPolicy::Personnel);
    List->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(8)];
    TSharedPtr<SComboButton> Filter;
    SAssignNew(Filter, SComboButton)
        .ButtonStyle(&ButtonStyle())
        .ContentPadding(FMargin(9, 4))
        .ButtonContent()[Live([this, Draft] {
            return Draft->Filter ? ChannelName(*Draft->Filter) : LOCTEXT("TravelAllHubs", "All hubs");
        })];
    Filter->SetOnGetMenuContent(FOnGetContent::CreateLambda([this, Draft, Weak = TWeakPtr<SComboButton>(Filter)] {
        return ChannelList(true, Draft->Filter, [Draft, Weak](TOptional<FGuid> Id) {
            Draft->Filter = Id;
            if (const auto Button = Weak.Pin())
                Button->SetIsOpen(false);
        });
    }));
    Group(List, LOCTEXT("MapHeadHub", "ONLY THIS HUB (UNTIL YOU QUIT)"), Filter.ToSharedRef());
    Group(List, LOCTEXT("MapHeadLimit", "MARKER LIMIT"),
          SNew(SSpinBox<int32>)
              .Font(Font(14))
              .MinValue(0)
              .MaxValue(FTeleportLogisticsMapPolicy::MaxLimit)
              .Value_Lambda([Draft] { return Draft->Policy.Limit; })
              .OnValueChanged_Lambda([Draft](int32 Value) { Draft->Policy.Limit = Value; }));
    List->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Live(
        [this] {
            const auto *Host = MapHost();
            return Host ? FText::Format(LOCTEXT("MapShown", "{0} of {1} markers shown, not counting Personnel Teleporters"),
                                        TeleportLogisticsNumber(Host->MapShown), TeleportLogisticsNumber(Host->MapWanted)) : FText::GetEmpty();
        },
        12, TextMuted)];
    List->AddSlot().AutoHeight()[Action(
        LOCTEXT("ApplyChanges", "Apply changes"),
        [this, Draft] {
            if (auto *Host = MapHost(); Host && UTeleportLogisticsConfig::SetMapPolicy(this, Draft->Policy))
                Host->SetMapFilter(Draft->Filter);
            FSlateApplication::Get().DismissAllMenus();
            return FReply::Handled();
        },
        [] { return true; }, true)];
    return SNew(SBox).WidthOverride(340)[Surface(List, Panel, FMargin(14))];
}
TSharedRef<SWidget> UTeleportLogisticsWidget::BuildRoutes()
{
    auto Box = SNew(SVerticalBox);
    Group(Box, LOCTEXT("HeadChannel", "CHANNEL"), ChannelPicker());
    Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(LOCTEXT("HeadRoutes", "ROUTES"), 12, TextMuted, true)];
    Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SAssignNew(SearchField, SEditableTextBox)
                                                        .Style(&InputStyle())
                                                        .HintText(LOCTEXT("SearchRoutes", "Search routes…"))
                                                        .OnTextChanged_Lambda([this](const FText &) {
                                                            LastListKey.Empty();
                                                            RenderLists();
                                                        })];
    Box->AddSlot().FillHeight(1)[SNew(SScrollBox) +
        SScrollBox::Slot()[SAssignNew(RoutesBox, SVerticalBox)]];
    return Box;
}
TSharedRef<SWidget> UTeleportLogisticsWidget::BuildMetrics()
{
    auto Metrics = SNew(SHorizontalBox);
    auto Metric = [this](const FText &Label, TFunction<FText()> Value) {
        auto B = SNew(SVerticalBox);
        B->AddSlot().AutoHeight()[Text(Label, 12, Hex(TEXT("5B5B5B")), true)];
        B->AddSlot().AutoHeight().Padding(0, 2)[Live(Value, 16, Hex(TEXT("323232")), true)];
        return SNew(SBox).MinDesiredHeight(76)[SNew(SBorder).BorderImage(&MeterBrush).Padding(FMargin(14, 12))[B]];
    };
    Metrics->AddSlot().FillWidth(1).Padding(
        0, 0, 4, 0)[Metric(LOCTEXT("HeadThroughput", "THROUGHPUT"), [this] { return Rate(PreviewRoute()); })];
    Metrics->AddSlot().FillWidth(1)[Metric(LOCTEXT("HeadState", "STATE"), [this] {
        const auto *R = PreviewRoute();
        if (!R) return RouteField && !RouteField->GetText().ToString().TrimStartAndEnd().IsEmpty()
            ? LOCTEXT("NewRoute", "New route") : LOCTEXT("Unassigned", "Unassigned");
        // Idle when the throughput beside it reads 0. Units are items, or litres shown as 0.1 m³.
        const bool Idle = R->UnitsPerMinute < (R->Medium == ETeleportLogisticsMedium::Items ? .5 : 50);
        return R->Paused ? LOCTEXT("RouteStatePaused", "Paused") : Idle ? LOCTEXT("RouteStateIdle", "Idle") : LOCTEXT("RouteStateActive", "Active");
    })];
    return Metrics;
}
TSharedRef<SWidget> UTeleportLogisticsWidget::BuildEndpoint()
{
    const auto *E = Cast<ATeleportLogisticsEndpoint>(Context);
    const bool Fluid = E && E->Medium == ETeleportLogisticsMedium::Fluid;
    auto Left = SNew(SVerticalBox);
    Group(Left, LOCTEXT("HeadLabel", "ENDPOINT LABEL"), SAssignNew(NameField, SEditableTextBox)
        .Style(&InputStyle()).Text(FText::FromString(Context ? Context->Label : TEXT("")))
        .IsReadOnly_Lambda([this] { return Pending || !Data.ContextAvailable; })
        .OnTextChanged_Lambda([this](const FText &) { StageChanges(); }));
    Left->AddSlot().FillHeight(1)[BuildRoutes()];
    Left->AddSlot().AutoHeight().Padding(0, 8, 0, 4)[Text(LOCTEXT("HeadRouteName", "ROUTE NAME"), 12, TextMuted, true)];
    Left->AddSlot().AutoHeight()[SAssignNew(RouteField, SEditableTextBox)
        .Style(&InputStyle()).HintText(LOCTEXT("RouteHint", "Choose a route or enter a new name"))
        .ToolTipText(LOCTEXT("RouteTip", "Select an existing route above, or enter a new name. Apply changes to save."))
        .IsReadOnly_Lambda([this] { return Pending || !Data.ContextAvailable; })
        .OnTextChanged_Lambda([this](const FText &) { StageChanges(); })];

    auto Right = SNew(SVerticalBox);
    Right->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(
        E && E->Input ? LOCTEXT("HeadSend", "SEND TO NETWORK") : LOCTEXT("HeadReceive", "RECEIVE FROM NETWORK"), 12, TextMuted, true)];
    Right->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Live([this] {
        return FText::Format(INVTEXT("{0} / {1}"), ChannelName(SelectedChannel),
            RouteField && !RouteField->GetText().IsEmpty() ? RouteField->GetText() : LOCTEXT("ChooseRoute", "Choose a route"));
    }, 15, FicsitOrange, true)];
    Right->AddSlot().AutoHeight()[BuildMetrics()];
    Right->AddSlot().AutoHeight().Padding(0, 4, 0, 12)[Text(LOCTEXT("MergeNote", "Inputs merge; outputs share deliveries."), 12, TextMuted)];
    auto Buffer = SNew(SVerticalBox);
    Buffer->AddSlot().AutoHeight()[Text(LOCTEXT("HeadBuffer", "LOCAL BUFFER"), 12, TextMuted, true)];
    Buffer->AddSlot().AutoHeight().Padding(0, 2)[Live([this, Fluid] {
        if (!Data.ContextAvailable) return LOCTEXT("WaitingServer", "Waiting for server…");
        return Fluid ? FText::Format(LOCTEXT("BufferFluid", "{0} / {1} m³"), TeleportLogisticsNumber(Data.Buffered / 1000.0, 1),
                                     TeleportLogisticsNumber(Data.Capacity / 1000.0, 1))
            : FText::Format(LOCTEXT("BufferItems", "{0} / {1} items"), TeleportLogisticsNumber(Data.Buffered), TeleportLogisticsNumber(Data.Capacity));
    }, 16, Fluid ? Cyan : TextPrimary, true)];
    Buffer->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(8)[SNew(SProgressBar)
        .Percent_Lambda([this] { return TOptional<float>(Data.Capacity > 0 ? FMath::Clamp(float(Data.Buffered) / Data.Capacity, 0.f, 1.f) : 0.f); })
        .FillColorAndOpacity(Fluid ? Cyan : FicsitOrange)]];
    Right->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Surface(Buffer, Panel, FMargin(8))];
    Right->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Text(LOCTEXT("DrainNote", "Drain this buffer before changing routes."), 12, TextMuted)];
    auto Toggle = SNew(SHorizontalBox);
    Toggle->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Live([this] {
        return !Data.ContextAvailable ? LOCTEXT("Connecting", "Connecting…") : Data.EndpointEnabled ? LOCTEXT("StateEnabled", "Enabled") : LOCTEXT("StateStandby", "Standby");
    }, 14)];
    Toggle->AddSlot().AutoWidth().VAlign(VAlign_Center)[Sized(Action(LOCTEXT("ToggleButton", "Enable / standby"), [this] {
        BeginAction(TEXT("toggle")); return FReply::Handled();
    }, [this] { return CanAct(); }, false, LOCTEXT("ToggleTip", "Contents are retained while disabled.")))];
    Right->AddSlot().AutoHeight()[Toggle];
    // Second row mirrors the toggle row so both buttons share a width, and the left
    // cell states why the action is unavailable instead of hiding it in a tooltip.
    auto Empty = SNew(SHorizontalBox);
    Empty->AddSlot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock)
        .Font(Font(14))
        .Text_Lambda([this, Fluid] {
            if (!Data.ContextAvailable)
                return LOCTEXT("Connecting", "Connecting…");
            if (Data.Buffered <= 0)
                return LOCTEXT("NothingBuffered", "Nothing buffered");
            if (Fluid && Data.EndpointEnabled)
                return LOCTEXT("DisableToFlush", "Disable to flush");
            return Fluid ? LOCTEXT("DiscardsFluid", "Discards the fluid") : LOCTEXT("MovesItems", "Moves items to you");
        })
        .ColorAndOpacity_Lambda([this, Fluid] {
            const bool Blocked = Fluid && Data.EndpointEnabled && Data.Buffered > 0;
            return FSlateColor(Blocked ? Warning : TextMuted);
        })];
    Empty->AddSlot().AutoWidth().VAlign(VAlign_Center)[Sized(Fluid
        ? Action(LOCTEXT("FlushButton", "Flush local buffer"), [this] {
              if (UTeleportLogisticsConfig::ConfirmFluidFlush(this))
                ConfirmAction(TEXT("flush"));
            else
                BeginAction(TEXT("flush"));
            return FReply::Handled();
          }, [this] { return CanAct() && !Data.EndpointEnabled && Data.Buffered > 0; }, false,
              LOCTEXT("FlushTip", "Disable the endpoint first. The fluid is destroyed."))
        : Action(LOCTEXT("TakeButton", "Take buffered items"), [this] {
              BeginAction(TEXT("take")); return FReply::Handled();
          }, [this] { return CanAct() && Data.Buffered > 0; }, false,
              LOCTEXT("TakeTip", "Moves the buffer into your inventory. Whatever does not fit stays here.")))];
    Right->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Empty];
    Right->AddSlot().FillHeight(1)[SNullWidget::NullWidget];
    return SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.08f).Padding(0, 0, 8, 0)[Plate(Left)] +
        SHorizontalBox::Slot().FillWidth(1)[Plate(Right)];
}
TSharedRef<SWidget> UTeleportLogisticsWidget::Pager(int32 &Current, const int32 &Total)
{
    auto Pages = SNew(SHorizontalBox);
    Pages->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Live([&Current, &Total] {
        return FText::Format(INVTEXT("{0} / {1}"), Current + 1, FMath::Max(1, FMath::DivideAndRoundUp(Total, FTeleportLogisticsSnapshot::PageSize)));
    }, 12, TextMuted)];
    Pages->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[Action(LOCTEXT("PreviousShort", "Prev"), [this, &Current] {
        --Current;
        Refresh();
        return FReply::Handled();
    }, [this, &Current] { return CanAct() && Data.HubPowered && Current > 0; })];
    Pages->AddSlot().AutoWidth()[Action(LOCTEXT("Next", "Next"), [this, &Current] {
        ++Current;
        Refresh();
        return FReply::Handled();
    }, [this, &Current, &Total] {
        return CanAct() && Data.HubPowered && (Current + 1) * FTeleportLogisticsSnapshot::PageSize < Total;
    })];
    return SNew(SBox).Padding(FMargin(10, 6)).Visibility_Lambda([this, &Total] {
        return Data.HubPowered && Total > FTeleportLogisticsSnapshot::PageSize ? EVisibility::Visible : EVisibility::Collapsed;
    })[Pages];
}
void UTeleportLogisticsWidget::Section(const TSharedRef<SVerticalBox> &List, const FText &Title, TFunction<int32()> Count, bool &Folded,
                                       const TSharedRef<SWidget> &Body)
{
    // Both sections of a hub's list look the same: a bar with a count, which folds what is under it.
    List->AddSlot().AutoHeight().Padding(0, 0, 0, 2)[SNew(SButton)
        .ButtonStyle(&ButtonStyle())
        .ContentPadding(FMargin(4, 6))
        .HAlign(HAlign_Fill)
        .ButtonColorAndOpacity(FLinearColor(1.7f, 1.7f, 1.7f))
        .OnClicked_Lambda([&Folded] {
            Folded = !Folded;
            return FReply::Handled();
        })[SNew(SHorizontalBox) +
           SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(16)[Live(
               [&Folded] { return Folded ? INVTEXT("+") : INVTEXT("−"); }, 15, FicsitOrange, true)]] +
           SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Title, 14, TextPrimary, true)] +
           SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Live([Count] {
               const int32 N = Count();
               return N < 0 ? FText::GetEmpty() : FText::AsNumber(N); // not known
           }, 14, TextMuted, true)]]];
    List->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[SNew(SBox).Visibility_Lambda([&Folded] {
        return Folded ? EVisibility::Collapsed : EVisibility::Visible;
    })[Body]];
}
TSharedRef<SWidget> UTeleportLogisticsWidget::BuildRouteDetail()
{
    // What opens under the selected route. The controls come first, so a long list of endpoints cannot push them away.
    auto Box = SNew(SVerticalBox);
    auto Edit = SNew(SHorizontalBox);
    Edit->AddSlot().FillWidth(1).Padding(0, 0, 6, 0)[SAssignNew(RouteField, SEditableTextBox)
        .Style(&InputStyle()).HintText(LOCTEXT("RouteNameHint", "Route name"))
        .IsReadOnly_Lambda([this] { return !CanManage(); })];
    Edit->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Action(LOCTEXT("RenameButton", "Rename"), [this] {
        BeginAction(TEXT("rename")); return FReply::Handled();
    }, [this] { return CanManage() && !RouteField->GetText().IsEmpty(); })];
    Edit->AddSlot().AutoWidth()[Action(LOCTEXT("PauseButton", "Pause / resume"), [this] {
        BeginAction(TEXT("pause")); return FReply::Handled();
    }, [this] { return CanManage(); })];
    Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SBox).Visibility_Lambda([this] {
        return Data.HubPowered ? EVisibility::Visible : EVisibility::Collapsed;
    })[Edit]];
    auto Restricted = SNew(SHorizontalBox);
    Restricted->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[SNew(SComboButton)
        .ButtonStyle(&ButtonStyle())
        .ContentPadding(FMargin(10, 5))
        // A designer's hub keeps its routes on itself, so they have nowhere to move to.
        .IsEnabled_Lambda([this] { return CanManage() && !Context->IsBuildableInsideBlueprintDesigner(); })
        .ToolTipText(LOCTEXT("MoveTip", "Moves the route and all its teleporters. Nothing is emptied."))
        .OnGetMenuContent_Lambda([this] {
            return ChannelList(false, SelectedChannel, [this](TOptional<FGuid> Id) {
                FSlateApplication::Get().DismissAllMenus();
                MoveChannel = Id.Get(FGuid());
                if (const auto *R = Selected(); R && R->Channel != MoveChannel)
                    ConfirmAction(TEXT("move"));
            });
        })
        .ButtonContent()[Line(LOCTEXT("MoveButton", "Move to channel"), 14, TextPrimary)]];
    Restricted->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Action(LOCTEXT("ClearButton", "Clear buffers"), [this] {
        ConfirmAction(TEXT("clear")); return FReply::Handled();
    }, [this] { return CanManage() && Selected()->CanClear; }, false,
        LOCTEXT("ClearTip", "Pause the route first. Everything its teleporters hold is destroyed."))];
    Restricted->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Action(LOCTEXT("ResetButton", "Reset empty fluid route"), [this] {
        ConfirmAction(TEXT("reset-fluid")); return FReply::Handled();
    }, [this] { return CanManage() && Selected()->CanResetFluid; })];
    Restricted->AddSlot().AutoWidth()[Action(LOCTEXT("DeleteButton", "Delete unused route"), [this] {
        ConfirmAction(TEXT("delete")); return FReply::Handled();
    }, [this] { return CanManage() && Selected()->Inputs + Selected()->Outputs == 0; })];
    Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SBox).Visibility_Lambda([this] {
        return CanManage() ? EVisibility::Visible : EVisibility::Collapsed;
    })[Restricted]];
    Box->AddSlot().AutoHeight()[Pager(Page, Data.TotalEndpoints)];
    Box->AddSlot().AutoHeight()[SAssignNew(EndpointsBox, SVerticalBox)];
    return SNew(SBox).Padding(FMargin(40, 6, 0, 10))[Box];
}
TSharedRef<SWidget> UTeleportLogisticsWidget::BuildHub()
{
    const auto Column = [](const FText &Label, const TSharedRef<SWidget> &Field) {
        return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(Label, 12, TextMuted, true)] +
               SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(46)[Field]];
    };
    auto Top = SNew(SHorizontalBox);
    Top->AddSlot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(66).HeightOverride(66)[SNew(SButton)
        .ButtonStyle(&ButtonStyle())
        .ContentPadding(FMargin(0))
        .ToolTipText(LOCTEXT("HubIconTip", "Choose this network's icon. Its Personnel Teleporters show it on their arch, beside the hub's name."))
        .IsEnabled_Lambda([this] { return PickingIcon || (CanAct() && Data.HubPowered); })
        .OnClicked_Lambda([this] {
            PickIcon(!PickingIcon);
            return FReply::Handled();
        })[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image_Lambda([this]() -> const FSlateBrush * {
            const auto *Hub = Cast<ATeleportLogisticsHub>(Context);
            auto *Icons = Hub && GetWorld() ? AFGIconDatabaseSubsystem::Get(GetWorld()) : nullptr;
            const int32 Id = Icons && Icons->IsInitialized() ? Icons->ResolvePersistentGlobalIconId(Hub->NetworkIcon) : INDEX_NONE;
            return Id == INDEX_NONE ? &BuildingBrush : PortalIcon(Id);
        })]]]];
    Top->AddSlot().FillWidth(1).VAlign(VAlign_Bottom).Padding(0, 0, 10, 0)[Column(LOCTEXT("HeadHubName", "HUB / CHANNEL NAME"), SAssignNew(NameField, SEditableTextBox)
        .Style(&InputStyle()).Text(FText::FromString(Context ? Context->Label : TEXT("")))
        .IsReadOnly_Lambda([this] { return Pending || !Data.HubPowered; })
        .OnTextChanged_Lambda([this](const FText &) { StageChanges(); }))];
    Top->AddSlot().FillWidth(1).VAlign(VAlign_Bottom).Padding(0, 0, 10, 0)[Column(LOCTEXT("HeadChannel", "CHANNEL"), ChannelPicker())];
    Top->AddSlot().FillWidth(1).VAlign(VAlign_Bottom)[Column(LOCTEXT("HeadSearch", "SEARCH"), SAssignNew(SearchField, SEditableTextBox)
        .Style(&InputStyle())
        .HintText_Lambda([this] {
            return PickingIcon ? LOCTEXT("IconSearch", "Search sign icons…") : LOCTEXT("SearchHub", "Search routes and teleporters…");
        })
        .OnTextChanged_Lambda([this](const FText &) {
            if (!PickingIcon)
                RenderLists();
            else if (auto *World = GetWorld()) // one rebuild for a burst of typing
                World->GetTimerManager().SetTimer(IconSearchTimer, this, &UTeleportLogisticsWidget::ShowIcons, .2f, false);
        }))];

    RouteDetail = BuildRouteDetail();
    auto List = SNew(SVerticalBox);
    SAssignNew(RoutesBox, SVerticalBox);
    Section(List, LOCTEXT("HeadRoutes", "ROUTES"), [this] { return VisibleRouteCount; }, RoutesFolded, RoutesBox.ToSharedRef());
    auto Portals = SNew(SVerticalBox);
    Portals->AddSlot().AutoHeight()[Pager(PortalPage, Data.TotalPortals)];
    Portals->AddSlot().AutoHeight()[Directory.ToSharedRef()];
    // A designer's hub cannot be given Personnel Teleporters until it is placed.
    if (!Context || !Context->IsBuildableInsideBlueprintDesigner())
        Section(List, LOCTEXT("HeadPortals", "PERSONNEL TELEPORTERS"), [this] { return Data.HubPowered ? Data.TotalPortals : INDEX_NONE; }, PortalsFolded, Portals);
    SAssignNew(IconRows, SVerticalBox);

    auto Body = SNew(SVerticalBox);
    Body->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[Top];
    // One scrolling list. The icon picker takes its place, not a second one beside it.
    Body->AddSlot().FillHeight(1)[SAssignNew(ListScroll, SScrollBox) + SScrollBox::Slot()[SAssignNew(ListHost, SBox)[List]]];
    HubList = List;
    return Plate(Body);
}
void UTeleportLogisticsWidget::PickIcon(bool Open)
{
    PickingIcon = Open;
    IconsSorted.Empty();
    SearchField->SetText(FText::GetEmpty());
    ListHost->SetContent(Open ? IconRows.ToSharedRef() : HubList.ToSharedRef());
    ListScroll->SetScrollOffset(0);
    if (auto *World = GetWorld())
        World->GetTimerManager().ClearTimer(IconSearchTimer); // set by emptying the search
    if (Open)
        ShowIcons();
    else
        RenderLists();
}
void UTeleportLogisticsWidget::ShowIcons()
{
    IconRows->ClearChildren();
    const int32 Total = TeleportLogisticsIcons::Fill(*IconRows, GetWorld(), IconsSorted, SearchField->GetText().ToString(), 16, LOCTEXT("HubIconNone", "No icon"),
        [this](int32 Id) { return PortalIcon(Id); }, [this] { return CanAct() && Data.HubPowered; }, [this](int32 Id) {
            PickedIcon = Id;
            BeginAction(TEXT("icon"));
            PickIcon(false);
        });
    if (Total > 400)
        IconRows->AddSlot().AutoHeight().Padding(0, 8)[Text(FText::Format(LOCTEXT("IconsFirst", "First 400 of {0} icons · search to narrow"), Total), 12, TextMuted)];
}
TSharedRef<SWidget> UTeleportLogisticsWidget::BuildPanel()
{
    LoadPresentation();
    LastListKey.Empty();
    LastDirectoryKey.Empty();
    LastEndpointsKey.Empty();
    Directory = SNew(SVerticalBox);
    const bool IsHub = Cast<ATeleportLogisticsHub>(Context) != nullptr;
    const auto *E = Cast<ATeleportLogisticsEndpoint>(Context);
    const FText Title = IsHub                                   ? LOCTEXT("TitleHub", "Teleporter Hub")
                          : E && E->Medium == ETeleportLogisticsMedium::Fluid ? LOCTEXT("TitleFluid", "Fluid Teleporter")
                                                                  : LOCTEXT("TitleItem", "Item Teleporter");
    auto Layout = SNew(SVerticalBox);
    auto Identity = SNew(SHorizontalBox);
    Identity->AddSlot().AutoWidth().Padding(
        0, 0, 14, 0)[SNew(SBox).WidthOverride(40).HeightOverride(40)[SNew(SImage).Image(&BuildingBrush)]];
    Identity->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Live(
        [this, IsHub, E] {
            const FText Id = IsHub ? LOCTEXT("TitleHub", "Teleporter Hub")
                             : E && E->Medium == ETeleportLogisticsMedium::Fluid
                                 ? (!E->Input ? LOCTEXT("TitleFluidOutput", "Fluid Teleporter (Out)") : LOCTEXT("TitleFluidInput", "Fluid Teleporter (In)"))
                                 : (E && !E->Input ? LOCTEXT("TitleItemOutput", "Item Teleporter (Out)") : LOCTEXT("TitleItemInput", "Item Teleporter (In)"));
            // BeginPlay seeds a building's label from its display name, so the second
            // line repeats the first until the player renames it. A dedicated server
            // seeds it in English.
            const FText Detail = IsHub ? FText::FromString(Data.ContextLabel) : RoutePath(Data.AssignedRoute);
            const FString *Source = FTextInspector::GetSourceString(Id);
            return Detail.IsEmpty() || Detail.EqualTo(Id) || (Source && Detail.ToString() == *Source)
                       ? Id : FText::Format(INVTEXT("{0}\n{1}"), Id, Detail);
        },
        16)];
    Identity->AddSlot().AutoWidth().VAlign(VAlign_Center)[Live(
        [this, IsHub]() -> FText {
            if (!Data.ContextAvailable)
                return LOCTEXT("CapsConnecting", "CONNECTING");
            return IsHub ? (Data.HubPowered ? LOCTEXT("CapsPowered", "POWERED") : LOCTEXT("CapsUnpowered", "UNPOWERED"))
                         : (Data.EndpointEnabled ? LOCTEXT("CapsEnabled", "ENABLED") : LOCTEXT("CapsDisabled", "DISABLED"));
        },
        14, FicsitOrange, true)];
    Layout->AddSlot().AutoHeight()[Surface(Identity, PanelRaised, FMargin(16, 10))];
    if (IsHub)
        Layout->AddSlot().AutoHeight()[SNew(SBox).Visibility_Lambda([this] {
            return Data.ContextAvailable && !Data.HubPowered ? EVisibility::Visible : EVisibility::Collapsed;
        })[Surface(Text(LOCTEXT("HubUnpowered", "Hub unpowered. Connect power to manage routes; transport continues."),
                        12, Warning),
                   Hex(TEXT("393225")))]];
    const auto Body = IsHub ? BuildHub() : BuildEndpoint();
    // The only persistent scroll area is the data list. Do not nest viewport
    // scroll boxes around a fixed-height body: that clips fields and adds axes.
    Layout->AddSlot().FillHeight(1).Padding(0, 8)[Body];
    auto Footer = SNew(SHorizontalBox);
    Footer->AddSlot().AutoWidth().Padding(0, 0, 14, 0)[Action(
        IsHub ? LOCTEXT("ApplyHub", "Apply hub name") : LOCTEXT("ApplyChanges", "Apply changes"),
        [this] {
            BeginAction(TEXT("apply"));
            return FReply::Handled();
        },
        [this] { return CanApply(); }, true)];
    Footer->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Live(
        [this] {
            return !Data.ContextAvailable ? LOCTEXT("ConnectingServer", "Connecting to server…")
                   : Pending ? LOCTEXT("Validating", "Validating with server…")
                   : NameTooLong() ? LOCTEXT("NameTooLong", "Names can contain up to 64 characters.")
                   : Dirty ? LOCTEXT("Unsaved", "Unsaved changes · Apply to save")
                           : LOCTEXT("NoUnsaved", "No unsaved changes");
        },
        12, TextMuted)];
    Footer->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[MapOptions()];
    Footer->AddSlot().AutoWidth()[Action(
        LOCTEXT("RefreshButton", "Refresh"),
        [this] {
            Refresh();
            return FReply::Handled();
        },
        [this] { return !Pending; })];
    Layout->AddSlot().AutoHeight()[Surface(Footer, PanelRaised, FMargin(14, 10))];
    Layout->AddSlot().AutoHeight()[Surface(
        SAssignNew(Status, STextBlock)
            .Font(Font(13))
            .ColorAndOpacity_Lambda([this] { return LastActionFailed ? ErrorColor : TextMuted; })
            .AutoWrapText(true)
            .Text(LOCTEXT("ConnectingTeleporter", "Connecting to Teleporter…")),
        Panel, FMargin(14, 8))];
    const auto Window = Frame(Surface(Layout, Panel, FMargin(8)), Title);
    Window->SetEnabled(TAttribute<bool>::CreateLambda([this] { return Confirmation.IsEmpty(); }));
    auto Overlay = SNew(SOverlay) + SOverlay::Slot()[Window] +
                   SOverlay::Slot()[SAssignNew(ConfirmationHost, SBox).Visibility(EVisibility::Collapsed)];
    RenderLists();
    return SNew(SOverlay) +
           SOverlay::Slot()[Surface(SNullWidget::NullWidget, FLinearColor(0, 0, 0, .38f), FMargin(0))] +
           SOverlay::Slot()
               .HAlign(HAlign_Center)
               .VAlign(VAlign_Center)
               .Padding(48)[SNew(SScaleBox)
                    .Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                    [SNew(SBox).WidthOverride(IsHub ? 1080 : 940).HeightOverride(IsHub ? 760 : 740)[Overlay]]];
}
void UTeleportLogisticsWidget::BeginAction(const FString &ActionName)
{
    if (!CanAct())
        return;
    FString Name = NameField ? NameField->GetText().ToString().TrimStartAndEnd() : FString();
    FString Route = RouteField ? RouteField->GetText().ToString().TrimStartAndEnd() : FString();
    if ((ActionName == TEXT("apply") && !CanApply()) ||
        (ActionName != TEXT("apply") && ActionName != TEXT("icon") && Cast<ATeleportLogisticsHub>(Context) && !CanManage()))
        return;
    Pending = true;
    PendingSince = FPlatformTime::Seconds();
    PendingAction = ActionName;
    LastActionFailed = false;
    Status->SetText(LOCTEXT("WaitingConfirm", "Waiting for server confirmation…"));
    if (auto *Hub = Cast<ATeleportLogisticsHub>(Context))
    {
        if (ActionName == TEXT("apply"))
            Remote->ServerRenameHub(Hub, Name);
        else if (ActionName == TEXT("icon"))
            Remote->ServerSetHubIcon(Hub, PickedIcon);
        else
            Remote->ServerControl(Hub, SelectedRoute, ActionName, ActionName == TEXT("move") ? MoveChannel.ToString() : Route);
    }
    else if (auto *Endpoint = Cast<ATeleportLogisticsEndpoint>(Context))
    {
        if (ActionName == TEXT("apply"))
            Remote->ServerConfigure(Endpoint, SelectedChannel, Route, Name);
        else if (ActionName == TEXT("toggle"))
            Remote->ServerToggle(Endpoint);
        else if (ActionName == TEXT("flush"))
            Remote->ServerFlushFluid(Endpoint);
        else if (ActionName == TEXT("take"))
            Remote->ServerTakeBuffer(Endpoint);
    }
    Confirmation.Empty();
    UpdateConfirmation();
    Refresh();
}
void UTeleportLogisticsWidget::ConfirmAction(const FString &ActionName)
{
    Confirmation = ActionName;
    ConfirmationRoute = SelectedRoute;
    UpdateConfirmation();
}
void UTeleportLogisticsWidget::UpdateConfirmation()
{
    if (!ConfirmationHost)
        return;
    if (Confirmation.IsEmpty())
    {
        ConfirmationHost->SetVisibility(EVisibility::Collapsed);
        ConfirmationHost->SetContent(SNullWidget::NullWidget);
        return;
    }
    const FString ActionName = Confirmation;
    auto Content = SNew(SVerticalBox);
    Content->AddSlot().AutoHeight().Padding(
        0, 0, 0, 14)[Text(ActionName == TEXT("flush")    ? LOCTEXT("ConfirmFlush", "Flush local fluid buffer?")
                          : ActionName == TEXT("move")   ? FText::Format(LOCTEXT("ConfirmMove", "Move route to {0}?"), ChannelName(MoveChannel))
                          : ActionName == TEXT("clear")  ? LOCTEXT("ConfirmClear", "Clear this route's buffers?")
                          : ActionName == TEXT("delete") ? LOCTEXT("ConfirmDelete", "Delete unused route?")
                                                         : LOCTEXT("ConfirmReset", "Reset fluid type?"),
                          23, TextPrimary, true)];
    Content->AddSlot().AutoHeight().Padding(0, 0, 0, 20)[Text(
        ActionName == TEXT("flush") ? LOCTEXT("ConfirmFlushText",
                "This permanently discards the fluid in this endpoint. Attached pipes are untouched. The endpoint must remain disabled.")
        : ActionName == TEXT("move")
            ? LOCTEXT("ConfirmMoveText", "All its teleporters move with it and keep what they hold. Afterwards, only a hub that manages that channel can change the route.")
        : ActionName == TEXT("clear")
            ? LOCTEXT("ConfirmClearText", "This permanently destroys the items or fluid held in every teleporter on the route. Attached belts and pipes are untouched.")
        : ActionName == TEXT("delete")
            ? LOCTEXT("ConfirmDeleteText", "The selected route will be removed. No endpoints may still be attached.")
            : LOCTEXT("ConfirmResetText",
                "Every endpoint must be disabled and empty. Connected pipes must be empty or contain the new fluid."),
        16)];
    Content->AddSlot().AutoHeight()[SNew(SHorizontalBox) +
                                    SHorizontalBox::Slot().FillWidth(1).Padding(
                                        0, 0, 10, 0)[Action(LOCTEXT("Cancel", "Cancel"),
                                                            [this] {
                                                                Confirmation.Empty();
                                                                UpdateConfirmation();
                                                                return FReply::Handled();
                                                            })] +
                                    SHorizontalBox::Slot().FillWidth(1)[Action(
                                        LOCTEXT("Confirm", "Confirm"),
                                        [this, ActionName] {
                                            BeginAction(ActionName);
                                            return FReply::Handled();
                                        },
                                        [this, ActionName] {
                                            if (ActionName == TEXT("flush"))
                                                return CanAct() && !Data.EndpointEnabled && Data.Buffered > 0;
                                            return CanManage() && ConfirmationRoute == SelectedRoute &&
                                                   (ActionName == TEXT("move")    ? true
                                                    : ActionName == TEXT("clear") ? Selected()->CanClear
                                                    : ActionName == TEXT("delete")
                                                        ? Selected()->Inputs + Selected()->Outputs == 0
                                                        : Selected()->CanResetFluid);
                                        },
                                        true)]];
    ConfirmationHost->SetVisibility(EVisibility::Visible);
    ConfirmationHost->SetContent(
        SNew(SOverlay) +
        SOverlay::Slot()[Surface(SNullWidget::NullWidget, FLinearColor(0, 0, 0, .82f), FMargin(0))] +
        SOverlay::Slot()
            .HAlign(HAlign_Center)
            .VAlign(VAlign_Center)
            .Padding(20)[SNew(SBox).WidthOverride(480)[Plate(Content)]]);
}
void UTeleportLogisticsWidget::Refresh()
{
    if (Closing)
        return;
    if (Pending && FPlatformTime::Seconds() - PendingSince > 8)
    {
        Pending = false;
        LastActionFailed = true;
        if (Status)
            Status->SetText(
                LOCTEXT("NoConfirm", "No server confirmation received. Refresh and try again."));
    }
    if (!IsValid(Context))
    {
        Close();
        return;
    }
    if (!Remote)
    {
        auto *PC = Cast<AFGPlayerController>(GetOwningPlayer());
        if (PC)
            Remote = Cast<UTeleportLogisticsRemoteCall>(PC->GetRemoteCallObjectOfClass(UTeleportLogisticsRemoteCall::StaticClass()));
        if (!Remote)
        {
            if (Status)
                Status->SetText(LOCTEXT("WaitingConnection", "Waiting for the teleporter connection…"));
            return;
        }
        SnapshotHandle = Remote->OnSnapshot.AddUObject(this, &UTeleportLogisticsWidget::Receive);
        UE_LOG(LogTeleportLogistics, Verbose, TEXT("TeleportLogistics: interaction connection ready for %s"), *GetNameSafe(Context));
    }
    const double Now = FPlatformTime::Seconds();
    // A page, channel or route the last request did not ask for goes as soon as the
    // server's 0.25 s read limit allows, not after the idle wait; one sent inside that
    // limit is dropped there and would cost a full wait.
    const bool Changed = Page != RequestedPage || PortalPage != RequestedPortalPage || SelectedChannel != RequestedChannel || SelectedRoute != RequestedRoute;
    if (Now - LastPollSent < (Changed ? 0.26 : Data.ContextAvailable && !Pending ? PollSeconds : 0.30))
        return;
    LastPollSent = Now;
    RequestedPage = Page;
    RequestedPortalPage = PortalPage;
    RequestedChannel = SelectedChannel;
    RequestedRoute = SelectedRoute;
    NextRequestId = Remote->AllocateSnapshotRequest();
    Remote->ServerSnapshot(Context, SelectedChannel, SelectedRoute, Page, PortalPage, NextRequestId);
}
void UTeleportLogisticsWidget::Receive(const FTeleportLogisticsSnapshot &Snapshot)
{
    if (Closing || !IsValid(Context) || (Snapshot.ContextActor != Context && Snapshot.Context != Context->TeleporterId) ||
        Snapshot.RequestId <= LastReceivedRequestId)
        return;
    if (!Status || !NameField || !RouteField)
        return;
    LastReceivedRequestId = Snapshot.RequestId;
    const bool Completed = Pending && Snapshot.MutationRevision != Data.MutationRevision;
    Data = Snapshot;
    // Every list shows these in this order: by name, Mine 2 before Mine 10, with Default (no id) first.
    const auto ByName = [](const auto &A, const auto &B) {
        const int32 Order = UE::ComparisonUtility::CompareNaturalOrder(*A.Name, *B.Name);
        return Order == 0 ? A.Id < B.Id : Order < 0;
    };
    Data.Channels.Sort([&ByName](const auto &A, const auto &B) {
        return A.Id.IsValid() == B.Id.IsValid() ? ByName(A, B) : !A.Id.IsValid();
    });
    Data.Routes.Sort(ByName);
    // Only accept the page the newest request asked for. A snapshot still in flight when
    // the player pages would otherwise pull the view straight back to where it was.
    if (Snapshot.RequestId == NextRequestId && RequestedPage == Page)
        Page = Data.Page;
    if (Snapshot.RequestId == NextRequestId && RequestedPortalPage == PortalPage)
        PortalPage = Data.PortalPage;
    RouteIndices.Reset();
    for (int32 I = 0; I < Data.Routes.Num(); ++I)
        RouteIndices.Add(Data.Routes[I].Id, I);
    if (Completed)
    {
        Pending = false;
        LastActionFailed = !Data.MutationSucceeded;
        if (Data.MutationSucceeded && PendingAction == TEXT("apply"))
        {
            Dirty = false;
            InitializedSelection = false;
        }
        if (Data.MutationSucceeded && PendingAction == TEXT("move"))
            SelectedRoute.Invalidate(); // It has left this list, which stays for the next one.
        ActionMessage = Data.MutationMessage;
    }
    if (!InitializedSelection && Data.ContextAvailable)
    {
        SyncingFields = true;
        if (Cast<ATeleportLogisticsEndpoint>(Context))
        {
            SelectedRoute = Data.AssignedRoute;
            if (const auto *R = Selected())
            {
                SelectedChannel = R->Channel;
                RouteField->SetText(FText::FromString(R->Name));
            }
        }
        else
            SelectedChannel = Data.Context;
        NameField->SetText(FText::FromString(Data.ContextLabel));
        SyncingFields = false;
        InitializedSelection = true;
    }
    if (Completed || (!Pending && !LastActionFailed))
        Status->SetText(ActionMessage.IsEmpty() || !Data.ContextAvailable ? Data.Message : ActionMessage);
    RenderLists();
}
void UTeleportLogisticsWidget::RenderLists()
{
    if (!RoutesBox || !Directory)
        return;
    const FString Search = SearchField ? SearchField->GetText().ToString() : FString();
    const auto *Endpoint = Cast<ATeleportLogisticsEndpoint>(Context);
    TArray<FGuid> Visible;
    VisibleRouteCount = 0;
    const bool Listed = RoutesListed(SelectedChannel);
    FString Key = SelectedChannel.ToString() + Search + (Data.ContextAvailable ? TEXT("ready") : TEXT("waiting")) +
                  (Listed ? TEXT("") : TEXT("loading"));
    for (const auto &R : Data.Routes)
    {
        if (!Listed || R.Channel != SelectedChannel || (Endpoint && R.Medium != Endpoint->Medium) ||
            (!Search.IsEmpty() && !R.Name.Contains(Search, ESearchCase::IgnoreCase)))
            continue;
        Visible.Add(R.Id);
        Key += R.Id.ToString() + R.Name;
    }
    VisibleRouteCount = Visible.Num();
    const bool IsHub = Cast<ATeleportLogisticsHub>(Context) != nullptr;
    if (IsHub)
        Key += SelectedRoute.ToString(); // its endpoints open under it
    // Snapshot metrics update through attributes. Rebuild rows only if their
    // membership/order changes, preserving focus and scroll while polling.
    if (Key != LastListKey)
    {
        LastListKey = Key;
        RoutesBox->ClearChildren();
        for (const FGuid Id : Visible)
        {
            const TSharedRef<STextBlock> RouteName = SNew(STextBlock)
                                  .Font(Font(14))
                                  .OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                                  .Text_Lambda([this, Id] {
                                      const auto *R = FindRoute(Id);
                                      return FText::FromString(R ? R->Name : TEXT(""));
                                  })
                                  .ToolTipText_Lambda([this, Id] { return RoutePath(Id); })
                                  .ColorAndOpacity_Lambda([this, Id] {
                                      return Id == SelectedRoute ? FicsitOrange : TextPrimary;
                                  });
            const TSharedRef<STextBlock> Figures = Live(
                [this, Id] {
                    const auto *R = FindRoute(Id);
                    return R ? FText::Format(R->Paused ? LOCTEXT("RouteRowPaused", "{0} in / {1} out · {2} · Paused") : LOCTEXT("RouteRow", "{0} in / {1} out · {2}"),
                                             R->Inputs, R->Outputs, Rate(R)) : FText::GetEmpty();
                },
                12, TextMuted);
            TSharedPtr<SWidget> Row;
            if (IsHub)
                Row = SNew(SHorizontalBox) +
                      SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(16)[Live(
                          [this, Id] { return Id == SelectedRoute ? INVTEXT("−") : INVTEXT("+"); }, 15, TextMuted, true)]] +
                      SHorizontalBox::Slot().FillWidth(.53f).VAlign(VAlign_Center).Padding(0, 0, 6, 0)[RouteName] +
                      SHorizontalBox::Slot().FillWidth(.47f).VAlign(VAlign_Center)[Figures];
            else
                Row = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[RouteName] +
                      SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[Figures];
            RoutesBox->AddSlot().AutoHeight().Padding(
                0, 0, 0, 3)[SNew(SButton)
                                .ButtonStyle(&ButtonStyle())
                                .ContentPadding(IsHub ? FMargin(0) : FMargin(10, 5))
                                .HAlign(HAlign_Fill)
                                .IsEnabled_Lambda([this] { return !Pending && Confirmation.IsEmpty(); })
                                .OnClicked_Lambda([this, Id] {
                                    // A hub's open route clicked again closes, but not by the second half of a double click.
                                    const bool Again = Id == SelectedRoute && Cast<ATeleportLogisticsHub>(Context);
                                    if (!Again || FPlatformTime::Seconds() - SelectedAt > .4)
                                        SelectRoute(Again ? FGuid() : Id);
                                    return FReply::Handled();
                                })[SNew(SBorder)
                                       .BorderImage(FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox")))
                                       .BorderBackgroundColor_Lambda([this, Id] {
                                           return Id == SelectedRoute ? PanelSelected : PanelRaised;
                                       })
                                       .Padding(IsHub ? FMargin(2, 6) : FMargin(2))[Row.ToSharedRef()]]];
            if (IsHub && Id == SelectedRoute)
                RoutesBox->AddSlot().AutoHeight()[RouteDetail.ToSharedRef()];
        }
        if (Visible.IsEmpty())
            RoutesBox->AddSlot().AutoHeight().Padding(10, 24)[Text(
                Data.ContextAvailable
                    ? !Listed ? LOCTEXT("LoadingRoutes", "Loading routes…")
                    : Search.IsEmpty()
                          ? (Cast<ATeleportLogisticsHub>(Context) ? LOCTEXT("NoChannelRoutes", "No routes in this channel. Assign an endpoint to create one.") : LOCTEXT("NoRoutes", "No routes yet. Enter a route name below."))
                          : LOCTEXT("NoMatchingRoutes", "No matching routes. Clear the search or enter a new route name.")
                    : LOCTEXT("ConnectingNetwork", "Connecting to the teleporter network…"),
                14, TextMuted)];
    }
    if (!IsHub)
        return;
    RenderEndpoints();
    // Nothing is drawn until the snapshot for this channel arrives, so an empty list is never a guess.
    const bool PortalsReady = Data.PortalsListed && Data.Channel == SelectedChannel;
    FString PortalsKey = FString(Data.HubPowered ? TEXT("on") : TEXT("off")) + (PortalsReady ? TEXT("listed") : TEXT("")) + Search;
    for (const auto &P : Data.Portals)
        PortalsKey += P.Id.ToString() + P.Name + FString::FromInt(P.IconId) + (P.Powered ? TEXT("p") : TEXT("")) +
                      (P.Available ? TEXT("a") : TEXT("")) + P.Location.ToCompactString();
    if (PortalsKey == LastDirectoryKey)
        return;
    LastDirectoryKey = PortalsKey;
    Directory->ClearChildren();
    if (!Data.HubPowered)
        Directory->AddSlot().AutoHeight().Padding(10, 16)[Text(
            LOCTEXT("PortalsNeedPower", "Power this hub to list its Personnel Teleporters. You can still travel to them."), 14, TextMuted)];
    else if (PortalsReady)
        RenderPortals(Search);
}
void UTeleportLogisticsWidget::RenderEndpoints()
{
    // Rows are rebuilt only when what they list changes. Enabled and buffered figures
    // read the newest snapshot live, so a poll no longer rebuilds up to a page of rows a second
    // and resets hover in the list.
    const auto *Route = Selected();
    const bool None = Route && Route->Inputs + Route->Outputs == 0;
    FString Key = FString(Data.HubPowered ? TEXT("on") : TEXT("off")) + SelectedRoute.ToString() + (None ? TEXT("none") : TEXT(""));
    for (const auto &E : Data.Endpoints)
        Key += E.Id.ToString() + E.Name;
    if (Key == LastEndpointsKey)
        return;
    LastEndpointsKey = Key;
    EndpointsBox->ClearChildren();
    if (!Data.HubPowered)
    {
        EndpointsBox->AddSlot().AutoHeight().Padding(10, 12)[Text(
            LOCTEXT("DirectoryNeedsPower", "Power this hub to view its endpoint directory. Transport continues without power."), 14, TextMuted)];
        return;
    }
    int32 Shown = 0;
    for (const auto &E : Data.Endpoints)
    {
        if (E.Route != SelectedRoute)
            continue;
        const auto Find = [this, Id = E.Id] {
            return Data.Endpoints.FindByPredicate([Id](const FTeleportLogisticsEndpointView &V) { return V.Id == Id; });
        };
        const bool Fluid = E.Medium == ETeleportLogisticsMedium::Fluid;
        auto Row = SNew(SHorizontalBox);
        Row->AddSlot().FillWidth(.40f).VAlign(VAlign_Center).Padding(0, 0, 6, 0)[Line(FText::FromString(E.Name), 14)];
        Row->AddSlot().FillWidth(.13f).VAlign(VAlign_Center)[Text(
            FText::Format(INVTEXT("{0} · {1}"), E.Input ? LOCTEXT("DirectionIn", "IN") : LOCTEXT("DirectionOut", "OUT"),
                          Fluid ? LOCTEXT("TypeFluid", "Fluid") : LOCTEXT("TypeItems", "Items")), 12, Fluid ? Cyan : TextPrimary)];
        Row->AddSlot().FillWidth(.24f).VAlign(VAlign_Center)[SNew(STextBlock)
            .Font(Font(12))
            .AutoWrapText(true)
            .Text_Lambda([Find, Fluid]() -> FText {
                const auto *V = Find();
                if (!V)
                    return FText::GetEmpty();
                return FText::Format(INVTEXT("{0} · {1}"), V->Enabled ? LOCTEXT("StateEnabled", "Enabled") : LOCTEXT("StateDisabled", "Disabled"),
                    Fluid ? FText::Format(LOCTEXT("HeldFluid", "{0} m³"), TeleportLogisticsNumber(V->Buffered / 1000.0, 1))
                          : FText::Format(LOCTEXT("HeldItems", "{0} items"), TeleportLogisticsNumber(V->Buffered)));
            })
            .ColorAndOpacity_Lambda([Find]() -> FSlateColor {
                const auto *V = Find();
                return V && V->Enabled ? TextPrimary : TextMuted;
            })];
        Row->AddSlot().FillWidth(.23f).VAlign(VAlign_Center)[Place(E.Location)];
        EndpointsBox->AddSlot().AutoHeight().Padding(0, 0, 0, 2)[Surface(Row, Shown++ % 2 ? Hex(TEXT("292929")) : PanelRaised, FMargin(10, 8))];
    }
    if (!Shown && None) // otherwise they are still on their way
        EndpointsBox->AddSlot().AutoHeight().Padding(10, 12)[Text(LOCTEXT("DirectoryEmpty", "No endpoints are attached to this route."), 14, TextMuted)];
}
void UTeleportLogisticsWidget::RenderPortals(const FString &Filter)
{
    int32 Shown = 0;
    for (const auto &P : Data.Portals)
    {
        if (!Filter.IsEmpty() && !P.Name.Contains(Filter, ESearchCase::IgnoreCase))
            continue;
        auto Row = SNew(SHorizontalBox);
        Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(28).HeightOverride(28)[
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image_Lambda([this, Id = P.IconId] { return PortalIcon(Id); })]]];
        Row->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Line(FText::FromString(P.Name), 15)];
        auto Columns = SNew(SHorizontalBox);
        Columns->AddSlot().FillWidth(.53f).VAlign(VAlign_Center).Padding(0, 0, 6, 0)[Row];
        Columns->AddSlot().FillWidth(.24f).VAlign(VAlign_Center)[Text(
            !P.Powered ? LOCTEXT("PortalUnpowered", "Unpowered") : P.Available ? LOCTEXT("PortalReady", "Ready") : LOCTEXT("DestinationCooldown", "Cooldown"),
            12, !P.Powered ? ErrorColor : P.Available ? Green : Warning)];
        Columns->AddSlot().FillWidth(.23f).VAlign(VAlign_Center)[Place(P.Location)];
        Directory->AddSlot().AutoHeight().Padding(0, 0, 0, 2)[Surface(Columns, Shown++ % 2 ? Hex(TEXT("292929")) : PanelRaised, FMargin(10, 8))];
    }
    if (!Shown)
        Directory->AddSlot().AutoHeight().Padding(10, 16)[Text(
            !Data.Portals.IsEmpty() ? LOCTEXT("PortalsNoMatch", "No teleporters on this page match your search.")
            : SelectedChannel.IsValid() ? LOCTEXT("PortalsNone", "No Personnel Teleporters use this hub. To add one, open it and choose this hub.")
                                        : LOCTEXT("PortalsNoneWithoutHub", "There are no Personnel Teleporters without a hub."),
            14, TextMuted)];
}
const FSlateBrush *UTeleportLogisticsWidget::PortalIcon(int32 Id)
{
    if (const auto *Existing = PortalIcons.Find(Id))
        return Existing->Get();
    auto *Icons = GetWorld() ? AFGIconDatabaseSubsystem::Get(GetWorld()) : nullptr;
    auto *Texture = Icons && Icons->IsInitialized() ? Cast<UTexture2D>(Icons->GetIconTextureFromIconID(Id)) : nullptr;
    if (!Texture)
        return &PortalBrush; // not kept: the database may still be replicating
    auto Brush = MakeShared<FSlateBrush>();
    Brush->SetResourceObject(Texture);
    Brush->ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
    PortalIconResources.AddUnique(Texture);
    return PortalIcons.Add(Id, Brush).Get();
}
FReply UTeleportLogisticsWidget::Close()
{
    if (Closing)
        return FReply::Handled();
    Closing = true;
    StopPolling();

    // PopWidget is the Blueprint presentation teardown used by the game itself.
    // RemoveInteractWidget alone only drops stack/input ownership and leaves
    // the visible window in BP_GameUI's hierarchy.
    bool Popped = false;
    if (auto *PC = GetOwningPlayer())
        if (auto *HUD = Cast<AFGHUD>(PC->GetHUD()))
            if (auto *GameUI = HUD->GetGameUI())
                Popped = GameUI->PopWidget(this);

    // Also make a retained Slate reference inert immediately. Destruct can be
    // delayed by focus paths/animations, and the owning HUD may already be gone.
    SetVisibility(ESlateVisibility::Collapsed);
    if (ContentRoot)
    {
        ContentRoot->SetVisibility(EVisibility::Collapsed);
        ContentRoot->SetContent(SNullWidget::NullWidget);
    }
    RemoveFromParent();
    UE_LOG(LogTeleportLogistics, Verbose, TEXT("TeleportLogistics: closed interaction for %s, native pop=%s"),
           *GetNameSafe(mInteractObject), Popped ? TEXT("true") : TEXT("false"));
    return FReply::Handled();
}
FReply UTeleportLogisticsWidget::NativeOnPreviewKeyDown(const FGeometry &Geometry, const FKeyEvent &Key)
{
    // Preview runs before editable fields can consume Escape to cancel editing.
    if (Key.GetKey() == EKeys::Escape || UTeleportLogisticsConfig::IsCloseKey(this, Key))
        return Close();
    return Super::NativeOnPreviewKeyDown(Geometry, Key);
}
FReply UTeleportLogisticsWidget::NativeOnKeyDown(const FGeometry &Geometry, const FKeyEvent &Key)
{
    if (Key.GetKey() == EKeys::Escape)
        return Close();
    return Super::NativeOnKeyDown(Geometry, Key);
}
void UTeleportLogisticsWidget::OnEscapePressed_Implementation()
{
    Close();
}
void UTeleportLogisticsWidget::StopPolling()
{
    if (GetWorld())
    {
        GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);
        GetWorld()->GetTimerManager().ClearTimer(IconSearchTimer);
    }
    if (Remote)
        Remote->OnSnapshot.Remove(SnapshotHandle);
    Remote = nullptr;
    SnapshotHandle.Reset();
}
void UTeleportLogisticsWidget::NativeDestruct()
{
    Closing = true;
    StopPolling();
    Super::NativeDestruct();
}
void UTeleportLogisticsWidget::ReleaseSlateResources(bool Children)
{
    Super::ReleaseSlateResources(Children);
    ContentRoot.Reset();
    RoutesBox.Reset();
    Directory.Reset();
    NameField.Reset();
    RouteField.Reset();
    SearchField.Reset();
    Status.Reset();
    RouteDetail.Reset();
    HubList.Reset();
    EndpointsBox.Reset();
    IconRows.Reset();
    ListScroll.Reset();
    ListHost.Reset();
    ConfirmationHost.Reset();
}

#undef LOCTEXT_NAMESPACE
