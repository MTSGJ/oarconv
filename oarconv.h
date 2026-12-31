/** 
    Convert OAR Files to Collada Files
*/

#include "OARTool.h"
#include "oarconv_help.h"


#define OARCONV_VERSION           "2.0.0" // 2026/12/29 support FBX, Linden Tree and System Avatar
//#define OARCONV_VERSION           "1.9.1" // 2026/12/27 fix Unity and UE related issues
//#define OARCONV_VERSION           "1.8.3" // 2024/09/18 implemented a function to expand OAR file
//#define OARCONV_VERSION           "1.8.2" // 2024/09/15 for complex skeleton
//#define OARCONV_VERSION           "1.8.1" // 2024/09/12 fix Unity/Editor/GLTFAutoCollider.cs, output Folder.
//#define OARCONV_VERSION           "1.8.0" // 2024/09/06 for glTF or FBX
//#define OARCONV_VERSION           "1.7.5" // 2024/05/27 fix OAR file path include spaces
//#define OARCONV_VERSION           "1.7.4" // 2024/05/27 fix stack size, fix spellmiss
//#define OARCONV_VERSION           "1.7.3" // 2024/05/26 add magic string to no offset file name
//#define OARCONV_VERSION           "1.7.2" // 2024/05/23 support object information (center coordiname)
//#define OARCONV_VERSION           "1.7.1" // 2024/05/22 support no offset file
//#define OARCONV_VERSION           "1.7.0" // 2024/05/20 for DAE Joints File
//#define OARCONV_VERSION           "1.6.0" // 2024/04/21 for OBJ File
//#define OARCONV_VERSION           "1.5.0" // 2024/01/26 less texture
//#define OARCONV_VERSION           "1.4.6" // 2024/01/05 Unity 2022 support
//#define OARCONV_VERSION           "1.4.5" // 2020/12/05 for latest JunkBox Library
//#define OARCONV_VERSION           "1.4.4" // 2016/05/11 fix tree rotation bug. regenerate tree images
//#define OARCONV_VERSION           "1.4.3" // 2016/04/28 correct Gray Scale Sculpt Image
//#define OARCONV_VERSION           "1.4.2" // 2015/10/23 support MS Windws
//#define OARCONV_VERSION           "1.4.1" // 2015/09/23 fix memory leak of STLTool, for VS C++
//#define OARCONV_VERSION           "1.4.0" // 2015/09/22 support STL and BREP 
//#define OARCONV_VERSION           "1.3.4" // 2015/09/05 add position offset
//#define OARCONV_VERSION           "1.3.3" // 2015/09/02 fix ProfileCurve and HollowShape Bug
//#define OARCONV_VERSION           "1.3.2" // 2015/08/31 change select shader
//#define OARCONV_VERSION           "1.3.1" // 2015/08/26 support comps->factor of JPEG2000
//#define OARCONV_VERSION           "1.3.0" // 2015/08/23 modify additional name of Texture, for materials
//#define OARCONV_VERSION           "1.2.0" // 2015/08/22 for Unity Shader
//#define OARCONV_VERSION           "1.1.0" // 2015/05/31 for hollow, phantom, texture....
//#define OARCONV_VERSION           "1.0.0" // 2014/10/14 first version

