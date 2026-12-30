#pragma once
#include "CoreMinimal.h"
#include "Configuration/ModConfiguration.h"
#include "TeleportLogisticsSettings.generated.h"

/** What the host puts on the map, for everyone. */
struct FTeleportLogisticsMapPolicy
{
    static constexpr int32 MaxLimit = 10000;
    bool Endpoints = true;
    bool Hubs = true;
    bool Personnel = true;
    /** Hubs and endpoints together. Unreal's UI crashes at 65,536 animation entries, and one network reached that
     *  with about 18,000 markers. */
    int32 Limit = 5000;
    bool operator==(const FTeleportLogisticsMapPolicy &) const = default;
};

/**
 * Client-side preferences, and which map markers the host creates.
 *
 * Buffer sizes, power draw, the route ceiling and travel timings stay compile-time constants: SML writes
 * configuration to a per-client file, so exposing a gameplay number would let one client disagree with the host.
 * Only the host reads the map settings, since representations are created under HasAuthority.
 */
UCLASS()
class TELEPORTLOGISTICS_API UTeleportLogisticsConfig : public UModConfiguration
{
    GENERATED_BODY()
  public:
    UTeleportLogisticsConfig();
    static FTeleportLogisticsMapPolicy MapPolicy(const UObject *Context);
    /** Changes and saves the host's settings; the subsystem applies them on its next poll. */
    static bool SetMapPolicy(const UObject *Context, const FTeleportLogisticsMapPolicy &Policy);

    /** Seconds between snapshot polls while an interaction window is open. */
    static float RefreshSeconds(const UObject *Context);
    /** Whether the look-at panel names the channel and route. */
    static bool ShowRouteInLookAt(const UObject *Context);
    /** Whether flushing a fluid endpoint asks for confirmation first. */
    static bool ConfirmFluidFlush(const UObject *Context);
    /** Whether endpoints write their throughput to the log once a second. */
    static bool LogThroughput(const UObject *Context);
    /** Whether this key press should close a window: E, with "Close windows with E" on,
     *  and no text field focused. */
    /** Whether "Close windows with E" is on. */
    static bool CloseWithE(const UObject *Context);
    static bool IsCloseKey(const UObject *Context, const struct FKeyEvent &Key);
    /** The "Show in the Logistics build menu tab" setting, or null before SML has loaded it. */
    static class UConfigPropertyBool *LogisticsTabSetting(const class UGameInstance *Instance);
};
