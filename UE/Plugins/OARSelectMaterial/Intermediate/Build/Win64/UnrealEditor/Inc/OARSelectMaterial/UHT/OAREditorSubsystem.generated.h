// Copyright Epic Games, Inc. All Rights Reserved.
/*===========================================================================
	Generated code exported from UnrealHeaderTool.
	DO NOT modify this manually! Edit the corresponding .h files instead!
===========================================================================*/

// IWYU pragma: private, include "OAREditorSubsystem.h"

#ifdef OARSELECTMATERIAL_OAREditorSubsystem_generated_h
#error "OAREditorSubsystem.generated.h already included, missing '#pragma once' in OAREditorSubsystem.h"
#endif
#define OARSELECTMATERIAL_OAREditorSubsystem_generated_h

#include "UObject/ObjectMacros.h"
#include "UObject/ScriptMacros.h"

PRAGMA_DISABLE_DEPRECATION_WARNINGS

// ********** Begin Class UOAREditorSubsystem ******************************************************
struct Z_Construct_UClass_UOAREditorSubsystem_Statics;
OARSELECTMATERIAL_API UClass* Z_Construct_UClass_UOAREditorSubsystem_NoRegister();

#define FID_HostProject_Plugins_OARSelectMaterial_Source_OARSelectMaterial_Public_OAREditorSubsystem_h_54_INCLASS_NO_PURE_DECLS \
private: \
	static void StaticRegisterNativesUOAREditorSubsystem(); \
	friend struct ::Z_Construct_UClass_UOAREditorSubsystem_Statics; \
	static UClass* GetPrivateStaticClass(); \
	friend OARSELECTMATERIAL_API UClass* ::Z_Construct_UClass_UOAREditorSubsystem_NoRegister(); \
public: \
	DECLARE_CLASS2(UOAREditorSubsystem, UEditorSubsystem, COMPILED_IN_FLAGS(0), CASTCLASS_None, TEXT("/Script/OARSelectMaterial"), Z_Construct_UClass_UOAREditorSubsystem_NoRegister) \
	DECLARE_SERIALIZER(UOAREditorSubsystem)


#define FID_HostProject_Plugins_OARSelectMaterial_Source_OARSelectMaterial_Public_OAREditorSubsystem_h_54_ENHANCED_CONSTRUCTORS \
	/** Standard constructor, called after all reflected properties have been initialized */ \
	NO_API UOAREditorSubsystem(); \
	/** Deleted move- and copy-constructors, should never be used */ \
	UOAREditorSubsystem(UOAREditorSubsystem&&) = delete; \
	UOAREditorSubsystem(const UOAREditorSubsystem&) = delete; \
	DECLARE_VTABLE_PTR_HELPER_CTOR(NO_API, UOAREditorSubsystem); \
	DEFINE_VTABLE_PTR_HELPER_CTOR_CALLER(UOAREditorSubsystem); \
	DEFINE_DEFAULT_CONSTRUCTOR_CALL(UOAREditorSubsystem) \
	NO_API virtual ~UOAREditorSubsystem();


#define FID_HostProject_Plugins_OARSelectMaterial_Source_OARSelectMaterial_Public_OAREditorSubsystem_h_51_PROLOG
#define FID_HostProject_Plugins_OARSelectMaterial_Source_OARSelectMaterial_Public_OAREditorSubsystem_h_54_GENERATED_BODY \
PRAGMA_DISABLE_DEPRECATION_WARNINGS \
public: \
	FID_HostProject_Plugins_OARSelectMaterial_Source_OARSelectMaterial_Public_OAREditorSubsystem_h_54_INCLASS_NO_PURE_DECLS \
	FID_HostProject_Plugins_OARSelectMaterial_Source_OARSelectMaterial_Public_OAREditorSubsystem_h_54_ENHANCED_CONSTRUCTORS \
private: \
PRAGMA_ENABLE_DEPRECATION_WARNINGS


class UOAREditorSubsystem;

// ********** End Class UOAREditorSubsystem ********************************************************

#undef CURRENT_FILE_ID
#define CURRENT_FILE_ID FID_HostProject_Plugins_OARSelectMaterial_Source_OARSelectMaterial_Public_OAREditorSubsystem_h

PRAGMA_ENABLE_DEPRECATION_WARNINGS
