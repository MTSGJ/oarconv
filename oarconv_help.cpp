/*    
*/

#include "oarconv_help.h"


void  oarconv_help(FILE* fp)
{
    fprintf(fp, "\n");
    fprintf(fp, " oarconv ");
    fprintf(fp, "[-i OAR_directory] [-o output_directory] [-a adding_assets_directories_that_separated_by_':'] [-f object_xml_file]\n");
    fprintf(fp, "         [-t terrain_texture_scale] [-c external_convert_command_of_jp2]\n");
    fprintf(fp, "         [-s start_no.] [-e end_no.]\n");
    fprintf(fp, "         [-x shift_of_x_direction] [-y shift_of_y_direction] [-z shift_of_z_direction]\n");
    fprintf(fp, "         [--oar OAR_file]\n");
    fprintf(fp, "         [--dae | --obj | --gltf | --glb | --fbx | --stl] [--unity | --ue] [--dg | --nooffset] [--joint] [--ltree] [--noavatar]\n");
    fprintf(fp, "         [-d] [-v] [-h | --help]\n");
    fprintf(fp, "\n");

    fprintf(fp, "   -i : specify OAR directory. default is %s\n", OART_DEFAULT_INP_DIR);
    fprintf(fp, "   -o : specify output directory. default is %s\n", OART_DEFAULT_DAE_DIR);
    fprintf(fp, "   -f : specify object xml file. only specified file is converted.\n");
    fprintf(fp, "   -a : specify adding assets directories that separated by ':'. default is %s\n", OART_DEFAULT_AST_DIR);
    fprintf(fp, "   -t : specify Terrain texture scale (repeat size of the textures in meters). default is %f\n", TRNT_DEFAULT_TEX_SCALE);
    fprintf(fp, "   -c : specify external convert command from jp2 to other image. default is \"%s\"\n", OART_JP2_DECOMP_COM);
    fprintf(fp, "   -s : specify start number of xml file. default is 0.\n");
    fprintf(fp, "   -e : specify end number of xml file. count from zero. default is -1 (minus number means infinity).\n");
    fprintf(fp, "   -x : specify shift of x direction of all objects. default is 0.0\n");
    fprintf(fp, "   -y : specify shift of y direction of all objects. default is 0.0\n");
    fprintf(fp, "   -z : specify shift of z direction of all objects. default is 0.0\n");

    fprintf(fp, "   --oar : specify OAR file. The -i option has priority.\n");

    fprintf(fp, "   --dae : output Collada DAE file(s).\n");
    fprintf(fp, "   --obj : output Wavefront OBJ file(s).\n");
    fprintf(fp, "   --gltf: output glTF file(s).\n");
    fprintf(fp, "   --glb : output glb file(s). \n");
    fprintf(fp, "   --fbx : output FBX (binary 7.4) file(s). with --joint, the skeletons and skins of rigged meshes are also output.\n");
    fprintf(fp, "   --stl : output STL ASCII file(s).\n");
    fprintf(fp, "   --unity : for Unity Engine.\n");
    fprintf(fp, "   --ue  : for Unreal Engine.\n");
    fprintf(fp, "   --dg  : degenerate shift data to the origin.\n");
    fprintf(fp, "   --tga : use TGA file as texture.\n");
    fprintf(fp, "   --png : use PNG file as texture. (default)\n");
    fprintf(fp, "   --nooffset : same for --dg\n");
    fprintf(fp, "   --joint : Process Joints (DAE, glTF, glb and FBX)\n");
    fprintf(fp, "   --ltree : generate Linden trees with the same shape as the Second Life Viewer. default is billboard trees.\n");
    fprintf(fp, "   --noavatar : do not export avatars. by default, static non-mesh (system) avatars are generated from the appearance notecards in the objects\n");
    fprintf(fp, "                (shape algorithm ported from the Second Life Viewer). each avatar is output as a separate solid object.\n");
    fprintf(fp, "                the avatar data (avatar_lad.xml etc.) are read from character/ in the assets directories.\n");

    fprintf(fp, "   -d : debug mode. display debug information. \n");
    fprintf(fp, "   -v : display version information. \n");
    fprintf(fp, "   -h : display this help messages. \n");
    fprintf(fp, "   --help : display this help messages. \n");
    fprintf(fp, "\n");
    fprintf(fp, " ex.) oarconv -i OAR -a /usr/local/opensim/bin:./assets --dae --unity --joint --tga \n");
    fprintf(fp, " ex.) oarconv -i OAR -a /usr/local/opensim/bin/assets/TexturesAssetSet:./assets --obj --ue --dg -d\n");
    fprintf(fp, " ex.) oarconv -i OAR -s 0 -e 0 --dae --unity # output terrain data only\n");
    fprintf(fp, "\n");

    fflush(fp);
    return;
}

