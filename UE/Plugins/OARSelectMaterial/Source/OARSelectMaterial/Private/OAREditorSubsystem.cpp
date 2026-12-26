/**
* Import Post処理 for OAR   by Fumi.Iseki
*                                  v1.3.0 
*/

#include "OAREditorSubsystem.h"
#include "Subsystems/ImportSubsystem.h"
#include "EditorFramework/AssetImportData.h"
#include "Factories/FbxFactory.h"
#include "Factories/FbxAssetImportData.h"
#include "InterchangeAssetImportData.h"
#include "InterchangeManager.h"
#include "InterchangeSourceData.h"
#include "InterchangeTranslatorBase.h"
#include "Materials/MaterialInstance.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogOARSelectMaterial, Log, All);


void UOAREditorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	//
	if (GEditor != NULL) {
		UImportSubsystem* ImportSubsystem = GEditor->GetEditorSubsystem<UImportSubsystem>();
		if (ImportSubsystem != NULL) {
			OnAssetPostImportHandle = ImportSubsystem->OnAssetPostImport.AddUObject(this, &UOAREditorSubsystem::OnAssetPostImport);
		}
	}
}


void UOAREditorSubsystem::Deinitialize()
{
	if (GEditor != NULL) {
		UImportSubsystem* ImportSubsystem = GEditor->GetEditorSubsystem<UImportSubsystem>();
		if (ImportSubsystem != NULL) {
			ImportSubsystem->OnAssetPostImport.Remove(OnAssetPostImportHandle);
		}
	}
	Super::Deinitialize();
}


void UOAREditorSubsystem::OnAssetPostImport(UFactory* Factory, UObject* CreatedObject)
{
	if (CreatedObject != NULL) {
		FString class_name = CreatedObject->GetClass()->GetName();

		// Static Mesh
		if (class_name.Equals(FString(TEXT("StaticMesh")))) {
			UStaticMesh* mesh = Cast<UStaticMesh>(CreatedObject);
			FString mesh_name = mesh->GetName();
			//UE_LOG(LogTemp, Log, TEXT("UOAREditorSubsystem: Processing for %s"), *mesh_name);

			// ファントム処理（インポート元の形式に関係なく行う）
			if (mesh_name.Find(FString(TEXT(OBJ_PHANTOM_PREFIX))) == 0) {
				UStaticMeshEditorSubsystem* MeshSubsystem = GEditor->GetEditorSubsystem<UStaticMeshEditorSubsystem>();
				if (MeshSubsystem != NULL) {
					MeshSubsystem->RemoveCollisions(mesh);
				}
			}

			// インポート元の形式の判定（メッシュごとに1回）．
			// glTF/GLB は UE 標準のインポータが作ったマテリアル（PBR，Unlit，透過）を保持する．判定できない場合も保持する．
			FString reason;
			EOARImportCheck check = CheckImportFormat(Factory, mesh, reason);
			if (check == EOARImportCheck::KeepGltf) {
				// 正常な経路なので通常は表示しない
				UE_LOG(LogOARSelectMaterial, Verbose, TEXT("%s: materials are kept (glTF/GLB: %s)"), *mesh_name, *reason);
				return;
			}
			if (check != EOARImportCheck::Replace) {
				// 形式不明，矛盾，元ファイルの欠損など．調査できるように表示する
				UE_LOG(LogOARSelectMaterial, Log, TEXT("%s: materials are kept (%s)"), *mesh_name, *reason);
				return;
			}
			UE_LOG(LogOARSelectMaterial, Verbose, TEXT("%s: materials are processed (%s)"), *mesh_name, *reason);

			// マテリアルスロットの走査（途中に NULL のスロットがあっても後続を処理する）
			int32 num_slots = mesh->GetStaticMaterials().Num();
			for (int32 slot = 0; slot < num_slots; slot++) {
				UMaterialInterface* mtlif = mesh->GetMaterial(slot);
				if (mtlif == NULL) continue;
				FString mtl_name = mtlif->GetName();
				//
				// パラメータの復元．OAR 用の有効なパラメータが無いマテリアルは変更しない
				if (!GetTextureParams(mtl_name)) continue;

				// マテリアルの選択
				UMaterialInterface* new_mtlif = SelectMaterialInterface();
				if (new_mtlif == NULL) continue;
				mesh->SetMaterial(slot, new_mtlif);		// Static Materialを登録

				// パラメータの適用
				UMaterialInstanceDynamic* material = UMaterialInstanceDynamic::Create(new_mtlif, mesh);
				if (material != NULL) {
					// Texture
					FString mtl_path = mtlif->GetPathName();
					FString texture_path = GetTexturePath(mtl_path, mtl_name);
					UTexture* texture = Cast<UTexture>(StaticLoadObject(UTexture::StaticClass(), NULL, *texture_path));
					if (texture != NULL) {
						material->SetTextureParameterValue(FName(TEXT("Texture")), texture);
					}
					// Some Parameters
					material->SetVectorParameterValue(FName(TEXT("BaseColor")), FLinearColor(colorRed, colorGreen, colorBlue));
					material->SetScalarParameterValue(FName(TEXT("Transparent")), transparent);
					material->SetScalarParameterValue(FName(TEXT("Cutoff")), cutoff);
					material->SetScalarParameterValue(FName(TEXT("Shininess")), shininess);
					material->SetScalarParameterValue(FName(TEXT("Glow")), glow);
					material->SetScalarParameterValue(FName(TEXT("Bright")), bright);
					material->SetScalarParameterValue(FName(TEXT("Light")),light);
					// Setup
					mesh->SetMaterial(slot, material);
				}
			}
		}

		// Material or MaterialInstanceConstant
		else if (CreatedObject->GetName().Find(FString(TEXT("MATERIAL_"))) == 0) {
			if (class_name.Equals(FString(TEXT("MaterialInstanceConstant")))) {
				//UE_LOG(LogTemp, Log, TEXT("Material Instance = %s"), *(CreatedObject->GetName()));
			}
			else if (class_name.Equals(FString(TEXT("Material")))) {
				//UE_LOG(LogTemp, Log, TEXT("Material = %s"), *(CreatedObject->GetName()));
			}
		}

		// Texture2D
		else if (class_name.Equals(FString(TEXT("Texture2D")))) {
			//UE_LOG(LogTemp, Log, TEXT("Texture2D = %s"), *(CreatedObject->GetName()));
		}
	}
}


FString UOAREditorSubsystem::GetTexturePath(FString mtl_path, FString mtl_name)
{
	FString _txpath = mtl_path.Left(mtl_path.Find(mtl_name));
	FString _txname = FString(TEXT("00000000-0000-0000-0000-000000000000"));
	//
	int32 _stt_name = mtl_name.Find(TEXT("_"));
	int32 _end_name = mtl_name.Find(TEXT("_"), ESearchCase::CaseSensitive, ESearchDir::FromEnd, mtl_name.Len());

	int32 _len_txname = _end_name - _stt_name - 1;
	if (_len_txname > 0) {
		_txname = mtl_name.Left(_end_name).Right(_len_txname);
	}
	FString texture_name = _txpath + FString(TEXT("TEX_")) + _txname;

	return texture_name;
}


/**
  マテリアル名 MATERIAL_[テクスチャ名]_[パラメータ] からパラメータを復元する．
  OAR 用の有効なパラメータを取得できた場合だけメンバに設定して true を返す．
  失敗した場合はメンバを変更せずに false を返す（前回のマテリアルの値を使わないこと）．
*/
bool  UOAREditorSubsystem::GetTextureParams(FString mtl_name)
{
	// OAR 用の名前か
	FString _prefix = FString(TEXT(MATERIAL_NAME_PREFIX));
	if (!mtl_name.StartsWith(_prefix, ESearchCase::CaseSensitive)) return false;

	// テクスチャ名とパラメータの区切り（テクスチャ名は1文字以上．地形の名前には _ が含まれ得る）
	int32 _name_end = mtl_name.Find(TEXT("_"), ESearchCase::CaseSensitive, ESearchDir::FromEnd, mtl_name.Len());
	if (_name_end <= _prefix.Len()) return false;
	FString _params_str = mtl_name.Right(mtl_name.Len() - _name_end - 1);

	if (_params_str.Len() != MATERIAL_BASE64_SIZE) return false;
	// Base64 の文字（/ は出力側で - に置き換えられている）以外を含む名前は対象外
	for (int32 i = 0; i < _params_str.Len(); i++) {
		TCHAR c = _params_str[i];
		if (!((c >= TEXT('A') && c <= TEXT('Z')) || (c >= TEXT('a') && c <= TEXT('z')) ||
		      (c >= TEXT('0') && c <= TEXT('9')) || c == TEXT('+') || c == TEXT('-'))) return false;
	}
	_params_str = _params_str.Replace(TEXT("-"), TEXT("/"));
	//UE_LOG(LogTemp, Log, TEXT("params = %s"), *_params_str);

	TArray<uint8> dec;
	if (!FBase64::Decode(_params_str, dec)) return false;
	if (dec.Num() != MATERIAL_PARAMS_SIZE) return false;

	// 種別（O: Object, T: Tree, G: Grass, E: Earth）．それ以外は対象外
	char _kind = (char)dec[MATERIAL_PARAMS_KIND];
	if (_kind != 'O' && _kind != 'T' && _kind != 'G' && _kind != 'E') return false;

	// 以下，すべての確認を通った後でだけメンバを更新する
    colorRed    = 1.0f - (float)dec[0] / 255.0f;
    colorGreen  = 1.0f - (float)dec[1] / 255.0f;
    colorBlue   = 1.0f - (float)dec[2] / 255.0f;
    transparent = 1.0f - (float)dec[3] / 255.0f;
    cutoff      = (float)dec[4] / 255.0f;
    shininess   = (float)dec[5] / 255.0f;
    glow        = (float)dec[6] / 255.0f;
    bright      = (float)dec[7] / 255.0f;
    light       = (float)dec[8] / 255.0f;
    alphaMode   = (int)dec[9]/10;           // 0: NONE, 1: BLENDING, 2: MASKING, 3: EMISSIVE
    int has_alp = (int)dec[9]%10;           // 0: No, 1: YES
    /*
    short[] tmp = new short[1];
    Buffer.BlockCopy(dec, 13, tmp, 0, 2);
    shiftU      = (float)tmp[0] / 2000.0f;
    Buffer.BlockCopy(dec, 15, tmp, 0, 2);
    shiftV      = (float)tmp[0] / 2000.0f;
    Buffer.BlockCopy(dec, 17, tmp, 0, 2);
    scaleU      = (float)tmp[0] / 100.0f;
    Buffer.BlockCopy(dec, 19, tmp, 0, 2);
    scaleV      = (float)tmp[0] / 100.0f;
    Buffer.BlockCopy(dec, 21, tmp, 0, 2);
    rotate      = (float)tmp[0] / 2000.0f;
    */
    kind = _kind;

	if (cutoff > 0.9f) cutoff = 0.9f;
    if (has_alp == 1) hasAlpha = true;
    else              hasAlpha = false;
	return true;
}


/**
  Aito Select for Material
*/
UMaterialInterface* UOAREditorSubsystem::SelectMaterialInterface()
{
	UMaterialInterface* mtlif = NULL;

	if (kind == 'T' || kind == 'G') {
		mtlif = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), NULL,
			*FString(TEXT(MATERIAL_SHADER_TREE))));
	}
	else if (kind == 'E') {
		mtlif = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), NULL,
			*FString(TEXT(MATERIAL_SHADER_EARTH))));
	}
	//
	else if (alphaMode == 0) {					// Alpha NONE
		//mtlif = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), NULL,
		//	*FString(TEXT(MATERIAL_SHADER_GENERAL))));
    }
	else if (alphaMode == 1) {					// Alpha BLENDING
		if (hasAlpha) {
			mtlif = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), NULL,
				*FString(TEXT(MATERIAL_SHADER_TRANS))));
		}
		else if (transparent < 0.9f) {
			if (transparent < 0.01f) {
				mtlif = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), NULL,
					*FString(TEXT(MATERIAL_SHADER_CUTOFF))));
			}
			else {
				mtlif = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), NULL,
					*FString(TEXT(MATERIAL_SHADER_TRANS))));
			}
		}
	}
	//
	else if (alphaMode == 2 && hasAlpha) {		// Alpha MASKING (Cutoff)
		mtlif = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), NULL,
			*FString(TEXT(MATERIAL_SHADER_CUTOFF))));
	}
	//
	else if (alphaMode == 3 && hasAlpha) {		// Alpha EMISSIVE (not supported)
		mtlif = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), NULL,
			*FString(TEXT(MATERIAL_SHADER_CUTOFF))));
	}

	if (mtlif == NULL) {
		mtlif = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), NULL,
			*FString(TEXT(MATERIAL_SHADER_GENERAL))));
	}

	return mtlif;
}

/**
  インポート元の形式の判定．マテリアルを差し替えてよいインポートかどうかを分類して返す．
  Replace    : 旧 FBX Factory の経路（FBX/OBJ）と，Interchange の OBJ/FBX の経路．差し替える．
  KeepGltf   : glTF/GLB であることが明確な場合．UE 標準のマテリアルを保持する（正常な経路）．
  KeepUnknown: その他の形式，判定できない場合，判定に矛盾がある場合，元ファイルが無い場合．元のマテリアルを保持する．
  reason には判定の理由を返す．判定のためにインポートや再インポートを開始したり，アセットを変更したりはしない．
*/
EOARImportCheck  UOAREditorSubsystem::CheckImportFormat(UFactory* Factory, UStaticMesh* mesh, FString& reason)
{
	if (mesh == NULL) {
		reason = TEXT("no mesh");
		return EOARImportCheck::KeepUnknown;
	}
	UAssetImportData* import_data = mesh->GetAssetImportData();
	if (import_data == NULL) {
		reason = TEXT("no asset import data");
		return EOARImportCheck::KeepUnknown;
	}
	TArray<FString> files = import_data->ExtractFilenames();
	if (files.Num() == 0) {
		reason = TEXT("no source file in asset import data");
		return EOARImportCheck::KeepUnknown;
	}

	// 旧 FBX Factory の経路．この Factory が扱うのは FBX と OBJ だけ
	if (import_data->IsA<UFbxAssetImportData>()) {
		if (Factory != NULL && Factory->IsA<UFbxFactory>()) {
			reason = TEXT("legacy FBX factory (FBX/OBJ)");
			return EOARImportCheck::Replace;
		}
		reason = TEXT("legacy FBX import data without FBX factory");
		return EOARImportCheck::KeepUnknown;
	}

	// Interchange の経路（Factory は NULL で通知される）
	UInterchangeAssetImportData* interchange_data = Cast<UInterchangeAssetImportData>(import_data);
	if (interchange_data == NULL) {
		reason = FString(TEXT("unknown asset import data: ")) + import_data->GetClass()->GetPathName();
		return EOARImportCheck::KeepUnknown;
	}
	if (Factory != NULL) {
		reason = FString(TEXT("interchange import data with factory: ")) + Factory->GetClass()->GetPathName();
		return EOARImportCheck::KeepUnknown;
	}

	// 記録されたパイプラインに glTF 用のものがあれば glTF/GLB
	TArray<UObject*> pipelines = interchange_data->GetPipelines();
	for (UObject* pipeline : pipelines) {
		if (pipeline != NULL && pipeline->GetClass()->GetPathName().Equals(TEXT(INTERCHANGE_GLTF_PIPELINE))) {
			reason = TEXT("glTF pipeline was used");
			return EOARImportCheck::KeepGltf;
		}
	}

	// UE がその元ファイルに使う Translator（インポート時と同じ選択）．すべての元ファイルで OBJ か FBX に一致すること
	UInterchangeManager& manager = UInterchangeManager::GetInterchangeManager();
	FString translator_path;
	for (const FString& file : files) {
		if (file.IsEmpty() || !FPaths::FileExists(file)) {
			reason = FString(TEXT("source file not found: ")) + file;
			return EOARImportCheck::KeepUnknown;
		}
		UInterchangeSourceData* source_data = UInterchangeManager::CreateSourceData(file);
		UInterchangeTranslatorBase* translator = (source_data != NULL) ? manager.GetTranslatorForSourceData(source_data) : NULL;
		if (translator == NULL) {
			reason = FString(TEXT("no translator for: ")) + file;
			return EOARImportCheck::KeepUnknown;
		}
		FString path = translator->GetClass()->GetPathName();
		if (!path.Equals(TEXT(INTERCHANGE_OBJ_TRANSLATOR)) && !path.Equals(TEXT(INTERCHANGE_FBX_TRANSLATOR))) {
			reason = FString(TEXT("translator: ")) + path;
			// glTF/GLB であることが明確なのは，元ファイルが1つで glTF の Translator の場合だけ（複数の元ファイルの混在は矛盾として扱う）
			if (path.Equals(TEXT(INTERCHANGE_GLTF_TRANSLATOR)) && files.Num() == 1) return EOARImportCheck::KeepGltf;
			return EOARImportCheck::KeepUnknown;
		}
		if (!translator_path.IsEmpty() && !translator_path.Equals(path)) {
			reason = TEXT("source files use different translators");
			return EOARImportCheck::KeepUnknown;
		}
		translator_path = path;
	}

	// 念のため，glTF のマテリアル（Interchange の glTF 用の親マテリアルを持つもの）があれば差し替えない（OBJ/FBX の Translator と矛盾するので KeepUnknown）
	int32 num_slots = mesh->GetStaticMaterials().Num();
	for (int32 slot = 0; slot < num_slots; slot++) {
		UMaterialInstance* instance = Cast<UMaterialInstance>(mesh->GetMaterial(slot));
		int32 depth = 0;
		while (instance != NULL && depth++ < 16) {
			UMaterialInterface* parent = instance->Parent;
			if (parent == NULL) break;
			if (parent->GetPathName().StartsWith(TEXT(INTERCHANGE_GLTF_MATERIAL_DIR))) {
				reason = TEXT("glTF material found in the slots");
				return EOARImportCheck::KeepUnknown;
			}
			instance = Cast<UMaterialInstance>(parent);
		}
	}

	reason = FString(TEXT("interchange: ")) + translator_path;
	return EOARImportCheck::Replace;
}