#include "EmotionHooks.h"
#include "UEmotionComponent.h"
#include "GameFramework/Actor.h"

namespace EmotionHooks
{
    void Send(const AActor* Actor, FName EventId, float Scale)
    {
        if (!Actor) return;
        if (UEmotionComponent* C = Actor->FindComponentByClass<UEmotionComponent>()) C->OnEvent(EventId, Scale);
    }
    Emotion::FModifiers Mods(const AActor* Actor)
    {
        if (Actor)
            if (const UEmotionComponent* C = Actor->FindComponentByClass<UEmotionComponent>()) return C->GetModifiers();
        return Emotion::FModifiers();
    }
}
