#include "MultiBuilderHooks.h"

#include "MultiBuildModeDescriptor.h"

#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Hologram/FGFactoryBuildingHologram.h"
#include "Hologram/FGHologram.h"
#include "InputCoreTypes.h"
#include "Patching/NativeHookManager.h"
#include "UObject/UnrealType.h"

namespace
{
	struct FMultiBuilderState
	{
		int32 Width = 1;
		int32 Depth = 1;
		int32 Height = 1;
	};

	TMap<TWeakObjectPtr<AFGHologram>, FMultiBuilderState> GStateByHologram;
	bool GHooksRegistered = false;

	bool IsMultiBuildMode(const AFGHologram* Hologram)
	{
		return IsValid(Hologram) && Hologram->IsCurrentBuildMode(UMultiBuildModeDescriptor::StaticClass());
	}

	bool IsFactoryHologramSupported(const AFGFactoryBuildingHologram* Hologram)
	{
		if (!IsValid(Hologram))
		{
			return false;
		}

		const TSubclassOf<AActor> BuildClass = Hologram->GetBuildClass();
		return BuildClass != nullptr;
	}

	FMultiBuilderState& GetOrCreateState(AFGHologram* Hologram)
	{
		return GStateByHologram.FindOrAdd(Hologram);
	}

	void ResetState(AFGHologram* Hologram)
	{
		if (!IsValid(Hologram))
		{
			return;
		}

		GStateByHologram.FindOrAdd(Hologram) = FMultiBuilderState{};
	}

	void RemoveState(AFGHologram* Hologram)
	{
		GStateByHologram.Remove(Hologram);
	}

	bool HasNonDefaultState(const AFGHologram* Hologram)
	{
		const FMultiBuilderState* State = GStateByHologram.Find(const_cast<AFGHologram*>(Hologram));
		return State != nullptr && (State->Width != 1 || State->Depth != 1 || State->Height != 1);
	}

	FMultiBuilderState FindStateOrDefault(const AFGHologram* Hologram)
	{
		if (const FMultiBuilderState* State = GStateByHologram.Find(const_cast<AFGHologram*>(Hologram)))
		{
			return *State;
		}

		return FMultiBuilderState{};
	}

	int32 GetSignedExtentLimit(const AFGFactoryBuildingHologram* Hologram)
	{
		static const FIntProperty* MaxZoopProperty = FindFProperty<FIntProperty>(AFGFactoryBuildingHologram::StaticClass(), TEXT("mMaxZoopAmount"));
		if (MaxZoopProperty == nullptr || !IsValid(Hologram))
		{
			return 10;
		}

		const int32 NativeMaxZoop = MaxZoopProperty->GetPropertyValue_InContainer(Hologram);
		return FMath::Max(1, NativeMaxZoop + 1);
	}

	int32 ApplyScrollStep(int32 CurrentValue, int32 Delta, int32 Limit)
	{
		int32 Result = CurrentValue;
		const int32 Direction = FMath::Sign(Delta);
		const int32 StepCount = FMath::Abs(Delta);

		for (int32 Index = 0; Index < StepCount; ++Index)
		{
			if (Direction > 0)
			{
				Result = (Result == -1) ? 1 : Result + 1;
			}
			else if (Direction < 0)
			{
				Result = (Result == 1) ? -1 : Result - 1;
			}

			Result = FMath::Clamp(Result, -Limit, Limit);
			if (Result == 0)
			{
				Result = Direction > 0 ? 1 : -1;
			}
		}

		return Result;
	}

	int32 ToNativeZoopExtent(int32 SignedExtent)
	{
		return SignedExtent > 0 ? SignedExtent - 1 : SignedExtent + 1;
	}

	int32 GetVolumeCellCount(const FMultiBuilderState& State)
	{
		return FMath::Abs(State.Width) * FMath::Abs(State.Depth) * FMath::Abs(State.Height);
	}

	bool IsKeyDown(const AFGHologram* Hologram, const FKey& Key)
	{
		if (!IsValid(Hologram))
		{
			return false;
		}

		const APawn* InstigatorPawn = Hologram->GetConstructionInstigator();
		if (!IsValid(InstigatorPawn))
		{
			return false;
		}

		const APlayerController* PlayerController = Cast<APlayerController>(InstigatorPawn->GetController());
		return IsValid(PlayerController) && PlayerController->IsInputKeyDown(Key);
	}

	enum class EMultiBuilderAxis : uint8
	{
		None,
		Width,
		Depth,
		Height
	};

	EMultiBuilderAxis ResolveAxisSelection(const AFGHologram* Hologram)
	{
		const bool bXHeld = IsKeyDown(Hologram, EKeys::X);
		const bool bZHeld = IsKeyDown(Hologram, EKeys::Z);

		if (bXHeld && bZHeld)
		{
			return EMultiBuilderAxis::Height;
		}
		if (bXHeld)
		{
			return EMultiBuilderAxis::Width;
		}
		if (bZHeld)
		{
			return EMultiBuilderAxis::Depth;
		}

		return EMultiBuilderAxis::None;
	}

	void SetDesiredZoop(AFGFactoryBuildingHologram* Hologram, const FIntVector& DesiredZoop)
	{
		static const FStructProperty* DesiredZoopProperty = FindFProperty<FStructProperty>(AFGFactoryBuildingHologram::StaticClass(), TEXT("mDesiredZoop"));
		if (DesiredZoopProperty == nullptr || !IsValid(Hologram))
		{
			return;
		}

		void* ValuePtr = DesiredZoopProperty->ContainerPtrToValuePtr<void>(Hologram);
		check(ValuePtr != nullptr);
		*reinterpret_cast<FIntVector*>(ValuePtr) = DesiredZoop;
	}

	void SetBuildStep(AFGFactoryBuildingHologram* Hologram, EFactoryBuildingHologramBuildStep BuildStep)
	{
		static const FEnumProperty* BuildStepProperty = FindFProperty<FEnumProperty>(AFGFactoryBuildingHologram::StaticClass(), TEXT("mBuildStep"));
		if (BuildStepProperty == nullptr || !IsValid(Hologram))
		{
			return;
		}

		void* ValuePtr = BuildStepProperty->ContainerPtrToValuePtr<void>(Hologram);
		check(ValuePtr != nullptr);
		*reinterpret_cast<EFactoryBuildingHologramBuildStep*>(ValuePtr) = BuildStep;
	}

	void RefreshZoopPreview(AFGFactoryBuildingHologram* Hologram)
	{
		if (!IsValid(Hologram))
		{
			return;
		}

		static const FName OnRepDesiredZoopName(TEXT("OnRep_DesiredZoop"));
		if (UFunction* Function = Hologram->FindFunction(OnRepDesiredZoopName))
		{
			Hologram->ProcessEvent(Function, nullptr);
		}
	}

	void ApplyStateToHologram(AFGFactoryBuildingHologram* Hologram, const FMultiBuilderState& State)
	{
		const FIntVector DesiredZoop(
			ToNativeZoopExtent(State.Depth),
			ToNativeZoopExtent(State.Width),
			ToNativeZoopExtent(State.Height));

		SetDesiredZoop(Hologram, DesiredZoop);
		SetBuildStep(Hologram, EFactoryBuildingHologramBuildStep::FBHBS_Zoop);
		RefreshZoopPreview(Hologram);
	}

	void ApplyDefaultState(AFGFactoryBuildingHologram* Hologram)
	{
		SetDesiredZoop(Hologram, FIntVector::ZeroValue);
		SetBuildStep(Hologram, EFactoryBuildingHologramBuildStep::FBHBS_PlacementAndRotation);
		RefreshZoopPreview(Hologram);
	}

	void UpdateStateFromScroll(AFGFactoryBuildingHologram* Hologram, int32 Delta)
	{
		FMultiBuilderState& State = GetOrCreateState(Hologram);
		const int32 Limit = GetSignedExtentLimit(Hologram);

		switch (ResolveAxisSelection(Hologram))
		{
		case EMultiBuilderAxis::Width:
			State.Width = ApplyScrollStep(State.Width, Delta, Limit);
			break;
		case EMultiBuilderAxis::Depth:
			State.Depth = ApplyScrollStep(State.Depth, Delta, Limit);
			break;
		case EMultiBuilderAxis::Height:
			State.Height = ApplyScrollStep(State.Height, Delta, Limit);
			break;
		case EMultiBuilderAxis::None:
		default:
			return;
		}

		ApplyStateToHologram(Hologram, State);
	}
}

void FMultiBuilderHooks::Register()
{
	if (GHooksRegistered)
	{
		return;
	}

	GHooksRegistered = true;

	AFGFactoryBuildingHologram* FactoryHologramCDO = GetMutableDefault<AFGFactoryBuildingHologram>();
	check(FactoryHologramCDO != nullptr);

	SUBSCRIBE_METHOD_VIRTUAL_AFTER(
		AFGFactoryBuildingHologram::GetSupportedBuildModes_Implementation,
		FactoryHologramCDO,
		[](const AFGFactoryBuildingHologram* Self, TArray<TSubclassOf<UFGBuildGunModeDescriptor>>& OutBuildModes)
		{
			if (IsFactoryHologramSupported(Self))
			{
				OutBuildModes.AddUnique(UMultiBuildModeDescriptor::StaticClass());
			}
		});

	SUBSCRIBE_METHOD_VIRTUAL(
		AFGHologram::Scroll,
		FactoryHologramCDO,
		[](auto& Scope, AFGHologram* Self, int32 Delta)
		{
			AFGFactoryBuildingHologram* FactoryHologram = Cast<AFGFactoryBuildingHologram>(Self);
			if (!IsValid(FactoryHologram) || !IsMultiBuildMode(Self))
			{
				Scope(Self, Delta);
				return;
			}

			if (ResolveAxisSelection(Self) == EMultiBuilderAxis::None)
			{
				Scope(Self, Delta);
				return;
			}

			UpdateStateFromScroll(FactoryHologram, Delta);
			Scope.Cancel();
		});

	SUBSCRIBE_METHOD_VIRTUAL_AFTER(
		AFGHologram::OnBuildModeChanged,
		FactoryHologramCDO,
		[](AFGHologram* Self, TSubclassOf<UFGHologramBuildModeDescriptor> BuildMode)
		{
			AFGFactoryBuildingHologram* FactoryHologram = Cast<AFGFactoryBuildingHologram>(Self);
			if (!IsValid(FactoryHologram))
			{
				return;
			}

			if (BuildMode == UMultiBuildModeDescriptor::StaticClass())
			{
				ResetState(Self);
				ApplyStateToHologram(FactoryHologram, GetOrCreateState(Self));
				return;
			}

			RemoveState(Self);
			ApplyDefaultState(FactoryHologram);
		});

	SUBSCRIBE_METHOD_VIRTUAL(
		AFGHologram::IsChanged,
		FactoryHologramCDO,
		[](auto& Scope, const AFGHologram* Self)
		{
			if (IsMultiBuildMode(Self) && HasNonDefaultState(Self))
			{
				Scope.Override(true);
				return;
			}

			Scope(Self);
		});

	SUBSCRIBE_METHOD_VIRTUAL(
		AFGHologram::HandleReset,
		FactoryHologramCDO,
		[](auto& Scope, AFGHologram* Self)
		{
			AFGFactoryBuildingHologram* FactoryHologram = Cast<AFGFactoryBuildingHologram>(Self);
			if (IsValid(FactoryHologram) && IsMultiBuildMode(Self) && HasNonDefaultState(Self))
			{
				ResetState(Self);
				ApplyStateToHologram(FactoryHologram, GetOrCreateState(Self));
				Scope.Override(true);
				return;
			}

			Scope(Self);
		});

	SUBSCRIBE_METHOD_VIRTUAL(
		AFGFactoryBuildingHologram::GetBaseCostMultiplier,
		FactoryHologramCDO,
		[](auto& Scope, const AFGFactoryBuildingHologram* Self)
		{
			if (IsMultiBuildMode(Self))
			{
				const FMultiBuilderState State = FindStateOrDefault(Self);
				Scope.Override(GetVolumeCellCount(State));
				return;
			}

			Scope(Self);
		});

	SUBSCRIBE_METHOD_VIRTUAL(
		AFGHologram::CanBeZooped,
		FactoryHologramCDO,
		[](auto& Scope, const AFGHologram* Self)
		{
			if (IsMultiBuildMode(Self))
			{
				Scope.Override(true);
				return;
			}

			Scope(Self);
		});

	SUBSCRIBE_METHOD_VIRTUAL_AFTER(
		AFGHologram::Destroyed,
		FactoryHologramCDO,
		[](AFGHologram* Self)
		{
			RemoveState(Self);
		});
}
