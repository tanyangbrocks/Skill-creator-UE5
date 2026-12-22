#include "AbilityPointCalculator.h"

FAbilityPointConfig& FAbilityPointCalculator::Config()
{
    static FAbilityPointConfig Instance;
    return Instance;
}
