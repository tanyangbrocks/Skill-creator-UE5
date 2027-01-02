#include "LlamaServerProcess.h"
#include "DiagLog.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <errhandlingapi.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
	// 2026-12-27：遊戲崩潰或被強制結束時 Subsystem::Deinitialize 不會跑，llama-server 變成孤兒
	// （一個「已配置」4.1 GB，三個孤兒吃掉約 12 GB 提交額度，造成載入時單幀卡 8～11 秒）。
	// 解法：把子行程放進「關閉時結束全部」的 Job Object。遊戲行程不管怎麼結束，作業系統都會關閉
	// 這個 Job 的控制代碼並一併結束裡面的伺服器，不依賴任何遊戲程式碼有沒有跑到。
	void BindToKillOnCloseJob(const FProcHandle& Proc)
	{
		static void* JobHandle = nullptr;   // 整個遊戲行程共用一個，生命週期到行程結束（不主動關閉）
		if (!JobHandle)
		{
			JobHandle = ::CreateJobObjectW(nullptr, nullptr);
			if (!JobHandle)
			{
				SC_DIAG(LlamaServerProcess, Warn, TEXT("NPCBrain: CreateJobObject 失敗 (GetLastError=%lu)，崩潰時 llama-server 可能殘留"), ::GetLastError());
				return;
			}
			JOBOBJECT_EXTENDED_LIMIT_INFORMATION Info = {};
			Info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
			if (!::SetInformationJobObject(JobHandle, JobObjectExtendedLimitInformation, &Info, sizeof(Info)))
			{
				SC_DIAG(LlamaServerProcess, Warn, TEXT("NPCBrain: SetInformationJobObject 失敗 (GetLastError=%lu)"), ::GetLastError());
				::CloseHandle(JobHandle);
				JobHandle = nullptr;
				SC_EXIT(NpcExit, "檔案", "SetInformationJobObject_JobHandle_JobObjectExtendedLimit");
				return;
			}
		}
		if (::AssignProcessToJobObject(JobHandle, Proc.Get()))
		{
				SC_DIAG(LlamaServerProcess, Info, TEXT("NPCBrain: llama-server 已綁定 Job Object（遊戲行程結束時自動一併結束）"));
		}
		else
		{
				SC_DIAG(LlamaServerProcess, Warn, TEXT("NPCBrain: AssignProcessToJobObject 失敗 (GetLastError=%lu)，崩潰時 llama-server 可能殘留"), ::GetLastError());
		}
	}
#include "Windows/HideWindowsPlatformTypes.h"
#endif

	// 啟動前清掉孤兒：同一支 llama-server.exe（路徑相同）、而且父行程已經不在的，視為先前崩潰留下的，結束它。
	// 父行程還活著的（例如另一個正在玩的遊戲視窗）不動。
	void KillOrphanedLlamaServers(const FString& ServerExePath)
	{
		const FString Want = FPaths::ConvertRelativePathToFull(ServerExePath).Replace(TEXT("\\"), TEXT("/"));
		int32 Killed = 0;
		FPlatformProcess::FProcEnumerator Enumerator;
		while (Enumerator.MoveNext())
		{
			const FPlatformProcess::FProcEnumInfo Info = Enumerator.GetCurrent();
			if (!Info.GetName().Equals(TEXT("llama-server.exe"), ESearchCase::IgnoreCase)) { SC_EXIT(NpcExit, "檔案", "Info_GetName_Equals_TEXT_llama_server_exe_ESearchCase_Ig"); continue; }
			const FString Path = Info.GetFullPath().Replace(TEXT("\\"), TEXT("/"));
			if (!Path.Equals(Want, ESearchCase::IgnoreCase)) { SC_EXIT(NpcExit, "檔案", "Path_Equals_Want_ESearchCase_IgnoreCase"); continue; }
			if (FPlatformProcess::IsApplicationRunning(Info.GetParentPID())) { SC_EXIT(NpcExit, "檔案", "FPlatformProcess_IsApplicationRunning_Info_GetParentPID"); continue; }
			FProcHandle H = FPlatformProcess::OpenProcess(Info.GetPID());
			if (!H.IsValid()) { SC_EXIT(NpcExit, "檔案", "H_IsValid"); continue; }
			FPlatformProcess::TerminateProc(H, /*bKillTree=*/ true);
			FPlatformProcess::CloseProc(H);
			++Killed;
			SC_DIAG(LlamaServerProcess, Warn, TEXT("NPCBrain: 結束孤兒 llama-server PID=%u（父行程 %u 已不存在）"), Info.GetPID(), Info.GetParentPID());
		}
		SC_DIAG(LlamaServerProcess, Info, TEXT("NPCBrain: 啟動前清孤兒完成，結束 %d 個"), Killed);
	}
}

bool FLlamaServerProcess::Launch(const FString& ServerExePath, const FString& ModelPath,
                                  int32 Port, int32 ContextSize, int32 NumThreads)
{
	if (!IFileManager::Get().FileExists(*ServerExePath))
	{
		SC_DIAG(LlamaServerProcess, Error, TEXT("NPCBrain: llama-server.exe not found: %s"), *ServerExePath);
		return false;
	}
	if (!IFileManager::Get().FileExists(*ModelPath))
	{
		SC_DIAG(LlamaServerProcess, Error, TEXT("NPCBrain: model file not found: %s"), *ModelPath);
		return false;
	}

	CachedPort = Port;
	KillOrphanedLlamaServers(ServerExePath);

	// --no-mmap avoids mmap issues on Windows; --host 127.0.0.1 for security
	const FString Args = FString::Printf(
		TEXT("--model \"%s\" --port %d --ctx-size %d --threads %d --host 127.0.0.1 --no-mmap"),
		*ModelPath, Port, ContextSize, NumThreads);

	FPlatformProcess::CreatePipe(ReadPipe, WritePipe);

	// 子程式啟動前先壓住 Windows 的「映像錯誤」對話框：
	// CreateProcess 預設繼承父程式的 ErrorMode；設 SEM_FAILCRITICALERRORS 讓
	// DLL 載入失敗只回傳錯誤碼而不彈出阻塞視窗（不影響遊戲本體）。
#if PLATFORM_WINDOWS
	const UINT OldErrorMode = ::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
#endif

	ProcessHandle = FPlatformProcess::CreateProc(
		*ServerExePath,
		*Args,
		/*bLaunchDetached=*/ false,
		/*bLaunchHidden=*/   true,
		/*bLaunchReallyHidden=*/ true,
		nullptr,
		0,
		*FPaths::GetPath(ServerExePath),
		WritePipe,
		ReadPipe
	);

#if PLATFORM_WINDOWS
	::SetErrorMode(OldErrorMode);
#endif

	if (!ProcessHandle.IsValid())
	{
		SC_DIAG(LlamaServerProcess, Error, TEXT("NPCBrain: Failed to spawn llama-server.exe"));
		FPlatformProcess::ClosePipe(ReadPipe, WritePipe);
		ReadPipe = WritePipe = nullptr;
		SC_EXIT(NpcExit, "FLlamaServerProcess::Launch", "ProcessHandle_IsValid");
		return false;
	}

#if PLATFORM_WINDOWS
	BindToKillOnCloseJob(ProcessHandle);
#endif
	SC_DIAG(LlamaServerProcess, Info, TEXT("NPCBrain: llama-server launched (port %d)"), Port);
	return true;
}

void FLlamaServerProcess::Shutdown()
{
	if (ProcessHandle.IsValid())
	{
		FPlatformProcess::TerminateProc(ProcessHandle, /*bKillTree=*/ true);
		FPlatformProcess::CloseProc(ProcessHandle);
		ProcessHandle.Reset();
		SC_DIAG(LlamaServerProcess, Info, TEXT("NPCBrain: llama-server stopped"));
	}
	if (ReadPipe || WritePipe)
	{
		FPlatformProcess::ClosePipe(ReadPipe, WritePipe);
		ReadPipe = WritePipe = nullptr;
	}
}

bool FLlamaServerProcess::IsRunning() const
{
	FProcHandle Handle = ProcessHandle;
	return Handle.IsValid() && FPlatformProcess::IsProcRunning(Handle);
}
