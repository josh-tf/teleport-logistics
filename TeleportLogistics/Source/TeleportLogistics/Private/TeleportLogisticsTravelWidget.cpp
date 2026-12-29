#include "TeleportLogisticsTravel.h"
#include "TeleportLogisticsAsset.h"
#include "TeleportLogisticsSettings.h"
#include "TeleportLogisticsWidget.h"
#include "FGPlayerController.h"
#include "FGHUD.h"
#include "UI/FGGameUI.h"
#include "Engine/Font.h"
#include "UObject/StrongObjectPtr.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "InputCoreTypes.h"
#include "FGIconDatabaseSubsystem.h"
#include "Engine/Texture2D.h"
#include "Widgets/Images/SImage.h"

#define LOCTEXT_NAMESPACE "TeleportLogistics"

namespace
{
// The palette of the teleporter and hub windows.
FLinearColor TravelHex(const TCHAR *Value)
{
    return FLinearColor(FColor::FromHex(Value));
}
const FLinearColor TravelText = TravelHex(TEXT("E8E8E8"));
const FLinearColor TravelMuted = TravelHex(TEXT("ADADAD"));
const FLinearColor TravelOrange = TravelHex(TEXT("E8963C"));
const FLinearColor TravelCyan = TravelHex(TEXT("4FC3E8"));
const FLinearColor TravelGreen = TravelHex(TEXT("7FC05F"));
const FLinearColor TravelYellow = TravelHex(TEXT("E8C33C"));
const FLinearColor TravelRed = TravelHex(TEXT("D1705E"));
const FLinearColor TravelPanel = TravelHex(TEXT("202021"));
const FLinearColor TravelRaised = TravelHex(TEXT("333333"));

FSlateFontInfo TravelFont(int32 Size, bool Bold = false)
{
    static TStrongObjectPtr<UFont> Family(
        LoadObject<UFont>(nullptr, TEXT("/Game/FactoryGame/Interface/Font/DescriptionText.DescriptionText")));
    const FName Face = Bold ? TEXT("Bold") : TEXT("Regular");
    return Family.IsValid() ? FSlateFontInfo(Family.Get(), Size * .9f, Face) : FCoreStyle::GetDefaultFontStyle(Face, Size * .9f);
}
TSharedRef<STextBlock> Caption(const FText &S, int32 Size = 14, bool Wrap = false, FLinearColor Color = TravelText, bool Bold = false)
{
    return SNew(STextBlock)
        .Text(S)
        .Font(TravelFont(Size, Bold))
        .ColorAndOpacity(Color)
        .AutoWrapText(Wrap)
        .OverflowPolicy(Wrap ? ETextOverflowPolicy::Clip : ETextOverflowPolicy::Ellipsis);
}
TSharedRef<SWidget> Back(const TSharedRef<SWidget> &W, FLinearColor C = TravelPanel, FMargin Padding = FMargin(14))
{
    return SNew(SBorder)
        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(C)
        .Padding(Padding)[W];
}
const FButtonStyle &TravelButton()
{
    static FButtonStyle Style = [] {
        FButtonStyle V;
        V.SetNormal(FSlateColorBrush(TravelRaised));
        V.SetHovered(FSlateColorBrush(TravelHex(TEXT("505050"))));
        V.SetPressed(FSlateColorBrush(TravelOrange));
        V.SetDisabled(FSlateColorBrush(TravelHex(TEXT("242424"))));
        V.SetNormalPadding(FMargin(6, 3));
        V.SetPressedPadding(FMargin(6, 3));
        return V;
    }();
    return Style;
}
const FEditableTextBoxStyle &TravelInput()
{
    static FEditableTextBoxStyle Style = [] {
        auto V = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(TEXT("NormalEditableTextBox"));
        V.SetFont(TravelFont(14))
            .SetForegroundColor(TravelText)
            .SetFocusedForegroundColor(TravelText)
            .SetBackgroundColor(FLinearColor::White)
            .SetPadding(FMargin(9, 6));
        V.SetBackgroundImageNormal(FSlateColorBrush(TravelHex(TEXT("141414"))));
        V.SetBackgroundImageHovered(FSlateColorBrush(TravelHex(TEXT("202020"))));
        V.SetBackgroundImageFocused(FSlateColorBrush(TravelHex(TEXT("3A2F22"))));
        return V;
    }();
    return Style;
}
/** A field with its name above it. */
TSharedRef<SWidget> TravelField(const FText &Label, const TSharedRef<SWidget> &Field)
{
    return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Caption(Label, 12, false, TravelMuted, true)] +
           SVerticalBox::Slot().AutoHeight()[Field];
}
FText TravelHubName(const FString &Network)
{
    return Network.IsEmpty() ? LOCTEXT("TravelNoHub", "No hub") : FText::FromString(Network);
}
FText TravelDistance(double Centimetres)
{
    const double Metres = Centimetres / 100;
    return Metres < 1000 ? FText::Format(LOCTEXT("TravelMetres", "{0} m"), TeleportLogisticsNumber(Metres))
                         : FText::Format(LOCTEXT("TravelKilometres", "{0} km"), TeleportLogisticsNumber(Metres / 1000, 1));
}
} // namespace
UTeleportLogisticsTravelWidget::UTeleportLogisticsTravelWidget(const FObjectInitializer &I) : Super(I)
{
    mSupportsCaching = false;
    mSupportsStacking = false;
    SetIsFocusable(true);
    mUseKeyboard = mUseMouse = mCaptureInput = mDisablePlayerActions = mDisableBuildGunActions =
        mDisablePlayerEquipmentManagement = mFlushMouseKeysOnOpen = true;
    mDesiredHorizontalAlignment = HAlign_Fill;
    mDesiredVerticalAlignment = VAlign_Fill;
    mDesiredAlignmentSize = FSlateChildSize(ESlateSizeRule::Fill);
}
void UTeleportLogisticsTravelWidget::Init_Implementation()
{
    Super::Init_Implementation();
    Start();
}
void UTeleportLogisticsTravelWidget::NativeConstruct()
{
    Super::NativeConstruct();
    Start();
}
void UTeleportLogisticsTravelWidget::Start()
{
    Source = Cast<ATeleportLogisticsTravelHub>(mInteractObject);
    if (Name && Source)
    {
        Name->SetText(FText::FromString(Source->HubName));
        Chosen = Source->HubNetwork.IsEmpty() ? FGuid() : Source->HubChannel;
        ShowName = Source->ShowName;
    }
    if (!Closing && Source && GetWorld())
        GetWorld()->GetTimerManager().SetTimer(PollTimer, this, &UTeleportLogisticsTravelWidget::Poll, .1f, true, .01f);
}
TSharedRef<SWidget> UTeleportLogisticsTravelWidget::RebuildWidget()
{
    Source = Cast<ATeleportLogisticsTravelHub>(mInteractObject);
    PlateTexture = TeleportLogisticsAsset<UTexture2D>(TEXT("/TeleportLogistics/UI/T_TeleporterUI_Plate.T_TeleporterUI_Plate"));
    FallbackTexture = TeleportLogisticsAsset<UTexture2D>(
        TEXT("/TeleportLogistics/Icons/T_TeleporterTravelHub_256.T_TeleporterTravelHub_256"));
    FallbackBrush.SetResourceObject(FallbackTexture);
    FallbackBrush.ImageSize = FallbackTexture ? FVector2D(FallbackTexture->GetSizeX(), FallbackTexture->GetSizeY())
                                              : FVector2D(40);
    FallbackBrush.DrawAs = ESlateBrushDrawType::Image;
    PlateBrush.SetResourceObject(PlateTexture);
    PlateBrush.DrawAs = ESlateBrushDrawType::Box;
    PlateBrush.Margin = FMargin(.1f);
    const auto Button = [](const FText &Label, TFunction<void()> Do, TFunction<bool()> Enabled, FLinearColor Tint = FLinearColor::White) {
        return SNew(SButton)
            .ButtonStyle(&TravelButton())
            .ButtonColorAndOpacity(Tint)
            .HAlign(HAlign_Center)
            .VAlign(VAlign_Center)
            .IsEnabled_Lambda([Enabled] { return Enabled(); })
            .OnClicked_Lambda([Do] {
                Do();
                return FReply::Handled();
            })[Caption(Label)];
    };
    const auto WhenListing = [this] { return PickingIcons ? EVisibility::Collapsed : EVisibility::Visible; };

    auto Header = SNew(SHorizontalBox);
    Header->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(16, 0)[Caption(LOCTEXT("TravelTitle", "Personnel Teleporter"), 18)];
    Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[
        SNew(STextBlock)
            .Font(TravelFont(14, true))
            .Visibility_Lambda([this] { return Data.Sequence ? EVisibility::Visible : EVisibility::Hidden; })
            .ColorAndOpacity_Lambda([this] { return Data.Powered ? TravelGreen : TravelYellow; })
            .Text_Lambda([this] { return Data.Powered ? LOCTEXT("CapsPowered", "POWERED") : LOCTEXT("CapsUnpowered", "UNPOWERED"); })];
    Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[TeleportLogisticsCloseKeys(this, 12)];
    Header->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(54).HeightOverride(42)[SNew(SButton)
        .ButtonStyle(&TravelButton())
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        .ToolTipText(LOCTEXT("Close", "Close"))
        .OnClicked_Lambda([this] { return Close(); })[Caption(INVTEXT("×"), 18)]]];

    // This teleporter: its icon, name and hub.
    auto Setup = SNew(SHorizontalBox);
    Setup->AddSlot().AutoWidth().Padding(0, 0, 14, 0)[SNew(SBox).WidthOverride(58).HeightOverride(58)[SNew(SButton)
        .ButtonStyle(&TravelButton())
        .ToolTipText(LOCTEXT("TravelChooseIcon", "Choose icon"))
        .IsEnabled_Lambda([this] { return !Pending; })
        .OnClicked_Lambda([this] {
            ToggleIcons();
            return FReply::Handled();
        })[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image_Lambda([this] {
            auto *Icons = Source && GetWorld() ? AFGIconDatabaseSubsystem::Get(GetWorld()) : nullptr;
            return IconBrush(Icons && Icons->IsInitialized() ? Icons->ResolvePersistentGlobalIconId(Source->HubIcon) : INDEX_NONE);
        })]]]];
    const auto SaveOnEnter = [this](const FText &, ETextCommit::Type How) {
        if (How == ETextCommit::OnEnter)
            Save();
    };
    Setup->AddSlot().FillWidth(1.4f).Padding(0, 0, 12, 0)[TravelField(
        LOCTEXT("TravelNameCaps", "NAME"),
        SNew(SBox).HeightOverride(36)[SAssignNew(Name, SEditableTextBox)
            .Style(&TravelInput())
            .Font(TravelFont(14))
            .Text(FText::FromString(Source ? Source->HubName : TEXT("")))
            .HintText(LOCTEXT("TravelNameHint", "Name this teleporter"))
            .OnTextCommitted_Lambda(SaveOnEnter)])];
    ShowName = !Source || Source->ShowName;
    Setup->AddSlot().FillWidth(1).Padding(0, 0, 12, 0)[TravelField(
        LOCTEXT("TravelHubCaps", "HUB"),
        SNew(SBox).HeightOverride(36)[SNew(SComboButton)
            .ButtonStyle(&TravelButton())
            .ToolTipText(LOCTEXT("TravelHubTip", "Lists this teleporter under a Teleporter Hub's name. You can still travel to every hub."))
            .HasDownArrow(false) // the engine's arrow is not in every build
            .OnGetMenuContent_Lambda([this] { return HubMenu(); })
            .ButtonContent()[SNew(SHorizontalBox) +
                SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock)
                    .Font(TravelFont(14))
                    .ColorAndOpacity_Lambda([this] { return Chosen.IsValid() ? TravelText : TravelMuted; })
                    .OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                    .Text_Lambda([this] { return ChosenName(); })] +
                SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Caption(INVTEXT("▼"), 12)]]])];
    Setup->AddSlot().AutoWidth().VAlign(VAlign_Bottom).Padding(0, 0, 8, 0)[SNew(SBox).HeightOverride(36)[SNew(SButton)
        .ButtonStyle(&TravelButton())
        .VAlign(VAlign_Center)
        .ToolTipText(LOCTEXT("TravelShowNameTip", "Shows the name, icon and hub on the beam above the arch, once you have named the teleporter."))
        .OnClicked_Lambda([this] {
            ShowName = !ShowName;
            return FReply::Handled();
        })[SNew(SHorizontalBox) +
           SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(16).HeightOverride(16)[
               SNew(SBorder)
                   .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                   .BorderBackgroundColor(TravelMuted)
                   .Padding(2)[SNew(SImage)
                       .Image(FCoreStyle::Get().GetBrush("WhiteBrush"))
                       .ColorAndOpacity_Lambda([this] { return ShowName ? TravelOrange : TravelHex(TEXT("141414")); })]]] +
           SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Caption(LOCTEXT("TravelShowName", "Show on arch"))]]]];
    Setup->AddSlot().AutoWidth().VAlign(VAlign_Bottom)[SNew(SBox).HeightOverride(36).MinDesiredWidth(76)[Button(
        LOCTEXT("TravelSave", "Save"), [this] { Save(); }, [this] { return CanSave(); }, TravelOrange)]];

    Search = SNew(SEditableTextBox)
        .Style(&TravelInput())
        .Font(TravelFont(14))
        .HintText(LOCTEXT("TravelSearch", "Search names and hubs…"))
        .OnTextChanged_Lambda([this](const FText &) {
            if (PickingIcons)
            {
                // Collapse a burst of typing into one rebuild; four
                // hundred cells is too much to reconstruct per key.
                if (auto *World = GetWorld())
                    World->GetTimerManager().SetTimer(IconSearchTimer, this, &UTeleportLogisticsTravelWidget::ShowIcons, .2f, false);
                return;
            }
            Page = 0;
            Selected.Invalidate();
            LastList.Empty();
        });
    auto List = SNew(SVerticalBox);
    List->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Search.ToSharedRef()];
    List->AddSlot().FillHeight(1)[SNew(SBorder).BorderImage(&PlateBrush).Padding(12)[
        SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Rows, SVerticalBox)]]];

    auto Body = SNew(SHorizontalBox);
    Body->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(238).Padding(FMargin(0, 0, 10, 0)).Visibility_Lambda(WhenListing)[
        SNew(SVerticalBox) +
        SVerticalBox::Slot().AutoHeight().Padding(2, 9, 0, 14)[Caption(LOCTEXT("TravelHubsCaps", "HUBS"), 12, false, TravelMuted, true)] +
        SVerticalBox::Slot().FillHeight(1)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(NetworkList, SVerticalBox)]]]];
    Body->AddSlot().FillWidth(1)[List];

    auto Footer = SNew(SHorizontalBox);
    Footer->AddSlot().FillWidth(1).VAlign(VAlign_Center)[SAssignNew(Status, STextBlock)
        .Font(TravelFont(13))
        .AutoWrapText(true)
        .ColorAndOpacity(TravelMuted)
        .Visibility_Lambda([this] { return PickingIcons ? EVisibility::Hidden : EVisibility::Visible; })
        .Text(LOCTEXT("TravelConnecting", "Connecting to teleporter directory…"))];
    Footer->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0)[SNew(STextBlock)
        .Font(TravelFont(13))
        .ColorAndOpacity(TravelMuted)
        .Text_Lambda([this] {
            if (PickingIcons)
                return FText::Format(IconTotal > 400 ? LOCTEXT("IconsFirst", "First 400 of {0} icons · search to narrow")
                                                     : LOCTEXT("IconCount", "{0} {0}|plural(one=icon,other=icons)"),
                                     IconTotal);
            return FText::Format(LOCTEXT("DestinationPage", "Page {0} / {1} · {2} destinations"), Page + 1,
                                 FMath::Max(1, FMath::DivideAndRoundUp(Data.Total, FTeleportLogisticsTravelDirectory::PageSize)), Data.Total);
        })];
    auto Pages = SNew(SHorizontalBox).Visibility_Lambda([this] {
        return !PickingIcons && Data.Total > FTeleportLogisticsTravelDirectory::PageSize ? EVisibility::Visible : EVisibility::Collapsed;
    });
    Pages->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(
        LOCTEXT("Previous", "Previous"), [this] { TurnPage(-1); }, [this] { return Page > 0 && !Pending; })];
    Pages->AddSlot().AutoWidth()[Button(LOCTEXT("Next", "Next"), [this] { TurnPage(1); }, [this] {
        return (Page + 1) * FTeleportLogisticsTravelDirectory::PageSize < Data.Total && !Pending;
    })];
    Footer->AddSlot().AutoWidth()[Pages];

    auto Layout = SNew(SVerticalBox);
    Layout->AddSlot().AutoHeight()[Back(Header, TravelHex(TEXT("3E3E3E")), FMargin(0))];
    Layout->AddSlot().AutoHeight().Padding(8, 8, 8, 0)[Back(Setup, TravelHex(TEXT("2A2A2A")), FMargin(14, 10))];
    Layout->AddSlot().FillHeight(1).Padding(8)[Body];
    Layout->AddSlot().AutoHeight().Padding(8, 0, 8, 8)[SNew(SBox).MinDesiredHeight(44)[Back(Footer, TravelHex(TEXT("2A2A2A")), FMargin(14, 6))]];
    RenderNetworks();
    SAssignNew(Root, SBox);
    Root->SetContent(
        SNew(SOverlay) + SOverlay::Slot()[Back(SNullWidget::NullWidget, FLinearColor(0, 0, 0, .38f))] +
        SOverlay::Slot()
            .HAlign(HAlign_Center)
            .VAlign(VAlign_Center)
            .Padding(48)[SNew(SScaleBox)
                             .Stretch(EStretch::ScaleToFit)
                             .StretchDirection(EStretchDirection::DownOnly)
                                 [SNew(SBox).WidthOverride(1080).HeightOverride(700)[Back(Layout, TravelPanel, FMargin(0))]]]);
    return Root.ToSharedRef();
}
FString UTeleportLogisticsTravelWidget::TypedName() const
{
    return Name ? Name->GetText().ToString().TrimStartAndEnd() : FString();
}
FText UTeleportLogisticsTravelWidget::ChosenName() const
{
    const auto *Hub = Data.Hubs.FindByPredicate([this](const auto &H) { return H.Id == Chosen; });
    return TravelHubName(Hub ? Hub->Name : Source && Chosen.IsValid() && Chosen == Source->HubChannel ? Source->HubNetwork : FString());
}
bool UTeleportLogisticsTravelWidget::CanSave() const
{
    if (!Remote || Pending || !IsValid(Source))
        return false;
    const FString NewName = TypedName();
    return !NewName.IsEmpty() && NewName.Len() <= 64 &&
           (!NewName.Equals(Source->HubName) || Chosen != (Source->HubNetwork.IsEmpty() ? FGuid() : Source->HubChannel) || ShowName != Source->ShowName);
}
FReply UTeleportLogisticsTravelWidget::Save()
{
    if (CanSave())
        Remote->ServerConfigure(Source, TypedName(), Chosen, ShowName);
    else if (Status && TypedName().Len() > 64)
    {
        FeedbackUntil = FPlatformTime::Seconds() + 6;
        Status->SetText(LOCTEXT("TravelTooLong", "Names can be up to 64 characters long."));
    }
    return FReply::Handled();
}
void UTeleportLogisticsTravelWidget::FilterBy(const TOptional<FString> &NewFilter)
{
    Filter = NewFilter;
    Page = 0;
    Selected.Invalidate();
    LastList.Empty();
}
void UTeleportLogisticsTravelWidget::TurnPage(int32 By)
{
    Page += By;
    Selected.Invalidate();
    LastList.Empty();
}
TSharedRef<SWidget> UTeleportLogisticsTravelWidget::HubMenu()
{
    auto List = SNew(SVerticalBox);
    const auto Add = [this, &List](FGuid Id, const FString &Label) {
        List->AddSlot().AutoHeight()[SNew(SButton)
            .ButtonStyle(&TravelButton())
            .OnClicked_Lambda([this, Id] {
                Chosen = Id;
                FSlateApplication::Get().DismissAllMenus();
                return FReply::Handled();
            })[Caption(TravelHubName(Label), 14, false, Id == Chosen ? TravelOrange : TravelText)]];
    };
    Add(FGuid(), FString());
    for (const auto &Hub : Data.Hubs)
        Add(Hub.Id, Hub.Name);
    return SNew(SBox).WidthOverride(300).MaxDesiredHeight(300)[SNew(SScrollBox) + SScrollBox::Slot()[List]];
}
void UTeleportLogisticsTravelWidget::RenderNetworks()
{
    if (!NetworkList)
        return;
    NetworkList->ClearChildren();
    const auto Add = [this](const FText &Label, int32 Count, const TOptional<FString> &Choice) {
        NetworkList->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SButton)
            .ButtonStyle(&TravelButton())
            .HAlign(HAlign_Fill)
            .ToolTipText(Label)
            .ButtonColorAndOpacity_Lambda([this, Choice] {
                return Filter == Choice ? TravelOrange * 1.6f : FLinearColor::White;
            })
            .OnClicked_Lambda([this, Choice] {
                FilterBy(Choice);
                return FReply::Handled();
            })[SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1).Padding(2, 2, 8, 2)[Caption(Label)] +
               SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Caption(TeleportLogisticsNumber(Count), 13, false, TravelMuted)]]];
    };
    Add(LOCTEXT("TravelAllHubs", "All hubs"), Data.Everywhere, {});
    bool Named = false, Listed = !Filter.IsSet();
    for (const auto &N : Data.Networks)
    {
        Named |= !N.Name.IsEmpty();
        Listed |= Filter.IsSet() && Filter->Equals(N.Name, ESearchCase::IgnoreCase);
    }
    if (Named)
        for (const auto &N : Data.Networks)
            Add(TravelHubName(N.Name), N.Count, N.Name);
    else
        NetworkList->AddSlot().AutoHeight().Padding(2, 8)[Caption(
            LOCTEXT("TravelHubsEmpty", "Build a Teleporter Hub and choose it above to group teleporters under its name."), 13, true, TravelMuted)];
    // The chosen network's last teleporter was moved or dismantled.
    if (!Listed)
        FilterBy({});
}
void UTeleportLogisticsTravelWidget::Poll()
{
    if (Closing || !IsValid(Source))
    {
        Close();
        return;
    }
    if (!Status || !Search || !Rows)
        return;
    if (!Remote)
        if (auto *PC = Cast<AFGPlayerController>(GetOwningPlayer()))
        {
            Remote =
                Cast<UTeleportLogisticsTravelRemote>(PC->GetRemoteCallObjectOfClass(UTeleportLogisticsTravelRemote::StaticClass()));
            if (Remote)
            {
                DirectoryHandle = Remote->OnDirectory.AddUObject(this, &UTeleportLogisticsTravelWidget::Receive);
                ResultHandle = Remote->OnResult.AddUObject(this, &UTeleportLogisticsTravelWidget::Result);
            }
        }
    if (Pending && FPlatformTime::Seconds() - PendingSince > 10)
    {
        Pending = false;
        FeedbackUntil = FPlatformTime::Seconds() + 6;
        Status->SetText(LOCTEXT("TravelTimedOut", "Travel request timed out. Try again."));
    }
    if (Remote && !Pending && !PickingIcons)
    {
        const FString Query = Search->GetText().ToString().Left(64);
        const double Now = FPlatformTime::Seconds();
        // Keep one request in flight. A slow connection must not lose every
        // response to a newer poll, and an old page/search must not reset edits.
        const bool NewQuery = DirectoryEpoch == 0 || RequestedSearch != Query || RequestedFilter != Filter || RequestedPage != Page;
        // The server answers at most every .4 s, so a changed search or network waits that long and an idle list polls each second.
        if (Now - DirectoryRequestedAt < (NewQuery ? .6 : DirectoryRequest ? 3. : 1.))
            return;
        RequestedSearch = Query;
        RequestedFilter = Filter;
        RequestedPage = Page;
        DirectoryRequestedAt = Now;
        DirectoryRequest = Remote->NextSequence();
        if (NewQuery)
            DirectoryEpoch = DirectoryRequest;
        Remote->ServerDirectory(Source, Query, !Filter.IsSet(), Filter.Get(FString()), Page, DirectoryRequest);
    }
}
void UTeleportLogisticsTravelWidget::Receive(const FTeleportLogisticsTravelDirectory &D)
{
    if (Closing || PickingIcons || D.Source != Source || D.Sequence <= Data.Sequence ||
        D.Sequence < DirectoryEpoch)
        return;
    if (!Status || !Search || !Rows)
        return;
    DirectoryRequest = 0;
    if (RequestedSearch != Search->GetText().ToString().Left(64) || RequestedFilter != Filter || RequestedPage != Page)
        return;
    Data = D;
    Page = D.Page;
    if (!Pending && FPlatformTime::Seconds() >= FeedbackUntil)
        Status->SetText(D.Message);
    FString Key = FString::FromInt(Page) + Search->GetText().ToString() + (Filter.IsSet() ? TEXT("|") + *Filter : FString()) +
                  FString::FromInt(D.Everywhere) + Source->HubNetwork;
    for (const auto &N : D.Networks)
        Key += N.Name + FString::FromInt(N.Count);
    for (const auto &Row : D.Destinations)
        Key += Row.Id.ToString() + Row.Name + Row.Network + FString::FromInt(Row.IconId) + FString::FromInt(Row.Available) +
               FString::FromInt(Row.Powered) + Row.Location.ToCompactString();
    if (Key == LastList)
        return;
    LastList = Key;
    RenderNetworks();
    Rows->ClearChildren();
    if (D.Destinations.IsEmpty())
        Rows->AddSlot().AutoHeight().Padding(20)[Caption(
            D.Everywhere == 0
                ? LOCTEXT("TravelNoOthers", "No other destinations. Build another Personnel Teleporter and connect it to power.")
                : LOCTEXT("TravelNoMatch", "No matching destinations. Clear the search to see every destination."), 14, true)];
    const bool Headings = D.Networks.ContainsByPredicate([](const auto &N) { return !N.Name.IsEmpty(); });
    const FString *Heading = nullptr;
    for (const auto &Row : D.Destinations)
    {
        if (Headings && (!Heading || !Heading->Equals(Row.Network, ESearchCase::IgnoreCase)))
        {
            auto Title = SNew(SHorizontalBox);
            Title->AddSlot().AutoWidth()[Caption(TravelHubName(Row.Network), 14, false, Row.Network.IsEmpty() ? TravelMuted : TravelCyan, true)];
            if (!Row.Network.IsEmpty() && Row.Network.Equals(Source->HubNetwork, ESearchCase::IgnoreCase))
                Title->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0)[Caption(LOCTEXT("TravelThisHub", "This teleporter's hub"), 12, false, TravelMuted)];
            Rows->AddSlot().AutoHeight().Padding(2, Heading ? 10 : 0, 0, 6)[Title];
        }
        Heading = &Row.Network;
        const FLinearColor StateColor = !Row.Powered ? TravelRed : Row.Available ? TravelGreen : TravelYellow;
        auto Lines = SNew(SVerticalBox);
        Lines->AddSlot().AutoHeight()[Caption(FText::FromString(Row.Name), 16)];
        Lines->AddSlot().AutoHeight()[Caption(!Row.Powered    ? LOCTEXT("DestinationUnpowered", "Unpowered")
                                              : Row.Available ? LOCTEXT("DestinationReady", "Ready · click to travel")
                                                              : LOCTEXT("DestinationCooldown", "Cooldown"),
                                              12, false, StateColor)];
        auto RowBody = SNew(SHorizontalBox);
        RowBody->AddSlot()
            .AutoWidth()
            .VAlign(VAlign_Center)
            .Padding(0, 0, 14, 0)[SNew(SBox).WidthOverride(40).HeightOverride(40)[SNew(SScaleBox).Stretch(
                EStretch::ScaleToFit)[SNew(SImage).Image_Lambda(
                    [this, Id = Row.IconId] { return IconBrush(Id); })]]];
        RowBody->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Lines];
        RowBody->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 4, 0)[Caption(
            TravelDistance(FVector::Distance(Source->GetActorLocation(), Row.Location)), 14, false, TravelMuted)];
        Rows->AddSlot().AutoHeight().Padding(
            0, 0, 0, 6)[SNew(SButton)
                            .ButtonStyle(&TravelButton())
                            .ContentPadding(FMargin(8, 4))
                            .HAlign(HAlign_Fill)
                            .ToolTipText(FText::Format(INVTEXT("X {0}   Y {1}   Z {2}"), TeleportLogisticsNumber(Row.Location.X / 100),
                                                       TeleportLogisticsNumber(Row.Location.Y / 100), TeleportLogisticsNumber(Row.Location.Z / 100)))
                            .ButtonColorAndOpacity_Lambda([this, Id = Row.Id] {
                                return Selected == Id ? TravelOrange * 1.6f : FLinearColor::White;
                            })
                            .IsEnabled_Lambda([this, Available = Row.Available] {
                                return Remote && Data.Powered && Available && !Pending;
                            })
                            .OnClicked_Lambda([this, Id = Row.Id] {
                                Selected = Id;
                                Pending = true;
                                PendingSince = FPlatformTime::Seconds();
                                Status->SetText(LOCTEXT("TravelChecking", "Checking destination…"));
                                Remote->ServerTravel(Source, Id);
                                return FReply::Handled();
                            })[RowBody]];
    }
}
void UTeleportLogisticsTravelWidget::Result(ATeleportLogisticsTravelHub *ResultSource, bool Success, const FText &Message)
{
    if (Closing || ResultSource != Source)
        return;
    Pending = false;
    if (Success)
    {
        Close();
        return;
    }
    FeedbackUntil = FPlatformTime::Seconds() + 6;
    if (Status)
        Status->SetText(Message);
}
FReply UTeleportLogisticsTravelWidget::Close()
{
    if (Closing)
        return FReply::Handled();
    Closing = true;
    if (GetWorld())
    {
        GetWorld()->GetTimerManager().ClearTimer(PollTimer);
        GetWorld()->GetTimerManager().ClearTimer(IconSearchTimer);
    }
    if (Remote)
    {
        Remote->OnDirectory.Remove(DirectoryHandle);
        Remote->OnResult.Remove(ResultHandle);
    }
    if (auto *PC = GetOwningPlayer())
        if (auto *HUD = Cast<AFGHUD>(PC->GetHUD()))
            if (auto *UI = HUD->GetGameUI())
                UI->PopWidget(this);
    SetVisibility(ESlateVisibility::Collapsed);
    if (Root)
    {
        Root->SetVisibility(EVisibility::Collapsed);
        Root->SetContent(SNullWidget::NullWidget);
    }
    RemoveFromParent();
    return FReply::Handled();
}
void UTeleportLogisticsTravelWidget::OnEscapePressed_Implementation()
{
    Close();
}
FReply UTeleportLogisticsTravelWidget::NativeOnPreviewKeyDown(const FGeometry &G, const FKeyEvent &K)
{
    return K.GetKey() == EKeys::Escape || UTeleportLogisticsConfig::IsCloseKey(this, K) ? Close()
                                                                                        : Super::NativeOnPreviewKeyDown(G, K);
}
void UTeleportLogisticsTravelWidget::NativeDestruct()
{
    if (GetWorld())
    {
        GetWorld()->GetTimerManager().ClearTimer(PollTimer);
        GetWorld()->GetTimerManager().ClearTimer(IconSearchTimer);
    }
    if (Remote)
    {
        Remote->OnDirectory.Remove(DirectoryHandle);
        Remote->OnResult.Remove(ResultHandle);
    }
    Super::NativeDestruct();
}

const FSlateBrush *UTeleportLogisticsTravelWidget::IconBrush(int32 Id)
{
    if (auto *Existing = IconBrushes.Find(Id))
        return Existing->Get();
    UTexture2D *Texture = nullptr;
    if (auto *DB = AFGIconDatabaseSubsystem::Get(GetWorld()))
        if (DB->IsInitialized())
            Texture = Cast<UTexture2D>(DB->GetIconTextureFromIconID(Id));
    // Deliberately uncached. The database may still be replicating when a row first
    // paints, and caching the placeholder against the id meant the chosen icon never
    // appeared for the rest of the window's life.
    if (!Texture)
        return &FallbackBrush;
    auto Brush = MakeShared<FSlateBrush>();
    Brush->SetResourceObject(Texture);
    Brush->ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
    Brush->DrawAs = ESlateBrushDrawType::Image;
    IconResources.AddUnique(Texture);
    IconBrushes.Add(Id, Brush);
    return &Brush.Get();
}
int32 TeleportLogisticsIcons::Fill(SVerticalBox &Rows, UWorld *World, TArray<FIconData> &Sorted, const FString &Typed, int32 Columns,
                                   const FText &None, TFunction<const FSlateBrush *(int32)> Brush, TFunction<bool()> Enabled,
                                   TFunction<void(int32)> Pick)
{
    auto *DB = AFGIconDatabaseSubsystem::Get(World);
    if (!DB || !DB->IsInitialized())
    {
        Rows.AddSlot()
            .AutoHeight()[Caption(LOCTEXT("IconsLoading", "Sign icons are still loading. Reopen the picker shortly."))];
        return 0;
    }
    // Ordered once when the picker opens. The filter below preserves relative order, so
    // sorting the whole library on every keystroke produced the same list at a cost that
    // grew with the typing.
    if (Sorted.IsEmpty())
    {
        for (const auto &I : DB->GetAllIconData())
            if (!I.Hidden && !I.Animated)
                Sorted.Add(I);
        Sorted.Sort([](const FIconData &A, const FIconData &B) { return A.IconName.CompareTo(B.IconName) < 0; });
    }
    TArray<FIconData> Icons;
    const FString Query = Typed.TrimStartAndEnd();
    // IconName is only authored for some icons; the rest take their name from the
    // descriptor they were generated from, so matching on it alone finds almost
    // nothing. The soft references carry the asset names without needing a load,
    // and those are what a player's search terms actually look like.
    const auto Matches = [&Query](const FIconData &I) {
        if (Query.IsEmpty())
            return true;
        if (I.IconName.ToString().Contains(Query))
            return true;
        if (!I.ItemDescriptor.IsNull() && I.ItemDescriptor.GetAssetName().Contains(Query))
            return true;
        return !I.Texture.IsNull() && I.Texture.GetAssetName().Contains(Query);
    };
    for (const auto &I : Sorted)
        if ((!I.SearchOnly || !Query.IsEmpty()) && Matches(I))
            Icons.Add(I);
    const int32 Total = Icons.Num();
    // The grid already lives in a scroll box, and only two of its rows fit, so
    // paging on top of that meant scrolling a page, paging, then scrolling back.
    // Show the lot and let the scroll box do the work; the cap only bounds the
    // unfiltered case, and says so rather than silently truncating.
    constexpr int32 MaxShown = 400;
    const int32 Shown = FMath::Min(Total, MaxShown);
    Rows.AddSlot().AutoHeight().Padding(0, 0, 0,
                                         8)[SNew(SButton)
                                                .ButtonStyle(&TravelButton())
                                                .IsEnabled_Lambda([Enabled] { return Enabled(); })
                                                .OnClicked_Lambda([Pick] {
                                                    Pick(INDEX_NONE);
                                                    return FReply::Handled();
                                                })[Caption(None)]];
    TSharedPtr<SHorizontalBox> Line;
    for (int32 N = 0; N < Shown; ++N)
    {
        if ((N % Columns) == 0)
        {
            Line = SNew(SHorizontalBox);
            Rows.AddSlot().AutoHeight().Padding(0, 3)[Line.ToSharedRef()];
        }
        const auto &I = Icons[N];
        Line->AddSlot().AutoWidth().Padding(
            3, 0)[SNew(SButton)
                      .ButtonStyle(&TravelButton())
                      .ToolTipText(I.IconName)
                      .IsEnabled_Lambda([Enabled] { return Enabled(); })
                      .OnClicked_Lambda([Pick, Id = I.ID] {
                          Pick(Id);
                          return FReply::Handled();
                      })
                          [SNew(SBox).WidthOverride(52).HeightOverride(52)[SNew(SScaleBox).Stretch(
                              EStretch::ScaleToFit)[SNew(SImage).Image_Lambda(
                              // Resolved when the cell is first painted. The scroll box
                              // culls what is off screen, so opening the picker does not
                              // pull four hundred textures off disk at once.
                              [Brush, Id = I.ID] { return Brush(Id); })]]]];
    }
    if (Icons.IsEmpty())
        Rows.AddSlot().AutoHeight()[Caption(LOCTEXT("IconNoMatch", "No matching icons."))];
    return Total;
}
void UTeleportLogisticsTravelWidget::ToggleIcons()
{
    PickingIcons = !PickingIcons;
    if (!PickingIcons)
        IconsSorted.Empty();
    if (auto *World = GetWorld())
        World->GetTimerManager().ClearTimer(IconSearchTimer);
    LastList.Empty();
    Selected.Invalidate();
    Search->SetText(FText::GetEmpty());
    Search->SetHintText(
        PickingIcons ? LOCTEXT("IconSearch", "Search sign icons…") : LOCTEXT("TravelSearch", "Search names and hubs…"));
    Rows->ClearChildren();
    if (PickingIcons)
        ShowIcons();
    else
    {
        DirectoryRequest = 0;
        DirectoryEpoch = 0;
        Poll();
    }
}
void UTeleportLogisticsTravelWidget::ShowIcons()
{
    if (!Rows || !PickingIcons)
        return;
    Rows->ClearChildren();
    Rows->AddSlot().AutoHeight().Padding(
        0, 0, 0, 10)[SNew(SButton).ButtonStyle(&TravelButton()).OnClicked_Lambda([this] {
        ToggleIcons();
        return FReply::Handled();
    })[Caption(LOCTEXT("IconBack", "Back to destinations"))]];
    IconTotal = TeleportLogisticsIcons::Fill(*Rows, GetWorld(), IconsSorted, Search->GetText().ToString(), 11,
        LOCTEXT("IconDefault", "Use default Personnel Teleporter icon"), [this](int32 Id) { return IconBrush(Id); },
        [this] { return Remote != nullptr; }, [this](int32 Id) {
            Remote->ServerSetIcon(Source, Id);
            ToggleIcons();
        });
}

#undef LOCTEXT_NAMESPACE
