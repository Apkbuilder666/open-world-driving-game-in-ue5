#pragma once
#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SLeafWidget.h"

class ASaltPlayerController;
class UTexture2D;

/** Everything drawn over the game: speedometer, minimap, event read-outs and menus. Laid out on a 1080-line grid. */
class SSaltScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSaltScreen) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ASaltPlayerController>, Owner)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920, 1080); }
	virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override;

private:
	struct FPen;
	void DrawDriving(FPen& P) const;
	void DrawMap(FPen& P) const;
	void DrawEvent(FPen& P) const;
	void DrawMenu(FPen& P) const;
	int32 RowAt(const FGeometry& G, const FVector2D& Screen) const;
	TWeakObjectPtr<ASaltPlayerController> Owner;
	TStrongObjectPtr<UTexture2D> MapTexture;
	FSlateBrush White;
	mutable FSlateBrush Map;
};
