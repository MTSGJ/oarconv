//
// SelectOARShader for oarconv by Fumi.Iseki 2015-2026 (C) v1.9.4
//
// see also https://github.com/MTSGJ/oarconv
//
// URP: OpenSim (Blinn-Phong) のパラメータから URP の Lit / Unlit の設定を決める．
//      規則は GLB 出力（JunkBox_Lib++ MeshLib/GLTFDataTool.cpp の addMaterialParameters()）と同じ．
//      どちらかを変更する場合は両方を直すこと．
//      メッシュアバターで，Alpha ブレンドかつテクスチャに Alpha がある一般のオブジェクト（髪など）は Unlit の半透明にする
//      （GLB でも KHR_materials_unlit で同じ）．メッシュアバターの判定は oarconv が行い，マテリアル名の属性
//      （byte 12）で渡される．経験的な判定（スキンを持つメッシュ）であり，人型以外も含まれる．
// HDRP, BRP: 従来どおり（v1.7.9 の処理）
// v1.9.1: Unity 6.7 対応．インポート中の CreateAsset() が禁止されたため，マテリアルを Materials フォルダに
//         作らず，モデルに埋め込んで OnPreprocessMaterialDescription() で設定する．
// v1.9.2: 有効なパイプラインの判定を GraphicsSettings.currentRenderPipeline で行う．最初のインポートで
//         Shader.Find() が失敗する場合に，URP のシェーダをパッケージのパスから読み込む．
// v1.9.3: URP で，Alpha ブレンドかつテクスチャに Alpha がある一般のオブジェクトを Unlit の半透明にする（v1.7.9 と同じ）．
//         InitShader() の URP 用の未使用の定義を削除．
// v1.9.4: v1.9.3 の Unlit の半透明を，メッシュアバター（マテリアル名の属性の byte 12 が 1）だけにする．GLB と同じ条件．
//         この属性の無い旧版の DAE では，Unlit の半透明にならない（使うには oarconv で再変換が必要）．
//
//

using UnityEngine;
using UnityEditor;
using UnityEditor.AssetImporters;
using UnityEngine.Rendering;
using System;
using System.IO;



public sealed class SelectOARShader : AssetPostprocessor
{
    private string GeneralShader;
    private string TreeShader;
    private string EarthShader;
    private string TransShader;          // Alpha Blending
    private string TransCutShader;       // Alpha Cutoff

    private const string PhantomFolder  = "Phantoms";

    private float colorRed      = 0.0f;
    private float colorGreen    = 0.0f;
    private float colorBlue     = 0.0f;
    private float transparent   = 1.0f;  //
    private float cutoff        = 0.0f;
    private float cutoffRaw     = 0.0f;  // 0.9 の上限をかける前の値（URP 用．OpenSim の AlphaMaskCutoff/255）
    private float shininess     = 0.0f;
    private float glow          = 0.0f;
    private float bright        = 0.0f;
    private float light         = 0.0f;
    private int   alphaMode     = 0;     // 0: NONE, 1: BLENDING, 2: MASKING, 3: EMISSIVE
    private bool  hasAlpha      = false;
    private float specExp       = 0.0f;  // Glossiness (OpenSim Materials の SpecExp)．古い形式の名前では 0
    private float envIntensity  = 0.0f;  // Environment (OpenSim Materials の EnvIntensity)．古い形式の名前では 0
    private bool  isAvatar      = false; // メッシュアバター（スキン付きメッシュ．経験的な判定で人型以外も含む）．古い形式の名前では false
//  private float shiftU        = 0.0f;
//  private float shiftV        = 0.0f;
//  private float scaleU        = 1.0f;
//  private float scaleV        = 1.0f;
//  private float rotate        = 0.0f;
    private char  kind          = 'O';   // O: Object, T: Tree, G: Grass, E: Earth

    private const string HDRP_Shader     = "HDRP/Lit";
    private const string URP_Shader      = "Universal Render Pipeline/Lit";
    private const string URP_UnlitShader = "Universal Render Pipeline/Unlit";
    private const string URP_ShaderPath  = "Packages/com.unity.render-pipelines.universal/Shaders/";
    private const string BRP_Shader      = "Standard";
    private const string NONE_Shader     = "NONE";


    public SelectOARShader() : base()
    {
        InitShader();
    }



    void OnPreprocessModel()
    {
        //Debug.Log("Unity Version = " + UnityEngine.Application.unityVersion);
        string currentFolder = GetAssetFolder(assetPath);
        ModelImporter modelImporter = assetImporter as ModelImporter;

        // Unity 6.7 では，インポート中（OnAssignMaterialModel など）の AssetDatabase.CreateAsset() が禁止され，
        // ModelImporterMaterialLocation.External も廃止された．そのため Materials フォルダに .mat を作らず，
        // マテリアルはモデルに埋め込み（InPrefab），OnPreprocessMaterialDescription() で設定する．
        // .mat が必要な場合は，Inspector の Materials タブの Extract Materials で取り出せる．
        modelImporter.materialImportMode = ModelImporterMaterialImportMode.ImportViaMaterialDescription;
        modelImporter.materialLocation = ModelImporterMaterialLocation.InPrefab;

        /*
        if (!modelImporter.importSettingsMissing) {
        }
        modelImporter.animationType = ModelImporterAnimationType.None;
        */

        modelImporter.addCollider = true;
        if (currentFolder.EndsWith("/" + PhantomFolder)) {
            modelImporter.addCollider = false;
        }
    }


    /**
     * 有効なレンダーパイプラインの標準シェーダ名を返す．
     * Shader.Find() による存在確認だけでは，URP と HDRP の両方のパッケージが導入されている場合に，
     * 有効でない方を選ぶことがある．そのため，有効なパイプラインアセット（Quality の設定を含む）の型で判定する．
     * パイプラインアセットが無い場合は BRP，未対応の SRP の場合は NONE_Shader．
     */
    static string GetActivePipelineShader()
    {
        RenderPipelineAsset pipeline = GraphicsSettings.currentRenderPipeline;
        if (pipeline == null) return BRP_Shader;

        string type = pipeline.GetType().FullName;
        if (type.StartsWith("UnityEngine.Rendering.HighDefinition.")) return HDRP_Shader;
        if (type.StartsWith("UnityEngine.Rendering.Universal."))      return URP_Shader;
        return NONE_Shader;
    }


    /**
     * シェーダを名前で探す．
     * 新しいプロジェクトの最初のインポートでは，シェーダがまだメモリに読み込まれておらず，Shader.Find() が null を
     * 返すことがある（Unity 6.7 で確認）．その場合，URP のシェーダはパッケージ内のパスから読み込む．
     * URP の FBXMaterialDescriptionPreprocessor もシェーダをアセットのパスから読み込んでいる．
     */
    static Shader FindShader(string name)
    {
        Shader shader = Shader.Find(name);
        if (shader != null) return shader;

        string path = null;
        if      (name == URP_Shader)      path = URP_ShaderPath + "Lit.shader";
        else if (name == URP_UnlitShader) path = URP_ShaderPath + "Unlit.shader";
        if (path != null) shader = AssetDatabase.LoadAssetAtPath<Shader>(path);
        return shader;
    }


    void InitShader()
    {
        string _generalShader = GetActivePipelineShader();
        Shader shdr = null;
        if (_generalShader != NONE_Shader) shdr = FindShader(_generalShader);
        if (shdr == null) {
            GeneralShader = NONE_Shader;
        }
        else {
            GeneralShader = _generalShader;
        }

        //
        if (GeneralShader == HDRP_Shader) {
            TreeShader          = "Unlit/Transparent";
            EarthShader         = "HDRP/Lit";
            TransShader         = "Unlit/Transparent";                                  // Alpha Blending
            TransCutShader      = "Unlit/Transparent";                                  // Alpha Cutoff
        }
        // URP は SetMaterialShader_URP() で URP_Shader と URP_UnlitShader だけを使う
        else if (GeneralShader == BRP_Shader) {
            TreeShader          = "Legacy Shaders/Transparent/Cutout/Soft Edge Unlit";
            EarthShader         = "Standard";
            //TransShader         = "Unlit/Transparent";                                   // Alpha Blending
            //TransShader         = "Legacy Shaders/Transparent/Diffuse";                  // Alpha Blending
            TransShader         = "Legacy Shaders/Transparent/Cutout/Diffuse";           // Alpha Blending
            TransCutShader      = "Legacy Shaders/Transparent/Cutout/Diffuse";           // Alpha Cutoff
        }

        //Debug.Log("General Shadr = " + GeneralShader);
        return;
    }



    // このスクリプトを変更して，モデルを再インポートさせる場合は値を増やす
    public override uint GetVersion()
    {
        return 5;
    }


    /**
     * モデルのマテリアルごとに呼ばれる（ImportViaMaterialDescription）．
     * description.materialName は oarconv が付けたマテリアル名（MATERIAL_xxx_<Base64>）．
     * oarconv 以外のモデル（名前を解析できない）のマテリアルは変更しない．
     */
    void OnPreprocessMaterialDescription(MaterialDescription description, Material material, AnimationClip[] clips)
    {
        if (GeneralShader == NONE_Shader) return;
        if (string.IsNullOrEmpty(description.materialName) || !description.materialName.StartsWith("MATERIAL_")) return;
        if (!getParamsFromMaterialName(description.materialName)) return;
        if (kind != 'O' && kind != 'T' && kind != 'G' && kind != 'E') return;

        // ベースのテクスチャ（URP の前処理は .dae を扱わないため，ここで設定する）
        Texture texture = null;
        TexturePropertyDescription textureProperty;
        if (description.TryGetProperty("DiffuseColor", out textureProperty)) texture = textureProperty.texture;

        material.shader = FindShader(GeneralShader);
        if (texture != null) {
            SetTextureIfExists(material, "_BaseMap", texture);
            SetTextureIfExists(material, "_BaseColorMap", texture);
            SetTextureIfExists(material, "_MainTex", texture);
        }
        material.name = description.materialName;  // SetMaterialShader_*() は名前からパラメータを得る

        if (GeneralShader == HDRP_Shader) {
            SetMaterialShader_HDRP(material);
        }
        else if (GeneralShader == URP_Shader) {
            SetMaterialShader_URP(material);
        }
        else { 
            SetMaterialShader_BRP(material);
        }
    }


    /**
     * High Definition Render Pipeline (HDRP)
     */
    bool SetMaterialShader_HDRP(Material material)
    {
        bool ret = getParamsFromMaterialName(material.name);
        if (!ret) return ret;

        material.shader = Shader.Find(GeneralShader);

        if (kind == 'T' || kind == 'G') {       // Tree or Grass
            material.shader = Shader.Find(TreeShader);
        }
        else if (kind == 'E') {                 // Terrain
            material.shader = Shader.Find(EarthShader);
            if (material.HasProperty("_Smoothness")) material.SetFloat("_Smoothness", 0.0f); // Stop the reflection
        }
        //
        else if (alphaMode == 0) {              // Alpha NONE
            material.shader = Shader.Find(GeneralShader);
        }
        //
        else if (alphaMode == 1) {              // Alpha BLENDING
            if (hasAlpha) {
                material.shader = Shader.Find(TransShader);
            }
            else if (transparent < 0.9f) {
                material.shader = Shader.Find(GeneralShader);
                if (material.HasProperty("_SurfaceType")) material.SetFloat("_SurfaceType", 1.0f);
                if (material.HasProperty("_BlendMode")) material.SetFloat("_BlendMode", 1.0f);
            }
        }
        //
        else if (alphaMode == 2 && hasAlpha) {  // Alpha MASKING (Cutoff)
            material.shader = Shader.Find(TransCutShader);
            if (material.HasProperty("_Cutoff")) {
                if (cutoff > 0.0f) material.SetFloat("_Cutoff", cutoff);
                else               material.SetFloat("_Cutoff", 0.9f);
            }
        }
        //
        else if (alphaMode == 3 && hasAlpha){  // Alpha EMISSIVE (not supported)
        }

        // Color
        if (material.HasProperty("_BaseColor")) {
            material.SetColor("_BaseColor", new Color(colorRed, colorGreen, colorBlue, transparent));
        }
        if (material.HasProperty("_Color")) {
            material.SetColor("_Color", new Color(colorRed, colorGreen, colorBlue, transparent));
        }

        //
        if (bright > 0.5f) {
            if (material.HasProperty("_UseEmissiveIntensity")) material.SetInt("_UseEmissiveIntensity", 1);
            if (material.HasProperty("_EmissiveExposureWeight")) material.SetFloat("_EmissiveExposureWeight", 0.0f);
        }
        //
        if (glow > 0.0f) {
            if (material.HasProperty("_Glossiness")) material.SetFloat("_Glossiness", glow);
        }
        //
        if (shininess > 0.0f) {
            if (material.HasProperty("_Shininess")) {
                material.SetFloat("_Shininess", shininess);
            }
            else if (material.HasProperty("_Metallic")) {
                material.SetFloat("_Metallic", shininess);
                if (material.HasProperty("_Smoothness")) material.SetFloat("_Smoothness", shininess);
            }
        }
        else {
            if (material.HasProperty("_EnableBlendModePreserveSpecularLighting")) {
                material.SetFloat("_EnableBlendModePreserveSpecularLighting", 0.0f);
            }
            if (material.HasProperty("_EnergyConservingSpecularColor")) {
                 material.SetFloat("_EnergyConservingSpecularColor", 0.0f);
            }
        }
        
        return true;
    }


    /**
     * Universal Render Pipeline (URP)
     */
    bool SetMaterialShader_URP(Material material)
    {
        bool ret = getParamsFromMaterialName(material.name);
        if (!ret) return ret;

        // Unlit（ライティングを受けない）にするもの
        //   フルブライト（GLB では KHR_materials_unlit）．地形は対象外
        //   メッシュアバターの一般のオブジェクトで，Alpha ブレンドかつテクスチャに Alpha があるもの（髪など）．
        //   URP の Unlit の半透明にする．GLB（GLTFDataTool.cpp）の KHR_materials_unlit と同じ条件．
        bool unlit = (bright > 0.5f && kind != 'E') || IsUnlitTransparent();
        Shader shader = FindShader(unlit ? URP_UnlitShader : URP_Shader);
        if (shader == null) {
            Debug.LogWarning("SelectOARShader: shader not found: " + (unlit ? URP_UnlitShader : URP_Shader));
            return false;
        }

        Texture baseTex = null;
        if (material.HasProperty("_BaseMap")) baseTex = material.GetTexture("_BaseMap");
        if (baseTex == null && material.HasProperty("_MainTex")) baseTex = material.GetTexture("_MainTex");

        material.shader = shader;
        if (baseTex != null) SetTextureIfExists(material, "_BaseMap", baseTex);

        // Surface: 0 不透明, 1 半透明（Alpha ブレンド）, 2 切り抜き（Alpha Clipping）
        int surface = GetSurfaceType();
        SetFloatIfExists(material, "_Surface",   (surface == 1) ? 1.0f : 0.0f);
        SetFloatIfExists(material, "_Blend",     0.0f);     // Alpha
        SetFloatIfExists(material, "_AlphaClip", (surface == 2) ? 1.0f : 0.0f);
        // 切り抜きの場合だけ，OpenSim の AlphaMaskCutoff をそのまま使う（GLB と同じ．0 なら全ての画素を描画する）．
        // それ以外はシェーダの既定値のままにする．
        if (surface == 2) SetFloatIfExists(material, "_Cutoff", cutoffRaw);

        // Color
        if (material.HasProperty("_BaseColor")) {
            material.SetColor("_BaseColor", new Color(colorRed, colorGreen, colorBlue, transparent));
        }

        if (!unlit) {
            // OpenSim (Blinn-Phong) のマテリアルは金属ではない
            float smoothness = (kind == 'E') ? 0.0f : GetSmoothness();
            bool  specular   = (kind != 'E') && (GetShinyLevel() > 0 || specExp > 0.0f || envIntensity > 0.0f);
            SetFloatIfExists(material, "_Metallic",   0.0f);
            SetFloatIfExists(material, "_Smoothness", smoothness);
            // 光沢の設定が無い面（顔など）は，ハイライトと環境の映り込みを切る
            SetFloatIfExists(material, "_SpecularHighlights",     specular ? 1.0f : 0.0f);
            SetFloatIfExists(material, "_EnvironmentReflections", specular ? 1.0f : 0.0f);

            // グロー: 色 × グロー を発光色にし，ベースのテクスチャを発光マップにも使う
            if (glow > 0.0f && material.HasProperty("_EmissionColor")) {
                material.SetColor("_EmissionColor", new Color(colorRed*glow, colorGreen*glow, colorBlue*glow));
                if (baseTex != null) SetTextureIfExists(material, "_EmissionMap", baseTex);
                EnableRealtimeEmission(material);
            }
        }

        // キーワード，描画順，ブレンドの設定を URP の ShaderGUI で確定させる
        ValidateMaterialWithShaderGUI(material);

        return true;
    }


    /**
     * Unlit の半透明にするもの: メッシュアバターの一般のオブジェクトで，Alpha ブレンドかつテクスチャに Alpha がある（髪など）．
     * 木と草（T/G），地形（E），切り抜き（MASK），アバター以外の一般のオブジェクトは含まない．
     * GLB（GLTFDataTool.cpp の addMaterialParameters()）と同じ条件にすること．
     * メッシュアバターの判定（oarconv の isMeshAvatarSkin()）は経験的なもので，スキンを持つメッシュをすべて対象にするため，
     * 人型以外（アニメッシュの NPC，馬等）も含まれる．判定の属性の無い旧版の DAE では false になる．
     */
    bool IsUnlitTransparent()
    {
        return isAvatar && kind == 'O' && alphaMode == 1 && hasAlpha;
    }


    /**
     * 半透明・切り抜きの判定．GLB 出力（GLTFDataTool.cpp）の alphaMode と同じ規則．
     * @retval 0: 不透明，1: 半透明（Alpha ブレンド），2: 切り抜き（Alpha Clipping）
     */
    int GetSurfaceType()
    {
        if (kind == 'T' || kind == 'G') return 1;               // Tree or Grass
        if (alphaMode == 0) return 0;                           // Alpha NONE（テクスチャのアルファは無視）
        if (alphaMode == 1 && hasAlpha) return 1;               // Alpha BLENDING
        if (alphaMode == 2 && hasAlpha) return 2;               // Alpha MASKING
        return (transparent <= 0.99f) ? 1 : 0;                  // EMISSIVE（未対応）など
    }


    /**
     * レガシーの Shiny の段階．0: なし，1: 低，2: 中，3: 高
     */
    int GetShinyLevel()
    {
        return Mathf.Clamp(Mathf.RoundToInt(shininess*3.0f), 0, 3);   // shininess = Shiny/3
    }


    /**
     * OpenSim (Blinn-Phong) のパラメータから PBR の smoothness (= 1 - roughness) を求める．
     * GLB 出力（GLTFDataTool.cpp の _gltf_smoothness()）と同じ表．どちらかを変更する場合は両方を直すこと．
     *   OpenSim の Materials（Glossiness，Environment）が設定されている場合: Glossiness
     *   それ以外はレガシーの Shiny から: なし 0.0，低 0.3，中 0.5，高 0.7（経験的な値）
     */
    float GetSmoothness()
    {
        if (specExp > 0.0f || envIntensity > 0.0f) return Mathf.Clamp01(specExp);
        float[] shinySmoothness = { 0.0f, 0.3f, 0.5f, 0.7f };
        return shinySmoothness[GetShinyLevel()];
    }


    static void SetFloatIfExists(Material material, string name, float value)
    {
        if (material.HasProperty(name)) material.SetFloat(name, value);
    }


    static void SetTextureIfExists(Material material, string name, Texture texture)
    {
        if (material.HasProperty(name)) material.SetTexture(name, texture);
    }


    /**
     * URP は globalIlluminationFlags の RealtimeDirectEmission（Unity 6.7）で _EMISSION を有効にする．
     * Unity のバージョンによって名前が異なる可能性があるため，名前で探す．
     */
    static void EnableRealtimeEmission(Material material)
    {
        MaterialGlobalIlluminationFlags flag;
        if (Enum.TryParse<MaterialGlobalIlluminationFlags>("RealtimeDirectEmission", out flag) ||
            Enum.TryParse<MaterialGlobalIlluminationFlags>("RealtimeEmissive", out flag)) {
            material.globalIlluminationFlags = flag;
        }
    }


    /**
     * シェーダの ShaderGUI（URP では LitShader，UnlitShader）の ValidateMaterial() を呼び，
     * プロパティに合わせてキーワード，描画順，ブレンドの設定を確定させる．
     * プロパティを設定するだけでは，Inspector で開くまでこれらが反映されないため．
     */
    static void ValidateMaterialWithShaderGUI(Material material)
    {
        MaterialEditor editor = Editor.CreateEditor(material) as MaterialEditor;
        if (editor == null) return;
        try {
            if (editor.customShaderGUI != null) {
                editor.customShaderGUI.ValidateMaterial(material);
            }
            else {
                Debug.LogWarning("SelectOARShader: ShaderGUI not found for " + material.shader.name);
            }
        }
        finally {
            UnityEngine.Object.DestroyImmediate(editor);
        }
    }


    static string GetAssetFolder(string path)
    {
        string folder = Path.GetDirectoryName(path);
        if (folder == null) return "";
        return folder.Replace('\\', '/');
    }


    /**
     * Bult-in Render Pioeline  (BRP)
     */
    bool SetMaterialShader_BRP(Material material)
    {
        bool ret = getParamsFromMaterialName(material.name);
        if (!ret) return false;

        material.shader = Shader.Find(GeneralShader);

        if (kind == 'T' || kind == 'G') {       // Tree or Grass
            material.shader = Shader.Find(TreeShader);
        }
        else if (kind == 'E') {                 // Terrain
            material.shader = Shader.Find(EarthShader);
        }
        //
        else if (alphaMode == 0) {              // Alpha NONE
            material.shader = Shader.Find(GeneralShader);
        }
        //
        else if (alphaMode == 1) {              // Alpha BLENDING
            if (hasAlpha) {
                material.shader = Shader.Find(TransShader);
            }
            else if (transparent < 0.9f) {
                if (transparent < 0.01f) material.shader = Shader.Find(TransCutShader);
                if (material.HasProperty("_Surface")) {
                    material.SetFloat("_Surface", 1.0f);
                    material.SetOverrideTag("RenderType", "Transparent");
                }
            }
        }
        //
        else if (alphaMode == 2 && hasAlpha) {  // Alpha MASKING (Cutoff)
            material.shader = Shader.Find(TransCutShader);
            if (material.HasProperty("_Cutoff")) {
                if (cutoff > 0.0f) material.SetFloat("_Cutoff", cutoff);
                else               material.SetFloat("_Cutoff", 0.9f);
            }
        }
        //
        else if (alphaMode == 3 && hasAlpha) {  // Alpha EMISSIVE (not supported)
        }

        // Color
        if (material.HasProperty("_BaseColor")) {
            material.SetColor("_BaseColor", new Color(colorRed, colorGreen, colorBlue, transparent));
        }
        if (material.HasProperty("_Color")) {
            material.SetColor("_Color", new Color(colorRed, colorGreen, colorBlue, transparent));
        }

        /*
        if (bright > 0.5f) {	// 0.0 or 1.0
            material.globalIlluminationFlags = MaterialGlobalIlluminationFlags.BakedEmissive;
            //material.EnableKeyword("_EMISSION");
            if (material.HasProperty("_EmissionColor")) {
                material.SetColor("_EmissionColor", new Color(colorRed, colorGreen, colorBlue, transparent));
            }
        }*/
        /*
        if (glow > 0.0f) {
            if (material.HasProperty("_Glossiness")) material.SetFloat("_Glossiness", glow);
        }*/
        //
        if (shininess > 0.0f) {
            if (material.HasProperty("_Shininess")) {
                material.SetFloat("_Shininess", shininess);
            }
            else if (material.HasProperty("_Metallic")) {
                material.SetFloat("_Metallic", shininess);
                if (material.HasProperty("_Glossiness")) material.SetFloat("_Glossiness", shininess);
            }
        }
        else {
            if (material.HasProperty("_SpecularHighlights")) material.SetFloat("_SpecularHighlights", 0.0f);
            //if (material.HasProperty("_GlossyReflections"))  material.SetFloat("_GlossyReflections",  0.0f);
        }

        return true;
    }



    private bool getParamsFromMaterialName(string name)
    {
        bool  ret = false;
        int atr_len = 32;    // MTRL_ATTR_LEN /3*4 (36/3*4 = 32)
        //
        if (name.Length >= atr_len) {
            string sub = name.Substring(name.Length - atr_len, atr_len);
            string enc = sub.Replace('-', '/');
            enc = enc.Replace('$', '/');           // for old version
            //
            if (enc.Length == atr_len) {
                try {
                    byte[] dec = Convert.FromBase64String(enc);    // MTRL_ATTR_LEN (32/4*3 = 24)
                    colorRed    = 1.0f - (float)dec[0] / 255.0f;
                    colorGreen  = 1.0f - (float)dec[1] / 255.0f;
                    colorBlue   = 1.0f - (float)dec[2] / 255.0f;
                    transparent = 1.0f - (float)dec[3] / 255.0f;
                    cutoff      = (float)dec[4] / 255.0f;
                    cutoffRaw   = cutoff;
                    shininess   = (float)dec[5] / 255.0f;
                    glow        = (float)dec[6] / 255.0f;
                    bright      = (float)dec[7] / 255.0f;
                    light       = (float)dec[8] / 255.0f;
                    alphaMode   = (int)dec[9]/10;           // 0: NONE, 1: BLENDING, 2: MASKING, 3: EMISSIVE
                    int has_alp = (int)dec[9]%10;           // 0: No, 1: YES
                    specExp      = (float)dec[10] / 255.0f; // Glossiness．古い形式の名前では 0
                    envIntensity = (float)dec[11] / 255.0f; // Environment．古い形式の名前では 0
                    isAvatar     = (dec[12] & 0x01) != 0;   // メッシュアバター．古い形式の名前では 0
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
                    kind = (char)dec[23];
                    
                    if (cutoff > 0.9f) cutoff = 0.9f;
                    if (has_alp == 1) hasAlpha = true;
                    else              hasAlpha = false;
                    ret = true;
                }
                catch {
                    UnityEngine.Debug.Log("SelectOARShader: Base64 Decode Error = " + enc);
                }
            }
        }
        return ret;
    }
    
}
