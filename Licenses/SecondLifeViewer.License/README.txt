Second Life Viewer Source Code
https://github.com/secondlife/viewer

Copyright (C) 2010, Linden Research, Inc.
Licensed under the GNU Lesser General Public License, version 2.1 only (LICENSE.txt).

The following files of OAR Converter contain code ported from the Second Life Viewer
Source Code, and those parts are distributed under the LGPL version 2.1.

    SculptMesher.cpp, SculptMesher.h
        indra/llmath/llvolume.cpp
            sculpt_calc_mesh_resolution(), LLVolume::sculptGenerateMapVertices(),
            LLProfile::genNGon(), LLPath::genNGon(), LLVolumeFace::createSide()
        indra/newview/llviewertexture.cpp, indra/newview/llvovolume.cpp, indra/llimage/llimage.h
            handling of large sculpt maps

    LindenTree.cpp, LindenTree.h
        indra/newview/llvotree.cpp, indra/newview/llvotree.h
            LLVOTree::updateGeometry(), LLVOTree::updateMesh(), LLVOTree::genBranchPipeline(),
            LLVOTree::appendMesh(), LLVOTree::calcNumVerts() (generation of the tree mesh)
        indra/newview/noise.cpp, indra/newview/noise.h
            noise3(), turbulence3(), init() (Perlin noise used for the branch shape)
        indra/newview/app_settings/trees.xml
            parameters of the tree species (copied)

    LindenAvatar.cpp, LindenAvatar.h
        indra/llappearance/llpolymesh.cpp, llpolymorph.cpp
            LLPolyMeshSharedData::loadMesh(), LLPolyMorphData::loadBinary() (.llm files),
            LLPolyMorphTarget::apply() (morph targets and volume morphs)
        indra/llappearance/lldriverparam.cpp, indra/llcharacter/llvisualparam.cpp, indra/llmath/llquantize.h
            LLDriverParam::setWeight(), LLDriverParam::getDrivenWeight(), LLVisualParam::setWeight(), U8_to_F32()
        indra/llappearance/llpolyskeletaldistortion.cpp
            LLPolySkeletalDistortion::setInfo(), apply() (skeletal parameters)
        indra/llappearance/llavatarappearance.cpp, llavatarjointmesh.cpp, llavatarappearancedefines.cpp
            parsing of avatar_lad.xml and avatar_skeleton.xml, computeBodySize(), skin joints,
            constants of the meshes and the baked textures
        indra/llcharacter/lljoint.cpp, indra/llmath/xform.cpp, indra/llmath/llquaternion.cpp
            joint transformations, joint position overrides, mayaQ(), LLQuaternion::setQuat()
        indra/newview/llvoavatar.cpp, llviewerjointmesh.cpp, llskinningutil.cpp
            parseAppearanceMessage(), buildCharacter(), updateCharacter() (pelvis height),
            uploadJointMatrices(), initSkinningMatrixPalette()
        indra/newview/app_settings/shaders/class1/avatar/avatarSkinV.glsl
            getSkinnedTransform() (skinning of the base meshes)

    The avatar data files (indra/newview/character/avatar_lad.xml, avatar_skeleton.xml and *.llm)
    are NOT included in OAR Converter, because their license has not been confirmed. The user copies
    them into character/ of an assets directory (see assets/character/README.txt).

    AvatarTool.cpp is original code of OAR Converter (BSD 3-Clause License). Some decisions in it
    (baked texture indices, IMG_INVISIBLE, the alpha mask cutoff 0.2, the placement of the attachments,
    the skinning of the rigged meshes, the conditions of the joint position overrides and the mapping
    of unknown joints to mPelvis) follow the behavior of the viewer; no viewer code is copied.

LICENSE.txt        : GNU Lesser General Public License, version 2.1 (LICENSE of the viewer repository)
LICENSE-source.txt : doc/LICENSE-source.txt of the viewer repository
