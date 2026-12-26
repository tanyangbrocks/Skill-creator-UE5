// 面板截圖：不開視窗、不用人操作，把 SSkEdPanel 用 FWidgetRenderer 畫成 1280x720 的 PNG。
// 需要真的 RHI（不能加 -nullrhi），所以用 scripts\snapshot-panel.ps1 啟動（它會先檢查電腦忙不忙）。
// 一般的 `Automation RunTests SkillEditorUI`（含 -nullrhi）遇到沒有 RHI 會直接略過，不算失敗。
// 輸出路徑：命令列 -SnapshotOut=<完整路徑.png>，預設 <專案>/Saved/Screenshots/skill-panel.png。
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AssetCompilingManager.h"
#include "ContentStreaming.h"
#include "Framework/Application/SlateApplication.h"
#include "Slate/WidgetRenderer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "RHI.h"
#include "UI/SSkEdPanel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillEditorUISnapshotPanelTest,
	"SkillEditorUI.Snapshot.Panel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillEditorUISnapshotPanelTest::RunTest(const FString& Parameters)
{
	if (!FApp::CanEverRender() || GUsingNullRHI || !FSlateApplication::IsInitialized())
	{
		AddWarning(TEXT("沒有 RHI／Slate（用了 -nullrhi？），略過截圖。要截圖請用 scripts\\snapshot-panel.ps1"));
		return true;
	}

	FString OutPath;
	if (!FParse::Value(FCommandLine::Get(), TEXT("SnapshotOut="), OutPath) || OutPath.IsEmpty())
	{
		OutPath = FPaths::ProjectSavedDir() / TEXT("Screenshots/skill-panel.png");
	}

	const FVector2D DrawSize(1280.0, 720.0);
	TSharedRef<SSkEdPanel> Panel = SNew(SSkEdPanel);
	Panel->LoadSampleForSnapshot();

	FWidgetRenderer* Renderer = new FWidgetRenderer(true);
	UTextureRenderTarget2D* RT = nullptr;
	// 多畫幾格讓動畫與延後建立的部分（右側摘要、圖示載入）穩定下來。
	// 貼圖在編輯器裡是非同步編譯、串流的，沒等完會畫成灰白棋盤格的佔位圖，所以每一格都先等完。
	for (int32 i = 0; i < 12; ++i)
	{
		FAssetCompilingManager::Get().FinishAllCompilation();
		IStreamingManager::Get().StreamAllResources(5.0f);
		RT = Renderer->DrawWidget(Panel, DrawSize);
		FlushRenderingCommands();
	}
	if (!RT)
	{
		delete Renderer;
		AddError(TEXT("FWidgetRenderer 沒有畫出東西"));
		return false;
	}

	TArray<FColor> Pixels;
	FTextureRenderTargetResource* Res = RT->GameThread_GetRenderTargetResource();
	const bool bRead = Res && Res->ReadPixels(Pixels);
	delete Renderer;
	if (!bRead || Pixels.Num() != 1280 * 720)
	{
		AddError(FString::Printf(TEXT("讀回像素失敗（%d 個）"), Pixels.Num()));
		return false;
	}
	for (FColor& C : Pixels) { C.A = 255; }

	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(1280, 720, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutPath), true);
	if (!FFileHelper::SaveArrayToFile(Png, *OutPath))
	{
		AddError(FString::Printf(TEXT("寫不出 %s"), *OutPath));
		return false;
	}
	AddInfo(FString::Printf(TEXT("SNAPSHOT_OK %s"), *OutPath));
	return true;
}

#endif
