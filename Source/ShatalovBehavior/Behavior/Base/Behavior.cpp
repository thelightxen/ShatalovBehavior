// (c) XenFFly

#include "Behavior.h"

#include "BehAnim.h"
#include "BehMove.h"
#include "GameplayTasksComponent.h"
#include "Kismet/KismetMathLibrary.h"

DEFINE_LOG_CATEGORY(LogBehavior);

UBehavior::UBehavior(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer), TaskQueue(nullptr), bIsInterrupted(false), bIsLocked(false), bOneInstance(false), bSelectingTask(false)
{
	bTickingTask = true;
}

void UBehavior::Activate()
{
	Super::Activate();
	
	if (GetBehaviorOwner() && bOneInstance)
		GetBehaviorOwner()->Instances.Add(GetClass());

	BehStart();

	Behaviors.StableSort([](const FBehaviorData& Lhs, const FBehaviorData& Rhs) {
		return Lhs.RandomWeight < Rhs.RandomWeight;
		});
}

void UBehavior::TickTask(float DeltaTime)
{
	Super::TickTask(DeltaTime);
	BehTick(DeltaTime);

	if (!IsLocked() && m_bNeedToFinish)
	{
		EndTask();
		m_bNeedToFinish = false;
		return;
	}
	
	if (!IsLocked() && DelayedTasks.Num() > 0)
	{
		for (int i = 0; i < DelayedTasks.Num() ; i++)
		{
			FDelayedBehavior& DelayedBehavior = DelayedTasks[i];
			DelayedBehavior.Time = FMath::Clamp(DelayedBehavior.Time - DeltaTime, 0.f, DelayedBehavior.Time);
			
			if (DelayedBehavior.Time <= 0 && !GetChildBehavior() && !IsValid(TaskQueue))
			{
				if (DelayedBehavior.Behavior && DelayedBehavior.Behavior->GetState() == EGameplayTaskState::Uninitialized)
				{
					DelayedBehavior.Behavior->InitTask(*this, DelayedBehavior.Behavior->Priority);
					DelayedBehavior.Behavior->ReadyForActivation();
					DelayedTasks.RemoveAt(i);
				}
			}
		}
	}

	// Wait for behavior Queue
	if (!IsLocked() && IsValid(TaskQueue))
	{
		if (TaskQueue->Type == BT_Base)
		{
			UBehavior* BehaviorBase = GetBehaviorOwner()->GetChildBehavior();
			if (IsValid(BehaviorBase) && !BehaviorBase->IsFinished())
				BehaviorBase->FinishBehavior(BR_Skipped, "OverrideTask");
		}
		else if (GetChildBehavior() && TaskQueue->Priority > GetChildBehavior()->Priority)
			return;

		if (TaskQueue->GetState() == EGameplayTaskState::Uninitialized)
		{
			TaskQueue->InitTask(TaskQueue->Type == BT_Base ? *GetBehaviorOwner() : *this, TaskQueue->Priority);
			TaskQueue->ReadyForActivation();
			TaskQueue = nullptr;
		}
	}

	if (Type == BT_Base)
	{
		// Reduce cooldown
		for (int i = 0; i < Behaviors.Num(); i++)
			Behaviors[i].CurrentCooldown = FMath::Clamp(Behaviors[i].CurrentCooldown - DeltaTime, 0.f, Behaviors[i].Cooldown);

		SelectBehavior();
	}
}

/*void UBehavior::NotifyAnim_Implementation(const UNativeAnimNotify* AnimNotify, class UAnimSequenceBase* Animation)
{
	if (GetUsedActor())
		Cast<AFlatActor>(GetUsedActor())->Notify(AnimNotify, Animation);
}*/

UBehavior* UBehavior::RunBehavior(TSubclassOf<UBehavior> Behavior, bool bReady)
{
	if (!IsValid(Behavior))
	{
		UE_LOG(LogBehavior, Error, TEXT("Behavior is invalid: %s)."), *GetFullName());
		return nullptr;
	}
	
	if (GetBehaviorOwner() && GetBehaviorOwner()->Instances.Contains(Behavior))
		return nullptr;

	UBehavior* BehNew = NewObject<UBehavior>(this, Behavior);
	
	switch (BehNew->Type)
	{
	case BT_Parallel:
		BehNew->InitTask(*GetGameplayTasksComponent(), BehNew->Priority);
		if (bReady)
			BehNew->ReadyForActivation();
		break;
	case BT_Default:
		if (!IsValid(GetChildBehavior()) || BehNew->Priority <= GetChildBehavior()->Priority && !GetChildBehavior()->IsLocked())
		{
			if (IsValid(GetChildBehavior()) && !GetChildBehavior()->IsFinished())
				GetChildBehavior()->FinishBehavior(BR_Skipped, "OverrideTask");

			BehNew->InitTask(*this, BehNew->Priority);
				
			if (bReady)
				BehNew->ReadyForActivation();
		}
		else
		{
			if (TaskQueue) TaskQueue->MarkPendingKill();
			TaskQueue = BehNew;
		}
		break;
	case BT_Base:
		if (!GetBehaviorOwner())
			break;

		if (!IsLocked())
		{
			BehNew->InitTask(*GetBehaviorOwner(), BehNew->Priority);
			if (bReady)
				BehNew->ReadyForActivation();
		}
		else
		{
			if (TaskQueue) TaskQueue->MarkPendingKill();
			TaskQueue = BehNew;
		}
		break;
	}

	return BehNew;
}

UBehavior* UBehavior::RunDelayedBehavior(TSubclassOf<UBehavior> Behavior, float Time)
{
	if (!IsValid(Behavior))
	{
		UE_LOG(LogBehavior, Error, TEXT("Behavior is invalid: %s)."), *GetFullName());
		return nullptr;
	}

	UBehavior* BehNew = NewObject<UBehavior>(this, Behavior);
	DelayedTasks.Add(FDelayedBehavior{BehNew, Time});
	return BehNew;
}

void UBehavior::FinishBehavior(TEnumAsByte<EBehaviorResult> Result, const FString& FailedCode)
{
	if (IsBehaviorValid())
	{
		if (bIsFinishing)
			return;

		bIsFinishing = true;

		// We finish child tasks ourselves, because we need to use FinishBehavior() instead EndTask() 
		UBehavior* Child = GetChildBehavior();
		if (IsValid(Child) && Child->IsBehaviorValid())
		{
			Child->FinishBehavior(BR_Skipped, "BehAbort");
		}

		FinishResult = Result;
		FinishFailedCode = FailedCode;

		if (IsLocked())
		{
			m_bNeedToFinish = true;
			return;
		}
		else EndTask();
	}
	else UE_LOG(LogBehavior, Warning, TEXT("The task is already finished or invalid: %s)."), *GetFullName());
}

void UBehavior::OnDestroy(bool bInOwnerFinished)
{
	OnBehaviorFinished(FinishResult, FinishFailedCode);
	
	if (bOneInstance && GetBehaviorOwner() && GetBehaviorOwner()->Instances.Contains(GetClass()))
		GetBehaviorOwner()->Instances.Remove(GetClass());

	UBehavior* Parent = GetParentBehavior();
	if (IsValid(Parent))
	{
		Parent->OnChildBehaviorFinished(GetClass(), FinishResult, *FinishFailedCode);
		OnFinishBehavior.Broadcast(FinishResult, FinishFailedCode);

		if (Parent->Type == BT_Base && Parent->GetChildBehavior() == this && bOwnedByBase)
		{
			if (Parent->RepeatCount < Parent->MaxRandomRepeat)
			{
				Parent->RepeatCount++;
				UBehavior* NewBeh = Parent->RunBehavior(
					Parent->Behaviors[Parent->SelectedIndex].Behavior, true);
			}
			else
			{
				// Cooldown after end repeat
				Parent->Behaviors[Parent->SelectedIndex].CurrentCooldown =
					Parent->Behaviors[Parent->SelectedIndex].Cooldown;
			}
		}
	}

	if (IsBehaviorValid())
		Super::OnDestroy(bInOwnerFinished);
}

void UBehavior::SetInterrupted()
{
	bIsInterrupted = true;
	OnInterrupt();
}

void UBehavior::SetIsLocked(bool IsLocked)
{
	bIsLocked = IsLocked;

	if (IsValid(GetParentBehavior()))
		GetParentBehavior()->SetIsLocked(IsLocked);
}

TArray<FString> UBehavior::GetDebugHierarchi()
{
	if (IsPendingKill())
		return {};

	TArray<FString> Result;
	if (GetParentBehavior())
		Result.Add(GetFName().GetPlainNameString());

	if (Cast<UBehavior>(GetChildTask()))
		Result.Append(Cast<UBehavior>(GetChildTask())->GetDebugHierarchi());
	
	if (!GetChildBehavior())
		for (UBehavior* Parallel : GetParallelBehaviors())
			Result.Add(Parallel->GetFName().GetPlainNameString());

	return Result;
}

UBehavior* UBehavior::GetParentBehavior()
{
	if (IsValid(TaskOwner.GetObject()) && TaskOwner.GetObject()->IsA(UBehavior::StaticClass()))
		return Cast<UBehavior>(TaskOwner.GetObject());
	else return nullptr;
}

UBehavior* UBehavior::GetChildBehavior()
{
	return Cast<UBehavior>(GetChildTask());
}

UBehavior* UBehavior::GetBehaviorOwner()
{
	if (IsValid(GetParentBehavior()))
		return GetParentBehavior()->GetBehaviorOwner();
	 if (BehaviorIsOwnedByTasksComponent())
		return this;
	return nullptr;
}

UBehavior* UBehavior::GetBehaviorBase()
{
	if (IsValid(GetParentBehavior()))
		return GetParentBehavior()->GetBehaviorBase();
	
	if (BehaviorIsOwnedByTasksComponent())
		if (GetChildBehavior() && GetChildBehavior()->Type == BT_Base)
			return GetChildBehavior();
	
	return nullptr;
}

UBehavior* UBehavior::GetLastBehavior()
{
	if (IsValid(GetChildBehavior()))
		return GetChildBehavior()->GetLastBehavior();
	else return this;
}

void UBehavior::Ready()
{
	if (IsLocked())
		return;

	if (GetState() == EGameplayTaskState::AwaitingActivation)
		ReadyForActivation();
	else UE_LOG(LogBehavior, Error, TEXT("Cannot set state: Ready (for %s)."), *GetFullName());
}

TArray<UBehavior*> UBehavior::GetParallelBehaviors()
{
	TArray<UBehavior*> Result;
	if (GetGameplayTasksComponent())
		for (auto Task = GetGameplayTasksComponent()->GetKnownTaskIterator(); Task; ++Task)
		{
			UBehavior* BehCast = Cast<UBehavior>(*Task);
			if (IsValid(BehCast) && BehCast->Type == BT_Parallel)
				Result.Add(BehCast);
		}
	return Result;
}

class AAIController* UBehavior::GetAIController()
{
	APawn* PawnOwner = Cast<APawn>(GetOwnerActor());
	if (IsValid(PawnOwner))
	{
		return Cast<AAIController>(PawnOwner->GetController());
	}
	else return nullptr;
}

void UBehavior::SelectBehavior()
{
	if (IsBehaviorValid() && Behaviors.Num() > 0 && !bSelectingTask && !IsValid(GetChildBehavior()))
	{
		SelectedIndex = 0;
		bSelectingTask = true;
		float TotalWeight = 0.f;
		TArray<bool> FailedBehaviors; 

		// Sum weight
		for (const FBehaviorData& BehData : Behaviors)
			if (CanExecuteBehavior(BehData))
				{
				TotalWeight += BehData.RandomWeight;
					FailedBehaviors.Add(false);
				}
			else FailedBehaviors.Add(true);

		if (TotalWeight <= 0.f && !FailedBehaviors.Contains(true))
		{
			UE_LOG(LogBehavior, Error, TEXT("All tasks have zero weight: %s"), *GetFullName());
			GetParentBehavior()->FinishBehavior(BR_Failed, "BehBase_Failed_Weight=ZERO");
			return;
		}

		float RandomPoint = FMath::FRandRange(0.f, TotalWeight);

		float AccumulatedWeight = 0.f;
		for (int i = 0; i < Behaviors.Num(); i++)
		{
			if (!CanExecuteBehavior(Behaviors[i]))
				continue;

			AccumulatedWeight += Behaviors[i].RandomWeight;
			if (RandomPoint <= AccumulatedWeight)
			{
				SelectedIndex = i;
				MaxRandomRepeat = UKismetMathLibrary::RandomIntegerInRange(0, Behaviors[i].MaxRandRepeat);
				RepeatCount = 0;
				UBehavior* BehRandom = RunBehavior(Behaviors[i].Behavior, false);
				BehRandom->bOwnedByBase = true;
				BehRandom->Ready();
				Behaviors[i].CurrentPerStage++;
				bSelectingTask = false;
				return;
			}
		}
		bSelectingTask = false;
	}
	else if (Behaviors.Num() == 0)
		UE_LOG(LogBehavior, Error, TEXT("Behavior Type is BT_Base, but Behaviors array is empty: %s"), *GetFullName());
}

bool UBehavior::CanExecuteBehavior(const FBehaviorData& Behavior)
{
	return (Behavior.CurrentCooldown == 0.0f && (Behavior.MaxPerStage != Behavior.CurrentPerStage ||
		Behavior.MaxPerStage == 0));
}

// Custom
void UBehavior::RunBehMove(FVector TargetLocation, float AcceptanceRadius)
{
	UBehMove* BehMove = Cast<UBehMove>(RunBehavior(UBehMove::StaticClass(), false));
	BehMove->TargetLocation = TargetLocation;
	BehMove->AcceptanceRadius = AcceptanceRadius;
	BehMove->Ready();
}

UBehAnim* UBehavior::RunBehAnim(UAnimSequenceBase* Animation, bool bLooping, bool bResetPose)
{
	UBehAnim* BehAnim = Cast<UBehAnim>(RunBehavior(UBehAnim::StaticClass(), false));
	if (!BehAnim)
		return nullptr;
	BehAnim->Animation = Animation;
	BehAnim->bLooping = bLooping;
	BehAnim->bResetPose = bResetPose;
	BehAnim->Ready();
	return BehAnim;
}

// ~Custom
