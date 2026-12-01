// (c) XenFFly

#pragma once

#include "CoreMinimal.h"
#include "GameplayTask.h"
#include "AIController.h"
#include "Behavior.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogBehavior, Log, All);

UENUM(BlueprintType)
enum EBehaviorType
{
	BT_Default UMETA(DisplayName = "Default", ToolTip = "Default task"),
	BT_Parallel UMETA(DisplayName = "Parallel", ToolTip = "Parallel task, runs separately from the main thread."),
	BT_Base UMETA(DisplayName = "Base", ToolTip = "A task that contains an array of Default tasks, can call them in random order.")
};

UENUM(BlueprintType)
enum EBehaviorResult
{
	BR_Success UMETA(DisplayName = "Success", ToolTip = "Task executed successfully."),
	BR_Failed UMETA(DisplayName = "Failed", ToolTip = "Failed while executing task."),
	BR_Skipped UMETA(DisplayName = "Skipped", ToolTip = "Task was skipped.")
};

USTRUCT(BlueprintType)
struct FDelayedBehavior
{
	GENERATED_BODY()
	
public:
	UPROPERTY()
	UBehavior* Behavior;
	
	UPROPERTY()
	float Time;
	
	FDelayedBehavior() {};

	FDelayedBehavior(UBehavior* InBehavior, float InTime)
	{
		Behavior = InBehavior;
		Time = InTime;
	}
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFinish, EBehaviorResult, Result, FString, FailedCode);

USTRUCT(BlueprintType)
struct FBehaviorData
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TSubclassOf<UBehavior> Behavior;

	/*
	Do Behavior N times per stage (reset after RefreshLevel).
	MaxPerStage = 0 - unlimited times.
	*/
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 MaxPerStage = 0;

	// Random Weight for this Behavior
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float RandomWeight = .5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Cooldown = 0.f;

	// Random repeat Behavior <= N times.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 MaxRandRepeat = 0;

	UPROPERTY(BlueprintReadOnly)
	int32 CurrentPerStage = 0;
	
	UPROPERTY(BlueprintReadOnly)
	float CurrentCooldown = 0.f;

	FBehaviorData() {};

	FBehaviorData(TSubclassOf<UBehavior> InBehavior, int32 InMaxPerStage, float InRandomWeight, float InCooldown, int32 InMaxRandRepeat)
	{
		Behavior = InBehavior;
		MaxPerStage = InMaxPerStage;
		RandomWeight = InRandomWeight;
		Cooldown = InCooldown;
		MaxRandRepeat = InMaxRandRepeat;
	}
};

UCLASS(Blueprintable, HideFunctions = (EndTask))
class SHATALOVBEHAVIOR_API UBehavior : public UGameplayTask
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TEnumAsByte<EBehaviorType> Type = BT_Default;

	/**
	 * If the priority is lower (or equal) than the new task, the old task is completed and the new one is started.
	 * If the priority is higher, the new task is added to the queue and waits for the previous task to finish.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	uint8 Priority = 127;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bOneInstance;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Base, meta = (EditCondition = "Type==EBehaviorType::BT_Base"))
	TArray<FBehaviorData> Behaviors;
	
	UPROPERTY()
	TArray<TSubclassOf<UBehavior>> Instances;
	
	UPROPERTY()
	UBehavior* TaskQueue;
	
	UPROPERTY()
	TArray<FDelayedBehavior> DelayedTasks;

	UPROPERTY()
	bool bIsInterrupted;
	
	UPROPERTY()
	bool bIsLocked;

	UPROPERTY(BlueprintReadOnly)
	bool bIsFinishing;

	UPROPERTY()
	AActor* UsedActor;
	
	UPROPERTY(BlueprintAssignable)
	FOnFinish OnFinishBehavior;

public:
	UBehavior(const FObjectInitializer& ObjectInitializer);
	virtual void TickTask(float DeltaTime) override;
	virtual void Activate() override;
	virtual void OnDestroy(bool bInOwnerFinished) override;

public: // Blueprints
	// Called when the task starts
	UFUNCTION(BlueprintImplementableEvent, DisplayName = "BehStart", Category = Behavior)
	void BehStart();

	// Tick function for this task
	UFUNCTION(BlueprintImplementableEvent, DisplayName = "BehTick", Category = Behavior)
	void BehTick(float DeltaTime);

	// For current Behavior
	UFUNCTION(BlueprintNativeEvent, Category = Behavior)
	void OnBehaviorFinished(EBehaviorResult Result, const FString& FailedCode);
	virtual void OnBehaviorFinished_Implementation(EBehaviorResult Result, const FString& FailedCode) {};

	// Check any completed BehMove
	UFUNCTION(BlueprintNativeEvent, Category = Behavior)
	void OnMoveCompleted(EPathFollowingResult::Type Result);
	virtual void OnMoveCompleted_Implementation(EPathFollowingResult::Type Result) {};

	// Child Behavior has finished.
	UFUNCTION(BlueprintNativeEvent, Category = Behavior)
	void OnChildBehaviorFinished(TSubclassOf<UBehavior> Behavior, EBehaviorResult Result, const FString& FailedCode);
	virtual void OnChildBehaviorFinished_Implementation(TSubclassOf<UBehavior> Behavior, EBehaviorResult Result, const FString& FailedCode) {};
	
	// Task is interrupted externally
	UFUNCTION(BlueprintNativeEvent, Category = Behavior)
	void OnInterrupt();
	virtual void OnInterrupt_Implementation() {};

	/* UFUNCTION(BlueprintNativeEvent, Category = Behavior)
	void NotifyAnim(const UNativeAnimNotify* AnimNotify, class UAnimSequenceBase* Animation);
	virtual void NotifyAnim_Implementation(const UNativeAnimNotify* AnimNotify, class UAnimSequenceBase* Animation);*/

public:
	UFUNCTION(BlueprintCallable, Category = Behavior)
	UBehavior* RunBehavior(TSubclassOf<UBehavior> Behavior, bool bReady = true);
	
	UFUNCTION(BlueprintCallable, Category = Behavior)
	UBehavior* RunDelayedBehavior(TSubclassOf<UBehavior> Behavior, float Time);

	UFUNCTION(BlueprintCallable, Category = Behavior)
	void FinishBehavior(TEnumAsByte<EBehaviorResult> Result, const FString& FailedCode = "");

	// Calls Interrupt event for fast finishing tasks
	UFUNCTION(BlueprintCallable, Category = Behavior)
	void SetInterrupted();
	
	UFUNCTION(BlueprintPure, Category = Behavior)
	bool IsInterrupted() const { return bIsInterrupted; };
	
	// Prevent finising tasks and all childs.
	UFUNCTION(BlueprintCallable, Category = Behavior)
	void SetIsLocked(bool IsLocked);
	
	UFUNCTION(BlueprintPure, Category = Behavior)
	bool IsLocked() const { return bIsLocked; };
	
	UFUNCTION(BlueprintCallable, Category = Behavior)
	TArray<FString> GetDebugHierarchi();

	// Get reference to parent Behavior
	UFUNCTION(BlueprintPure, Category = Behavior)
	UBehavior* GetParentBehavior();

	// Get reference to child Behavior
	UFUNCTION(BlueprintPure, Category = Behavior)
	UBehavior* GetChildBehavior();

	/* Returns the first/owner Behavior. 
	 * For example, if state is "UBehavior (Core) -> BehMain -> BehAction -> BehAnim", the function will return a reference to UBehavior.
	 */
	UFUNCTION(BlueprintPure, Category = Behavior)
	UBehavior* GetBehaviorOwner();
	
	/* Returns the Base Behavior after Owner. 
	 * For example, if state is "UBehavior (Core) -> BehMain -> BehAction -> BehAnim", the function will return a reference to BehMain. 
	 * Or returns nullptr if no Behavior Base.
	 */
	UFUNCTION(BlueprintPure, Category = Behavior)
	UBehavior* GetBehaviorBase();

	/* Returns the last Behavior.
	 * For example, if state is "UBehavior (Core) -> BehMain -> BehAction -> BehAnim", the function will return a reference to BehAnim.
	 */
	UFUNCTION(BlueprintCallable)
	UBehavior* GetLastBehavior();

	// Get the next task
	UFUNCTION(BlueprintCallable)
	UBehavior* GetBehaviorInQueue() { return TaskQueue; };

	UFUNCTION(BlueprintPure, DisplayName = "IsOwnedByTasksComponent", Category = Behavior)
	bool BehaviorIsOwnedByTasksComponent() const { return IsOwnedByTasksComponent(); };

	// Activate Behavior
	UFUNCTION(BlueprintCallable, Category = Behavior)
	void Ready();

	UFUNCTION(BlueprintCallable, Category = Behavior)
	TArray<UBehavior*> GetParallelBehaviors();

	UFUNCTION(BlueprintCallable, Category = Behavior)
	AAIController* GetAIController();

	UFUNCTION(BlueprintCallable, Category = Behavior)
	bool IsBehaviorValid() { return !IsFinished() && !IsPendingKill(); };

	template<typename TLambda>
	void BehDelay(FTimerHandle& TimerHandle, TLambda&& Lambda, float DelayTime)
	{
		TWeakObjectPtr<UBehavior> WeakThis(this);
		GetWorld()->GetTimerManager().SetTimer(
			TimerHandle,
			[WeakThis, Lambda = std::forward<TLambda>(Lambda)]()
			{
				if (WeakThis.IsValid() && WeakThis.Get()->IsBehaviorValid())
				{
					Lambda();
				}
			},
			DelayTime,
			false
		);
	}

	UFUNCTION(BlueprintCallable)
	void SetUsedActor(AActor* ActorToUse) { UsedActor = ActorToUse; };

	UFUNCTION(BlueprintCallable)
	AActor* GetUsedActor() { return UsedActor; };


private:
	void SelectBehavior();
	bool CanExecuteBehavior(const FBehaviorData& Behavior);

	FBehaviorData LastSelected;
	int32 RepeatCount = 0, MaxRandomRepeat = 0, SelectedIndex = 0;
	bool bSelectingTask;

	TEnumAsByte<EBehaviorResult> FinishResult = BR_Skipped;
	FString FinishFailedCode;
	bool bOwnedByBase;
	bool m_bNeedToFinish;

protected:

	template<typename T>
	FString EnumToString(const FString& enumName, const T value)
	{
		UEnum* pEnum = FindObject<UEnum>(ANY_PACKAGE, *enumName);
		return *(pEnum ? pEnum->GetNameStringByIndex(static_cast<uint8>(value)) : "null");
	}

public:
	// Move to Location implementation.
	UFUNCTION(BlueprintCallable)
	void RunBehMove(FVector TargetLocation, float AcceptanceRadius = 10.f);

	UFUNCTION(BlueprintCallable)
	UBehAnim* RunBehAnim(UAnimSequenceBase* Animation, bool bLooping, bool bResetPose = true);

	/*
	* From HNCODE
	// Only in C++, because using it in blueprints is dangerous and unnecessary.
	void RunBehDoor(class ADoor* Door);
	*/
};
