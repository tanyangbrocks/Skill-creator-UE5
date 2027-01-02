#ifndef UE_MODULE_NAME   // 獨立測試程式（有 main，用 g++ 跑），不進 UBT 編譯
// 把 CaptureModel.h 的階級、曲線、道具、小生物表輸出成 JSON（給 scripts/build_capture_tab.py 寫進設定集）。
#include "CaptureModel.h"
#include "CompanionSpace.h"
#include <cstdio>
using namespace Capture;
int main()
{
    std::printf("{\"tiers\":[");
    for (size_t i = 0; i < Tiers().size(); ++i) { const FTier& T = Tiers()[i]; std::printf("%s{\"id\":\"%s\",\"name\":\"%s\",\"limit\":%.2f,\"curve\":\"%s\"}", i ? "," : "", T.Id.c_str(), T.Name.c_str(), double(T.Limit), T.CurveId.c_str()); }
    std::printf("],\"curves\":[");
    for (size_t i = 0; i < Curves().size(); ++i) { const FCurve& C = Curves()[i]; std::printf("%s{\"id\":\"%s\",\"pts\":[", i ? "," : "", C.Id.c_str()); for (size_t k = 0; k < C.Pts.size(); ++k) std::printf("%s[%.2f,%.3f]", k ? "," : "", double(C.Pts[k].first), double(C.Pts[k].second)); std::printf("]}"); }
    std::printf("],\"devices\":[");
    for (size_t i = 0; i < Devices().size(); ++i) { const FDevice& D = Devices()[i]; std::printf("%s{\"id\":\"%s\",\"name\":\"%s\",\"kind\":\"%s\",\"power\":%.2f,\"speed\":%.0f,\"range\":%.0f,\"recover\":%.2f,\"breakRate\":%.2f}", i ? "," : "", D.Id.c_str(), D.Name.c_str(), D.Kind == Device::Rope ? "rope" : "net", double(D.Power), double(D.ThrowSpeedUnits), double(D.RangeUnits), double(D.RecoverOnMiss), double(D.BreakOnUse)); }
    std::printf("],\"statuses\":[");
    for (size_t i = 0; i < StatusTable().size(); ++i) std::printf("%s{\"status\":\"%s\",\"mul\":%.2f}", i ? "," : "", StatusTable()[i].Status.c_str(), double(StatusTable()[i].Mul));
    std::printf("],\"critters\":[");
    for (size_t i = 0; i < Critters().size(); ++i) { const FCritter& C = Critters()[i]; std::printf("%s{\"id\":\"%s\",\"name\":\"%s\",\"move\":\"%s\",\"escape\":%.2f,\"hp\":%d,\"size\":%.2f,\"time\":\"%s\",\"weight\":%.0f,\"use\":\"%s\"}", i ? "," : "", C.Id.c_str(), C.Name.c_str(), C.Move.c_str(), double(C.Escape), C.Hp, double(C.SizeUnits), C.Time.c_str(), double(C.Weight), C.Use.c_str()); }
    std::printf("],\"categories\":[");
    for (size_t i = 0; i < Companion::Categories().size(); ++i) std::printf("%s{\"id\":\"%s\",\"name\":\"%s\"}", i ? "," : "", Companion::Categories()[i].first.c_str(), Companion::Categories()[i].second.c_str());
    std::printf("],\"capacity\":%d}\n", Companion::DefaultCapacity);
    return 0;
}
#endif
