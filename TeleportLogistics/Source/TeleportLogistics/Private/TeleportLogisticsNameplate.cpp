#include "TeleportLogisticsNameplate.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Styling/CoreStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
constexpr double PlatePixelsPerCm = 5;
FSlateFontInfo PlateFont(float Size)
{
    static TStrongObjectPtr<UFont> Family(
        LoadObject<UFont>(nullptr, TEXT("/Game/FactoryGame/Interface/Font/DescriptionText.DescriptionText")));
    return Family.IsValid() ? FSlateFontInfo(Family.Get(), Size, TEXT("Bold")) : FCoreStyle::GetDefaultFontStyle("Bold", Size);
}
} // namespace

UTeleportLogisticsNameplate::UTeleportLogisticsNameplate(const FObjectInitializer &Init) : Super(Init)
{
    bManuallyRedraw = true;
    TickMode = ETickMode::Disabled;
    BlendMode = EWidgetBlendMode::Opaque;
    CastShadow = false;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
}
UTeleportLogisticsNameplate *UTeleportLogisticsNameplate::Make(AActor *On, const FVector &At, float Yaw, const FVector2D &SizeCm)
{
    auto *Plate = NewObject<UTeleportLogisticsNameplate>(On, NAME_None, RF_Transient);
    Plate->SetupAttachment(On->GetRootComponent());
    Plate->SetRelativeLocationAndRotation(At, FRotator(0, Yaw, 0));
    Plate->SetRelativeScale3D(FVector(1 / PlatePixelsPerCm));
    Plate->SetDrawSize(SizeCm * PlatePixelsPerCm);
    return Plate;
}
void UTeleportLogisticsNameplate::SetNear(bool Near)
{
    if (Near == IsRegistered())
        return;
    if (Near)
    {
        if (!Content)
            Content = SNew(SBox);
        RegisterComponent();
        SetSlateWidget(Content);
        return;
    }
    UnregisterComponent();
    ReleaseResources();
    if (RenderTarget)
        RenderTarget->ReleaseResource(); // now, not at some later garbage collection
    RenderTarget = nullptr;
    MaterialInstance = nullptr;
    Shown.Empty();
    if (Content)
        Content->SetContent(SNullWidget::NullWidget);
}
void UTeleportLogisticsNameplate::Show(const FString &Name, const FString &Network, UTexture2D *Icon, UTexture2D *NetworkIcon, bool Powered)
{
    if (!IsRegistered() || !Content)
        return;
    const FString Key = Name + TEXT("\n") + Network + TEXT("\n") + GetPathNameSafe(Icon) + TEXT("\n") + GetPathNameSafe(NetworkIcon) + (Powered ? TEXT("\n1") : TEXT("\n0"));
    if (Key != Shown)
    {
        Shown = Key;
        Content->SetContent(SNullWidget::NullWidget); // before the brushes it points at change
        ShownIcon = Icon;
        ShownNetworkIcon = NetworkIcon;
        const auto Fill = [](FSlateBrush &Brush, UTexture2D *Texture) -> const FSlateBrush * {
            Brush = FSlateBrush();
            if (!Texture)
                return nullptr;
            Brush.SetResourceObject(Texture);
            Brush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
            Brush.DrawAs = ESlateBrushDrawType::Image;
            Texture->SetForceMipLevelsToBeResident(30);
            return &Brush;
        };
        Content->SetContent(Face(Name, Network, Fill(IconBrush, Icon), Fill(NetworkBrush, NetworkIcon), Powered));
        // Not for ever: texture memory can be full.
        IconRedraws = Icon || NetworkIcon ? 15 : 0;
        RequestRenderUpdate();
    }
    else if (IconRedraws > 0)
    {
        --IconRedraws;
        RequestRenderUpdate();
    }
}
TSharedRef<SWidget> UTeleportLogisticsNameplate::Face(const FString &Name, const FString &Network, const FSlateBrush *Icon, const FSlateBrush *NetworkIcon, bool Powered)
{
    const FLinearColor White = Powered ? FLinearColor(.9, .9, .9) : FLinearColor(.12, .12, .12);
    const FLinearColor Cyan = Powered ? FLinearColor(FColor(0x4F, 0xC3, 0xE8)) : FLinearColor(.05, .08, .09);
    const FSlateBrush *Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
    auto Line = SNew(SHorizontalBox);
    const auto Picture = [&Line, Powered](const FSlateBrush *Brush, float Size) {
        if (Brush)
            Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 22, 0)
                [SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
                    [SNew(SImage).Image(Brush).ColorAndOpacity(Powered ? FLinearColor::White : FLinearColor(.2, .2, .2))]]];
    };
    if (!Network.IsEmpty())
    {
        Picture(NetworkIcon, 60);
        Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
            [SNew(STextBlock).Text(FText::FromString(Network)).Font(PlateFont(30)).ColorAndOpacity(Cyan)];
        Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(22, 0)
            [SNew(SBox).WidthOverride(4).HeightOverride(60)[SNew(SImage).Image(Solid).ColorAndOpacity(Cyan)]];
    }
    Picture(Icon, 84);
    Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
        [SNew(STextBlock).Text(FText::FromString(Name)).Font(PlateFont(46)).ColorAndOpacity(White)];
    // A thin lit edge around dark glass. A long name shrinks to fit.
    return SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(Cyan * .5f).Padding(3)
        [SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(.006, .008, .01)).Padding(FMargin(20, 2))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)[Line]]];
}
void UTeleportLogisticsNameplate::DrawWidgetToRenderTarget(float DeltaTime)
{
    Super::DrawWidgetToRenderTarget(DeltaTime);
    if (RenderTarget)
        RenderTarget->UpdateResourceImmediate(false); // makes its mips
}
void UTeleportLogisticsNameplate::UpdateRenderTarget(FIntPoint DesiredRenderTargetSize)
{
    // The engine's target has no mips, so the text shimmers from a few metres on. Ours, still without a size, gets it from Super.
    const bool New = !RenderTarget;
    if (New)
    {
        RenderTarget = NewObject<UTextureRenderTarget2D>(this);
        RenderTarget->bAutoGenerateMips = true;
        RenderTarget->Filter = TF_Trilinear;
        RenderTarget->ClearColor = FLinearColor::Transparent; // differs from the one it needs, so Super passes that to the material
    }
    Super::UpdateRenderTarget(DesiredRenderTargetSize);
    if (New)
        UpdateMaterialInstanceParameters();
}
