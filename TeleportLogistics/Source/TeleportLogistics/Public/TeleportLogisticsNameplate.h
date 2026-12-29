#pragma once
#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "TeleportLogisticsNameplate.generated.h"

/** The lit name on a Personnel Teleporter's top beam: Slate drawn to a texture, only when it changes. It is registered only
 *  while the player is near, so a far one costs no texture, tick or draw. Made at runtime on clients, never in a
 *  constructor, or holograms would copy it. */
UCLASS()
class TELEPORTLOGISTICS_API UTeleportLogisticsNameplate : public UWidgetComponent
{
    GENERATED_BODY()
  public:
    UTeleportLogisticsNameplate(const FObjectInitializer &Init);
    /** At is the middle of the face, relative to On's root. The face looks along +X turned by Yaw. */
    static UTeleportLogisticsNameplate *Make(AActor *On, const FVector &At, float Yaw, const FVector2D &SizeCm);
    void SetNear(bool Near);
    /** Call often: it only draws again when something changed, or while an icon is still streaming in. */
    void Show(const FString &Name, const FString &Network, UTexture2D *Icon, UTexture2D *NetworkIcon, bool Powered);
    static TSharedRef<SWidget> Face(const FString &Name, const FString &Network, const FSlateBrush *Icon, const FSlateBrush *NetworkIcon, bool Powered);

  protected:
    virtual void DrawWidgetToRenderTarget(float DeltaTime) override;
    virtual void UpdateRenderTarget(FIntPoint DesiredRenderTargetSize) override;

  private:
    TSharedPtr<class SBox> Content;
    FSlateBrush IconBrush, NetworkBrush;
    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> ShownIcon;
    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> ShownNetworkIcon;
    FString Shown;
    int32 IconRedraws = 0;
};
