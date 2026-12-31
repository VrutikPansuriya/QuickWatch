// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "QuickWatchReflection.h"
#include "Components/ActorComponent.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPtr.h"
#include "UObject/TextProperty.h"
#include "UObject/UnrealType.h"

FQuickWatchObjectDescriptor FQuickWatchObjectDescriptor::FromObject(const UObject* Obj)
{
	FQuickWatchObjectDescriptor Desc;
	if (!Obj)
	{
		Desc.LifecycleState = EQuickWatchLifecycleState::Destroyed;
		return Desc;
	}

	Desc.SessionObjectId = Obj->GetUniqueID();
	Desc.ObjectName = Obj->GetName();
	Desc.ClassName = Obj->GetClass() ? Obj->GetClass()->GetName() : TEXT("<None>");
	Desc.OuterName = Obj->GetOuter() ? Obj->GetOuter()->GetName() : TEXT("<None>");
	Desc.ObjectPath = Obj->GetPathName();

	if (!IsValid(Obj))
	{
		Desc.LifecycleState = EQuickWatchLifecycleState::PendingKill;
	}
	else
	{
		Desc.LifecycleState = EQuickWatchLifecycleState::Valid;
	}

	if (const UWorld* World = Obj->GetWorld())
	{
		Desc.WorldName = World->GetMapName();
	}

	if (const AActor* Actor = Cast<AActor>(Obj))
	{
		Desc.bIsActor = true;
		Desc.DisplayLabel = Actor->GetActorNameOrLabel();
		Desc.bHasAuthority = Actor->HasAuthority();
		Desc.OwnerName = Actor->GetOwner() ? Actor->GetOwner()->GetActorNameOrLabel() : TEXT("<None>");

		switch (Actor->GetLocalRole())
		{
		case ROLE_Authority: Desc.NetRoleText = TEXT("Authority"); break;
		case ROLE_AutonomousProxy: Desc.NetRoleText = TEXT("AutonomousProxy"); break;
		case ROLE_SimulatedProxy: Desc.NetRoleText = TEXT("SimulatedProxy"); break;
		default: Desc.NetRoleText = TEXT("None"); break;
		}

		if (const APawn* Pawn = Cast<APawn>(Actor))
		{
			Desc.bIsLocallyControlled = Pawn->IsLocallyControlled();
		}
	}
	else
	{
		Desc.DisplayLabel = Desc.ObjectName;
	}

	return Desc;
}

namespace QuickWatchReflection
{
	void ParsePathSegments(FName Path, TArray<FString>& OutSegments)
	{
		OutSegments.Reset();
		if (!Path.IsNone())
		{
			Path.ToString().ParseIntoArray(OutSegments, TEXT("."), true);
		}
	}

	FProperty* FindPropertyCaseInsensitive(const UStruct* Struct, const FString& Name)
	{
		if (!Struct || Name.IsEmpty())
		{
			return nullptr;
		}

		const FName LookupName(*Name, FNAME_Find);
		if (LookupName.IsNone())
		{
			return nullptr;
		}
		return Struct->FindPropertyByName(LookupName);
	}

	bool IsSafeZeroParamGetter(const UFunction* Func)
	{
		if (!IsValid(Func) || Func->NumParms != 1 || Func->ParmsSize == 0)
		{
			return false;
		}
		if (Func->HasAnyFunctionFlags(FUNC_Static | FUNC_Delegate | FUNC_MulticastDelegate | FUNC_UbergraphFunction | FUNC_EditorOnly))
		{
			return false;
		}
		if (!Func->HasAnyFunctionFlags(FUNC_BlueprintPure | FUNC_Const))
		{
			return false;
		}
		const FProperty* RetProp = Func->GetReturnProperty();
		if (!RetProp || !RetProp->HasAnyPropertyFlags(CPF_ReturnParm) || RetProp->HasAnyPropertyFlags(CPF_ReferenceParm))
		{
			return false;
		}
		return (RetProp->GetOffset_ForInternal() + RetProp->GetSize()) <= static_cast<int32>(Func->ParmsSize);
	}

	UFunction* FindZeroParamGetterFunction(const UClass* Cls, const FString& Name)
	{
		if (!Cls || Name.IsEmpty())
		{
			return nullptr;
		}

		const FName LookupName(*Name, FNAME_Find);
		if (LookupName.IsNone())
		{
			return nullptr;
		}

		UFunction* Func = Cls->FindFunctionByName(LookupName);
		return IsSafeZeroParamGetter(Func) ? Func : nullptr;
	}

	UActorComponent* FindComponentByQuery(AActor* Actor, const FString& Query)
	{
		if (!IsValid(Actor) || Query.IsEmpty())
		{
			return nullptr;
		}

		const FName ExactName(*Query, FNAME_Find);
		UActorComponent* PartialMatch = nullptr;

		for (UActorComponent* Comp : Actor->GetComponents())
		{
			if (!IsValid(Comp))
			{
				continue;
			}
			if (!ExactName.IsNone() && Comp->GetFName() == ExactName)
			{
				return Comp;
			}
			if (!PartialMatch && (Comp->GetName().Contains(Query, ESearchCase::IgnoreCase) ||
			                      Comp->GetClass()->GetName().Contains(Query, ESearchCase::IgnoreCase)))
			{
				PartialMatch = Comp;
			}
		}
		return PartialMatch;
	}

	FString GetPropertyCategory(const FProperty* Prop)
	{
#if WITH_EDITORONLY_DATA
		if (Prop && Prop->HasMetaData(TEXT("Category")))
		{
			return Prop->GetMetaData(TEXT("Category"));
		}
#endif
		return FString();
	}

	FString GetFunctionCategory(const UFunction* Func)
	{
#if WITH_EDITOR
		if (!IsValid(Func) || Func->HasAnyFunctionFlags(FUNC_Native))
		{
			return FString();
		}

		const UPackage* Pkg = Func->GetOutermost();
		if (!IsValid(Pkg) || Pkg->HasAnyPackageFlags(PKG_CompiledIn) || Pkg == GetTransientPackage())
		{
			return FString();
		}

		if (Pkg->GetName().StartsWith(TEXT("/Script/")))
		{
			return FString();
		}

		if (Func->HasMetaData(TEXT("Category")))
		{
			return Func->GetMetaData(TEXT("Category"));
		}
#endif
		return FString();
	}

	bool IsQuickWatchFeatured(const FProperty* Prop)
	{
		if (!Prop)
		{
			return false;
		}
		if (Prop->GetName().StartsWith(TEXT("QW_"), ESearchCase::IgnoreCase))
		{
			return true;
		}
		return GetPropertyCategory(Prop).Contains(TEXT("QuickWatch"), ESearchCase::IgnoreCase);
	}

	bool IsQuickWatchFeatured(const UFunction* Func)
	{
		if (!IsValid(Func))
		{
			return false;
		}
		if (Func->GetName().StartsWith(TEXT("QW_"), ESearchCase::IgnoreCase))
		{
			return true;
		}
		return GetFunctionCategory(Func).Contains(TEXT("QuickWatch"), ESearchCase::IgnoreCase);
	}

	bool IsEngineBasePackage(const UClass* Cls)
	{
		if (!Cls)
		{
			return true;
		}
		const FString Pkg = Cls->GetOutermost()->GetName();
		return Pkg.StartsWith(TEXT("/Script/Engine")) || Pkg.StartsWith(TEXT("/Script/CoreUObject"));
	}

	bool ShouldSkipInternalProperty(const FProperty* Prop)
	{
		if (!Prop)
		{
			return true;
		}
		const FString Name = Prop->GetName();
		if (Name.Contains(TEXT("UberGraphFrame")) || Name.StartsWith(TEXT("DefaultSceneRoot")))
		{
			return true;
		}
		return false;
	}

	FString GetFriendlyPropertyType(const FProperty* Prop)
	{
		if (!Prop) return TEXT("");
		if (CastField<FBoolProperty>(Prop)) return TEXT("bool");
		if (CastField<FFloatProperty>(Prop)) return TEXT("float");
		if (CastField<FDoubleProperty>(Prop)) return TEXT("double");
		if (CastField<FIntProperty>(Prop)) return TEXT("int32");
		if (CastField<FInt64Property>(Prop)) return TEXT("int64");
		if (CastField<FUInt32Property>(Prop)) return TEXT("uint32");
		if (const FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
		{
			return ByteProp->GetIntPropertyEnum() ? ByteProp->GetIntPropertyEnum()->GetName() : TEXT("uint8");
		}
		if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
		{
			return EnumProp->GetEnum() ? EnumProp->GetEnum()->GetName() : TEXT("enum");
		}
		if (CastField<FStrProperty>(Prop)) return TEXT("FString");
		if (CastField<FNameProperty>(Prop)) return TEXT("FName");
		if (CastField<FTextProperty>(Prop)) return TEXT("FText");
		if (CastField<FSoftClassProperty>(Prop)) return TEXT("TSoftClassPtr");
		if (CastField<FSoftObjectProperty>(Prop)) return TEXT("TSoftObjectPtr");
		if (CastField<FClassProperty>(Prop)) return TEXT("UClass*");
		if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
		{
			return ObjProp->PropertyClass ? FString::Printf(TEXT("%s*"), *ObjProp->PropertyClass->GetName()) : TEXT("UObject*");
		}
		if (const FStructProperty* StructProp = CastField<FStructProperty>(Prop))
		{
			return StructProp->Struct ? StructProp->Struct->GetName() : TEXT("struct");
		}
		if (CastField<FArrayProperty>(Prop)) return TEXT("TArray");
		if (CastField<FSetProperty>(Prop)) return TEXT("TSet");
		if (CastField<FMapProperty>(Prop)) return TEXT("TMap");
		return Prop->GetClass()->GetName();
	}

	FString MakeShortDisplayLabel(const FString& FullPath)
	{
		int32 LastDot = INDEX_NONE;
		if (!FullPath.FindLastChar(TEXT('.'), LastDot))
		{
			return FullPath;
		}

		const FString Prefix = FullPath.Left(LastDot);
		int32 PrevDot = INDEX_NONE;
		if (Prefix.FindLastChar(TEXT('.'), PrevDot))
		{
			return FullPath.Mid(PrevDot + 1);
		}
		return FullPath;
	}

	bool CanEditProperty(const FProperty* Prop)
	{
		if (!Prop || Prop->HasAnyPropertyFlags(CPF_ConstParm | CPF_DisableEditOnInstance))
		{
			return false;
		}
		if (CastField<FBoolProperty>(Prop) != nullptr ||
		    CastField<FFloatProperty>(Prop) != nullptr ||
		    CastField<FDoubleProperty>(Prop) != nullptr ||
		    CastField<FIntProperty>(Prop) != nullptr ||
		    CastField<FInt64Property>(Prop) != nullptr ||
		    CastField<FUInt32Property>(Prop) != nullptr ||
		    CastField<FEnumProperty>(Prop) != nullptr ||
		    CastField<FByteProperty>(Prop) != nullptr ||
		    CastField<FStrProperty>(Prop) != nullptr ||
		    CastField<FNameProperty>(Prop) != nullptr ||
		    CastField<FTextProperty>(Prop) != nullptr)
		{
			return true;
		}

		if (const FStructProperty* StructProp = CastField<FStructProperty>(Prop))
		{
			if (StructProp->Struct)
			{
				const FName SName = StructProp->Struct->GetFName();
				return SName == NAME_Vector || SName == NAME_Vector2D || SName == NAME_Rotator || SName == NAME_LinearColor;
			}
		}
		return false;
	}

	bool IsNumericProperty(const FProperty* Prop)
	{
		if (!Prop) return false;
		if (CastField<FFloatProperty>(Prop) || CastField<FDoubleProperty>(Prop) ||
		    CastField<FIntProperty>(Prop) || CastField<FInt64Property>(Prop) ||
		    CastField<FUInt32Property>(Prop))
		{
			return true;
		}
		if (const FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
		{
			return ByteProp->GetIntPropertyEnum() == nullptr;
		}
		return false;
	}

	bool IsExpandableProperty(const FProperty* Prop)
	{
		if (!Prop) return false;
		return CastField<FStructProperty>(Prop) != nullptr ||
		       CastField<FObjectPropertyBase>(Prop) != nullptr ||
		       CastField<FArrayProperty>(Prop) != nullptr ||
		       CastField<FSetProperty>(Prop) != nullptr ||
		       CastField<FMapProperty>(Prop) != nullptr;
	}

	bool TryExtractLeadingNumber(const FString& Text, double& OutNumber)
	{
		const FString Trimmed = Text.TrimStartAndEnd();
		if (Trimmed.IsEmpty())
		{
			return false;
		}

		const TCHAR First = Trimmed[0];
		const bool bStartsNumeric = FChar::IsDigit(First) ||
			((First == TEXT('-') || First == TEXT('+')) && Trimmed.Len() > 1 && FChar::IsDigit(Trimmed[1]));
		if (!bStartsNumeric)
		{
			return false;
		}

		int32 EndIdx = (First == TEXT('-') || First == TEXT('+')) ? 1 : 0;
		bool bSeenDot = false;
		while (EndIdx < Trimmed.Len())
		{
			const TCHAR C = Trimmed[EndIdx];
			if (FChar::IsDigit(C))
			{
				++EndIdx;
			}
			else if (C == TEXT('.') && !bSeenDot)
			{
				bSeenDot = true;
				++EndIdx;
			}
			else
			{
				break;
			}
		}

		if (EndIdx < Trimmed.Len() && !FChar::IsWhitespace(Trimmed[EndIdx]))
		{
			return false;
		}

		OutNumber = FCString::Atod(*Trimmed.Left(EndIdx));
		return true;
	}

	static FString FormatFloatWithPrecision(double Val, int32 Precision)
	{
		const int32 Clamped = FMath::Clamp(Precision, 0, 6);
		switch (Clamped)
		{
		case 0: return FString::Printf(TEXT("%.0f"), Val);
		case 1: return FString::Printf(TEXT("%.1f"), Val);
		case 2: return FString::Printf(TEXT("%.2f"), Val);
		case 3: return FString::Printf(TEXT("%.3f"), Val);
		case 4: return FString::Printf(TEXT("%.4f"), Val);
		case 5: return FString::Printf(TEXT("%.5f"), Val);
		default: return FString::Printf(TEXT("%.6f"), Val);
		}
	}

	static FString FormatEnumValue(const UEnum* Enum, int64 RawVal)
	{
		if (!Enum)
		{
			return FString::Printf(TEXT("%lld"), RawVal);
		}

		const FText DisplayText = Enum->GetDisplayNameTextByValue(RawVal);
		if (!DisplayText.IsEmpty())
		{
			return DisplayText.ToString();
		}
		return Enum->GetNameStringByValue(RawVal);
	}

	FString FormatTypedValue(const FQuickWatchTypedValue& Value, int32 Precision)
	{
		switch (Value.Kind)
		{
		case EQuickWatchValueKind::Invalid:
			return Value.StringVal.IsEmpty() ? TEXT("<Invalid>") : Value.StringVal;
		case EQuickWatchValueKind::Bool:
			return Value.BoolVal ? TEXT("True") : TEXT("False");
		case EQuickWatchValueKind::Int64:
			return FString::Printf(TEXT("%lld"), Value.IntVal);
		case EQuickWatchValueKind::Double:
			return FormatFloatWithPrecision(Value.DoubleVal, Precision);
		case EQuickWatchValueKind::Vector:
			return FString::Printf(TEXT("X=%s Y=%s Z=%s"),
				*FormatFloatWithPrecision(Value.VectorVal.X, Precision),
				*FormatFloatWithPrecision(Value.VectorVal.Y, Precision),
				*FormatFloatWithPrecision(Value.VectorVal.Z, Precision));
		case EQuickWatchValueKind::Vector2D:
			return FString::Printf(TEXT("X=%s Y=%s"),
				*FormatFloatWithPrecision(Value.Vector2DVal.X, Precision),
				*FormatFloatWithPrecision(Value.Vector2DVal.Y, Precision));
		case EQuickWatchValueKind::Rotator:
			return FString::Printf(TEXT("P=%s Y=%s R=%s"),
				*FormatFloatWithPrecision(Value.RotatorVal.Pitch, Precision),
				*FormatFloatWithPrecision(Value.RotatorVal.Yaw, Precision),
				*FormatFloatWithPrecision(Value.RotatorVal.Roll, Precision));
		case EQuickWatchValueKind::Quat:
			return FString::Printf(TEXT("X=%s Y=%s Z=%s W=%s"),
				*FormatFloatWithPrecision(Value.QuatVal.X, Precision),
				*FormatFloatWithPrecision(Value.QuatVal.Y, Precision),
				*FormatFloatWithPrecision(Value.QuatVal.Z, Precision),
				*FormatFloatWithPrecision(Value.QuatVal.W, Precision));
		case EQuickWatchValueKind::Transform:
		{
			const FVector Loc = Value.TransformVal.GetLocation();
			const FRotator Rot = Value.TransformVal.Rotator();
			const FVector Scl = Value.TransformVal.GetScale3D();
			return FString::Printf(TEXT("T(%s,%s,%s) R(%s,%s,%s) S(%s,%s,%s)"),
				*FormatFloatWithPrecision(Loc.X, Precision), *FormatFloatWithPrecision(Loc.Y, Precision), *FormatFloatWithPrecision(Loc.Z, Precision),
				*FormatFloatWithPrecision(Rot.Pitch, Precision), *FormatFloatWithPrecision(Rot.Yaw, Precision), *FormatFloatWithPrecision(Rot.Roll, Precision),
				*FormatFloatWithPrecision(Scl.X, Precision), *FormatFloatWithPrecision(Scl.Y, Precision), *FormatFloatWithPrecision(Scl.Z, Precision));
		}
		case EQuickWatchValueKind::LinearColor:
			return FString::Printf(TEXT("RGBA(%s, %s, %s, %s)"),
				*FormatFloatWithPrecision(Value.ColorVal.R, Precision),
				*FormatFloatWithPrecision(Value.ColorVal.G, Precision),
				*FormatFloatWithPrecision(Value.ColorVal.B, Precision),
				*FormatFloatWithPrecision(Value.ColorVal.A, Precision));
		case EQuickWatchValueKind::Enum:
		case EQuickWatchValueKind::ObjectRef:
		case EQuickWatchValueKind::String:
		case EQuickWatchValueKind::Container:
		case EQuickWatchValueKind::Struct:
		default:
			return Value.StringVal.IsEmpty() ? TEXT("(empty)") : Value.StringVal;
		}
	}

	static FString FormatSingleProperty(const FProperty* Prop, const void* ValuePtr, UObject* OwnerObj, int32 Precision, int32 Depth = 0)
	{
		if (!Prop || !ValuePtr)
		{
			return TEXT("<Invalid>");
		}

		FQuickWatchTypedValue Typed;
		if (Depth == 0 && ReadTypedProperty(Prop, ValuePtr, OwnerObj, Typed, Precision))
		{
			return FormatTypedValue(Typed, Precision);
		}

		if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
		{
			if (const UEnum* Enum = EnumProp->GetEnum())
			{
				const int64 RawVal = EnumProp->GetUnderlyingProperty()->GetSignedIntPropertyValue(ValuePtr);
				return FormatEnumValue(Enum, RawVal);
			}
		}

		if (const FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
		{
			if (const UEnum* Enum = ByteProp->GetIntPropertyEnum())
			{
				return FormatEnumValue(Enum, static_cast<int64>(ByteProp->GetPropertyValue(ValuePtr)));
			}
			return FString::FromInt(ByteProp->GetPropertyValue(ValuePtr));
		}

		if (const FBoolProperty* BoolProp = CastField<FBoolProperty>(Prop))
		{
			return BoolProp->GetPropertyValue(ValuePtr) ? TEXT("True") : TEXT("False");
		}
		if (const FIntProperty* IntProp = CastField<FIntProperty>(Prop))
		{
			return FString::FromInt(IntProp->GetPropertyValue(ValuePtr));
		}
		if (const FInt64Property* Int64Prop = CastField<FInt64Property>(Prop))
		{
			return FString::Printf(TEXT("%lld"), Int64Prop->GetPropertyValue(ValuePtr));
		}
		if (const FUInt32Property* UIntProp = CastField<FUInt32Property>(Prop))
		{
			return FString::Printf(TEXT("%u"), UIntProp->GetPropertyValue(ValuePtr));
		}
		if (const FFloatProperty* FloatProp = CastField<FFloatProperty>(Prop))
		{
			return FormatFloatWithPrecision(FloatProp->GetFloatingPointPropertyValue(ValuePtr), Precision);
		}
		if (const FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Prop))
		{
			return FormatFloatWithPrecision(DoubleProp->GetFloatingPointPropertyValue(ValuePtr), Precision);
		}
		if (const FSoftObjectProperty* SoftObjProp = CastField<FSoftObjectProperty>(Prop))
		{
			const FSoftObjectPtr& SoftPtr = SoftObjProp->GetPropertyValue(ValuePtr);
			return SoftPtr.IsNull() ? TEXT("<None>") : SoftPtr.ToSoftObjectPath().GetAssetName();
		}
		if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
		{
			UObject* ObjVal = ObjProp->GetObjectPropertyValue(ValuePtr);
			return IsValid(ObjVal) ? ObjVal->GetName() : TEXT("<None>");
		}

		if (Depth < 2)
		{
			if (const FMapProperty* MapProp = CastField<FMapProperty>(Prop))
			{
				FScriptMapHelper Helper(MapProp, ValuePtr);
				if (Helper.Num() == 0) return TEXT("(empty)");
				FString Out;
				int32 Printed = 0;
				for (int32 Idx = 0; Idx < Helper.GetMaxIndex(); ++Idx)
				{
					if (!Helper.IsValidIndex(Idx)) continue;
					if (Printed > 0) Out += TEXT(", ");
					if (Printed >= 6)
					{
						Out += FString::Printf(TEXT("+%d more"), Helper.Num() - Printed);
						break;
					}
					const FString KeyStr = FormatSingleProperty(MapProp->KeyProp, Helper.GetKeyPtr(Idx), OwnerObj, Precision, Depth + 1);
					const FString ValStr = FormatSingleProperty(MapProp->ValueProp, Helper.GetValuePtr(Idx), OwnerObj, Precision, Depth + 1);
					Out += FString::Printf(TEXT("%s: %s"), *KeyStr, *ValStr);
					++Printed;
				}
				return Out;
			}

			if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(Prop))
			{
				FScriptArrayHelper Helper(ArrayProp, ValuePtr);
				if (Helper.Num() == 0) return TEXT("(empty)");
				FString Out = TEXT("[");
				const int32 Limit = FMath::Min(Helper.Num(), 6);
				for (int32 Idx = 0; Idx < Limit; ++Idx)
				{
					if (Idx > 0) Out += TEXT(", ");
					Out += FormatSingleProperty(ArrayProp->Inner, Helper.GetElementPtr(Idx), OwnerObj, Precision, Depth + 1);
				}
				if (Helper.Num() > Limit)
				{
					Out += FString::Printf(TEXT(", +%d more"), Helper.Num() - Limit);
				}
				Out += TEXT("]");
				return Out;
			}

			if (const FSetProperty* SetProp = CastField<FSetProperty>(Prop))
			{
				FScriptSetHelper Helper(SetProp, ValuePtr);
				if (Helper.Num() == 0) return TEXT("(empty)");
				FString Out = TEXT("{");
				int32 Printed = 0;
				for (int32 Idx = 0; Idx < Helper.GetMaxIndex(); ++Idx)
				{
					if (!Helper.IsValidIndex(Idx)) continue;
					if (Printed > 0) Out += TEXT(", ");
					if (Printed >= 6)
					{
						Out += FString::Printf(TEXT("+%d more"), Helper.Num() - Printed);
						break;
					}
					Out += FormatSingleProperty(SetProp->ElementProp, Helper.GetElementPtr(Idx), OwnerObj, Precision, Depth + 1);
					++Printed;
				}
				Out += TEXT("}");
				return Out;
			}
		}

		FString ValueStr;
		Prop->ExportTextItem_Direct(ValueStr, ValuePtr, nullptr, OwnerObj, PPF_None);
		if (ValueStr.Len() > 96)
		{
			ValueStr = ValueStr.Left(93) + TEXT("...");
		}
		return ValueStr.IsEmpty() ? TEXT("(empty)") : ValueStr;
	}

	bool ReadTypedProperty(
		const FProperty* Prop,
		const void* ValuePtr,
		UObject* OwnerObj,
		FQuickWatchTypedValue& OutValue,
		int32 Precision)
	{
		OutValue = FQuickWatchTypedValue();
		if (!Prop || !ValuePtr)
		{
			return false;
		}

		OutValue.TypeName = GetFriendlyPropertyType(Prop);

		if (const FBoolProperty* BoolProp = CastField<FBoolProperty>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::Bool;
			OutValue.BoolVal = BoolProp->GetPropertyValue(ValuePtr);
			return true;
		}
		if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::Enum;
			const int64 RawVal = EnumProp->GetUnderlyingProperty()->GetSignedIntPropertyValue(ValuePtr);
			OutValue.IntVal = RawVal;
			OutValue.StringVal = FormatEnumValue(EnumProp->GetEnum(), RawVal);
			return true;
		}
		if (const FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
		{
			const uint8 RawByte = ByteProp->GetPropertyValue(ValuePtr);
			if (const UEnum* Enum = ByteProp->GetIntPropertyEnum())
			{
				OutValue.Kind = EQuickWatchValueKind::Enum;
				OutValue.IntVal = static_cast<int64>(RawByte);
				OutValue.StringVal = FormatEnumValue(Enum, OutValue.IntVal);
			}
			else
			{
				OutValue.Kind = EQuickWatchValueKind::Int64;
				OutValue.IntVal = static_cast<int64>(RawByte);
			}
			return true;
		}
		if (const FIntProperty* IntProp = CastField<FIntProperty>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::Int64;
			OutValue.IntVal = static_cast<int64>(IntProp->GetPropertyValue(ValuePtr));
			return true;
		}
		if (const FInt64Property* Int64Prop = CastField<FInt64Property>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::Int64;
			OutValue.IntVal = Int64Prop->GetPropertyValue(ValuePtr);
			return true;
		}
		if (const FUInt32Property* UIntProp = CastField<FUInt32Property>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::Int64;
			OutValue.IntVal = static_cast<int64>(UIntProp->GetPropertyValue(ValuePtr));
			return true;
		}
		if (const FFloatProperty* FloatProp = CastField<FFloatProperty>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::Double;
			OutValue.DoubleVal = static_cast<double>(FloatProp->GetFloatingPointPropertyValue(ValuePtr));
			return true;
		}
		if (const FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::Double;
			OutValue.DoubleVal = DoubleProp->GetFloatingPointPropertyValue(ValuePtr);
			return true;
		}
		if (const FStrProperty* StrProp = CastField<FStrProperty>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::String;
			OutValue.StringVal = StrProp->GetPropertyValue(ValuePtr);
			return true;
		}
		if (const FNameProperty* NameProp = CastField<FNameProperty>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::String;
			OutValue.StringVal = NameProp->GetPropertyValue(ValuePtr).ToString();
			return true;
		}
		if (const FTextProperty* TextProp = CastField<FTextProperty>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::String;
			OutValue.StringVal = TextProp->GetPropertyValue(ValuePtr).ToString();
			return true;
		}
		if (const FSoftObjectProperty* SoftObjProp = CastField<FSoftObjectProperty>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::ObjectRef;
			const FSoftObjectPtr& SoftPtr = SoftObjProp->GetPropertyValue(ValuePtr);
			OutValue.StringVal = SoftPtr.IsNull() ? TEXT("<None>") : SoftPtr.ToSoftObjectPath().ToString();
			if (UObject* Resolved = SoftPtr.Get())
			{
				OutValue.ObjectKeyVal = FObjectKey(Resolved);
			}
			return true;
		}
		if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::ObjectRef;
			UObject* ObjVal = ObjProp->GetObjectPropertyValue(ValuePtr);
			if (IsValid(ObjVal))
			{
				OutValue.ObjectKeyVal = FObjectKey(ObjVal);
				OutValue.StringVal = ObjVal->GetName();
			}
			else
			{
				OutValue.StringVal = TEXT("<None>");
			}
			return true;
		}
		if (const FStructProperty* StructProp = CastField<FStructProperty>(Prop))
		{
			if (StructProp->Struct)
			{
				const FName SName = StructProp->Struct->GetFName();
				if (SName == NAME_Vector)
				{
					OutValue.Kind = EQuickWatchValueKind::Vector;
					OutValue.VectorVal = *static_cast<const FVector*>(ValuePtr);
					return true;
				}
				if (SName == NAME_Vector3f)
				{
					OutValue.Kind = EQuickWatchValueKind::Vector;
					const FVector3f& V3f = *static_cast<const FVector3f*>(ValuePtr);
					OutValue.VectorVal = FVector(V3f.X, V3f.Y, V3f.Z);
					return true;
				}
				if (SName == NAME_Vector2D)
				{
					OutValue.Kind = EQuickWatchValueKind::Vector2D;
					OutValue.Vector2DVal = *static_cast<const FVector2D*>(ValuePtr);
					return true;
				}
				if (SName == NAME_Rotator)
				{
					OutValue.Kind = EQuickWatchValueKind::Rotator;
					OutValue.RotatorVal = *static_cast<const FRotator*>(ValuePtr);
					return true;
				}
				if (SName == NAME_Quat)
				{
					OutValue.Kind = EQuickWatchValueKind::Quat;
					OutValue.QuatVal = *static_cast<const FQuat*>(ValuePtr);
					return true;
				}
				if (SName == NAME_Transform)
				{
					OutValue.Kind = EQuickWatchValueKind::Transform;
					OutValue.TransformVal = *static_cast<const FTransform*>(ValuePtr);
					return true;
				}
				if (SName == NAME_LinearColor)
				{
					OutValue.Kind = EQuickWatchValueKind::LinearColor;
					OutValue.ColorVal = *static_cast<const FLinearColor*>(ValuePtr);
					return true;
				}
				if (SName == NAME_Color)
				{
					OutValue.Kind = EQuickWatchValueKind::LinearColor;
					const FColor& C8 = *static_cast<const FColor*>(ValuePtr);
					OutValue.ColorVal = C8.ReinterpretAsLinear();
					return true;
				}
			}

			OutValue.Kind = EQuickWatchValueKind::Struct;
			FString Exported;
			Prop->ExportTextItem_Direct(Exported, ValuePtr, nullptr, OwnerObj, PPF_None);
			if (Exported.Len() > 120)
			{
				Exported = Exported.Left(117) + TEXT("...");
			}
			OutValue.StringVal = Exported.IsEmpty() ? TEXT("(empty)") : Exported;
			return true;
		}
		if (CastField<FArrayProperty>(Prop) || CastField<FSetProperty>(Prop) || CastField<FMapProperty>(Prop))
		{
			OutValue.Kind = EQuickWatchValueKind::Container;
			OutValue.StringVal = FormatSingleProperty(Prop, ValuePtr, OwnerObj, Precision, 1);
			return true;
		}

		OutValue.Kind = EQuickWatchValueKind::String;
		Prop->ExportTextItem_Direct(OutValue.StringVal, ValuePtr, nullptr, OwnerObj, PPF_None);
		return true;
	}

	static bool ResolvePathContainerMutable(
		UObject* RootTarget,
		TArrayView<const FString> Segments,
		UObject*& OutObject,
		const UStruct*& OutStruct,
		void*& OutContainer)
	{
		if (!IsValid(RootTarget))
		{
			return false;
		}

		OutObject = RootTarget;
		OutStruct = RootTarget->GetClass();
		OutContainer = RootTarget;

		for (const FString& Seg : Segments)
		{
			FProperty* Prop = FindPropertyCaseInsensitive(OutStruct, Seg);

			if (!Prop)
			{
				if (AActor* Actor = Cast<AActor>(OutObject))
				{
					if (UActorComponent* Comp = FindComponentByQuery(Actor, Seg))
					{
						OutObject = Comp;
						OutStruct = Comp->GetClass();
						OutContainer = Comp;
						continue;
					}
				}
				return false;
			}

			void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(OutContainer);

			if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
			{
				UObject* NextObj = ObjProp->GetObjectPropertyValue(ValuePtr);
				if (!IsValid(NextObj))
				{
					return false;
				}
				OutObject = NextObj;
				OutStruct = NextObj->GetClass();
				OutContainer = NextObj;
			}
			else if (const FStructProperty* StructProp = CastField<FStructProperty>(Prop))
			{
				OutObject = nullptr;
				OutStruct = StructProp->Struct;
				OutContainer = ValuePtr;
			}
			else
			{
				return false;
			}
		}

		return true;
	}

	bool ResolvePathContainer(
		UObject* RootTarget,
		TArrayView<const FString> Segments,
		UObject*& OutObject,
		const UStruct*& OutStruct,
		const void*& OutContainer)
	{
		void* MutableContainer = nullptr;
		const bool bOk = ResolvePathContainerMutable(RootTarget, Segments, OutObject, OutStruct, MutableContainer);
		OutContainer = MutableContainer;
		return bOk;
	}

	static bool InvokeZeroParamGetterTyped(UObject* TargetObj, UFunction* Func, FQuickWatchTypedValue& OutValue, int32 Precision)
	{
		if (!IsValid(TargetObj) || !IsSafeZeroParamGetter(Func))
		{
			OutValue.Kind = EQuickWatchValueKind::Invalid;
			OutValue.StringVal = TEXT("<Invalid Fn>");
			return false;
		}

		FProperty* RetProp = Func->GetReturnProperty();
		alignas(16) uint8 StackBuf[512];
		const bool bUseStack = (Func->ParmsSize <= sizeof(StackBuf) && Func->GetMinAlignment() <= 16u);
		void* ParmsMem = bUseStack
			? static_cast<void*>(StackBuf)
			: FMemory::Malloc(Func->ParmsSize, FMath::Max<uint32>(Func->GetMinAlignment(), 16u));

		FMemory::Memzero(ParmsMem, Func->ParmsSize);

		for (TFieldIterator<FProperty> It(Func); It; ++It)
		{
			FProperty* Prop = *It;
			if (Prop && Prop->HasAnyPropertyFlags(CPF_Parm) &&
			    (Prop->GetOffset_ForInternal() + Prop->GetSize()) <= static_cast<int32>(Func->ParmsSize))
			{
				Prop->InitializeValue_InContainer(ParmsMem);
			}
		}

		TargetObj->ProcessEvent(Func, ParmsMem);

		const void* RetPtr = RetProp->ContainerPtrToValuePtr<void>(ParmsMem);
		const bool bReadOk = ReadTypedProperty(RetProp, RetPtr, TargetObj, OutValue, Precision);

		for (TFieldIterator<FProperty> It(Func); It; ++It)
		{
			FProperty* Prop = *It;
			if (Prop && Prop->HasAnyPropertyFlags(CPF_Parm) &&
			    (Prop->GetOffset_ForInternal() + Prop->GetSize()) <= static_cast<int32>(Func->ParmsSize))
			{
				Prop->DestroyValue_InContainer(ParmsMem);
			}
		}

		if (!bUseStack)
		{
			FMemory::Free(ParmsMem);
		}

		return bReadOk;
	}

	bool ReadTypedValueBySegments(
		UObject* Target,
		TArrayView<const FString> Segments,
		FQuickWatchTypedValue& OutValue,
		int32 Precision)
	{
		OutValue = FQuickWatchTypedValue();

		if (!IsValid(Target))
		{
			OutValue.StringVal = TEXT("<Destroyed>");
			return false;
		}
		if (Segments.Num() == 0)
		{
			OutValue.StringVal = TEXT("<Invalid>");
			return false;
		}

		const FString& LeafSeg = Segments.Last();
		const TArrayView<const FString> ParentSegments = Segments.LeftChop(1);

		UObject* CurrentObject = nullptr;
		const UStruct* CurrentStruct = nullptr;
		const void* CurrentContainer = nullptr;

		if (!ResolvePathContainer(Target, ParentSegments, CurrentObject, CurrentStruct, CurrentContainer) || !CurrentStruct)
		{
			OutValue.StringVal = TEXT("<None>");
			return false;
		}

		// 1. Reflected Property
		if (FProperty* Prop = FindPropertyCaseInsensitive(CurrentStruct, LeafSeg))
		{
			const void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(CurrentContainer);
			return ReadTypedProperty(Prop, ValuePtr, CurrentObject, OutValue, Precision);
		}

		// 2. Built-in Live Telemetry (Actor + Frame Perf)
		if (LeafSeg.Equals(TEXT("FPS"), ESearchCase::IgnoreCase))
		{
			OutValue.Kind = EQuickWatchValueKind::Double;
			OutValue.TypeName = TEXT("double");
			OutValue.DoubleVal = 1.0 / FMath::Max(FApp::GetDeltaTime(), 0.00001);
			return true;
		}
		if (LeafSeg.Equals(TEXT("FrameMS"), ESearchCase::IgnoreCase))
		{
			OutValue.Kind = EQuickWatchValueKind::Double;
			OutValue.TypeName = TEXT("double");
			OutValue.DoubleVal = FApp::GetDeltaTime() * 1000.0;
			return true;
		}

		if (AActor* Actor = Cast<AActor>(CurrentObject))
		{
			if (LeafSeg.Equals(TEXT("Speed"), ESearchCase::IgnoreCase) || LeafSeg.Equals(TEXT("Speed2D"), ESearchCase::IgnoreCase))
			{
				OutValue.Kind = EQuickWatchValueKind::Double;
				OutValue.TypeName = TEXT("double");
				OutValue.DoubleVal = Actor->GetVelocity().Size2D();
				return true;
			}
			if (LeafSeg.Equals(TEXT("Speed3D"), ESearchCase::IgnoreCase))
			{
				OutValue.Kind = EQuickWatchValueKind::Double;
				OutValue.TypeName = TEXT("double");
				OutValue.DoubleVal = Actor->GetVelocity().Size();
				return true;
			}
			if (LeafSeg.Equals(TEXT("Velocity"), ESearchCase::IgnoreCase))
			{
				OutValue.Kind = EQuickWatchValueKind::Vector;
				OutValue.TypeName = TEXT("FVector");
				OutValue.VectorVal = Actor->GetVelocity();
				return true;
			}
			if (LeafSeg.Equals(TEXT("Location"), ESearchCase::IgnoreCase))
			{
				OutValue.Kind = EQuickWatchValueKind::Vector;
				OutValue.TypeName = TEXT("FVector");
				OutValue.VectorVal = Actor->GetActorLocation();
				return true;
			}
			if (LeafSeg.Equals(TEXT("Rotation"), ESearchCase::IgnoreCase))
			{
				OutValue.Kind = EQuickWatchValueKind::Rotator;
				OutValue.TypeName = TEXT("FRotator");
				OutValue.RotatorVal = Actor->GetActorRotation();
				return true;
			}
			if (UActorComponent* Comp = FindComponentByQuery(Actor, LeafSeg))
			{
				OutValue.Kind = EQuickWatchValueKind::ObjectRef;
				OutValue.TypeName = Comp->GetClass()->GetName();
				OutValue.ObjectKeyVal = FObjectKey(Comp);
				OutValue.StringVal = Comp->GetName();
				return true;
			}
		}

		// 3. Pure / Const Zero-Param Getter Function
		if (IsValid(CurrentObject))
		{
			if (UFunction* GetterFn = FindZeroParamGetterFunction(CurrentObject->GetClass(), LeafSeg))
			{
				return InvokeZeroParamGetterTyped(CurrentObject, GetterFn, OutValue, Precision);
			}
		}

		OutValue.StringVal = FString::Printf(TEXT("<Not Found: %s>"), *LeafSeg);
		return false;
	}

	bool ReadTypedValue(UObject* Target, FName Path, FQuickWatchTypedValue& OutValue, int32 Precision)
	{
		TArray<FString> Segments;
		ParsePathSegments(Path, Segments);
		return ReadTypedValueBySegments(Target, Segments, OutValue, Precision);
	}

	FString ReadValueBySegments(UObject* Target, TArrayView<const FString> Segments, int32 Precision)
	{
		FQuickWatchTypedValue Typed;
		if (!ReadTypedValueBySegments(Target, Segments, Typed, Precision))
		{
			return Typed.StringVal.IsEmpty() ? TEXT("<Invalid>") : Typed.StringVal;
		}
		return FormatTypedValue(Typed, Precision);
	}

	FString ReadValue(UObject* Target, FName Path, int32 Precision)
	{
		TArray<FString> Segments;
		ParsePathSegments(Path, Segments);
		return ReadValueBySegments(Target, Segments, Precision);
	}

	bool WriteValue(UObject* Target, FName Path, const FString& NewValueText, FString& OutError)
	{
		if (!IsValid(Target))
		{
			OutError = TEXT("Target invalid");
			return false;
		}

		TArray<FString> Segments;
		ParsePathSegments(Path, Segments);
		if (Segments.Num() == 0)
		{
			OutError = TEXT("Invalid path");
			return false;
		}

		const FString LeafSeg = Segments.Pop();

		UObject* CurrentObject = nullptr;
		const UStruct* CurrentStruct = nullptr;
		void* CurrentContainer = nullptr;

		if (!ResolvePathContainerMutable(Target, Segments, CurrentObject, CurrentStruct, CurrentContainer) || !CurrentStruct)
		{
			OutError = TEXT("Path container invalid");
			return false;
		}

		FProperty* Prop = FindPropertyCaseInsensitive(CurrentStruct, LeafSeg);
		if (!Prop || !CanEditProperty(Prop))
		{
			OutError = TEXT("Property not editable");
			return false;
		}

		void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(CurrentContainer);

		if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
		{
			if (const UEnum* Enum = EnumProp->GetEnum())
			{
				for (int32 Idx = 0; Idx < Enum->NumEnums(); ++Idx)
				{
					if (Enum->GetDisplayNameTextByIndex(Idx).ToString().Equals(NewValueText, ESearchCase::IgnoreCase) ||
					    Enum->GetNameStringByIndex(Idx).Equals(NewValueText, ESearchCase::IgnoreCase))
					{
						EnumProp->GetUnderlyingProperty()->SetIntPropertyValue(ValuePtr, Enum->GetValueByIndex(Idx));
						return true;
					}
				}
			}
		}
		else if (const FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
		{
			if (const UEnum* Enum = ByteProp->GetIntPropertyEnum())
			{
				for (int32 Idx = 0; Idx < Enum->NumEnums(); ++Idx)
				{
					if (Enum->GetDisplayNameTextByIndex(Idx).ToString().Equals(NewValueText, ESearchCase::IgnoreCase) ||
					    Enum->GetNameStringByIndex(Idx).Equals(NewValueText, ESearchCase::IgnoreCase))
					{
						ByteProp->SetPropertyValue(ValuePtr, static_cast<uint8>(Enum->GetValueByIndex(Idx)));
						return true;
					}
				}
			}
		}

		const TCHAR* ImportResult = Prop->ImportText_Direct(*NewValueText, ValuePtr, CurrentObject, PPF_None);
		if (!ImportResult)
		{
			OutError = TEXT("Invalid value format");
			return false;
		}
		return true;
	}

	bool ToggleBoolValue(UObject* Target, FName Path)
	{
		if (!IsValid(Target))
		{
			return false;
		}

		TArray<FString> Segments;
		ParsePathSegments(Path, Segments);
		if (Segments.Num() == 0)
		{
			return false;
		}

		const FString LeafSeg = Segments.Pop();

		UObject* CurrentObject = nullptr;
		const UStruct* CurrentStruct = nullptr;
		void* CurrentContainer = nullptr;

		if (!ResolvePathContainerMutable(Target, Segments, CurrentObject, CurrentStruct, CurrentContainer) || !CurrentStruct)
		{
			return false;
		}

		if (FBoolProperty* BoolProp = CastField<FBoolProperty>(FindPropertyCaseInsensitive(CurrentStruct, LeafSeg)))
		{
			void* ValuePtr = BoolProp->ContainerPtrToValuePtr<void>(CurrentContainer);
			BoolProp->SetPropertyValue(ValuePtr, !BoolProp->GetPropertyValue(ValuePtr));
			return true;
		}
		return false;
	}

	bool ExecuteZeroParamFunction(UObject* Target, UFunction* Func)
	{
		if (!IsValid(Target) || !IsValid(Func) || Func->NumParms != 0)
		{
			return false;
		}
		Target->ProcessEvent(Func, nullptr);
		return true;
	}

	static FQuickWatchPropertyNode BuildNodeFromProperty(
		const FProperty* Prop,
		const void* ValuePtr,
		UObject* OwnerObj,
		const FString& FullPath,
		const FString& DisplayName,
		int32 Precision)
	{
		FQuickWatchPropertyNode Node;
		Node.Name = DisplayName;
		Node.FullPath = FullPath;
		Node.TypeName = GetFriendlyPropertyType(Prop);
		Node.Category = GetPropertyCategory(Prop);
		if (Node.Category.IsEmpty())
		{
			Node.Category = TEXT("General");
		}
		Node.bCanExpand = IsExpandableProperty(Prop);
		Node.bIsBool = (CastField<FBoolProperty>(Prop) != nullptr);
		Node.bCanEdit = CanEditProperty(Prop);
		Node.bIsNumeric = IsNumericProperty(Prop);
		Node.bIsReplicated = Prop->HasAnyPropertyFlags(CPF_Net);
		Node.bIsFeatured = IsQuickWatchFeatured(Prop);
		Node.bIsObjectRef = (CastField<FObjectPropertyBase>(Prop) != nullptr);

		if (const FArrayProperty* ArrProp = CastField<FArrayProperty>(Prop))
		{
			Node.bIsContainer = true;
			FScriptArrayHelper Helper(ArrProp, ValuePtr);
			Node.ContainerCount = Helper.Num();
		}
		else if (const FSetProperty* SetProp = CastField<FSetProperty>(Prop))
		{
			Node.bIsContainer = true;
			FScriptSetHelper Helper(SetProp, ValuePtr);
			Node.ContainerCount = Helper.Num();
		}
		else if (const FMapProperty* MapProp = CastField<FMapProperty>(Prop))
		{
			Node.bIsContainer = true;
			FScriptMapHelper Helper(MapProp, ValuePtr);
			Node.ContainerCount = Helper.Num();
		}

		ReadTypedProperty(Prop, ValuePtr, OwnerObj, Node.TypedValue, Precision);
		Node.FormattedValue = FormatTypedValue(Node.TypedValue, Precision);
		return Node;
	}

	void EnumerateObjectProperties(
		UObject* Target,
		const FString& BasePath,
		TArray<FQuickWatchPropertyNode>& OutNodes,
		bool bIncludeEngineProps,
		int32 Precision)
	{
		OutNodes.Reset();
		if (!IsValid(Target))
		{
			return;
		}

		for (UClass* Cls = Target->GetClass(); Cls; Cls = Cls->GetSuperClass())
		{
			if (!bIncludeEngineProps && IsEngineBasePackage(Cls))
			{
				break;
			}

			for (TFieldIterator<FProperty> It(Cls, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				const FProperty* Prop = *It;
				if (ShouldSkipInternalProperty(Prop))
				{
					continue;
				}

				const FString PropName = Prop->GetName();
				const FString FullPath = BasePath.IsEmpty() ? PropName : (BasePath + TEXT(".") + PropName);
				const void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(Target);
				OutNodes.Add(BuildNodeFromProperty(Prop, ValuePtr, Target, FullPath, PropName, Precision));
			}
		}
	}

	void ExpandPropertyPath(
		UObject* RootTarget,
		const FString& ParentPath,
		TArray<FQuickWatchPropertyNode>& OutChildren,
		bool bIncludeEngineProps,
		int32 Precision,
		int32 MaxContainerElements)
	{
		OutChildren.Reset();
		if (!IsValid(RootTarget))
		{
			return;
		}

		if (ParentPath.IsEmpty())
		{
			EnumerateObjectProperties(RootTarget, TEXT(""), OutChildren, bIncludeEngineProps, Precision);
			return;
		}

		TArray<FString> Segments;
		ParsePathSegments(FName(*ParentPath), Segments);
		if (Segments.Num() == 0)
		{
			return;
		}

		const FString LeafSeg = Segments.Last();
		const TArrayView<const FString> ContainerSegs = TArrayView<const FString>(Segments).LeftChop(1);

		UObject* CurrentObj = nullptr;
		const UStruct* CurrentStruct = nullptr;
		const void* CurrentContainer = nullptr;

		if (!ResolvePathContainer(RootTarget, ContainerSegs, CurrentObj, CurrentStruct, CurrentContainer) || !CurrentStruct)
		{
			return;
		}

		// Component check
		if (AActor* Actor = Cast<AActor>(CurrentObj))
		{
			if (UActorComponent* Comp = FindComponentByQuery(Actor, LeafSeg))
			{
				EnumerateObjectProperties(Comp, ParentPath, OutChildren, bIncludeEngineProps, Precision);
				return;
			}
		}

		FProperty* Prop = FindPropertyCaseInsensitive(CurrentStruct, LeafSeg);
		if (!Prop)
		{
			return;
		}

		const void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(CurrentContainer);

		if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
		{
			if (UObject* NextObj = ObjProp->GetObjectPropertyValue(ValuePtr))
			{
				if (IsValid(NextObj))
				{
					EnumerateObjectProperties(NextObj, ParentPath, OutChildren, bIncludeEngineProps, Precision);
				}
			}
		}
		else if (const FStructProperty* StructProp = CastField<FStructProperty>(Prop))
		{
			if (StructProp->Struct)
			{
				for (TFieldIterator<FProperty> It(StructProp->Struct); It; ++It)
				{
					const FProperty* ChildProp = *It;
					if (!ChildProp) continue;
					const FString ChildName = ChildProp->GetName();
					const FString ChildPath = ParentPath + TEXT(".") + ChildName;
					const void* ChildPtr = ChildProp->ContainerPtrToValuePtr<void>(ValuePtr);
					OutChildren.Add(BuildNodeFromProperty(ChildProp, ChildPtr, CurrentObj, ChildPath, ChildName, Precision));
				}
			}
		}
		else if (const FArrayProperty* ArrProp = CastField<FArrayProperty>(Prop))
		{
			FScriptArrayHelper Helper(ArrProp, ValuePtr);
			const int32 Limit = FMath::Min(Helper.Num(), MaxContainerElements);
			for (int32 Idx = 0; Idx < Limit; ++Idx)
			{
				const FString ElemName = FString::Printf(TEXT("[%d]"), Idx);
				const FString ElemPath = ParentPath + ElemName;
				OutChildren.Add(BuildNodeFromProperty(ArrProp->Inner, Helper.GetElementPtr(Idx), CurrentObj, ElemPath, ElemName, Precision));
			}
		}
		else if (const FSetProperty* SetProp = CastField<FSetProperty>(Prop))
		{
			FScriptSetHelper Helper(SetProp, ValuePtr);
			int32 Added = 0;
			for (int32 Idx = 0; Idx < Helper.GetMaxIndex() && Added < MaxContainerElements; ++Idx)
			{
				if (!Helper.IsValidIndex(Idx)) continue;
				const FString ElemName = FString::Printf(TEXT("{%d}"), Added);
				const FString ElemPath = ParentPath + ElemName;
				OutChildren.Add(BuildNodeFromProperty(SetProp->ElementProp, Helper.GetElementPtr(Idx), CurrentObj, ElemPath, ElemName, Precision));
				++Added;
			}
		}
		else if (const FMapProperty* MapProp = CastField<FMapProperty>(Prop))
		{
			FScriptMapHelper Helper(MapProp, ValuePtr);
			int32 Added = 0;
			for (int32 Idx = 0; Idx < Helper.GetMaxIndex() && Added < MaxContainerElements; ++Idx)
			{
				if (!Helper.IsValidIndex(Idx)) continue;
				const FString KeyStr = FormatSingleProperty(MapProp->KeyProp, Helper.GetKeyPtr(Idx), CurrentObj, Precision, 1);
				const FString ElemName = FString::Printf(TEXT("[%s]"), *KeyStr);
				const FString ElemPath = ParentPath + ElemName;
				OutChildren.Add(BuildNodeFromProperty(MapProp->ValueProp, Helper.GetValuePtr(Idx), CurrentObj, ElemPath, ElemName, Precision));
				++Added;
			}
		}
	}

	FQuickWatchFunctionInfo DescribeFunction(UFunction* Func)
	{
		FQuickWatchFunctionInfo Info;
		if (!IsValid(Func))
		{
			return Info;
		}

		Info.WeakFunction = Func;
		Info.FunctionName = Func->GetFName();
		Info.OwningClassName = Func->GetOwnerClass() ? Func->GetOwnerClass()->GetName() : TEXT("<None>");
		Info.Category = GetFunctionCategory(Func);
		if (Info.Category.IsEmpty())
		{
			Info.Category = TEXT("General");
		}

		Info.bIsBlueprintCallable = Func->HasAnyFunctionFlags(FUNC_BlueprintCallable);
		Info.bIsBlueprintPure = Func->HasAnyFunctionFlags(FUNC_BlueprintPure);
		Info.bIsConst = Func->HasAnyFunctionFlags(FUNC_Const);
		Info.bIsNative = Func->HasAnyFunctionFlags(FUNC_Native);
		Info.bIsNet = Func->HasAnyFunctionFlags(FUNC_Net);
		Info.bIsZeroParamCallable = (Func->NumParms == 0) &&
			!Func->HasAnyFunctionFlags(FUNC_Static | FUNC_Delegate | FUNC_MulticastDelegate | FUNC_UbergraphFunction | FUNC_EditorOnly);

		TArray<FString> Flags;
		if (Info.bIsBlueprintCallable) Flags.Add(TEXT("BlueprintCallable"));
		if (Info.bIsBlueprintPure) Flags.Add(TEXT("BlueprintPure"));
		if (Info.bIsConst) Flags.Add(TEXT("Const"));
		if (Info.bIsNative) Flags.Add(TEXT("Native"));
		if (Func->HasAnyFunctionFlags(FUNC_BlueprintEvent)) Flags.Add(TEXT("BlueprintEvent"));
		if (Func->HasAnyFunctionFlags(FUNC_NetServer)) Flags.Add(TEXT("ServerRPC"));
		if (Func->HasAnyFunctionFlags(FUNC_NetClient)) Flags.Add(TEXT("ClientRPC"));
		if (Func->HasAnyFunctionFlags(FUNC_NetMulticast)) Flags.Add(TEXT("MulticastRPC"));
		if (Func->HasAnyFunctionFlags(FUNC_Exec)) Flags.Add(TEXT("Exec"));
		if (Func->HasAnyFunctionFlags(FUNC_Static)) Flags.Add(TEXT("Static"));
		Info.FlagsSummary = FString::Join(Flags, TEXT(", "));

		for (TFieldIterator<FProperty> It(Func); It; ++It)
		{
			const FProperty* ParamProp = *It;
			if (!ParamProp || !ParamProp->HasAnyPropertyFlags(CPF_Parm))
			{
				continue;
			}

			FQuickWatchFunctionParamInfo PInfo;
			PInfo.Name = ParamProp->GetName();
			PInfo.TypeName = GetFriendlyPropertyType(ParamProp);
			PInfo.bIsReturn = ParamProp->HasAnyPropertyFlags(CPF_ReturnParm);
			PInfo.bIsOut = ParamProp->HasAnyPropertyFlags(CPF_OutParm) && !PInfo.bIsReturn;
			PInfo.bIsRef = ParamProp->HasAnyPropertyFlags(CPF_ReferenceParm);

			if (PInfo.bIsReturn)
			{
				Info.ReturnTypeName = PInfo.TypeName;
			}
			else if (PInfo.bIsOut)
			{
				Info.Outputs.Add(MoveTemp(PInfo));
			}
			else
			{
				Info.Inputs.Add(MoveTemp(PInfo));
			}
		}

		return Info;
	}

	void EnumerateClassFunctions(
		const UClass* Cls,
		TArray<FQuickWatchFunctionInfo>& OutFunctions,
		bool bIncludeEngineFunctions)
	{
		OutFunctions.Reset();
		if (!IsValid(Cls))
		{
			return;
		}

		TSet<FName> SeenNames;
		for (const UClass* CurCls = Cls; CurCls; CurCls = CurCls->GetSuperClass())
		{
			if (!bIncludeEngineFunctions && IsEngineBasePackage(CurCls))
			{
				break;
			}

			for (TFieldIterator<UFunction> It(CurCls, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				UFunction* Func = *It;
				if (!IsValid(Func) || Func->HasAnyFunctionFlags(FUNC_UbergraphFunction | FUNC_Delegate | FUNC_MulticastDelegate))
				{
					continue;
				}
				if (SeenNames.Contains(Func->GetFName()))
				{
					continue;
				}
				SeenNames.Add(Func->GetFName());
				OutFunctions.Add(DescribeFunction(Func));
			}
		}

		OutFunctions.Sort([](const FQuickWatchFunctionInfo& A, const FQuickWatchFunctionInfo& B)
		{
			return A.FunctionName.FastLess(B.FunctionName);
		});
	}

	FQuickWatchObjectSnapshot CaptureObjectSnapshot(
		UObject* Target,
		const FString& SnapshotName,
		bool bIncludeEngineProps,
		int32 Precision)
	{
		FQuickWatchObjectSnapshot Snap;
		Snap.CapturedTimestamp = FPlatformTime::Seconds();
		Snap.ObjectDesc = FQuickWatchObjectDescriptor::FromObject(Target);
		Snap.SnapshotName = SnapshotName.IsEmpty()
			? FString::Printf(TEXT("%s @ %.2fs"), *Snap.ObjectDesc.DisplayLabel, Snap.CapturedTimestamp)
			: SnapshotName;

		if (!IsValid(Target))
		{
			return Snap;
		}

		TArray<FQuickWatchPropertyNode> Nodes;
		EnumerateObjectProperties(Target, TEXT(""), Nodes, bIncludeEngineProps, Precision);
		for (const FQuickWatchPropertyNode& Node : Nodes)
		{
			FQuickWatchSnapshotProperty SP;
			SP.PropertyPath = Node.FullPath;
			SP.TypeName = Node.TypeName;
			SP.FormattedValue = Node.FormattedValue;
			SP.TypedValue = Node.TypedValue;
			SP.bIsContainer = Node.bIsContainer;
			SP.bIsObjectRef = Node.bIsObjectRef;
			SP.bIsReplicated = Node.bIsReplicated;
			Snap.Properties.Add(Node.FullPath, MoveTemp(SP));
		}

		if (AActor* Actor = Cast<AActor>(Target))
		{
			for (UActorComponent* Comp : Actor->GetComponents())
			{
				if (IsValid(Comp))
				{
					Snap.ComponentNames.Add(FString::Printf(TEXT("%s (%s)"), *Comp->GetName(), *Comp->GetClass()->GetName()));
				}
			}
			Snap.ComponentNames.Sort();
		}

		return Snap;
	}

	FQuickWatchObjectDiffResult CompareSnapshots(
		const FQuickWatchObjectSnapshot& Left,
		const FQuickWatchObjectSnapshot& Right)
	{
		FQuickWatchObjectDiffResult Result;
		Result.LeftLabel = Left.SnapshotName;
		Result.RightLabel = Right.SnapshotName;
		Result.LeftClassName = Left.ObjectDesc.ClassName;
		Result.RightClassName = Right.ObjectDesc.ClassName;
		Result.bSameClass = Left.ObjectDesc.ClassName.Equals(Right.ObjectDesc.ClassName, ESearchCase::IgnoreCase);

		TSet<FString> AllKeys;
		for (const auto& Pair : Left.Properties) AllKeys.Add(Pair.Key);
		for (const auto& Pair : Right.Properties) AllKeys.Add(Pair.Key);

		TArray<FString> SortedKeys = AllKeys.Array();
		SortedKeys.Sort();

		for (const FString& Key : SortedKeys)
		{
			const FQuickWatchSnapshotProperty* LProp = Left.Properties.Find(Key);
			const FQuickWatchSnapshotProperty* RProp = Right.Properties.Find(Key);

			FQuickWatchDiffEntry Entry;
			Entry.PropertyPath = Key;

			if (LProp && RProp)
			{
				Entry.TypeName = LProp->TypeName;
				Entry.LeftValue = LProp->FormattedValue;
				Entry.RightValue = RProp->FormattedValue;
				Entry.bIsContainer = LProp->bIsContainer || RProp->bIsContainer;
				Entry.bIsObjectRef = LProp->bIsObjectRef || RProp->bIsObjectRef;

				const bool bSame = LProp->TypedValue.IsValidValue() && RProp->TypedValue.IsValidValue()
					? LProp->TypedValue.EqualsTyped(RProp->TypedValue)
					: (LProp->FormattedValue == RProp->FormattedValue);

				Entry.Status = bSame ? EQuickWatchDiffStatus::Matching : EQuickWatchDiffStatus::Different;
				if (bSame) ++Result.MatchingCount;
				else ++Result.DifferentCount;
			}
			else if (LProp)
			{
				Entry.TypeName = LProp->TypeName;
				Entry.LeftValue = LProp->FormattedValue;
				Entry.RightValue = TEXT("<Missing>");
				Entry.bIsContainer = LProp->bIsContainer;
				Entry.bIsObjectRef = LProp->bIsObjectRef;
				Entry.Status = EQuickWatchDiffStatus::OnlyInLeft;
				++Result.MissingCount;
			}
			else if (RProp)
			{
				Entry.TypeName = RProp->TypeName;
				Entry.LeftValue = TEXT("<Missing>");
				Entry.RightValue = RProp->FormattedValue;
				Entry.bIsContainer = RProp->bIsContainer;
				Entry.bIsObjectRef = RProp->bIsObjectRef;
				Entry.Status = EQuickWatchDiffStatus::OnlyInRight;
				++Result.MissingCount;
			}

			Result.Entries.Add(MoveTemp(Entry));
		}

		// Compare components
		TSet<FString> LeftComps(Left.ComponentNames);
		TSet<FString> RightComps(Right.ComponentNames);
		TSet<FString> AllComps = LeftComps.Union(RightComps);
		TArray<FString> SortedComps = AllComps.Array();
		SortedComps.Sort();

		for (const FString& CompStr : SortedComps)
		{
			const bool bInL = LeftComps.Contains(CompStr);
			const bool bInR = RightComps.Contains(CompStr);
			FQuickWatchDiffEntry Entry;
			Entry.PropertyPath = FString::Printf(TEXT("[Component] %s"), *CompStr);
			Entry.TypeName = TEXT("Component");
			Entry.bIsComponent = true;
			Entry.LeftValue = bInL ? TEXT("Present") : TEXT("<Missing>");
			Entry.RightValue = bInR ? TEXT("Present") : TEXT("<Missing>");
			if (bInL && bInR)
			{
				Entry.Status = EQuickWatchDiffStatus::Matching;
				++Result.MatchingCount;
			}
			else if (bInL)
			{
				Entry.Status = EQuickWatchDiffStatus::OnlyInLeft;
				++Result.MissingCount;
			}
			else
			{
				Entry.Status = EQuickWatchDiffStatus::OnlyInRight;
				++Result.MissingCount;
			}
			Result.Entries.Add(MoveTemp(Entry));
		}

		return Result;
	}

	FQuickWatchObjectDiffResult CompareObjects(
		UObject* LeftObj,
		UObject* RightObj,
		bool bIncludeEngineProps,
		int32 Precision)
	{
		const FQuickWatchObjectSnapshot LeftSnap = CaptureObjectSnapshot(LeftObj, IsValid(LeftObj) ? LeftObj->GetName() : TEXT("<Invalid>"), bIncludeEngineProps, Precision);
		const FQuickWatchObjectSnapshot RightSnap = CaptureObjectSnapshot(RightObj, IsValid(RightObj) ? RightObj->GetName() : TEXT("<Invalid>"), bIncludeEngineProps, Precision);
		return CompareSnapshots(LeftSnap, RightSnap);
	}

	bool IsBlueprintProperty(const FProperty* Prop)
	{
		if (!Prop)
		{
			return false;
		}
		if (const UClass* OwnerClass = Prop->GetOwnerClass())
		{
#if WITH_EDITORONLY_DATA
			if (OwnerClass->ClassGeneratedBy != nullptr)
			{
				return true;
			}
#endif
			return OwnerClass->HasAnyClassFlags(CLASS_CompiledFromBlueprint);
		}
		if (const UStruct* OwnerStruct = Prop->GetOwnerStruct())
		{
			return OwnerStruct->GetOutermost() && !OwnerStruct->GetOutermost()->GetName().StartsWith(TEXT("/Script/"));
		}
		return false;
	}

	static void DumpPropertyRecursiveInternal(
		UObject* RootTarget,
		const FString& CurrentPath,
		int32 Depth,
		int32 MaxDepth,
		int32 Precision,
		int32 MaxElementsPerContainer,
		int32& InOutLineCount,
		FString& OutText)
	{
		constexpr int32 MaxTotalLines = 250;
		if (Depth > MaxDepth || InOutLineCount >= MaxTotalLines)
		{
			return;
		}

		TArray<FQuickWatchPropertyNode> Children;
		ExpandPropertyPath(RootTarget, CurrentPath, Children, false, Precision, MaxElementsPerContainer);

		const FString Indent = FString::ChrN(Depth * 2, TEXT(' '));
		for (const FQuickWatchPropertyNode& Child : Children)
		{
			if (InOutLineCount >= MaxTotalLines)
			{
				OutText += Indent + TEXT("... (truncated)\n");
				return;
			}

			OutText += FString::Printf(TEXT("%s%s (%s) = %s\n"), *Indent, *Child.Name, *Child.TypeName, *Child.FormattedValue);
			++InOutLineCount;

			if (Child.bCanExpand && Depth < MaxDepth && !Child.FullPath.IsEmpty())
			{
				DumpPropertyRecursiveInternal(
					RootTarget,
					Child.FullPath,
					Depth + 1,
					MaxDepth,
					Precision,
					MaxElementsPerContainer,
					InOutLineCount,
					OutText);
			}
		}
	}

	FString DumpPropertyRecursive(
		UObject* RootTarget,
		const FString& PropertyPath,
		int32 MaxDepth,
		int32 Precision,
		int32 MaxElementsPerContainer)
	{
		if (!IsValid(RootTarget))
		{
			return TEXT("<Invalid Target>");
		}

		const FString TopValue = ReadValue(RootTarget, FName(*PropertyPath), Precision);
		FString Output = FString::Printf(TEXT("=== QuickWatch Dump: %s.%s ===\n%s = %s\n"),
			*RootTarget->GetName(),
			*PropertyPath,
			*PropertyPath,
			*TopValue);

		int32 LineCount = 2;
		DumpPropertyRecursiveInternal(
			RootTarget,
			PropertyPath,
			1,
			FMath::Clamp(MaxDepth, 1, 6),
			Precision,
			MaxElementsPerContainer,
			LineCount,
			Output);

		return Output;
	}
}
