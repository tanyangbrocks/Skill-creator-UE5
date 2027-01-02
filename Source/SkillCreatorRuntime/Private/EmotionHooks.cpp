#include "EmotionHooks.h"
#include "DiagLog.h"
#include "UEmotionComponent.h"
#include "GameFramework/Actor.h"

namespace EmotionHooks
{
    void Send(const AActor* Actor, FName EventId, float Scale)
    {
        if (!Actor) { SC_EXIT(RuntimeExit, "檔案", "Actor"); return; }
        if (UEmotionComponent* C = Actor->FindComponentByClass<UEmotionComponent>()) C->OnEvent(EventId, Scale);
    }
    Emotion::FModifiers Mods(const AActor* Actor)
    {
        if (Actor)
            if (const UEmotionComponent* C = Actor->FindComponentByClass<UEmotionComponent>()) { SC_EXIT(RuntimeExit, "檔案", "const_UEmotionComponent_C_Actor_FindComponentByClass_UEm"); return C->GetModifiers(); }
        return Emotion::FModifiers();
    }
}
