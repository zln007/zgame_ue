#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ZLandscapeUI.generated.h"

class AZBattleHUD;
UCLASS()
class UZLandscapeUI : public UUserWidget
{
    GENERATED_BODY()
  public:
    UPROPERTY(Transient) TObjectPtr<AZBattleHUD> HUD;
    bool IsMouseGesture() const { return MouseButton.IsValid(); }
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
                              FSlateWindowElementList& List, int32 Layer, const FWidgetStyle& Style,
                              bool Enabled) const override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply NativeOnMouseMove(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply NativeOnMouseWheel(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply NativeOnTouchGesture(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& Event) override;
    virtual FReply NativeOnTouchStarted(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply NativeOnTouchMoved(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply NativeOnTouchEnded(const FGeometry& Geo, const FPointerEvent& Event) override;

  private:
    FKey MouseButton;
    TMap<uint32, FVector2D> TouchPixels;
    FVector2D PointerPixel(const FGeometry& Geo, const FPointerEvent& Event) const;
    void SendPointer(FVector2D Pixel, bool Pressed);
};
