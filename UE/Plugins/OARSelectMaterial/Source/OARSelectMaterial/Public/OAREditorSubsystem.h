/**
* Import Post処理 for OAR   by Fumi.Iseki
*
*          ver1.1.0  2024/02/26
**/

#pragma once

#define  MATERIAL_BASE64_SIZE       32
#define  MATERIAL_PARAMS_SIZE       24
#define  MATERIAL_PARAMS_KIND       (MATERIAL_PARAMS_SIZE - 1)
#define  MATERIAL_NAME_PREFIX       "MATERIAL_"     // OAR 用のマテリアル名: MATERIAL_[テクスチャ名]_[パラメータ(Base64 32文字)]

#define  MATERIAL_SHADER_TREE       "/OARSelectMaterial/Material/OAR_Tree"
#define  MATERIAL_SHADER_EARTH      "/OARSelectMaterial/Material/OAR_Earth"
#define  MATERIAL_SHADER_GENERAL    "/OARSelectMaterial/Material/OAR_General"
#define  MATERIAL_SHADER_TRANS      "/OARSelectMaterial/Material/OAR_Trans"
#define  MATERIAL_SHADER_CUTOFF     "/OARSelectMaterial/Material/OAR_Trans"

#define  OBJ_PHANTOM_PREFIX         "UNC_"
#define  OBJ_COLLIDER_PREFIX        "UCP_"

// インポート元の形式の判定に使う UE 5.7 のクラスとパス（クラスが見つからない場合は判定不能として元のマテリアルを保持する）
#define  INTERCHANGE_OBJ_TRANSLATOR     "/Script/InterchangeImport.InterchangeOBJTranslator"
#define  INTERCHANGE_FBX_TRANSLATOR     "/Script/InterchangeImport.InterchangeFbxTranslator"
#define  INTERCHANGE_GLTF_TRANSLATOR    "/Script/InterchangeImport.InterchangeGLTFTranslator"
#define  INTERCHANGE_GLTF_PIPELINE      "/Script/InterchangePipelines.InterchangeGLTFPipeline"
#define  INTERCHANGE_GLTF_MATERIAL_DIR  "/InterchangeAssets/gltf/"


#include "CoreMinimal.h"
#include "EditorSubsystem.h"
#include "Subsystems/ImportSubsystem.h"
#include "StaticMeshEditorSubsystem.h"

#include "OAREditorSubsystem.generated.h"


// インポート元の形式の判定結果
enum class EOARImportCheck : uint8
{
	Replace,        // OBJ/FBX: OAR 用のマテリアルに差し替える
	KeepGltf,       // glTF/GLB であることが明確: UE 標準のマテリアルを保持する（正常な経路）
	KeepUnknown,    // 形式不明，矛盾，元ファイルの欠損など: 元のマテリアルを保持する
};


/**
 * OARSELECTMATERIAL_API
 */
UCLASS()
class OARSELECTMATERIAL_API UOAREditorSubsystem : public UEditorSubsystem
{
	GENERATED_BODY()

private:
    float colorRed      = 0.0f;
    float colorGreen    = 0.0f;
    float colorBlue     = 0.0f;
    float transparent   = 1.0f;  //
    float cutoff        = 0.0f;
    float shininess     = 0.0f;
    float glow          = 0.0f;
    float bright        = 0.0f;
    float light         = 0.0f;
    int   alphaMode     = 0;     // 0: NONE, 1: BLENDING, 2: MASKING, 3: EMISSIVE
    bool  hasAlpha      = false;
//  float shiftU        = 0.0f;
//  float shiftV        = 0.0f;
//  float scaleU        = 1.0f;
//  float scaleV        = 1.0f;
//  float rotate        = 0.0f;
    char  kind          = 'O';   // O: Object, T: Tree, G: Grass, E: Earth

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	FDelegateHandle OnAssetPostImportHandle;
	void OnAssetPostImport(UFactory* Factory, UObject* CreatedObject);

	UMaterialInterface* SelectMaterialInterface();

	FString GetTexturePath(FString mtl_path, FString mtl_name);
	bool    GetTextureParams(FString mtl_name);		// OAR 用の有効なパラメータを取得できた場合だけ true（失敗時はメンバを変更しない）
	EOARImportCheck CheckImportFormat(UFactory* Factory, UStaticMesh* mesh, FString& reason);	// インポート元の形式の判定（差し替えるのは Replace の場合だけ）
};
