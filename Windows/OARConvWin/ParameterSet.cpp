#include  "stdafx.h"

#include  "ParameterSet.h"


using namespace jbxwl;


void  CParameterSet::init(void)
{
	configFilePath = makeConfigFilePath();
	configSizePath = makeConfigSizePath();

	// Parameters
	oarName       = _T("");
	baseFolder    = GetCurrentFolder();
	oarFolder     = GetCurrentFolder();
	outFolder     = _T(".\\");
	logFolder     = _T(".\\Log");

	startNum      =  1;
	stopNum       = -1;
	outputTerrain = TRUE;
	debugMode     = FALSE;
	noOffset      = FALSE;
	procJoints    = TRUE;
	lindenTree    = FALSE;
	noAvatar      = FALSE;      // 既定はアバターを出力する

	outputEngine  = JBXL_3D_ENGINE_UNITY;
	outputFormat  = JBXL_3D_FORMAT_GLB;
	terrainScale  = TRNT_DEFAULT_TEX_SCALE;
	xShift        = 0.0f;
	yShift        = 0.0f;
	zShift        = 0.0f;

	prefixOAR     = _T("OAR_");
	prefixOUT     = _T("DAE_");
	prefixDAE     = _T("DAE_");
	prefixOBJ     = _T("OBJ_");
	prefixGLTF    = _T("GLTF_");
	prefixGLB     = _T("GLB_");
	prefixFBX     = _T("FBX_");
	prefixSTL     = _T("STL_");
}


void  CParameterSet::readConfigFile(void)
{
	tList* lt = read_index_tList_file_t(configFilePath, ' ');
	if (lt==NULL) return;
	//
	oarFolder     = get_tstr_param_tList (lt, "oarFolder", (LPCTSTR)oarFolder);
	//outFolder     = get_tstr_param_tList (lt, "outFolder", (LPCTSTR)outFolder);
	logFolder     = get_tstr_param_tList (lt, "logFolder", (LPCTSTR)logFolder);

	startNum      = get_int_param_tList  (lt, "startNum", startNum);
	stopNum       = get_int_param_tList  (lt, "stopNum",  stopNum);

	outputTerrain = get_bool_param_tList (lt, "outputTerrain", outputTerrain);
	debugMode     = get_bool_param_tList (lt, "debugMode",  debugMode);
	noOffset      = get_bool_param_tList (lt, "noOffset", noOffset);
	procJoints    = get_bool_param_tList (lt, "procJoints", procJoints);
	lindenTree    = get_bool_param_tList (lt, "lindenTree", lindenTree);
	noAvatar      = get_bool_param_tList (lt, "noAvatar", noAvatar);       // 試験版の systemAvatar キーは使わない（キーが無い場合は出力する）

	outputEngine  = get_int_param_tList  (lt, "outputEngine", outputEngine);
    outputFormat  = get_int_param_tList  (lt, "outputFormat", outputFormat);
	{	// terrainScale は文字列全体が有限の数値であること，float への変換の前に範囲を確認する（不正な値は既定値．キーが無い場合は変えない）．他の設定値は従来どおり
		Buffer sbuf = buffer_key_tList(lt, "terrainScale", 1);
		if (sbuf.buf != NULL) terrainScale = jbxl::TerrainTextureScaleFromString((char*)sbuf.buf);
		free_Buffer(&sbuf);
	}
	{	// xShift 等は，数値でない値（有限でない，ロケールに依存しない変換ができない場合を含む）を NaN や 0.0 にせず，既定値（現在の値）のままにする．
		// 設定ファイルは本プログラムが書くので，不正な値は壊れたファイルとして扱う（キーが無い場合も現在の値のまま）．
		float shift = 0.0f;
		if (get_float_param_tList_checked(lt, "xShift", &shift) > 0) xShift = shift;
		if (get_float_param_tList_checked(lt, "yShift", &shift) > 0) yShift = shift;
		if (get_float_param_tList_checked(lt, "zShift", &shift) > 0) zShift = shift;
	}

	prefixOAR     = get_tstr_param_tList(lt, "prefixOAR", (LPCTSTR)prefixOAR);
	prefixDAE     = get_tstr_param_tList(lt, "prefixDAE", (LPCTSTR)prefixDAE);
	prefixOBJ     = get_tstr_param_tList(lt, "prefixOBJ", (LPCTSTR)prefixOBJ);
	prefixGLTF    = get_tstr_param_tList(lt, "prefixGLTF",(LPCTSTR)prefixGLTF);
	prefixGLB     = get_tstr_param_tList(lt, "prefixGLB", (LPCTSTR)prefixGLB);
	prefixFBX     = get_tstr_param_tList(lt, "prefixFBX", (LPCTSTR)prefixFBX);
	prefixSTL     = get_tstr_param_tList(lt, "prefixSTL", (LPCTSTR)prefixSTL);

	//
	if (outputFormat == JBXL_3D_FORMAT_DAE) {
		prefixOUT = prefixDAE;
	}
	else if (outputFormat == JBXL_3D_FORMAT_OBJ) {
		prefixOUT = prefixOBJ;
	}
	else if (outputFormat == JBXL_3D_FORMAT_GLTF) {
		prefixOUT = prefixGLTF;
	}
	else if (outputFormat == JBXL_3D_FORMAT_GLB) {
		prefixOUT = prefixGLB;
	}
	else if (outputFormat == JBXL_3D_FORMAT_FBX) {
		prefixOUT = prefixFBX;
	}
	else {
		prefixOUT = prefixSTL;
	}
	//
	del_all_tList(&lt);
	return;
}


void  CParameterSet::saveConfigFile(void)
{   
	FILE* fp = tfopen(configFilePath, _T("wb"));
	if (fp==NULL) return;

	// CString
	Buffer tmp = make_Buffer(LNAME);
	copy_ts2Buffer(oarFolder, &tmp);
	fprintf(fp, "oarFolder %s\n", (char*)tmp.buf);
	//copy_ts2Buffer(outFolder, &tmp);
	//fprintf(fp, "outFolder %s\n", (char*)tmp.buf);
	copy_ts2Buffer(logFolder, &tmp);
	fprintf(fp, "logFolder %s\n", (char*)tmp.buf);
	//
	copy_ts2Buffer(prefixOAR, &tmp);
	fprintf(fp, "prefixOAR %s\n", (char*)tmp.buf);
	copy_ts2Buffer(prefixDAE, &tmp);
	fprintf(fp, "prefixDAE %s\n", (char*)tmp.buf);
	copy_ts2Buffer(prefixOBJ, &tmp);
	fprintf(fp, "prefixOBJ %s\n", (char*)tmp.buf);
	copy_ts2Buffer(prefixGLTF, &tmp);
	fprintf(fp, "prefixGLTF %s\n", (char*)tmp.buf);
	copy_ts2Buffer(prefixGLB, &tmp);
	fprintf(fp, "prefixGLB %s\n", (char*)tmp.buf);
	copy_ts2Buffer(prefixFBX, &tmp);
	fprintf(fp, "prefixFBX %s\n", (char*)tmp.buf);
	copy_ts2Buffer(prefixSTL, &tmp);
	fprintf(fp, "prefixSTL %s\n", (char*)tmp.buf);
	//
	free_Buffer(&tmp);

	fprintf(fp, "startNum %d\n", startNum);
	fprintf(fp, "stopNum %d\n",  stopNum);
	//
	fprintf(fp, "outputEngine %d\n", outputEngine);
	fprintf(fp, "outputFormat %d\n", outputFormat);
	fprintf(fp, "terrainScale %f\n", terrainScale);
	fprintf(fp, "xShift %f\n", xShift);
	fprintf(fp, "yShift %f\n", yShift);
	fprintf(fp, "zShift %f\n", zShift);
	//
	if (outputTerrain) fprintf(fp, "outputTerrain %s\n", "TRUE");
	else               fprintf(fp, "outputTerrain %s\n", "FALSE");
	if (noOffset)      fprintf(fp, "noOffset %s\n", "TRUE");
	else               fprintf(fp, "noOffset %s\n", "FALSE");
	if (procJoints)    fprintf(fp, "procJoints %s\n", "TRUE");
	else               fprintf(fp, "procJoints %s\n", "FALSE");
	if (lindenTree)    fprintf(fp, "lindenTree %s\n", "TRUE");
	else               fprintf(fp, "lindenTree %s\n", "FALSE");
	if (noAvatar)      fprintf(fp, "noAvatar %s\n", "TRUE");
	else               fprintf(fp, "noAvatar %s\n", "FALSE");
	if (debugMode)     fprintf(fp, "debugMode %s\n", "TRUE");
	else               fprintf(fp, "debugMode %s\n", "FALSE");
	//
	fflush(fp);
	fclose(fp);
	return;
}


//////////////////////////////////////////////////////////////////
//

void  CParameterSet::readWindowSize(RECT* winsz)
{   
	if (winsz==NULL) return;

	tList* lt = read_index_tList_file_t(configSizePath, ' ');
	if (lt==NULL) return;
	//	
	winsz->left   = (LONG)get_int_param_tList(lt, "windowsPosX",  (int)winsz->left);
	winsz->top	  = (LONG)get_int_param_tList(lt, "windowsPosY",  (int)winsz->top);
	winsz->right  = (LONG)get_int_param_tList(lt, "windowsSizeX", (int)winsz->right);
	winsz->bottom = (LONG)get_int_param_tList(lt, "windowsSizeY", (int)winsz->bottom);

	del_all_tList(&lt);
	return;
}



void  CParameterSet::saveWindowSize(RECT winsz)
{   
	FILE* fp = tfopen(configSizePath, _T("wb"));
	if (fp==NULL) return;

	int wx = winsz.right  - winsz.left;
	int wy = winsz.bottom - winsz.top;
	if (winsz.left>0) fprintf(fp, "windowsPosX  %d\n", winsz.left);
	if (winsz.top>0)  fprintf(fp, "windowsPosY  %d\n", winsz.top);
	if (wx>0)		  fprintf(fp, "windowsSizeX %d\n", wx);
	if (wy>0)		  fprintf(fp, "windowsSizeY %d\n", wy);

	fflush(fp);
	fclose(fp);
	return;
}


CString  CParameterSet::makeConfigFilePath(void)
{
	// Roming
	CString configf = MakeWorkingFolderPath(_T(OARCONV_CONFIG_FILE), FALSE, _T(OARCONV_CONFIG_PATH), TRUE);

	return configf;
}


CString  CParameterSet::makeConfigSizePath(void)
{
	// Roming
	CString configf = MakeWorkingFolderPath(_T(OARCONV_WINSIZE_FILE), FALSE, _T(OARCONV_CONFIG_PATH), TRUE);

	return configf;
}
