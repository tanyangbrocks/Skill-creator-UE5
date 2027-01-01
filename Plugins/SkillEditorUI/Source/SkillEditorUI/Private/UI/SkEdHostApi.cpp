#include "SkEdHostApi.h"

FSkEdOptions& FSkEdHost::Options()
{
	static FSkEdOptions Instance;
	return Instance;
}

FSkEdSaveSkill& FSkEdHost::OnSave()
{
	static FSkEdSaveSkill Instance;
	return Instance;
}

FSkEdBeforeClose& FSkEdHost::OnBeforeClose()
{
	static FSkEdBeforeClose Instance;
	return Instance;
}

FSimpleMulticastDelegate& FSkEdHost::OnClosed()
{
	static FSimpleMulticastDelegate Instance;
	return Instance;
}

FSkEdHost::FPendingLoad& FSkEdHost::Pending()
{
	static FPendingLoad Instance;
	return Instance;
}
