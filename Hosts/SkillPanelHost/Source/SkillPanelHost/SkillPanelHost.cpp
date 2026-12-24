// 宿主專案的主模組：什麼都不做，只讓專案成為合法的 C++ 專案，好讓 UBT 編譯外掛。
#include "Modules/ModuleManager.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, SkillPanelHost, "SkillPanelHost");
