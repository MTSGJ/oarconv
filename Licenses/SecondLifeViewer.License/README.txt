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

LICENSE.txt        : GNU Lesser General Public License, version 2.1 (LICENSE of the viewer repository)
LICENSE-source.txt : doc/LICENSE-source.txt of the viewer repository
