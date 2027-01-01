#include "SaltScreen.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "SaltCarPawn.h"
#include "SaltCore.h"
#include "SaltEvents.h"
#include "SaltGameInstance.h"
#include "SaltPlayer.h"
#include "SaltSettings.h"
#include "Styling/CoreStyle.h"

namespace
{
const FLinearColor Ink(0.93f, 0.95f, 0.94f, 1.f), Dim(0.93f, 0.95f, 0.94f, 0.62f), Amber(1.f, 0.52f, 0.10f, 1.f), Red(1.f, 0.13f, 0.08f, 1.f), Panel(0.012f, 0.022f, 0.028f, 0.72f);
constexpr float MenuX = 120.f, MenuTop = 300.f, MenuW = 860.f, RowH = 50.f;
}

/** Draws in 1920 x 1080 units whatever the window size. */
struct SSaltScreen::FPen
{
	const FGeometry& G; FSlateWindowElementList& Out; int32 Layer; const FSlateBrush* White; float S; FVector2D Size;
	FPaintGeometry At(const FVector2D& P, const FVector2D& Z) const { return G.ToPaintGeometry(FVector2f(Z * S), FSlateLayoutTransform(FVector2f(P * S))); }
	static FSlateFontInfo Font(int32 Pt, bool bBold) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Pt); }
	void Box(const FVector2D& P, const FVector2D& Z, const FLinearColor& C) { FSlateDrawElement::MakeBox(Out, Layer, At(P, Z), White, ESlateDrawEffect::None, C); }
	void Brush(const FVector2D& P, const FVector2D& Z, const FSlateBrush* B, const FLinearColor& C) { FSlateDrawElement::MakeBox(Out, Layer, At(P, Z), B, ESlateDrawEffect::None, C); }
	/** Align: 0 left, 0.5 centre, 1 right. */
	void Text(const FVector2D& P, const FString& T, int32 Pt, const FLinearColor& C, float Align = 0.f, bool bBold = false)
	{
		const FSlateFontInfo F = Font(FMath::Max(6, FMath::RoundToInt(Pt * S)), bBold);
		const FVector2D W(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(T, F));
		FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2f(W), FSlateLayoutTransform(FVector2f(P * S - FVector2D(W.X * Align, 0)))), T, F, ESlateDrawEffect::None, C);
	}
	void Line(const TArray<FVector2f>& Pts, const FLinearColor& C, float W) { if (Pts.Num() > 1) { FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, W * S); } }
	void Arc(const FVector2D& C, float R, float A0, float A1, const FLinearColor& Col, float W) { TArray<FVector2f> P; const int32 N = FMath::Max(2, FMath::CeilToInt(FMath::Abs(A1 - A0) / 4.f)); for (int32 I = 0; I <= N; ++I) { const float A = FMath::DegreesToRadians(FMath::Lerp(A0, A1, I / static_cast<float>(N))); P.Add(FVector2f((C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R) * S)); } Line(P, Col, W); }
};

void SSaltScreen::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	White = *FCoreStyle::Get().GetBrush("WhiteBrush");
	if (UTexture2D* T = Salt::Load<UTexture2D>(TEXT("/Game/Textures/T_Minimap.T_Minimap"))) { MapTexture = TStrongObjectPtr<UTexture2D>(T); Map.SetResourceObject(T); Map.ImageSize = FVector2f(2048, 2048); Map.DrawAs = ESlateBrushDrawType::Image; }
	SetVisibility(EVisibility::Visible);
}

int32 SSaltScreen::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const ASaltPlayerController* Pc = Owner.Get(); if (!Pc) { return Layer; }
	const FVector2D Local(G.GetLocalSize()); const float S = FMath::Max(Local.Y / 1080.f, 0.1f);
	FPen P{ G, Out, Layer, &White, S, Local / S };
	if (Pc->Screen == ESaltScreen::Driving) { DrawDriving(P); DrawMap(P); DrawEvent(P); }
	if (Pc->Screen == ESaltScreen::Menu) { DrawMenu(P); }
	if (Pc->Screen == ESaltScreen::Photo) { P.Text({ 60, P.Size.Y - 80 }, FString::Printf(TEXT("f/%.1f   Q E aperture   V take photo   P back"), Pc->PhotoFstop), 15, Dim); }
	if (Pc->Screen == ESaltScreen::Replay) { P.Text({ 60, 54 }, TEXT("Replay"), 22, Ink, 0, true); P.Text({ 60, P.Size.Y - 80 }, TEXT("P photo mode   V back to driving"), 15, Dim); P.Box({ 60, P.Size.Y - 44 }, { P.Size.X - 120, 3 }, FLinearColor(1, 1, 1, .2f)); P.Box({ 60, P.Size.Y - 44 }, { (P.Size.X - 120) * Pc->ReplayAt / FMath::Max(1, Pc->ReplayCount()), 3 }, Amber); }
	return P.Layer + 4;
}

void SSaltScreen::DrawDriving(FPen& P) const
{
	const ASaltCarPawn* C = Owner->Car(); if (!C) { return; } const USaltUserSettings* Set = USaltUserSettings::Get(); const dc::CarSpec& Sp = C->GetSpec();
	const FVector2D Ce(P.Size.X - 215, P.Size.Y - 200); const float R = 138, A0 = 140, A1 = 400; const float Red01 = FMath::Clamp(C->Rpm() / static_cast<float>(Sp.RedlineRpm), 0.f, 1.f); const bool bHot = Red01 > 0.94f;
	P.Arc(Ce, R + 4, A0, A1, FLinearColor(0.01f, 0.02f, 0.025f, .55f), 26); P.Arc(Ce, R, A0, A1, FLinearColor(1, 1, 1, .16f), 6); P.Arc(Ce, R, FMath::Lerp(A0, A1, .92f), A1, FLinearColor(Red.R, Red.G, Red.B, .55f), 6); P.Arc(Ce, R, A0, FMath::Lerp(A0, A1, Red01), bHot ? Red : Amber, 9);
	if (!Sp.bElectric) { for (int32 K = 0; K <= static_cast<int32>(Sp.RedlineRpm / 1000); ++K) { const float A = FMath::DegreesToRadians(FMath::Lerp(A0, A1, K * 1000.f / Sp.RedlineRpm)); const FVector2D D(FMath::Cos(A), FMath::Sin(A)); P.Text(Ce + D * (R - 24) - FVector2D(0, 9), FString::FromInt(K), 10, Dim, .5f); } }
	const float V = FMath::Abs(C->SpeedMs()) * (Set && Set->bMph ? 2.23694f : 3.6f);
	P.Text(Ce - FVector2D(0, 58), FString::FromInt(FMath::RoundToInt(V)), 52, Ink, .5f, true); P.Text(Ce + FVector2D(0, 26), Set && Set->bMph ? TEXT("mph") : TEXT("km/h"), 13, Dim, .5f);
	const int32 Gr = C->Gear(); P.Text(Ce + FVector2D(0, 58), Gr < 0 ? TEXT("R") : Gr == 0 ? TEXT("N") : Sp.bElectric ? TEXT("D") : FString::FromInt(Gr), 28, bHot ? Red : Ink, .5f, true);
	if (C->Damage.Body > .05 || C->Damage.Engine > .05) { P.Text(Ce + FVector2D(0, 118), FString::Printf(TEXT("Damage %d%%"), FMath::RoundToInt(FMath::Max(C->Damage.Body, C->Damage.Engine) * 100)), 12, C->Damage.Engine > .4 ? Red : Amber, .5f); }
}

void SSaltScreen::DrawMap(FPen& P) const
{
	const ASaltCarPawn* C = Owner->Car(); if (!C || !MapTexture.IsValid()) { return; }
	const FVector2D Z(300, 300), O(52, P.Size.Y - 352); const double Span = 420.0; const FVector L = C->GetActorLocation() * 0.01;       // metres shown edge to edge
	const auto Uv = [](double X, double Y) { return FVector2D((Y + 1000.0) / 2000.0, (1000.0 - X) / 2000.0); };
	const FVector2D Half(Span / 4000.0, Span / 4000.0); FVector2D Mid = Uv(L.X, L.Y); Mid.X = FMath::Clamp(Mid.X, Half.X, 1 - Half.X); Mid.Y = FMath::Clamp(Mid.Y, Half.Y, 1 - Half.Y);
	P.Box(O - FVector2D(4, 4), Z + FVector2D(8, 8), Panel); Map.SetUVRegion(FBox2f(FVector2f(Mid - Half), FVector2f(Mid + Half))); P.Brush(O, Z, &Map, FLinearColor::White);
	const auto ToMap = [&](double X, double Y) { return O + (Uv(X, Y) - (Mid - Half)) / (Half * 2.0) * Z; }; const auto In = [&](const FVector2D& Q) { return Q.X > O.X && Q.Y > O.Y && Q.X < O.X + Z.X && Q.Y < O.Y + Z.Y; };
	if (const ASaltEvents* E = Owner->Events())
	{
		TArray<FVector2f> Run; const auto Flush = [&] { P.Line(Run, FLinearColor(0.10f, 0.75f, 1.f, .95f), 5); Run.Reset(); };
		for (const dc::Vec3& V : E->Route.P) { const FVector2D Q = ToMap(V.X, V.Y); if (In(Q)) { Run.Add(FVector2f(Q * P.S)); } else { Flush(); } } Flush();
		const auto Dot = [&](const dc::Vec3& V, const FLinearColor& Col, float R) { FVector2D Q = ToMap(V.X, V.Y); Q.X = FMath::Clamp(Q.X, O.X + R, O.X + Z.X - R); Q.Y = FMath::Clamp(Q.Y, O.Y + R, O.Y + Z.Y - R); P.Box(Q - FVector2D(R, R), { R * 2, R * 2 }, Col); };
		if (E->Mode == ESaltMode::Delivery) { Dot(E->Delivery.Goal(), Amber, 7); } else if (E->Mode != ESaltMode::FreeRoam && E->Race.GateCount()) { Dot(E->Race.GatePos(E->Race.Racers[static_cast<size_t>(E->Race.Player)].NextGate), Amber, 7); }
	}
	const FVector2D Me = ToMap(L.X, L.Y); const float Y = FMath::DegreesToRadians(C->GetActorRotation().Yaw); const FVector2D F(FMath::Sin(Y), -FMath::Cos(Y)), Rt(-F.Y, F.X);          // north is up
	P.Line({ FVector2f((Me - F * 7 + Rt * 7) * P.S), FVector2f((Me + F * 12) * P.S), FVector2f((Me - F * 7 - Rt * 7) * P.S), FVector2f((Me - F * 3) * P.S), FVector2f((Me - F * 7 + Rt * 7) * P.S) }, Ink, 3.5f);
}

static FString Clock(double T) { return FString::Printf(TEXT("%d:%05.2f"), static_cast<int32>(T) / 60, FMath::Fmod(FMath::Max(T, 0.0), 60.0)); }

void SSaltScreen::DrawEvent(FPen& P) const
{
	const ASaltEvents* E = Owner->Events(); if (!E) { return; } const float X = P.Size.X - 60;
	if (E->Mode == ESaltMode::Race || E->Mode == ESaltMode::TimeTrial)
	{
		const dc::Racer& R = E->Race.Racers[static_cast<size_t>(E->Race.Player)];
		P.Text({ X, 46 }, Clock(E->Race.Clock), 30, Ink, 1, true);
		if (E->Mode == ESaltMode::Race) { P.Text({ 60, 40 }, FString::Printf(TEXT("%d"), E->Race.Position(E->Race.Player)), 50, Ink, 0, true); P.Text({ 122, 66 }, FString::Printf(TEXT("/ %d"), static_cast<int32>(E->Race.Racers.size())), 20, Dim); if (E->Race.Route.bLoop) { P.Text({ X, 98 }, FString::Printf(TEXT("Lap %d of %d"), FMath::Min(R.Lap + 1, E->Race.Def.Laps), E->Race.Def.Laps), 16, Dim, 1); } if (R.BestLap > 0) { P.Text({ X, 126 }, TEXT("Best ") + Clock(R.BestLap), 16, Dim, 1); } }
		else { P.Text({ X, 98 }, TEXT("Gold ") + Clock(E->Par * 1.12), 16, E->Race.Clock <= E->Par * 1.12 ? Amber : Dim, 1); P.Text({ X, 126 }, TEXT("Silver ") + Clock(E->Par * 1.28), 16, Dim, 1); P.Text({ X, 154 }, TEXT("Bronze ") + Clock(E->Par * 1.5), 16, Dim, 1); }
	}
	if (E->Mode == ESaltMode::Delivery)
	{
		const bool bOn = E->Delivery.State == dc::DeliveryState::Driving || E->Delivery.State == dc::DeliveryState::Unloading; P.Text({ X, 46 }, Clock(E->Delivery.TimeLeft), 30, bOn && E->Delivery.TimeLeft < 15 ? Red : Ink, 1, true);
		P.Text({ X, 98 }, bOn ? FString::Printf(TEXT("Cargo %d%%"), FMath::RoundToInt(E->Delivery.CargoHealth * 100)) : FString(TEXT("Drive to the pick-up and stop")), 16, E->Delivery.CargoHealth < .5 ? Red : Dim, 1); if (E->Delivery.Hold > 0) { P.Text({ P.Size.X / 2, P.Size.Y * .62 }, bOn ? TEXT("Unloading") : TEXT("Loading"), 20, Ink, .5f); }
	}
	else if (E->Mode == ESaltMode::FreeRoam) { if (const USaltGameInstance* Gi = Owner->GetGameInstance<USaltGameInstance>()) { P.Text({ X, 50 }, FText::AsNumber(Gi->Career.Money).ToString() + TEXT(" cr"), 18, Dim, 1); } }
	if (E->BannerTime > 0) { const float A = FMath::Clamp(E->BannerTime * 2.f, 0.f, 1.f); FLinearColor C = Ink; C.A = A; P.Text({ P.Size.X / 2, P.Size.Y * .24 }, E->Banner, 46, C, .5f, true); C.A = A * .75f; P.Text({ P.Size.X / 2, P.Size.Y * .24 + 74 }, E->SubBanner, 20, C, .5f); }
}

void SSaltScreen::DrawMenu(FPen& P) const
{
	const FSaltMenuPage* Pg = Owner->Page(); if (!Pg) { return; }
	P.Box({ 0, 0 }, { MenuX + MenuW + 60, P.Size.Y }, FLinearColor(0.008f, 0.016f, 0.021f, .86f)); P.Box({ MenuX + MenuW + 60, 0 }, { P.Size.X, P.Size.Y }, FLinearColor(0.008f, 0.016f, 0.021f, .35f)); ++P.Layer;
	P.Text({ MenuX, 150 }, Pg->Title, 44, Ink, 0, true); P.Text({ MenuX, 230 }, Pg->Note, 16, Dim);
	for (int32 I = 0; I < Pg->Items.Num(); ++I)
	{
		const FSaltMenuItem& It = Pg->Items[I]; const float Y = MenuTop + I * RowH; const bool bSel = I == Pg->Selected; FLinearColor C = bSel ? FLinearColor(0.02f, 0.03f, 0.035f) : Ink; if (!It.bEnabled) { C = FLinearColor(Ink.R, Ink.G, Ink.B, .34f); }
		if (bSel) { P.Box({ MenuX - 18, Y }, { MenuW + 36, RowH - 6 }, It.bEnabled ? Amber : FLinearColor(1, 1, 1, .12f)); ++P.Layer; }
		P.Text({ MenuX, Y + 9 }, It.Label, 18, C, 0, bSel); P.Text({ MenuX + MenuW, Y + 9 }, It.Value, 18, C, 1);
	}
	P.Text({ MenuX, P.Size.Y - 74 }, TEXT("Enter select   Esc back"), 14, Dim);
}

int32 SSaltScreen::RowAt(const FGeometry& G, const FVector2D& Screen) const
{
	const FSaltMenuPage* Pg = Owner.IsValid() ? Owner->Page() : nullptr; if (!Pg) { return INDEX_NONE; }
	const float S = FMath::Max(static_cast<float>(G.GetLocalSize().Y) / 1080.f, 0.1f); const FVector2D L = FVector2D(G.AbsoluteToLocal(Screen)) / S; if (L.X < MenuX - 18 || L.X > MenuX + MenuW + 18 || L.Y < MenuTop) { return INDEX_NONE; }
	const int32 I = FMath::FloorToInt((L.Y - MenuTop) / RowH); return Pg->Items.IsValidIndex(I) ? I : INDEX_NONE;
}
FReply SSaltScreen::OnMouseMove(const FGeometry& G, const FPointerEvent& E) { const int32 I = RowAt(G, FVector2D(E.GetScreenSpacePosition())); if (I != INDEX_NONE) { Owner->SelectRow(I); return FReply::Handled(); } return FReply::Unhandled(); }
FReply SSaltScreen::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) { const int32 I = RowAt(G, FVector2D(E.GetScreenSpacePosition())); if (I != INDEX_NONE && E.GetEffectingButton() == EKeys::LeftMouseButton) { Owner->SelectRow(I); Owner->MenuAccept(); return FReply::Handled(); } return FReply::Unhandled(); }
