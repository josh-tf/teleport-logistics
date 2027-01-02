// Pictures of the real windows for the wiki, drawn offscreen by Slate with made-up data. scripts/capture-ui.sh runs it.
// Does nothing without -TeleportLogisticsWikiCapture=<folder>; sign icons come from -TeleportLogisticsWikiIcons=<folder>.
#if WITH_DEV_AUTOMATION_TESTS
#include "TeleportLogisticsWidget.h"
#include "TeleportLogisticsAsset.h"
#include "TeleportLogisticsBuilding.h"
#include "TeleportLogisticsNameplate.h"
#include "TeleportLogisticsRemoteCall.h"
#include "TeleportLogisticsTravel.h"
#include "FGPlayerController.h"
#include "Engine/Texture2D.h"
#include "AssetCompilingManager.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Slate/WidgetRenderer.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SEditableTextBox.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTeleportLogisticsWikiCaptureTest, "TeleportLogistics.Wiki.Capture",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTeleportLogisticsWikiCaptureTest::RunTest(const FString &)
{
    FString Out, IconFolder;
    if (!FParse::Value(FCommandLine::Get(), TEXT("TeleportLogisticsWikiCapture="), Out))
        return true;
    FParse::Value(FCommandLine::Get(), TEXT("TeleportLogisticsWikiIcons="), IconFolder);

    const auto Save = [&](const TSharedRef<SWidget> &Slate, const TCHAR *Name, FVector2D Size, float Scale) {
        FWidgetRenderer Renderer(true, true);
        const FVector2D Pixels = Size * Scale;
        // A plain target: the renderer writes the display's colours itself, and an sRGB target would brighten them again.
        auto *Target = FWidgetRenderer::CreateTargetFor(Pixels, TF_Bilinear, false);
        TStrongObjectPtr<UTextureRenderTarget2D> Keep(Target);
        for (int32 Pass = 0; Pass < 3; ++Pass) // text and icons that depend on size settle after the first
        {
            Renderer.DrawWidget(Target, Slate, Scale, Pixels, 0);
            FlushRenderingCommands();
            FAssetCompilingManager::Get().FinishAllCompilation(); // textures the drawing loaded, which otherwise wait for a frame
            FSlateApplication::Get().Tick(); // makes the engine's vector icons, such as the menu arrow
        }
        TArray<FColor> Data;
        Target->GameThread_GetRenderTargetResource()->ReadPixels(Data);
        for (FColor &C : Data)
            C.A = 255;
        TArray64<uint8> PNG;
        FImageUtils::PNGCompressImageArray(Pixels.X, Pixels.Y, Data, PNG);
        TestTrue(FString::Printf(TEXT("Saved %s"), Name), FFileHelper::SaveArrayToFile(PNG, *(Out / Name + TEXT(".png"))));
    };
    // The windows take their panels' size from the texture, which is a stand-in until it is built.
    for (const TCHAR *Path : {TEXT("/TeleportLogistics/UI/T_TeleporterUI_Plate.T_TeleporterUI_Plate"), TEXT("/TeleportLogistics/UI/T_TeleporterUI_Meter.T_TeleporterUI_Meter")})
        TestNotNull(Path, TeleportLogisticsAsset<UTexture2D>(Path));
    FAssetCompilingManager::Get().FinishAllCompilation();
    TArray<TStrongObjectPtr<UTexture2D>> Textures;
    TArray<TSharedPtr<FSlateBrush>> Icons;
    for (const TCHAR *File : {TEXT("CoalOre"), TEXT("CopperIngot"), TEXT("SteelBeam"), TEXT("Computer"), TEXT("QuartzCrystal"), TEXT("Plastic"), TEXT("UraniumOre")})
    {
        auto Brush = MakeShared<FSlateBrush>();
        if (auto *T = FImageUtils::ImportFileAsTexture2D(IconFolder / FString::Printf(TEXT("IconDesc_%s_256.png"), File)))
        {
            Textures.Emplace(T);
            Brush->SetResourceObject(T);
            Brush->ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
        }
        Icons.Add(Brush);
    }
    enum { Coal, Copper, Steel, Computer, Quartz, Plastic, Uranium };

    const FGuid North(1, 0, 0, 1), Steelworks(1, 0, 0, 2);
    const auto Route = [](int32 N, FGuid Channel, const TCHAR *Name, int32 In, int32 OutCount, double Rate, bool Fluid = false) {
        FTeleportLogisticsRoute R;
        R.Id = FGuid(2, 0, 0, N);
        R.Channel = Channel;
        R.Name = Name;
        R.Inputs = In;
        R.Outputs = OutCount;
        R.UnitsPerMinute = Fluid ? Rate * 1000 : Rate;
        R.Medium = Fluid ? ETeleportLogisticsMedium::Fluid : ETeleportLogisticsMedium::Items;
        return R;
    };
    const auto Base = [&] {
        FTeleportLogisticsSnapshot S;
        S.ContextAvailable = S.HubPowered = S.EndpointEnabled = true;
        for (const auto &[Id, Name] : TArray<TPair<FGuid, FString>>{{FGuid(), TEXT("Default")}, {North, TEXT("North Coast")}, {Steelworks, TEXT("Steelworks")}})
        {
            auto &C = S.Channels.AddDefaulted_GetRef();
            C.Id = Id;
            C.Name = Name;
        }
        S.Routes = {Route(1, FGuid(), TEXT("iron-plates"), 1, 1, 780), Route(2, FGuid(), TEXT("copper-sheets"), 1, 2, 300),
                    Route(3, FGuid(), TEXT("plastic"), 2, 1, 240), Route(4, FGuid(), TEXT("reinforced-plates"), 1, 1, 60),
                    Route(5, FGuid(), TEXT("sink-feed"), 4, 1, 1140), Route(6, FGuid(), TEXT("water-to-coal"), 2, 3, 900, true),
                    Route(7, FGuid(), TEXT("fuel"), 1, 2, 300, true)};
        S.Message = INVTEXT("Network online · Channels: 2 · Routes: 11");
        return S;
    };
    auto *PC = GetMutableDefault<AFGPlayerController>();
    using FEdit = TFunction<void(UTeleportLogisticsWidget &)>;
    const auto Shoot = [&](const TCHAR *Name, ATeleportLogisticsBuilding *Building, FTeleportLogisticsSnapshot S, const FEdit &Edit = {}) {
        TStrongObjectPtr<UTeleportLogisticsWidget> W(NewObject<UTeleportLogisticsWidget>());
        W->Initialize();
        W->mInteractObject = Building;
        const auto Slate = W->TakeWidget();
        W->Init_Implementation();
        W->Remote = NewObject<UTeleportLogisticsRemoteCall>(PC);
        for (int32 I = 0; I < Icons.Num(); ++I)
            W->PortalIcons.Add(I, Icons[I]);
        S.ContextActor = Building;
        S.RequestId = 1;
        S.TotalPortals = S.Portals.Num();
        S.TotalEndpoints = S.Endpoints.Num();
        W->Receive(S);
        if (Edit)
            Edit(*W);
        W->LastListKey.Empty();
        W->RenderLists();
        const bool Hub = Cast<ATeleportLogisticsHub>(Building) != nullptr;
        // Exactly the window: its 48 px margin is cropped by scripts/capture-ui.sh.
        Save(Slate, Name, FVector2D(Hub ? 1080 : 940, Hub ? 760 : 740) + 96, 1.5f);
        W->Close();
    };
    auto *ItemIn = GetMutableDefault<ATeleportLogisticsItemInput>();
    auto *ItemOut = GetMutableDefault<ATeleportLogisticsItemOutput>();
    auto *FluidIn = GetMutableDefault<ATeleportLogisticsFluidInput>();
    auto *HubActor = GetMutableDefault<ATeleportLogisticsHub>();

    auto S = Base();
    S.Routes.RemoveAt(0);
    S.Capacity = 256;
    S.ContextLabel = TEXT("Iron Works Loading Bay");
    Shoot(TEXT("ui-missing-route"), ItemIn, S, [](auto &W) { W.NameField->SetText(INVTEXT("Iron Works Unloading")); });
    Shoot(TEXT("ui-new-route"), ItemIn, S, [](auto &W) { W.RouteField->SetText(INVTEXT("iron-plates")); });

    S = Base();
    S.Capacity = 256;
    S.Buffered = 38;
    S.ContextLabel = TEXT("Main Factory Plates");
    S.AssignedRoute = S.Routes[0].Id;
    Shoot(TEXT("ui-item-out"), ItemOut, S);
    Shoot(TEXT("ui-search"), ItemOut, S, [](auto &W) { W.SearchField->SetText(INVTEXT("plate")); });

    S.EndpointEnabled = false;
    S.Buffered = 112;
    S.ContextLabel = TEXT("Iron Works Loading Bay");
    S.Routes[0].UnitsPerMinute = 0;
    Shoot(TEXT("ui-reassign"), ItemIn, S);

    S = Base();
    S.Capacity = 50000;
    S.Buffered = 18500;
    S.ContextLabel = TEXT("Lake Pump Station");
    S.AssignedRoute = S.Routes[5].Id;
    Shoot(TEXT("ui-fluid-in"), FluidIn, S);
    S.EndpointEnabled = false;
    Shoot(TEXT("ui-flush"), FluidIn, S, [](auto &W) { W.ConfirmAction(TEXT("flush")); });

    // A hub, on its own channel.
    S = Base();
    S.Context = S.Channel = North;
    S.ContextLabel = TEXT("North Coast");
    S.Routes = {Route(11, North, TEXT("steel-beams"), 2, 2, 540), Route(12, North, TEXT("coal"), 3, 2, 1800),
                Route(13, North, TEXT("limestone"), 1, 1, 480), Route(14, North, TEXT("old-copper"), 0, 0, 0),
                Route(15, North, TEXT("heavy-oil"), 1, 1, 0, true)};
    S.Routes[4].CanResetFluid = true;
    const FGuid Open = S.Routes[1].Id, Oil = S.Routes[4].Id, Unused = S.Routes[3].Id;
    const auto Endpoint = [&S](FGuid R, const TCHAR *Name, bool In, bool Enabled, int32 Held, FVector Metres, bool Fluid = false) {
        auto &E = S.Endpoints.AddDefaulted_GetRef();
        E.Id = FGuid(3, 0, 0, S.Endpoints.Num());
        E.Route = R;
        E.Name = Name;
        E.Input = In;
        E.Enabled = Enabled;
        E.Buffered = Held;
        E.Location = Metres * 100;
        E.Medium = Fluid ? ETeleportLogisticsMedium::Fluid : ETeleportLogisticsMedium::Items;
    };
    Endpoint(Open, TEXT("Coal Mine 1"), true, true, 4, {-1204, -1688, 96});
    Endpoint(Open, TEXT("Coal Mine 2"), true, true, 6, {-1236, -1671, 98});
    Endpoint(Open, TEXT("Coal Mine 3"), true, true, 3, {-1190, -1604, 101});
    Endpoint(Open, TEXT("Foundry Hall"), false, true, 22, {412, -905, 18});
    Endpoint(Open, TEXT("Coal Generators"), false, true, 31, {655, -1120, 12});
    const auto Portal = [&S](const TCHAR *Name, int32 Icon, bool Powered, bool Ready, FVector Metres) {
        auto &P = S.Portals.AddDefaulted_GetRef();
        P.Id = FGuid(4, 0, 0, S.Portals.Num());
        P.Name = Name;
        P.IconId = Icon;
        P.Powered = Powered;
        P.Available = Ready;
        P.Location = Metres * 100;
    };
    Portal(TEXT("Coal Yard"), Coal, true, true, {-1198, -1650, 97});
    Portal(TEXT("Quartz Cave"), Quartz, false, false, {-820, -2014, 143});
    Portal(TEXT("Steel Mill"), Steel, true, true, {398, -930, 18});
    S.PortalsListed = true;
    // The icon a hub shows is looked up in the world's icon database, so set the picture itself.
    const auto Pick = [&](FGuid Id) { return [&Icons, Id](UTeleportLogisticsWidget &W) {
        W.BuildingBrush = *Icons[Copper];
        W.SelectedRoute = Id;
        if (const auto *R = W.Selected())
            W.RouteField->SetText(FText::FromString(R->Name));
    }; };
    Shoot(TEXT("ui-hub"), HubActor, S, Pick(Open));
    Shoot(TEXT("ui-hub-list"), HubActor, S, Pick(FGuid()));
    Shoot(TEXT("ui-hub-delete"), HubActor, S, Pick(Unused));
    Endpoint(Oil, TEXT("Refinery Row"), true, false, 0, {1480, -622, 34}, true);
    Endpoint(Oil, TEXT("Residue Tanks"), false, false, 0, {1622, -540, 30}, true);
    S.Endpoints.RemoveAt(0, 5);
    Shoot(TEXT("ui-hub-reset"), HubActor, S, Pick(Oil));
    S.HubPowered = false;
    Shoot(TEXT("ui-hub-unpowered"), HubActor, S, Pick(FGuid()));

    // The Personnel Teleporter's window. Its source stands at the world's origin.
    auto *Hub = GetMutableDefault<ATeleportLogisticsTravelHub>();
    const auto Named = TGuardValue(Hub->HubName, FString(TEXT("Main Factory")));
    const auto Grouped = TGuardValue(Hub->HubNetwork, FString(TEXT("North Coast")));
    const auto Keyed = TGuardValue(Hub->HubChannel, North);
    TArray<FTeleportLogisticsTravelDestination> All;
    const auto Add = [&All](const TCHAR *Name, const TCHAR *Network, int32 Icon, bool Powered, bool Ready, FVector Metres) {
        auto &D = All.AddDefaulted_GetRef();
        D.Id = FGuid(5, 0, 0, All.Num());
        D.Name = Name;
        D.Network = Network;
        D.IconId = Icon;
        D.Powered = Powered;
        D.Available = Ready;
        D.Location = Metres * 100;
    };
    Add(TEXT("Coal Yard"), TEXT("North Coast"), Coal, true, true, {-598, -650, 97});
    Add(TEXT("Quartz Cave"), TEXT("North Coast"), Quartz, false, false, {-820, -1414, 143});
    Add(TEXT("Copper Ridge"), TEXT("Steelworks"), Copper, true, true, {1310, 402, 60});
    Add(TEXT("Steel Mill"), TEXT("Steelworks"), Steel, true, false, {398, -230, 18});
    Add(TEXT("Computer Lab"), TEXT("Steelworks"), Computer, true, true, {720, -188, 22});
    Add(TEXT("Uranium Outpost"), TEXT(""), Uranium, true, true, {-2140, 1802, 210});
    const auto Travel = [&](const TCHAR *Name, const TCHAR *Search, const TOptional<FString> &Only) {
        TStrongObjectPtr<UTeleportLogisticsTravelWidget> W(NewObject<UTeleportLogisticsTravelWidget>());
        W->Initialize();
        W->mInteractObject = Hub;
        const auto Slate = W->TakeWidget();
        W->Init_Implementation();
        W->Remote = NewObject<UTeleportLogisticsTravelRemote>(PC);
        for (int32 I = 0; I < Icons.Num(); ++I)
            W->IconBrushes.Add(I, Icons[I]);
        W->IconBrushes.Add(INDEX_NONE, Icons[Plastic]); // this teleporter's own
        W->Search->SetText(FText::FromString(Search));
        W->RequestedSearch = Search;
        W->Filter = W->RequestedFilter = Only;
        FTeleportLogisticsTravelDirectory D;
        D.Source = Hub;
        D.Sequence = 1;
        D.Powered = true;
        for (const auto &[Id, Label] : TArray<TPair<FGuid, FString>>{{North, TEXT("North Coast")}, {Steelworks, TEXT("Steelworks")}})
        {
            auto &C = D.Hubs.AddDefaulted_GetRef();
            C.Id = Id;
            C.Name = Label;
        }
        D.Fill(All, TEXT("North Coast"), !Only.IsSet(), Only.Get(FString()), Search, 0);
        D.Message = INVTEXT("Click a ready destination to travel. Both teleporters require 50 MW.");
        W->Receive(D);
        Save(Slate, Name, FVector2D(1080, 700) + 96, 1.5f);
        W->Close();
    };
    Travel(TEXT("ui-personnel"), TEXT(""), {});
    Travel(TEXT("ui-personnel-hub"), TEXT(""), FString(TEXT("Steelworks")));

    // The arch's sign, for the model's picture: 216 x 22 cm at 5 pixels a cm.
    Save(UTeleportLogisticsNameplate::Face(TEXT("Main Factory"), TEXT("North Coast"), Icons[Plastic].Get(), Icons[Copper].Get(), true), TEXT("nameplate"), FVector2D(1080, 110), 2);
    return true;
}
#endif
