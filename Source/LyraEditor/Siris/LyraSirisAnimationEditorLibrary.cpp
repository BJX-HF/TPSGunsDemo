#include "Siris/LyraSirisAnimationEditorLibrary.h"

#include "AssetCompilingManager.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimNotifies/AnimNotify.h"

void ULyraSirisAnimationEditorLibrary::FinishAssetCompilation()
{
	FAssetCompilingManager::Get().FinishAllCompilation();
}

bool ULyraSirisAnimationEditorLibrary::RestoreNotifyNamesFromSource(UAnimSequenceBase* Target, const UAnimSequenceBase* Source)
{
	if (!Target || !Source || Target == Source || !Target->GetPathName().StartsWith(TEXT("/Game/Characters/Siris_Youyou/Animations/SnowbreakPrepared/"))) { return false; }
	TMap<UClass*, FName> Names;
	for (const FAnimNotifyEvent& Event : Source->Notifies)
	{
		if (Event.Notify && !Event.NotifyName.IsNone())
		{
			if (const FName* Existing = Names.Find(Event.Notify->GetClass()); Existing && *Existing != Event.NotifyName) { return false; }
			Names.Add(Event.Notify->GetClass(), Event.NotifyName);
		}
	}
	for (const FAnimNotifyEvent& Event : Target->Notifies)
	{
		if (!Event.Notify || Event.Notify->GetOuter() != Target || !Names.Contains(Event.Notify->GetClass())) { return false; }
	}
	Target->Modify();
	for (FAnimNotifyEvent& Event : Target->Notifies) { Event.NotifyName = Names.FindChecked(Event.Notify->GetClass()); }
	Target->MarkPackageDirty();
	return true;
}
