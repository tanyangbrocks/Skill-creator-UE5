#pragma once
// 凍結／卡頓診斷（見 StallWatchdog.cpp）。模組啟動時呼叫 StartStallWatchdog()，關閉時 StopStallWatchdog()。
void StartStallWatchdog();
void StopStallWatchdog();
